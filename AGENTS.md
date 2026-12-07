## MANDATORY PRE-TASK PLAYBOOK SYNC (before every task)

Before starting any new task, sync with the Xbox UWP playbook (https://github.com/youdedend/xbox-uwp-playbook):

1. `git ls-remote https://github.com/youdedend/xbox-uwp-playbook.git refs/heads/main` (or `gh api repos/youdedend/xbox-uwp-playbook/commits/main --jq '.sha'`) for the latest `main` SHA.
2. Compare it with `.xbox_playbook_sha`. If new commits exist, inspect the diff, sync the updated `scripts/xbox_preflight_audit.py` and `docs/XBOX_LANDMINES.md`, then save the new SHA to `.xbox_playbook_sha`.

> **Xbox UWP guardrails (read before changing platform code):** [docs/XBOX_LANDMINES.md](docs/XBOX_LANDMINES.md)

# Repository Agent Notes

- Preserve the Xbox UWP AppContainer import audit and the signed MSIX CI path.
- Do not weaken UWP API/import restrictions to make a build pass.
- Run `python3 tests/audit_uwp_imports_test.py` and `python3 scripts/xbox_preflight_audit.py . --scorecard` for Xbox-facing changes.
- Keep `PT_XBOX_UWP` on the inbox D3D12 FL 11_0 / SM 6.4 path; do not use desktop Agility SDK, Vulkan, DXR, or unrestricted Win32 APIs in UWP code.
- Never select the console GPU by desktop VRAM minimums, `VendorId == 0x1414`, or desktop feature tiers; the Xbox adapter reports ~128 MiB dedicated (see `docs/XBOX_LANDMINES.md` Rule 16).
