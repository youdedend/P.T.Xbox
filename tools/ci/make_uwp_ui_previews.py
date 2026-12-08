#!/usr/bin/env python3
"""Render the Xbox bootstrap UI as four 1080p Gate 2 layout previews.

These are documentation renders from the UI layout and packaged art/font assets, not captures
from an Xbox console. Keep their text, actions, spacing, and states aligned with RunXboxUwpMainImpl
in src/main.cpp. The UWP pre-flight audit checks the required filenames and 1920x1080 dimensions.
"""

from __future__ import annotations

import argparse
import pathlib

from PIL import Image, ImageDraw, ImageFont

ROOT = pathlib.Path(__file__).resolve().parents[2]
WIDTH, HEIGHT = 1920, 1080
SAFE_X, SAFE_Y = 96, 48
BODY_TOP, BODY_BOTTOM = 110, 958
FOOTER_Y, FOOTER_H = 970, 62
RESAMPLE = Image.Resampling.LANCZOS

# Mirrors ThemeTokens and ApplyThemeTokens from src/engine/ui/theme_tokens.h.
TEXT = (232, 224, 204, 255)
MUTED = (158, 150, 135, 255)
ACCENT = (184, 140, 74, 255)
ACCENT_BRIGHT = (219, 173, 99, 255)
DANGER = (186, 56, 48, 255)
SURFACE = (27, 24, 22, 250)
SURFACE_ALT = (31, 28, 24, 252)
ROW_SELECTED = (72, 59, 41, 255)
ROW_NORMAL = (33, 30, 26, 255)
BORDER = (94, 79, 57, 210)


def _font(asset_dir: pathlib.Path, name: str, size: int) -> ImageFont.FreeTypeFont:
    path = asset_dir.parent.parent / "assets" / "fonts" / name
    if not path.is_file():
        raise FileNotFoundError(f"preview font missing: {path}")
    return ImageFont.truetype(str(path), size)


def _measure(draw: ImageDraw.ImageDraw, text: str, font: ImageFont.FreeTypeFont) -> tuple[int, int]:
    box = draw.textbbox((0, 0), text or "Ag", font=font, anchor="lt")
    return box[2] - box[0], box[3] - box[1]


def _wrapped(draw: ImageDraw.ImageDraw, text: str, xy: tuple[int, int], width: int,
             font: ImageFont.FreeTypeFont, fill=TEXT, spacing: int = 8) -> int:
    lines: list[str] = []
    line = ""
    for word in text.split():
        candidate = word if not line else f"{line} {word}"
        if line and draw.textlength(candidate, font=font) > width:
            lines.append(line)
            line = word
        else:
            line = candidate
    if line:
        lines.append(line)
    draw.multiline_text(xy, "\n".join(lines), font=font, fill=fill, spacing=spacing)
    return len(lines) * (_measure(draw, "Ag", font)[1] + spacing)


def _separator(draw: ImageDraw.ImageDraw, x: int, y: int, width: int) -> None:
    draw.line((x, y, x + width, y), fill=(94, 79, 57, 180), width=1)


def _panel(draw: ImageDraw.ImageDraw, box: tuple[int, int, int, int], fill=SURFACE, radius: int = 4) -> None:
    draw.rounded_rectangle(box, radius=radius, fill=fill, outline=BORDER, width=1)


def _base(asset_dir: pathlib.Path, page: str, fonts: dict[str, ImageFont.FreeTypeFont]) -> Image.Image:
    background_path = asset_dir / "SetupBackground.png"
    if not background_path.is_file():
        raise FileNotFoundError(f"setup background missing: {background_path}; run make_uwp_assets.py first")
    background = Image.open(background_path).convert("RGBA").resize((WIDTH, HEIGHT), RESAMPLE)
    scrim = Image.new("RGBA", background.size, (9, 8, 7, 168))
    canvas = Image.alpha_composite(background, scrim)
    draw = ImageDraw.Draw(canvas)

    # This strip labels the deliverable honestly; the actual UI begins in the 5% safe area below.
    draw.text((SAFE_X, 10), "GATE 2 / LAYOUT PREVIEW / NOT AN ON-CONSOLE CAPTURE",
              font=fonts["tiny"], fill=(190, 181, 164, 255), anchor="lt")
    draw.text((SAFE_X, 47), "P.T.", font=fonts["title"], fill=TEXT, anchor="lt")
    brand = "XBOX SERIES X|S  /  SETUP"
    brand_x = 207
    draw.text((brand_x, 57), brand, font=fonts["small"], fill=MUTED, anchor="lt")
    if page == "BROWSER":
        x = brand_x + int(draw.textlength(brand, font=fonts["small"])) + 34
        draw.text((x, 57), "STORAGE BROWSER", font=fonts["small"], fill=ACCENT_BRIGHT, anchor="lt")
    else:
        x = brand_x + int(draw.textlength(brand, font=fonts["small"])) + 34
        for label in ("HOME", "SETTINGS", "DIAGNOSTICS"):
            selected = label == page
            w = int(draw.textlength(label, font=fonts["tiny"])) + 28
            draw.rounded_rectangle((x, 49, x + w, 91), radius=3,
                                   fill=(69, 56, 37, 255), outline=(101, 83, 58, 220), width=1)
            draw.text((x + 14, 59), label, font=fonts["tiny"],
                      fill=ACCENT_BRIGHT if selected else MUTED, anchor="lt")
            x += w + 8

    _panel(draw, (SAFE_X, BODY_TOP, WIDTH - SAFE_X, BODY_BOTTOM), SURFACE)
    return canvas


