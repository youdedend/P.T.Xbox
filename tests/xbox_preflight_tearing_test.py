#!/usr/bin/env python3
"""Ensure advisory suppressions cannot hide unguarded CoreWindow tearing."""
import importlib.util
from pathlib import Path
import tempfile
import unittest

ROOT = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location("xbox_audit", ROOT / "scripts/xbox_preflight_audit.py")
audit = importlib.util.module_from_spec(spec)
spec.loader.exec_module(audit)


class TearingAuditTest(unittest.TestCase):
    def check_code(self, code):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            (root / "presenter.cpp").write_text(code, encoding="utf-8")
            return audit.audit_sources(root)

    def test_suppressed_hardcoded_flag_is_still_error(self):
        errors, warnings = self.check_code(
            "auto flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING; // xbox-audit-ignore: desktop-only\n")
        self.assertTrue(errors)
        self.assertFalse(warnings)

    def test_device_guard_suppresses_advisory_but_not_provenance_check(self):
        errors, warnings = self.check_code(
            "auto flags = device_.TearingSupported() ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0; // xbox-audit-ignore: desktop-only\n")
        self.assertFalse(errors)
        self.assertFalse(warnings)

    def test_console_device_guard_remains_hardwired_false(self):
        header = (ROOT / "src/engine/render/d3d12/present/d3d12_device.h").read_text(encoding="utf-8")
        self.assertIn("#ifdef PT_XBOX_UWP\n    bool TearingSupported() const { return false; }", header)


if __name__ == "__main__":
    unittest.main()
