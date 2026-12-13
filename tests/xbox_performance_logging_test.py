#!/usr/bin/env python3
"""Connections between the Xbox performance/log policies and the shipped paths."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]

class XboxPerformanceLogging(unittest.TestCase):
    def text(self, path):
        return (ROOT / path).read_text(encoding="utf-8")

    def test_selected_gameplay_target_uses_existing_display_composite(self):
        main = self.text("src/main.cpp")
        renderer = self.text("src/engine/render/renderer.cpp")
        self.assertIn("SelectedRenderSize(base_render_extent.width, base_render_extent.height", main)
        self.assertIn("app.renderer.SetRenderExtent(base_render_extent)", main)
        self.assertIn("case 6: cycle_xbox_resolution()", main)
        self.assertIn("MoveXboxSelection(settings_selection, 9, direction)", main)
        self.assertIn("if (index == 8) { dsu_selection = 0", main)
        self.assertIn("could not be saved", main)
        self.assertIn("case 7: toggle_xbox_fsr1()", main)
        self.assertIn("SetXboxFsr1Enabled(app.settings.display.xbox_fsr1)", main)
        self.assertIn("xbox::Fsr1Eligible", renderer)
        self.assertIn("shader unavailable; using original composite", renderer)
        self.assertIn("xbox_fsr1_composite.frag", renderer)
        self.assertIn("FsrEasuF(result", self.text("shaders/composite_main.glsl"))
        self.assertIn("window_extent.width != extent.width", renderer)
        self.assertIn("Composite(list, final_set_, 1.0f, fitted", renderer)
        self.assertIn("DisplayPacesCap(app.settings.display.vsync", main)
        self.assertEqual(main.count("DrawXboxTelemetryHud(app, telemetry);"), 1)

    def test_current_logs_never_depend_on_a_successful_rotation(self):
        log = self.text("src/engine/core/log.cpp")
        boot = self.text("uwp/uwp_main.cpp")
        self.assertIn("file.rotation_error = GetLastError()", log)
        self.assertIn("CREATE_ALWAYS, &ext", log)
        self.assertIn("first ? CREATE_ALWAYS : OPEN_EXISTING", boot)
        self.assertLess(boot.index("if (file == INVALID_HANDLE_VALUE)"), boot.index("g_boot_log_started.store(true"))
        for text in (log, boot):
            self.assertIn("FILE_FLAG_WRITE_THROUGH", text)
            self.assertIn("FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE", text)
            self.assertIn("FlushFileBuffers", text)
        self.assertIn("RetryXboxPrimaryIfNeeded()", log)

    def test_usb_is_not_flushed_from_the_log_producer(self):
        log = self.text("src/engine/core/log.cpp")
        self.assertIn("g_mirror_queue.Enqueue(xbox_line)", log)
        self.assertIn("g_mirror_queue.RequestFlush()", log)
        self.assertIn("g_mirror_queue.Dropped()", log)
        main = self.text("src/main.cpp")
        self.assertIn("pt::xbox::PathInside(path.lexically_normal().wstring(), pt::uwp::LocalStateFolder()", main)
        self.assertIn("pt::xbox::IsDiagnosticFile(PathUtf8(f.filename()))", self.text("uwp/uwp_fs.cpp"))

if __name__ == "__main__":
    unittest.main()