def _prompt_bar(canvas: Image.Image, asset_dir: pathlib.Path, items: tuple[tuple[str, str], ...],
                fonts: dict[str, ImageFont.FreeTypeFont]) -> None:
    draw = ImageDraw.Draw(canvas)
    _panel(draw, (SAFE_X, FOOTER_Y, WIDTH - SAFE_X, FOOTER_Y + FOOTER_H), (14, 12, 10, 236), radius=3)
    icon_dir = asset_dir / "icons"
    x = SAFE_X + 22
    y = FOOTER_Y + 15
    for index, (icon_name, label) in enumerate(items):
        icon_path = icon_dir / icon_name
        if icon_path.is_file():
            icon = Image.open(icon_path).convert("RGBA")
            icon_h = 30
            icon_w = max(1, round(icon.width * icon_h / icon.height))
            icon = icon.resize((icon_w, icon_h), RESAMPLE)
            canvas.alpha_composite(icon, (x, y))
            x += icon_w + 8
        draw = ImageDraw.Draw(canvas)
        draw.text((x, FOOTER_Y + 18), label, font=fonts["small"], fill=TEXT, anchor="lt")
        x += int(draw.textlength(label, font=fonts["small"]))
        if index + 1 < len(items):
            x += 26


def _finish(canvas: Image.Image, preview_dir: pathlib.Path, filename: str) -> pathlib.Path:
    preview_dir.mkdir(parents=True, exist_ok=True)
    path = preview_dir / filename
    canvas.convert("RGB").save(path, format="PNG", optimize=True)
    return path


