#!/usr/bin/env python3
"""Fast host checks for the selected launcher photo and packaging."""
from pathlib import Path
import struct
import unittest

ROOT = Path(__file__).resolve().parent.parent


class XboxLauncherAssetsTest(unittest.TestCase):
    def test_hallway_image_is_16_by_9(self):
        path = ROOT / "uwp/Assets/HallwayBackground.png"
        data = path.read_bytes()[:24]
        self.assertEqual(data[:8], b"\x89PNG\r\n\x1a\n")
        self.assertEqual(struct.unpack(">II", data[16:24]), (1536, 864))

    def test_launcher_asset_is_loaded_and_all_assets_are_packaged(self):
        theme = (ROOT / "src/engine/ui/theme_tokens.h").read_text(encoding="utf-8")
        cmake = (ROOT / "uwp/CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn('XboxAtlasImage::Hallway, "HallwayBackground.png"', theme)
        self.assertIn('copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/Assets"', cmake)

    def test_launcher_rows_use_padded_panels_and_supported_selectable_width(self):
        main = (ROOT / "src/main.cpp").read_text(encoding="utf-8")
        helper = (ROOT / "src/engine/ui/xbox_imgui_layout.h").read_text(encoding="utf-8")
        self.assertIn('BeginChild("##HomeActions", ImVec2(panel_w, -1.0f), ImGuiChildFlags_AlwaysUseWindowPadding)', main)
        self.assertIn('BeginChild("##SettingsRows", ImVec2(panel_w, -1.0f), ImGuiChildFlags_AlwaysUseWindowPadding)', main)
        self.assertIn('pt::ui::XboxSelectable(home_actions[i]', main)
        self.assertIn('pt::ui::XboxSelectable(label.c_str(), settings_selection', main)
        self.assertIn('pt::ui::XboxSelectable(debug_rows[', main)
        self.assertIn('ImGui::GetContentRegionAvail().x', helper)
        self.assertNotIn('ImVec2(-1.0f', helper)

    def test_direct_start_and_dsu_stay_opt_in_and_recoverable(self):
        settings = (ROOT / "src/engine/platform/settings.h").read_text(encoding="utf-8")
        main = (ROOT / "src/main.cpp").read_text(encoding="utf-8")
        self.assertIn("bool xbox_direct_start = false", settings)
        self.assertIn("bool auto_connect = false", settings)
        self.assertIn("xbox_direct_start && !safe_mode", main)
        self.assertIn("!first_status_frame, assets_ready", main)
        self.assertIn("std::chrono::seconds(3)", main)
        self.assertIn("toggle_xbox_direct_start()", main)
        self.assertIn("StartSearch()", main)
        self.assertIn("app.settings.dsu.auto_connect && !safe_mode", main)

    def test_telemetry_is_called_only_from_gameplay(self):
        main = (ROOT / "src/main.cpp").read_text(encoding="utf-8")
        self.assertEqual(main.count("DrawXboxTelemetryHud(app, telemetry);"), 1)
        game_end = main.index("int RunXboxUwpMainImpl(")
        self.assertLess(main.index("DrawXboxTelemetryHud(app, telemetry);"), game_end)


if __name__ == "__main__":
    unittest.main()
