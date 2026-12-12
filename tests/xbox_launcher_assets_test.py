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

    def test_telemetry_is_called_only_from_gameplay(self):
        main = (ROOT / "src/main.cpp").read_text(encoding="utf-8")
        self.assertEqual(main.count("DrawXboxTelemetryHud(app, telemetry);"), 1)
        game_end = main.index("int RunXboxUwpMainImpl(")
        self.assertLess(main.index("DrawXboxTelemetryHud(app, telemetry);"), game_end)


if __name__ == "__main__":
    unittest.main()