def _draw_home(asset_dir: pathlib.Path, preview_dir: pathlib.Path, fonts: dict[str, ImageFont.FreeTypeFont]) -> pathlib.Path:
    canvas = _base(asset_dir, "HOME", fonts)
    draw = ImageDraw.Draw(canvas)
    left = (124, 134, 1196, 934)
    right = (1214, 134, 1796, 934)
    _panel(draw, left, SURFACE_ALT)
    _panel(draw, right, SURFACE_ALT)

    x, y = 152, 158
    draw.text((x, y), "THE HALLWAY IS WAITING", font=fonts["small"], fill=ACCENT, anchor="lt")
    draw.text((x, y + 47), "Find your game data.", font=fonts["title"], fill=TEXT, anchor="lt")
    _wrapped(draw, "Browse LocalState or removable storage. Your game files stay on this console or USB drive.",
             (x, y + 112), 970, fonts["body"], TEXT, spacing=8)
    draw.text((x, y + 205), "A game-data folder contains pt.dat, or chunk1.psarc and texture.qar.",
              font=fonts["small"], fill=MUTED, anchor="lt")
    _separator(draw, x, y + 254, 1000)

    actions = (
        "Browse storage for game data",
        "Rescan storage",
        "Settings",
        "Diagnostics",
        "Exit P.T.",
    )
    row_y = y + 278
    for index, label in enumerate(actions):
        row = (x, row_y + index * 66, 1168, row_y + index * 66 + 58)
        draw.rounded_rectangle(row, radius=3,
                               fill=ROW_SELECTED if index == 0 else ROW_NORMAL,
                               outline=ACCENT_BRIGHT if index == 0 else (67, 59, 48, 180), width=1)
        draw.text((x + 20, row[1] + 12), label, font=fonts["body"], fill=TEXT, anchor="lt")
        if index == 0:
            draw.text((1140, row[1] + 12), ">", font=fonts["body"], fill=ACCENT_BRIGHT, anchor="lt")

    x, y = 1242, 158
    draw.text((x, y), "SETUP STATUS", font=fonts["small"], fill=ACCENT, anchor="lt")
    draw.text((x, y + 52), "Searching connected storage...", font=fonts["body"], fill=TEXT, anchor="lt")
    draw.text((x, y + 110), "Checking installed game files...", font=fonts["small"], fill=TEXT, anchor="lt")
    draw.text((x, y + 154), r"D:\DevelopmentFiles\PT", font=fonts["mono"], fill=MUTED, anchor="lt")
    draw.rounded_rectangle((x, y + 202, 1768, y + 228), radius=4, fill=(52, 47, 39, 255))
    draw.rounded_rectangle((x, y + 202, x + 260, y + 228), radius=4, fill=ACCENT)
    draw.text((x, y + 252), "Searching LocalState, USB storage and Device Portal folders.",
              font=fonts["small"], fill=MUTED, anchor="lt")
    _separator(draw, x, y + 328, 510)
    draw.text((x, y + 356), "STORAGE CHECKED", font=fonts["tiny"], fill=ACCENT, anchor="lt")
    draw.text((x, y + 397), "Internal app storage", font=fonts["body"], fill=TEXT, anchor="lt")
    draw.text((x, y + 444), "Removable drives D: through Z:", font=fonts["body"], fill=TEXT, anchor="lt")
    draw.text((x, y + 491), "DevelopmentFiles up to 3 folders deep", font=fonts["body"], fill=TEXT, anchor="lt")
    _separator(draw, x, y + 559, 510)
    draw.text((x, y + 585), "Files remain in their selected location.", font=fonts["small"], fill=MUTED, anchor="lt")
    draw.text((x, y + 624), "Nothing is uploaded or removed by this screen.", font=fonts["small"], fill=MUTED, anchor="lt")

    _prompt_bar(canvas, asset_dir,
                (("xbox_dpad.png", "Navigate"), ("xbox_button_a.png", "Open"),
                 ("xbox_button_x.png", "Rescan"), ("xbox_lb.png", "Previous page"),
                 ("xbox_rb.png", "Next page"), ("xbox_button_b.png", "Exit")), fonts)
    return _finish(canvas, preview_dir, "gate2-bootstrap.png")


def _draw_browser(asset_dir: pathlib.Path, preview_dir: pathlib.Path, fonts: dict[str, ImageFont.FreeTypeFont]) -> pathlib.Path:
    canvas = _base(asset_dir, "BROWSER", fonts)
    draw = ImageDraw.Draw(canvas)
    left = (124, 134, 1298, 934)
    right = (1316, 134, 1796, 934)
    _panel(draw, left, SURFACE_ALT)
    _panel(draw, right, SURFACE_ALT)

    x, y = 152, 158
    draw.text((x, y), "STORAGE ROOTS", font=fonts["small"], fill=ACCENT, anchor="lt")
    draw.text((x, y + 48), "Choose a location", font=fonts["mono"], fill=MUTED, anchor="lt")
    _separator(draw, x, y + 91, 1118)
    rows = (
        ("LocalState - app storage", "4.8 GiB free", False),
        (r"D:\ - removable storage", "NOT AVAILABLE", False),
        (r"E:\ - removable storage", "35.1 GiB free", True),
    )
    row_y = y + 118
    for index, (label, badge, selected) in enumerate(rows):
        top = row_y + index * 66
        box = (x, top, 1270, top + 56)
        draw.rounded_rectangle(box, radius=3, fill=ROW_SELECTED if selected else ROW_NORMAL,
                               outline=ACCENT_BRIGHT if selected else (67, 59, 48, 180), width=1)
        draw.text((x + 18, top + 11), label, font=fonts["body"], fill=TEXT, anchor="lt")
        badge_color = DANGER if badge == "NOT AVAILABLE" else ACCENT_BRIGHT if selected else MUTED
        draw.text((1238, top + 15), badge, font=fonts["tiny"], fill=badge_color, anchor="rt")
    draw.text((x, row_y + 226), "Choose a root to inspect its folders.", font=fonts["small"], fill=MUTED, anchor="lt")
    draw.text((x, row_y + 268), "Removable storage is read in place; game files are not copied.",
              font=fonts["small"], fill=MUTED, anchor="lt")

    x, y = 1344, 158
    draw.text((x, y), "FOLDER DETAILS", font=fonts["small"], fill=ACCENT, anchor="lt")
    draw.text((x, y + 52), r"E:\ - removable storage", font=fonts["body"], fill=TEXT, anchor="lt")
    draw.text((x, y + 103), "E:\\", font=fonts["mono"], fill=MUTED, anchor="lt")
    draw.text((x, y + 154), "Open the folder to inspect its contents.", font=fonts["small"], fill=MUTED, anchor="lt")
    _separator(draw, x, y + 211, 424)
    draw.text((x, y + 240), "Free space", font=fonts["small"], fill=MUTED, anchor="lt")
    draw.text((x, y + 275), "35.1 GiB", font=fonts["body"], fill=TEXT, anchor="lt")
    draw.text((x, y + 332), "Capacity", font=fonts["small"], fill=MUTED, anchor="lt")
    draw.text((x, y + 367), "1.8 TiB", font=fonts["body"], fill=TEXT, anchor="lt")
    draw.rounded_rectangle((x, y + 445, 1768, y + 507), radius=3,
                           fill=(69, 56, 37, 255), outline=ACCENT, width=1)
    draw.text((x + 18, y + 458), "Open selected folder", font=fonts["small"], fill=TEXT, anchor="lt")
    draw.text((x, y + 541), "Browse any folder name; only the game files are checked.",
              font=fonts["tiny"], fill=MUTED, anchor="lt")

    _prompt_bar(canvas, asset_dir,
                (("xbox_dpad.png", "Navigate"), ("xbox_button_a.png", "Open"),
                 ("xbox_button_y.png", "Select folder"), ("xbox_button_x.png", "Refresh"),
                 ("xbox_button_b.png", "Back")), fonts)
    return _finish(canvas, preview_dir, "gate2-folder-browser.png")


