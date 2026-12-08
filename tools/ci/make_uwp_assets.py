#!/usr/bin/env python3
"""Build P.T. Xbox dashboard assets from the five supplied official art sources.

Inputs (assets/official_pt by default):
  icon0.png       512-square forest tile with the stump and P.T. mark
  pic1.png        forest panorama for the wide dashboard tile
  pic0.png        defocused forest used behind the launcher/setup UI
  sPK11R.png      white brush-wordmark source
  P.T.logo.jpg    high-resolution wordmark reference for crop/aspect checks

The Windows dashboard resolves each base asset to its `scale-200` twin automatically.
Tiles are cropped to their target aspect ratio and resampled with Lanczos; no aspect-ratio
stretching is used. The splash carries only the white brush mark over true alpha, so its
manifest BackgroundColor and Frame 0 clear can match #0E0D0C without a rectangle or fringe.

Usage:
    python3 tools/ci/make_uwp_assets.py [--source-dir assets/official_pt] [--out uwp/Assets]
    python3 tools/ci/make_uwp_assets.py --previews  # Gate 1 art sheets + four Gate 2 UI screens
"""

from __future__ import annotations

import argparse
import pathlib
from collections import deque

from PIL import Image, ImageChops, ImageDraw, ImageFont, ImageOps

ROOT = pathlib.Path(__file__).resolve().parents[2]
THEME_BG = (14, 13, 12)
RESAMPLE = Image.Resampling.LANCZOS

ASSETS = (
    ("Square44x44Logo", (44, 44), (88, 88), "focused"),
    ("Square150x150Logo", (150, 150), (300, 300), "square"),
    ("Wide310x150Logo", (310, 150), (620, 300), "wide"),
    ("LargeTile", (310, 310), (620, 620), "square"),
    ("StoreLogo", (50, 50), (100, 100), "square"),
)


def _open_rgb(path: pathlib.Path) -> Image.Image:
    if not path.is_file():
        raise FileNotFoundError(f"required P.T. art input is missing: {path}")
    return Image.open(path).convert("RGB")


def _fit(source: Image.Image, size: tuple[int, int], centering=(0.5, 0.5)) -> Image.Image:
    """Cover the requested rectangle with a center crop; never distort the source."""
    return ImageOps.fit(source, size, method=RESAMPLE, centering=centering)


def _focused_square(source: Image.Image, size: tuple[int, int]) -> Image.Image:
    """Keep the stump and P.T. mark together for the small 44 px dashboard logo."""
    width, height = source.size
    side = min(336, width, height)
    # This crop intentionally anchors to the lower-left: the stump and title mark live there.
    left = 0
    top = max(0, height - side)
    crop = source.crop((left, top, left + side, top + side))
    return crop.resize(size, RESAMPLE)


def _clean_components(mask: Image.Image, threshold: int = 20, min_component: int = 6) -> Image.Image:
    """Drop isolated one-to-five-pixel specks while preserving brush edges and interior wear."""
    width, height = mask.size
    src = mask.tobytes()
    active = bytearray(1 if value >= threshold else 0 for value in src)
    visited = bytearray(width * height)
    keep = bytearray(width * height)

    for start, value in enumerate(active):
        if not value or visited[start]:
            continue
        queue = [start]
        visited[start] = 1
        component: list[int] = []
        while queue:
            index = queue.pop()
            component.append(index)
            x = index % width
            y = index // width
            y0 = max(0, y - 1)
            y1 = min(height - 1, y + 1)
            x0 = max(0, x - 1)
            x1 = min(width - 1, x + 1)
            for ny in range(y0, y1 + 1):
                row = ny * width
                for nx in range(x0, x1 + 1):
                    neighbour = row + nx
                    if active[neighbour] and not visited[neighbour]:
                        visited[neighbour] = 1
                        queue.append(neighbour)
        if len(component) >= min_component:
            for index in component:
                keep[index] = 1

    cleaned = bytearray(width * height)
    for index, alive in enumerate(keep):
        if alive:
            cleaned[index] = src[index]
    return Image.frombytes("L", (width, height), bytes(cleaned))


