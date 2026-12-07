> **Xbox UWP guardrails (read before changing platform code):** [docs/XBOX_LANDMINES.md](docs/XBOX_LANDMINES.md)

# Repository Agent Notes

- Preserve the Xbox UWP AppContainer import audit and the signed MSIX CI path.
- Do not weaken UWP API/import restrictions to make a build pass.
- Run `python3 tests/audit_uwp_imports_test.py` and `python3 scripts/xbox_preflight_audit.py . --scorecard` for Xbox-facing changes.
- Keep `PT_XBOX_UWP` on the inbox D3D12 FL 11_0 / SM 6.4 path; do not use desktop Agility SDK, Vulkan, DXR, or unrestricted Win32 APIs in UWP code.