def _draw_settings(asset_dir: pathlib.Path, preview_dir: pathlib.Path, fonts: dict[str, ImageFont.FreeTypeFont]) -> pathlib.Path:
    canvas = _base(asset_dir, "SETTINGS", fonts)
    draw = ImageDraw.Draw(canvas)
    left = (124, 134, 1196, 934)
    right = (1214, 134, 1796, 934)
    _panel(draw, left, SURFACE_ALT)
    _panel(draw, right, SURFACE_ALT)

    x, y = 152, 158
    draw.text((x, y), "DISPLAY AND CONTROLLER", font=fonts["small"], fill=ACCENT, anchor="lt")
    rows = (("Frame pacing", "On"), ("HDR output", "On"), ("Controller vibration", "On"))
    row_y = y + 58
    for index, (label, value) in enumerate(rows):
        top = row_y + index * 80
        box = (x, top, 1168, top + 64)
        draw.rounded_rectangle(box, radius=3, fill=ROW_SELECTED if index == 0 else ROW_NORMAL,
                               outline=ACCENT_BRIGHT if index == 0 else (67, 59, 48, 180), width=1)
        draw.text((x + 18, top + 14), label, font=fonts["body"], fill=TEXT, anchor="lt")
        draw.text((1142, top + 18), value, font=fonts["small"], fill=ACCENT_BRIGHT, anchor="rt")
    _separator(draw, x, row_y + 270, 1016)
    _wrapped(draw, "Changes apply immediately and are saved to this console. Controller vibration takes effect when gameplay starts.",
             (x, row_y + 297), 985, fonts["small"], TEXT, spacing=8)
    draw.text((x, row_y + 410), "Setting saved to this console.", font=fonts["small"], fill=ACCENT_BRIGHT, anchor="lt")

    x, y = 1242, 158
    draw.text((x, y), "RECOVERY STATUS", font=fonts["small"], fill=ACCENT, anchor="lt")
    draw.text((x, y + 56), "Normal startup", font=fonts["body"], fill=ACCENT_BRIGHT, anchor="lt")
    _wrapped(draw, "If a previous start failed, recovery options are applied for that run and automatically unlatch after a healthy session.",
             (x, y + 108), 510, fonts["small"], TEXT, spacing=8)
    _separator(draw, x, y + 257, 510)
    draw.text((x, y + 285), "SAFE MODE", font=fonts["tiny"], fill=ACCENT, anchor="lt")
    _wrapped(draw, "Mods, HDR and optional upscaling are temporarily disabled only during recovery. Saved preferences are unchanged.",
             (x, y + 326), 510, fonts["small"], MUTED, spacing=8)
    _separator(draw, x, y + 475, 510)
    _wrapped(draw, "VSync changes only the present interval; the swapchain stays in place.",
             (x, y + 501), 510, fonts["small"], MUTED, spacing=8)

    _prompt_bar(canvas, asset_dir,
                (("xbox_dpad.png", "Choose setting"), ("xbox_button_a.png", "Change"),
                 ("xbox_lb.png", "Previous page"), ("xbox_rb.png", "Next page"),
                 ("xbox_button_b.png", "Back")), fonts)
    return _finish(canvas, preview_dir, "gate2-settings.png")