def _logo_mask(source_dir: pathlib.Path) -> Image.Image:
    """Extract white ink from the RGBA logo; the JPG is only a shape/aspect reference."""
    brush_path = source_dir / "sPK11R.png"
    reference_path = source_dir / "P.T.logo.jpg"
    if not brush_path.is_file() or not reference_path.is_file():
        raise FileNotFoundError("sPK11R.png and P.T.logo.jpg are both required for the transparent splash")

    brush = Image.open(brush_path).convert("RGBA")
    luminance = ImageOps.grayscale(brush)
    # The supplied RGBA has a dark backing around white ink. Multiplying luminance by alpha
    # removes that backing and any dark fringe; the output RGB is rewritten to pure white below.
    mask = ImageChops.multiply(luminance, brush.getchannel("A"))
    mask = _clean_components(mask, threshold=20, min_component=6)

    reference = Image.open(reference_path).convert("L")
    reference_ink = reference.point(lambda value: 255 if value < 128 else 0)
    ref_bounds = reference_ink.getbbox()
    bounds = mask.point(lambda value: 255 if value >= 20 else 0).getbbox()
    if not ref_bounds or not bounds:
        raise ValueError("could not find the P.T. brush mark in the supplied logo sources")
    ref_w, ref_h = ref_bounds[2] - ref_bounds[0], ref_bounds[3] - ref_bounds[1]
    mark_w, mark_h = bounds[2] - bounds[0], bounds[3] - bounds[1]
    reference_ratio = ref_w / ref_h
    mark_ratio = mark_w / mark_h
    if abs(reference_ratio - mark_ratio) > 0.08:
        raise ValueError(
            f"sPK11R wordmark aspect {mark_ratio:.3f} does not match P.T.logo.jpg reference {reference_ratio:.3f}"
        )

    # The non-zero antialiasing fringe remains inside this crop; specks outside the logo do not.
    return mask.crop(bounds)


def _splash(size: tuple[int, int], logo: Image.Image) -> Image.Image:
    width, height = size
    mark_h = int(height * 0.68)
    mark_w = max(1, round(mark_h * logo.width / logo.height))
    mark = logo.resize((mark_w, mark_h), RESAMPLE)
    # Alpha is strictly zero outside the mark. RGB is pure white for every visible/antialiased pixel.
    white = Image.new("RGBA", mark.size, (255, 255, 255, 0))
    white.putalpha(mark)

    out = Image.new("RGBA", size, (0, 0, 0, 0))
    x = (width - mark_w) // 2
    y = (height - mark_h) // 2
    out.alpha_composite(white, (x, y))
    _assert_transparent_guard(out, 8)
    return out


def _assert_transparent_guard(image: Image.Image, guard: int) -> None:
    alpha = image.getchannel("A")
    width, height = image.size
    bands = (
        alpha.crop((0, 0, width, guard)),
        alpha.crop((0, height - guard, width, height)),
        alpha.crop((0, 0, guard, height)),
        alpha.crop((width - guard, 0, width, height)),
    )
    if any(band.getextrema() != (0, 0) for band in bands):
        raise AssertionError(f"transparent splash guard failed: the outer {guard}px must be alpha=0")
    for point in ((0, 0), (width - 1, 0), (0, height - 1), (width - 1, height - 1)):
        if alpha.getpixel(point) != 0:
            raise AssertionError(f"transparent splash corner {point} is not alpha=0")


