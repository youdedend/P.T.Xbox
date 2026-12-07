#!/usr/bin/env python3
"""Harden ImGui's SDL3 backend event path for the Xbox UWP startup loop.

``ImGui_ImplSDL3_ProcessEvent()`` asserts the platform backend data exists but the
assert is compiled out in Release, and then dereferences it (``bd->WantUpdateMonitors``,
``bd->WantUpdateGamepadsList``) *before* any null check. On the console the first
frame after "boot: audio devices" pumps events while that data is being set up; a null
``bd`` there is a write to address 0x18 -> 0xC0000005. The UWP build (asserts off, no
step debugger) goes through this patched copy instead of the upstream file.
"""

from __future__ import annotations

import argparse
import pathlib
import sys


def patch_source(src: str) -> str:
    src = src.replace("\r\n", "\n")

    # The backend-data getter already returns nullptr when the ImGui context or the
    # platform backend is not up; make every caller treat that as "not for us".
    old = """    ImGui_ImplSDL3_Data* bd = ImGui_ImplSDL3_GetBackendData();
    IM_ASSERT(bd != nullptr && "Context or backend not initialized! Did you call ImGui_ImplSDL3_Init()?");
    ImGuiIO& io = ImGui::GetIO();
"""
    new = """    ImGui_ImplSDL3_Data* bd = ImGui_ImplSDL3_GetBackendData();
    // UWP: the asserts are compiled out in Release, so the null check has to be real.
    // A missing platform backend must drop the event, not write through a null pointer.
    if (bd == nullptr)
        return false;
    ImGuiIO& io = ImGui::GetIO();
"""
    if old not in src:
        raise RuntimeError("Could not find the ImGui_ImplSDL3_ProcessEvent backend-data block")
    src = src.replace(old, new, 1)

    return src


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--input", type=pathlib.Path, required=True)
    ap.add_argument("--out-dir", type=pathlib.Path, required=True)
    args = ap.parse_args()
    args.out_dir.mkdir(parents=True, exist_ok=True)
    patched = patch_source(args.input.read_text(encoding="utf-8"))
    (args.out_dir / "imgui_impl_sdl3_uwp.cpp").write_text(patched, encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