def _draw_diagnostics(asset_dir: pathlib.Path, preview_dir: pathlib.Path, fonts: dict[str, ImageFont.FreeTypeFont]) -> pathlib.Path:
    canvas = _base(asset_dir, "DIAGNOSTICS", fonts)
    draw = ImageDraw.Draw(canvas)
    x, y = 152, 150
    draw.text((x, y), "LIVE DIAGNOSTICS", font=fonts["small"], fill=ACCENT, anchor="lt")
    y += 44
    for line in (
        "Console: Xbox Series X|S",
        "Display: 1920 x 1080 @ 60.0 Hz  |  HDR available",
        "Controller: connected",
        "Safe Mode: off",
    ):
        draw.text((x, y), line, font=fonts["small"], fill=TEXT, anchor="lt")
        y += 36

    y += 7
    _separator(draw, x, y, 1616)
    y += 18
    draw.text((x, y), "RENDERER", font=fonts["small"], fill=ACCENT, anchor="lt")
    y += 42
    for line in (
        "Adapter: Xbox Series X|S D3D12",
        "Dedicated memory field: 128 MiB (UMA; not total console memory)",
        "GPU allocation: 642 / 5,120 MiB",
    ):
        draw.text((x, y), line, font=fonts["small"], fill=TEXT, anchor="lt")
        y += 36

    y += 7
    _separator(draw, x, y, 1616)
    y += 18
    draw.text((x, y), "FILES AND LOGS", font=fonts["small"], fill=ACCENT, anchor="lt")
    y += 42
    for line in (
        "Network log stream: ready  |  PC log port: 47777",
        "Log files: pt.log and pt_boot.log in LocalState",
    ):
        draw.text((x, y), line, font=fonts["small"], fill=TEXT, anchor="lt")
        y += 36
    draw.text((x, y), r"C:\Users\User\AppData\Local\Packages\PTPort\LocalState",
              font=fonts["mono"], fill=MUTED, anchor="lt")
    y += 39
    draw.text((x, y), "LocalState free space: 148.2 GiB of 1.8 TiB", font=fonts["small"], fill=TEXT, anchor="lt")

    y += 43
    _separator(draw, x, y, 1616)
    y += 18
    draw.text((x, y), "BOOTSTRAP", font=fonts["small"], fill=ACCENT, anchor="lt")
    y += 42
    draw.text((x, y), "Asset scan: running", font=fonts["small"], fill=TEXT, anchor="lt")
    y += 36
    draw.text((x, y), "Searching connected storage...", font=fonts["small"], fill=TEXT, anchor="lt")
    y += 36
    draw.text((x, y), r"D:\DevelopmentFiles\PT", font=fonts["mono"], fill=MUTED, anchor="lt")

    _prompt_bar(canvas, asset_dir,
                (("xbox_lb.png", "Previous page"), ("xbox_rb.png", "Next page"),
                 ("xbox_button_b.png", "Back")), fonts)
    return _finish(canvas, preview_dir, "gate2-diagnostics.png")


def generate_ui_previews(asset_dir: pathlib.Path, preview_dir: pathlib.Path) -> list[pathlib.Path]:
    """Generate the four individually reviewable 1920x1080 bootstrap screens."""
    asset_dir = asset_dir.resolve()
    preview_dir = preview_dir.resolve()
    fonts = {
        "title": _font(asset_dir, "Cinzel-SemiBold.ttf", 40),
        "body": _font(asset_dir, "PT-Body-Sans.ttf", 30),
        "small": _font(asset_dir, "PT-Body-Sans.ttf", 24),
        "tiny": _font(asset_dir, "PT-Body-Sans.ttf", 19),
        "mono": _font(asset_dir, "PT-Code-Mono.ttf", 24),
    }
    return [
        _draw_home(asset_dir, preview_dir, fonts),
        _draw_browser(asset_dir, preview_dir, fonts),
        _draw_settings(asset_dir, preview_dir, fonts),
        _draw_diagnostics(asset_dir, preview_dir, fonts),
    ]


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate 1080p Gate 2 Xbox bootstrap UI previews.")
    parser.add_argument("--assets", type=pathlib.Path, default=ROOT / "uwp" / "Assets")
    parser.add_argument("--out", type=pathlib.Path, default=ROOT / "docs" / "ui-previews")
    args = parser.parse_args()
    for path in generate_ui_previews(args.assets, args.out):
        print(f"{path.relative_to(ROOT)} 1920x1080")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
