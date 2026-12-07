#!/usr/bin/env python3
"""Bound the WinRT WASAPI waits so a stuck audio activation degrades to silence, not a hang.

On Xbox UWP `ActivateAudioInterfaceAsync` is not reliably supported for playback endpoints:
for some device/format combinations the completion callback never fires. SDL3's WinRT
backend then blocks forever in three places, and because the caller is the WASAPI
management thread while the game's main thread is blocked in SDL_OpenAudioDevice(), the
whole process wedges (verified on Xbox Series S: the log stops dead at
"audio: opening playback", no fault, no further output).

The three unbounded waits and their bounded replacements:

  SDL_WasapiActivationHandler::WaitForCompletion   -> 5 s, then report failure
  SDL_WasapiDeviceEventHandler::WaitForCompletion  -> 2 s (device enumeration; console
                                                     fires these on CoreWindow startup)

A timeout makes SDL_OpenAudioDevice() return 0 with an error instead of hanging, which the
port already handles by continuing without sound (the audio path probes several channel
layouts and falls back to silent playback).
"""

from __future__ import annotations

import argparse
import pathlib
import sys

# Xbox is slow to cold-start the audio stack; 5 s is generous but finite.
ACTIVATION_TIMEOUT_MS = 5000
ENUMERATION_TIMEOUT_MS = 2000


def patch_source(src: str) -> str:
    src = src.replace("\r\n", "\n")

    # The class declaration must agree with the new bool return type.
    old_decl = """    void WaitForCompletion();
private:
    SDL_Semaphore *completion_semaphore;"""
    new_decl = """    bool WaitForCompletion();
private:
    SDL_Semaphore *completion_semaphore;"""
    if old_decl not in src:
        raise RuntimeError("Could not find the SDL_WasapiActivationHandler declaration")
    src = src.replace(old_decl, new_decl, 1)

    # 1. Activation handler: the blocking one that wedges SDL_OpenAudioDevice.
    old = """void SDL_WasapiActivationHandler::WaitForCompletion()
{
    if (completion_semaphore) {
        SDL_WaitSemaphore(completion_semaphore);
        SDL_DestroySemaphore(completion_semaphore);
        completion_semaphore = NULL;
    }
}
"""
    new = f"""bool SDL_WasapiActivationHandler::WaitForCompletion()
{{
    if (!completion_semaphore) {{
        return true;
    }}
    // Xbox UWP: ActivateAudioInterfaceAsync does not always complete for playback
    // endpoints, and this runs on the WASAPI management thread while the main thread
    // waits in SDL_OpenAudioDevice(). An unbounded wait wedges the whole process.
    const bool completed = SDL_WaitSemaphoreTimeout(completion_semaphore, {ACTIVATION_TIMEOUT_MS});
    if (completed) {{
        SDL_DestroySemaphore(completion_semaphore);
        completion_semaphore = NULL;
    }}
    // On a timeout the WinRT callback may still fire later on another thread. The semaphore is
    // deliberately left alive so that late SDL_SignalSemaphore() cannot touch freed memory:
    // leaking one semaphore per failed activation beats a use-after-free on the console.
    return completed;
}}
"""
    if old not in src:
        raise RuntimeError("Could not find SDL_WasapiActivationHandler::WaitForCompletion")
    src = src.replace(old, new, 1)

    # Report a timeout as an activation failure instead of reading a half-built client.
    old2 = """    // !!! FIXME: the problems in SDL2 that needed this to be synchronous are _probably_ solved by SDL3, and this can block indefinitely if a user prompt is shown to get permission to use a microphone.
    handler.Get()->WaitForCompletion();  // block here until we have an answer, so this is synchronous to us after all.
"""
    new2 = f"""    // Bounded wait (see SDL_WasapiActivationHandler::WaitForCompletion): on Xbox the
    // completion callback can never arrive, and blocking here wedges the process. On a timeout
    // the async operation is not finished, so its result must not be read -- bail out and let
    // the caller fall through to silent playback.
    if (!handler.Get()->WaitForCompletion()) {{
        async->Release();
        return SDL_SetError("WASAPI audio activation timed out after {ACTIVATION_TIMEOUT_MS} ms; continuing without sound");
    }}
"""
    if old2 not in src:
        raise RuntimeError("Could not find the ActivateAudioInterfaceAsync WaitForCompletion call")
    src = src.replace(old2, new2, 1)

    # 2. Device enumeration handler: same hazard while DeviceWatcher feeds the list.
    old3 = """void SDL_WasapiDeviceEventHandler::WaitForCompletion()
{
    if (this->completed_semaphore) {
        SDL_WaitSemaphore(this->completed_semaphore);
        SDL_DestroySemaphore(this->completed_semaphore);
        this->completed_semaphore = nullptr;
    }
}
"""
    new3 = f"""void SDL_WasapiDeviceEventHandler::WaitForCompletion()
{{
    if (this->completed_semaphore) {{
        // Bounded for the same reason as the activation handler: a console that never
        // delivers the watcher callback must not wedge initialization. We continue with
        // whatever devices arrived before the deadline.
        const bool completed = SDL_WaitSemaphoreTimeout(this->completed_semaphore, {ENUMERATION_TIMEOUT_MS});
        if (completed) {{
            // Same ownership rule as the activation handler: a late watcher callback must not
            // signal a destroyed semaphore, so only tear it down once the wait really finished.
            SDL_DestroySemaphore(this->completed_semaphore);
            this->completed_semaphore = nullptr;
        }}
    }}
}}
"""
    if old3 not in src:
        raise RuntimeError("Could not find SDL_WasapiDeviceEventHandler::WaitForCompletion")
    src = src.replace(old3, new3, 1)

    return src


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--input", type=pathlib.Path, required=True)
    ap.add_argument("--out", type=pathlib.Path, required=True)
    args = ap.parse_args()
    patched = patch_source(args.input.read_text(encoding="utf-8"))
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(patched, encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
