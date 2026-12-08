// Xbox UWP playback through XAudio2 2.9 -- see uwp_audio_xaudio2.h for why SDL's WASAPI path had
// to be replaced on the console.

#include "engine/audio/uwp_audio_xaudio2.h"

#ifdef PT_XBOX_UWP

#include <xaudio2.h>

#include <algorithm>
#include <cstring>
#include <mutex>

#include "engine/core/log.h"

namespace pt::audio::uwp {

namespace {

// 48 kHz / 2 ch at ~10 ms per buffer: small enough that latency stays imperceptible, large enough
// that the mixer thread is not woken more than a few hundred times a second.
constexpr uint32_t kBufferFrames = 480;
constexpr uint32_t kRingBuffers = 3;

const char* HResultName(long result) {
    switch (static_cast<unsigned long>(result)) {
        case 0x80070005UL: return "E_ACCESSDENIED";
        case 0x8007000EUL: return "E_OUTOFMEMORY";
        case 0x80070057UL: return "E_INVALIDARG";
        case 0x80040110UL: return "CLASS_E_NOAGGREGATION";
        case 0x88960001UL: return "XAUDIO2_E_INVALID_CALL";
        case 0x88960002UL: return "XAUDIO2_E_XMA_DECODER_ERROR";
        case 0x88960003UL: return "XAUDIO2_E_XAPO_CREATION_FAILED";
        case 0x88960004UL: return "XAUDIO2_E_DEVICE_INVALIDATED";
        default: return "unknown";
    }
}

IXAudio2* Engine(void* raw) { return static_cast<IXAudio2*>(raw); }
IXAudio2SourceVoice* SourceVoice(void* raw) { return static_cast<IXAudio2SourceVoice*>(raw); }

std::mutex g_active_engines_mutex;
std::vector<XAudio2Output*> g_active_engines;
bool g_engines_suspended = false;

void RegisterActiveEngine(XAudio2Output* output) {
    if (!output) return;
    std::lock_guard lock(g_active_engines_mutex);
    if (std::find(g_active_engines.begin(), g_active_engines.end(), output) == g_active_engines.end()) {
        g_active_engines.push_back(output);
    }
    // Open can overlap a PLM transition. If it finished after the suspend notification,
    // immediately stop the just-created engine instead of leaving audio running in the background.
    if (g_engines_suspended) output->StopEngine();
}

void UnregisterActiveEngine(XAudio2Output* output) {
    std::lock_guard lock(g_active_engines_mutex);
    std::erase(g_active_engines, output);
}

}  // namespace

// XAudio2 signals buffer completion through this interface. Without it there is no refill
// callback at all, and a ring of any size drains after one trip. The instance is owned by the
// XAudio2Output and released only after the source voice is destroyed.
struct VoiceCallback final : IXAudio2VoiceCallback {
    explicit VoiceCallback(XAudio2Output* owner) : owner_(owner) {}

    void STDMETHODCALLTYPE OnBufferEnd(void* buffer_context) override {
        if (owner_ != nullptr && buffer_context != nullptr) {
            owner_->SubmitBuffer(buffer_context, kBufferFrames);
        }
    }

    // The rest are required by the interface and deliberately do nothing: the ring is
    // self-refilling, and a stream end would mean the renderer stopped producing.
    void STDMETHODCALLTYPE OnBufferStart(void*) override {}
    void STDMETHODCALLTYPE OnLoopEnd(void*) override {}
    void STDMETHODCALLTYPE OnVoiceProcessingPassStart(UINT32) override {}
    void STDMETHODCALLTYPE OnVoiceProcessingPassEnd() override {}
    void STDMETHODCALLTYPE OnStreamEnd() override {}
    void STDMETHODCALLTYPE OnVoiceError(void*, HRESULT error) override {
        LogWarn("audio: xaudio2: voice error hr=0x{:08X} ({}); the ring keeps refilling",
                static_cast<unsigned long>(error), HResultName(error));
    }