def _render_tiles(source_dir: pathlib.Path, out_dir: pathlib.Path) -> list[tuple[str, tuple[int, int]]]:
    icon = _open_rgb(source_dir / "icon0.png")
    panorama = _open_rgb(source_dir / "pic1.png")
    if icon.width != icon.height:
        raise ValueError(f"icon0.png must be square; got {icon.size}")
    logo = _logo_mask(source_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    written: list[tuple[str, tuple[int, int]]] = []
    for stem, base_size, scaled_size, kind in ASSETS:
        for suffix, size in (("", base_size), (".scale-200", scaled_size)):
            if kind == "wide":
                image = _fit(panorama, size, centering=(0.50, 0.58))
            elif kind == "focused":
                image = _focused_square(icon, size)
            else:
                image = _fit(icon, size)
            path = out_dir / f"{stem}{suffix}.png"
            image.save(path, format="PNG", optimize=True)
            written.append((path.name, image.size))

    for suffix, size in (("", (620, 300)), (".scale-200", (1240, 600))):
        image = _splash(size, logo)
        path = out_dir / f"SplashScreen{suffix}.png"
        image.save(path, format="PNG", optimize=True)
        written.append((path.name, image.size))

    # 960x540 is ample for this intentionally defocused 16:9 launcher background and keeps the
    # ImGui atlas upload compact. The runtime draws it first, then applies a translucent scrim.
    backdrop = _fit(_open_rgb(source_dir / "pic0.png"), (960, 540))
    path = out_dir / "SetupBackground.png"
    backdrop.save(path, format="PNG", optimize=True)
    written.append((path.name, backdrop.size))
    return written


def _load_font(name: str, size: int) -> ImageFont.FreeTypeFont:
    path = ROOT / "assets" / "fonts" / name
    if not path.is_file():
        raise FileNotFoundError(f"preview font missing: {path}")
    return ImageFont.truetype(str(path), size)


def _draw_label(draw: ImageDraw.ImageDraw, xy: tuple[int, int], text: str, font: ImageFont.FreeTypeFont,
                fill=(218, 212, 195), anchor=None) -> None:
    draw.text(xy, text, font=font, fill=fill, anchor=anchor)


def _preview_tiles(out_dir: pathlib.Path, asset_dir: pathlib.Path) -> pathlib.Path:
    canvas = Image.new("RGB", (1920, 1080), (14, 13, 12))
    draw = ImageDraw.Draw(canvas)
    title = _load_font("Cinzel-SemiBold.ttf", 48)
    body = _load_font("PT-Body-Sans.ttf", 25)
    small = _load_font("PT-Body-Sans.ttf", 20)
    _draw_label(draw, (76, 56), "P.T.  /  DASHBOARD ART", title, (239, 236, 225))
    _draw_label(draw, (78, 122), "OFFICIAL FOREST ART  |  SCALE-200 ASSETS  |  NO ASPECT-RATIO STRETCH", body,
                (160, 152, 136))

    def tile(filename: str, xy: tuple[int, int], display_size: tuple[int, int], label: str, native: str) -> None:
        image = Image.open(asset_dir / filename).convert("RGBA")
        shown = image.resize(display_size, RESAMPLE)
        canvas.paste(shown, xy, shown)
        y = xy[1] + display_size[1] + 14
        _draw_label(draw, (xy[0], y), label, body, (229, 222, 206))
        _draw_label(draw, (xy[0], y + 34), native, small, (148, 141, 127))

    tile("LargeTile.scale-200.png", (76, 210), (500, 500), "LARGE TILE", "620 x 620 native")
    tile("Wide310x150Logo.scale-200.png", (650, 210), (620, 300), "WIDE TILE", "620 x 300 native")
    tile("Square150x150Logo.scale-200.png", (650, 590), (300, 300), "SQUARE TILE", "300 x 300 native")
    tile("Square44x44Logo.scale-200.png", (1030, 615), (176, 176), "SMALL TILE", "88 x 88 native · stump + P.T.")
    tile("StoreLogo.scale-200.png", (1275, 653), (200, 200), "STORE LOGO", "100 x 100 native")
    _draw_label(draw, (1515, 690), "P.T.", _load_font("Cinzel-SemiBold.ttf", 58), (239, 236, 225))
    _draw_label(draw, (1518, 758), "7780s STUDIO", body, (160, 152, 136))
    _draw_label(draw, (1518, 820), "Transparent wordmark", small, (148, 141, 127))

    out_dir.mkdir(parents=True, exist_ok=True)
    path = out_dir / "gate1-scale200-tiles.png"
    canvas.save(path, format="PNG", optimize=True)
    return path


def _preview_splash(out_dir: pathlib.Path, asset_dir: pathlib.Path) -> pathlib.Path:
    canvas = Image.new("RGB", (1920, 1080), THEME_BG)
    draw = ImageDraw.Draw(canvas)
    title = _load_font("Cinzel-SemiBold.ttf", 44)
    body = _load_font("PT-Body-Sans.ttf", 23)
    _draw_label(draw, (72, 48), "P.T.  /  SPLASH SCREEN", title, (239, 236, 225))
    _draw_label(draw, (74, 108), "1240 x 600 transparent wordmark  |  manifest / first-frame clear: #0E0D0C", body,
                (160, 152, 136))
    splash = Image.open(asset_dir / "SplashScreen.scale-200.png").convert("RGBA")
    x = (canvas.width - splash.width) // 2
    y = 220
    canvas.paste(splash, (x, y), splash)
    # A thin guide at the image bounds makes it obvious that the splash is transparent art,
    # not an opaque card. It belongs to the preview only, not to SplashScreen.scale-200.png.
    guide = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    ImageDraw.Draw(guide).rectangle((x, y, x + splash.width - 1, y + splash.height - 1),
                                    outline=(111, 95, 73, 100), width=1)
    canvas = Image.alpha_composite(canvas.convert("RGBA"), guide).convert("RGB")
    _draw_label(ImageDraw.Draw(canvas), (74, 1010), "8 px edge guard: alpha = 0  |  White brush ink only", body,
                (160, 152, 136))
    out_dir.mkdir(parents=True, exist_ok=True)
    path = out_dir / "gate1-splash-screen.png"
    canvas.save(path, format="PNG", optimize=True)
    return path


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate P.T. Xbox official-art tiles and transparent splash.")
    parser.add_argument("--source-dir", type=pathlib.Path, default=ROOT / "assets" / "official_pt")
    parser.add_argument("--out", type=pathlib.Path, default=ROOT / "uwp" / "Assets")
    parser.add_argument("--previews", action="store_true", help="also generate Gate 1 art sheets and four Gate 2 UI previews")
    parser.add_argument("--preview-dir", type=pathlib.Path, default=ROOT / "docs" / "ui-previews")
    args = parser.parse_args()

    written = _render_tiles(args.source_dir, args.out)
    for name, size in written:
        print(f"{name:38} {size[0]}x{size[1]}")

    if args.previews:
        for path in (_preview_tiles(args.preview_dir, args.out), _preview_splash(args.preview_dir, args.out)):
            print(f"{path.relative_to(ROOT)} 1920x1080")
        if __package__:
            from .make_uwp_ui_previews import generate_ui_previews
        else:
            from make_uwp_ui_previews import generate_ui_previews
        for path in generate_ui_previews(args.out, args.preview_dir):
            print(f"{path.relative_to(ROOT)} 1920x1080")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
