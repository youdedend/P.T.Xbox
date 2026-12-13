#!/usr/bin/env python3
"""Fast host checks for the selected launcher photo and packaging."""
from pathlib import Path
import struct
import hashlib
import unittest

ROOT = Path(__file__).resolve().parent.parent


class XboxLauncherAssetsTest(unittest.TestCase):
    def test_hallway_image_is_16_by_9(self):
        path = ROOT / "uwp/Assets/HallwayBackground.png"
        data = path.read_bytes()[:24]
        self.assertEqual(data[:8], b"\x89PNG\r\n\x1a\n")
        self.assertEqual(struct.unpack(">II", data[16:24]), (1536, 864))
        self.assertEqual(hashlib.sha256(path.read_bytes()).hexdigest(),
                         "2ee67bf07ef2ba33871e600c4ad1ce93c4a481b1c5ce8d823c13efd479abaa4e")

    def test_launcher_asset_is_loaded_and_all_assets_are_packaged(self):
        theme = (ROOT / "src/engine/ui/theme_tokens.h").read_text(encoding="utf-8")
        cmake = (ROOT / "uwp/CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn('XboxAtlasImage::Hallway, "HallwayBackground.png"', theme)
        self.assertIn('copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/Assets"', cmake)

    def test_concept_rows_keep_controls_and_diagnostics(self):
        main = (ROOT / "src/main.cpp").read_text(encoding="utf-8")
        widgets = (ROOT / "src/engine/ui/xbox_concept_widgets.h").read_text(encoding="utf-8")
        self.assertIn('XboxConceptCard("##Play"', main)
        self.assertIn('XboxConceptCard("##Setting"', main)
        self.assertIn('"Start game directly", "Render resolution", "FSR 1 EASU", "DSU controllers"', main)
        self.assertIn('##DiagnosticSummary', main)
        self.assertIn('debug_details = !debug_details', main)
        self.assertIn('debug_scroll_delta', main)
        self.assertIn('ImGui::InvisibleButton', widgets)
        self.assertIn('pt::ui::XboxSelectable(debug_rows[', main)

    def test_navigation_dispatch_and_status_feedback_remain(self):
        main = (ROOT / "src/main.cpp").read_text(encoding="utf-8")
        loop = main[main.index("while (SDL_PollEvent(&ev))", main.index("int RunXboxUwpMainImpl(")):
                    main.index("if (first_status_frame)", main.index("int RunXboxUwpMainImpl("))]
        for token in ("SDL_GAMEPAD_BUTTON_DPAD_UP", "SDL_GAMEPAD_BUTTON_DPAD_DOWN",
                      "SDL_GAMEPAD_BUTTON_DPAD_LEFT", "SDL_GAMEPAD_BUTTON_DPAD_RIGHT",
                      "SDL_GAMEPAD_BUTTON_SOUTH", "SDL_GAMEPAD_BUTTON_WEST",
                      "SDL_GAMEPAD_BUTTON_EAST", "SDL_GAMEPAD_BUTTON_LEFT_SHOULDER",
                      "SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER", "activate_home()",
                      "activate_setting(settings_selection)", "activate_debug()",
                      "change_page(-1)", "change_page(1)", "manual_rescan = true"):
            self.assertIn(token, loop)
        self.assertIn('XboxBumperBadge("LB"', main)
        self.assertIn('XboxBumperBadge("RB"', main)
        self.assertIn('XboxRefreshIcon(', main)
        self.assertIn('XboxConceptStatusBar(', main)
        self.assertIn('(auto_start_armed && !auto_start_cancelled)', main)
        self.assertIn('setup_status.find("could not be saved")', main)
        widgets = (ROOT / "src/engine/ui/xbox_concept_widgets.h").read_text(encoding="utf-8")
        self.assertIn('FILES FOUND', widgets)  # Presence checks, not a false integrity-verification claim.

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