    void Detach() { owner_ = nullptr; }

private:
    XAudio2Output* owner_ = nullptr;
};

XAudio2Output::~XAudio2Output() {
    Close();
}

void XAudio2Output::Log(const char* text) const {
    LogInfo("audio: xaudio2: {}", text);
}

bool XAudio2Output::Open(uint32_t sample_rate, uint32_t channels, RenderFunction render) {
    Close();
    closing_.store(false, std::memory_order_release);
    engine_stopped_.store(false, std::memory_order_release);
    render_ = std::move(render);
    sample_rate_ = sample_rate;
    channels_ = channels;

    // --- IXAudio2Create ------------------------------------------------------------------
    // This spins up the console's own mixer; unlike WASAPI activation it is a plain in-process
    // call with no management thread and no async completion to wait for.
    LogInfo("audio: xaudio2: creating engine ({} Hz, {} ch)", sample_rate_, channels_);
    IXAudio2* engine = nullptr;
    HRESULT hr = XAudio2Create(&engine, 0, XAUDIO2_DEFAULT_PROCESSOR);
    if (FAILED(hr) || engine == nullptr) {
        LogWarn("audio: xaudio2: XAudio2Create failed hr=0x{:08X} ({}); playing without sound",
                static_cast<unsigned long>(hr), HResultName(hr));
        return false;
    }
    engine_ = engine;
    Log("XAudio2Create ok");

    // --- CreateMasteringVoice ------------------------------------------------------------
    IXAudio2MasteringVoice* mastering = nullptr;
    hr = engine->CreateMasteringVoice(&mastering, channels_, sample_rate_, 0, nullptr, nullptr,
                                      AudioCategory_GameEffects);
    if (FAILED(hr) || mastering == nullptr) {
        LogWarn("audio: xaudio2: CreateMasteringVoice failed hr=0x{:08X} ({}); playing without sound",
                static_cast<unsigned long>(hr), HResultName(hr));
        Close();
        return false;
    }
    mastering_voice_ = mastering;

    // Log the format the console actually granted, so a mismatch is visible rather than audible.
    XAUDIO2_VOICE_DETAILS details{};
    mastering->GetVoiceDetails(&details);
    device_name_ = "Xbox XAudio2 mastering voice";
    LogInfo("audio: xaudio2: CreateMasteringVoice ok -- {} Hz, {} ch", details.InputSampleRate,
            details.InputChannels);

    // --- CreateSourceVoice ---------------------------------------------------------------
    // IEEE float at the renderer's own rate: no conversion stage, so what P.T. mixes is what the
    // console plays.
    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
    format.nChannels = static_cast<WORD>(channels_);
    format.nSamplesPerSec = sample_rate_;
    format.wBitsPerSample = 32;
    format.nBlockAlign = static_cast<WORD>(channels_ * sizeof(float));
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;
    format.cbSize = 0;

    auto* callback = new VoiceCallback(this);
    callback_ = callback;

    IXAudio2SourceVoice* source = nullptr;
    hr = engine->CreateSourceVoice(&source, &format, 0, XAUDIO2_DEFAULT_FREQ_RATIO, callback, nullptr, nullptr);
    if (FAILED(hr) || source == nullptr) {
        LogWarn("audio: xaudio2: CreateSourceVoice failed hr=0x{:08X} ({}); playing without sound",
                static_cast<unsigned long>(hr), HResultName(hr));
        Close();
        return false;
    }
    source_voice_ = source;
    LogInfo("audio: xaudio2: CreateSourceVoice ok -- {} Hz, {} ch IEEE float", sample_rate_, channels_);

    // --- Prime the ring ------------------------------------------------------------------
    // Two buffers must be queued before Start: XAudio2 only signals OnBufferEnd for a buffer that
    // actually finished, so a one-buffer ring would starve after the first ~10 ms of sound.
    ring_.assign(kRingBuffers, std::vector<float>(static_cast<size_t>(kBufferFrames) * channels_, 0.0f));
    for (uint32_t i = 0; i < kRingBuffers - 1; ++i) {
        if (!SubmitBuffer(ring_[i].data(), kBufferFrames)) {
            Close();
            return false;
        }
    }

    hr = source->Start(0);
    if (FAILED(hr)) {
        LogWarn("audio: xaudio2: Start failed hr=0x{:08X} ({}); playing without sound",
                static_cast<unsigned long>(hr), HResultName(hr));
        Close();
        return false;
    }

    RegisterActiveEngine(this);
    LogInfo("audio: xaudio2: playing -- {} Hz, {} ch, {} buffers of {} frames ({} ms each)", sample_rate_,
            channels_, kRingBuffers, kBufferFrames, (kBufferFrames * 1000) / sample_rate_);
    return true;
}

bool XAudio2Output::SubmitBuffer(void* buffer, uint32_t frames) {
    if (closing_.load(std::memory_order_acquire) || source_voice_ == nullptr || buffer == nullptr) {
        return false;
    }

    // Runs on the caller's thread while priming and on XAudio2's mixer thread afterwards; the
    // render function does its own locking, exactly as it did from SDL's audio callback.
    auto* samples = static_cast<float*>(buffer);
    if (render_) {
        render_(samples, frames, channels_);
    } else {
        std::memset(samples, 0, sizeof(float) * frames * channels_);
    }

    // Re-check: Close() may have started between the render and here.
    if (closing_.load(std::memory_order_acquire) || source_voice_ == nullptr) {
        return false;
    }

    XAUDIO2_BUFFER submit{};
    submit.AudioBytes = frames * channels_ * static_cast<uint32_t>(sizeof(float));
    submit.pAudioData = static_cast<const BYTE*>(buffer);
    submit.pContext = buffer;
    const HRESULT hr = SourceVoice(source_voice_)->SubmitSourceBuffer(&submit, nullptr);
    if (FAILED(hr)) {
        LogWarn("audio: xaudio2: SubmitSourceBuffer failed hr=0x{:08X} ({})", static_cast<unsigned long>(hr),
                HResultName(hr));
        return false;
    }
    rendered_buffers_.fetch_add(1, std::memory_order_relaxed);
    return true;
}

void XAudio2Output::Close() {
    // Stop refills first, then detach the callback, so no mixer thread can re-enter the ring
    // while it is being freed. Unregister under the same lock held by the PLM callbacks so the
    // engine cannot be stopped or restarted while its COM object is being destroyed.
    closing_.store(true, std::memory_order_release);
    UnregisterActiveEngine(this);

    if (source_voice_ != nullptr) {
        auto* source = SourceVoice(source_voice_);
        source->Stop(0);
        source->FlushSourceBuffers();
        source->DestroyVoice();
        source_voice_ = nullptr;
    }
    if (callback_ != nullptr) {
        static_cast<VoiceCallback*>(callback_)->Detach();
        delete static_cast<VoiceCallback*>(callback_);
        callback_ = nullptr;
    }
    if (mastering_voice_ != nullptr) {
        static_cast<IXAudio2MasteringVoice*>(mastering_voice_)->DestroyVoice();
        mastering_voice_ = nullptr;
    }
    if (engine_ != nullptr) {
        Engine(engine_)->Release();
        engine_ = nullptr;
    }
    ring_.clear();
    render_ = {};
    device_name_.clear();
    engine_stopped_.store(false, std::memory_order_release);
}

bool XAudio2Output::StopEngine() {
    if (engine_ == nullptr) return false;
    if (engine_stopped_.exchange(true, std::memory_order_acq_rel)) return true;
    Engine(engine_)->StopEngine();
    LogInfo("audio: xaudio2: engine stopped for UWP suspension");
    return true;
}

bool XAudio2Output::StartEngine() {
    if (engine_ == nullptr) return false;
    if (!engine_stopped_.exchange(false, std::memory_order_acq_rel)) return true;
    const HRESULT hr = Engine(engine_)->StartEngine();
    if (FAILED(hr)) {
        engine_stopped_.store(true, std::memory_order_release);
        LogWarn("audio: xaudio2: StartEngine on UWP resume failed hr=0x{:08X} ({})",
                static_cast<unsigned long>(hr), HResultName(hr));
        return false;
    }
    LogInfo("audio: xaudio2: engine restarted after UWP resume");
    return true;
}

void SuspendActiveEngines() noexcept {
    std::lock_guard lock(g_active_engines_mutex);
    g_engines_suspended = true;
    for (XAudio2Output* output : g_active_engines) {
        if (output) output->StopEngine();
    }
}

void ResumeActiveEngines() noexcept {
    std::lock_guard lock(g_active_engines_mutex);
    g_engines_suspended = false;
    for (XAudio2Output* output : g_active_engines) {
        if (output) output->StartEngine();
    }
}

}  // namespace pt::audio::uwp

#endif  // PT_XBOX_UWP
