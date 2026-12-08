#pragma once

// Xbox UWP playback through XAudio2 2.9.
//
// SDL3's WinRT WASAPI backend never returns from SDL_OpenAudioDevice on the console: the game
// thread blocks in WASAPI_ProxyToManagementThread waiting on a semaphore that the management
// thread cannot complete, because ActivateAudioInterfaceAsync never finishes for playback
// endpoints. Bounding the waits inside the management thread (the earlier fix) is not enough --
// the unbounded wait is on the caller's side, so the process still wedges with no log line.
//
// XAudio2 2.9 is the native Xbox Series X|S UWP audio API: it is the console's own mixer, it does
// not go through WASAPI activation at all, and it opens in well under a millisecond. This backend
// renders with the same callback the SDL path used, so nothing above it changes.
//
// Every failure path returns false with an HRESULT in the log. A dead audio device must degrade to
// silent gameplay, never to a hang.

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace pt::audio::uwp {

class XAudio2Output {
public:
    // Same contract as AudioOutput::RenderFunction: fill `interleaved` with `frames * channels`
    // floats of interleaved 32-bit float PCM.
    using RenderFunction = std::function<void(float* interleaved, uint32_t frames, uint32_t channels)>;

    XAudio2Output() = default;
    ~XAudio2Output();
    XAudio2Output(const XAudio2Output&) = delete;
    XAudio2Output& operator=(const XAudio2Output&) = delete;

    // Opens the mastering voice and one source voice, then starts the ring. Returns false (with
    // the failing call and its HRESULT logged) when the console refuses any step.
    bool Open(uint32_t sample_rate, uint32_t channels, RenderFunction render);

    // Stops and tears everything down. Safe to call twice, and safe on a half-opened instance.
    void Close();
    bool StopEngine();
    bool StartEngine();

    bool IsOpen() const { return source_voice_ != nullptr; }
    uint32_t Channels() const { return channels_; }
    uint32_t SampleRate() const { return sample_rate_; }
    const std::string& DeviceName() const { return device_name_; }

    // Render callbacks served so far, as a liveness breadcrumb for the boot log.
    uint64_t RenderedBuffers() const { return rendered_buffers_.load(std::memory_order_relaxed); }

private:
    // Fills `frames` of the given ring slot from render_ and resubmits it. Called from the
    // public Open() while priming and from the XAudio2 mixer thread for refills.
    bool SubmitBuffer(void* buffer, uint32_t frames);

    void Log(const char* text) const;

    // The IXAudio2VoiceCallback implementation lives in the .cpp (it needs <xaudio2.h>); this is
    // the pointer we hand to CreateSourceVoice and must outlive the source voice.
    friend struct VoiceCallback;
    void* callback_ = nullptr;

    void* engine_ = nullptr;           // IXAudio2*
    void* mastering_voice_ = nullptr;  // IXAudio2MasteringVoice*
    void* source_voice_ = nullptr;     // IXAudio2SourceVoice*

    // Set while Close() tears the ring down, so a mixer-thread refill cannot resubmit into a
    // voice that is being destroyed.
    std::atomic<bool> closing_{false};
    std::atomic<bool> engine_stopped_{false};

    RenderFunction render_;
    uint32_t channels_ = 2;
    uint32_t sample_rate_ = 48000;

    // Three-buffer ring: two queued while one is being filled. Plain storage keeps <xaudio2.h>
    // out of every translation unit that includes this header.
    std::vector<std::vector<float>> ring_;
    std::atomic<uint64_t> rendered_buffers_{0};
    std::string device_name_;
};

// PLM callbacks operate on the active UWP XAudio2 engine(s) without exposing IXAudio2 to
// the C++/CX shell translation unit.
void SuspendActiveEngines() noexcept;
void ResumeActiveEngines() noexcept;

}
