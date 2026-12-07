#!/usr/bin/env python3
"""Generate the Xbox Dashboard tile art and splash screen for P.T. Xbox.

Why this exists instead of hand-placed PNGs: the Xbox dashboard shows these at several DPI
scales, so every asset needs a crisp `scale-200` twin and every crop needs to respect the tile's
own safe area. Generating them from one composition keeps the set consistent, makes the layout
reviewable in a diff, and lets a palette change propagate everywhere at once.

Composition: the P.T. hallway -- dark walls converging on a lit doorway, film grain, vignette,
and a distressed wordmark. Fits the game's aesthetic instead of a generic forest still.

Usage:
    python3 tools/ci/make_uwp_assets.py [--out uwp/Assets]

The output is deterministic (fixed RNG seed), so re-running produces byte-identical files.
"""

from __future__ import annotations

import argparse
import math
import random
import pathlib

from PIL import Image, ImageDraw, ImageFilter, ImageFont

# Palette. THEME_BG must stay in step with ui::ThemeTokens::background (0.055, 0.050, 0.047)
# and with Package.appxmanifest's SplashScreen BackgroundColor, or the handoff from the Xbox
# splash to Frame 0 shows a visible seam.
THEME_BG = (14, 13, 12)
WALL_DARK = (9, 9, 11)
WALL_LIT = (46, 38, 33)
DOOR_GLOW = (255, 176, 92)
DOOR_CORE = (255, 226, 178)
AMBER_RIM = (196, 108, 44)
BLOOD = (122, 24, 20)
INK = (12, 11, 10)

SUPERSAMPLE = 4  # render large, downsample with Lanczos for crisp edges


# --------------------------------------------------------------------------------------
# Composition
# --------------------------------------------------------------------------------------
def _hallway(size: tuple[int, int]) -> Image.Image:
    """One-point-perspective corridor with a lit doorway.

    Deliberately graphic rather than photoreal: heavy silhouettes, a hot light slab, and a deep
    vignette read correctly at 44 px on the dashboard and at 620 px on a 4K tile. Painterly
    detail would turn to mud at the small size.
    """
    from PIL import ImageChops

    w, h = size
    img = Image.new("RGB", (w, h), (0, 0, 0))

    vx = w * 0.5           # vanishing point, horizontally centred
    vy = h * 0.47
    door_w = w * 0.115
    door_h = h * 0.34
    d_l, d_t = vx - door_w / 2, vy - door_h / 2
    d_r, d_b = vx + door_w / 2, vy + door_h / 2

    draw = ImageDraw.Draw(img)

    # --- walls and surfaces -------------------------------------------------------------
    # Near walls are pure black; the corridor brightens toward the doorway.
    draw.rectangle([0, 0, w, h], fill=(7, 7, 9))
    # Ceiling
    draw.polygon([(0, 0), (w, 0), (d_r, d_t), (d_l, d_t)], fill=(4, 4, 6))
    # Floor
    draw.polygon([(0, h), (w, h), (d_r, d_b), (d_l, d_b)], fill=(19, 16, 15))
    # Side walls, subtly warm so the door light feels like it bounces.
    for side, outer in ((-1, 0), (1, w)):
        draw.polygon([(outer, 0), (vx + side * door_w / 2, d_t),
                      (vx + side * door_w / 2, d_b), (outer, h)], fill=(30, 25, 21))

    # --- corridor depth cues ------------------------------------------------------------
    # Floor boards converging on the door, and wall seams: cheap but reads as perspective.
    for i in range(1, 9):
        t = i / 9.0
        ease = (1.0 - t) ** 2.2
        y_far = d_b + (h - d_b) * ease
        x_l = vx - door_w / 2 - (vx - 0) * ease
        x_r = vx + door_w / 2 + (w - vx) * ease
        shade = int(33 - 20 * ease)
        draw.line([(x_l, y_far), (x_r, y_far)], fill=(shade, shade - 2, shade - 3), width=2)
    for side, outer in ((-1, 0), (1, w)):
        for i in range(1, 7):
            t = i / 7.0
            ease = (1.0 - t) ** 2.0
            x_far = vx + side * door_w / 2
            x_near = x_far + (outer - x_far) * ease
            y_a = d_t * (1 - ease)
            y_b = d_b * (1 - ease) + h * ease
            shade = int(44 - 26 * ease)
            draw.line([(x_near, y_a), (x_near, y_b)], fill=(shade, shade - 5, shade - 9), width=2)

    # --- the doorway ---------------------------------------------------------------------
    # Light body, then the hot core, then a heavy frame so it reads as an opening, not a slab.
    glow = Image.new("RGB", (w, h), (0, 0, 0))
    ImageDraw.Draw(glow).rectangle([d_l, d_t, d_r, d_b], fill=(255, 168, 84))
    glow = glow.filter(ImageFilter.GaussianBlur(radius=w * 0.10))
    img = ImageChops.add(img, glow)

    glow_soft = Image.new("RGB", (w, h), (0, 0, 0))
    ImageDraw.Draw(glow_soft).rectangle([d_l, d_t, d_r, d_b], fill=(255, 214, 150))
    glow_soft = glow_soft.filter(ImageFilter.GaussianBlur(radius=w * 0.035))
    img = ImageChops.add(img, glow_soft)

    draw = ImageDraw.Draw(img)
    draw.rectangle([d_l, d_t, d_r, d_b], fill=(255, 232, 196))
    # A door standing slightly ajar: a dark wedge eating the right of the light.
    draw.polygon([(d_r, d_t), (d_r, d_b), (d_r - door_w * 0.42, d_b - door_h * 0.04),
                  (d_r - door_w * 0.30, d_t + door_h * 0.04)], fill=(26, 20, 16))
    # Frame: thick black jambs and lintel.
    jamb = max(3, int(w * 0.010))
    draw.rectangle([d_l - jamb, d_t - jamb, d_l, d_b], fill=(3, 3, 4))
    draw.rectangle([d_r, d_t - jamb, d_r + jamb, d_b], fill=(3, 3, 4))
    draw.rectangle([d_l - jamb, d_t - jamb, d_r + jamb, d_t], fill=(3, 3, 4))

    # --- floor light pool ----------------------------------------------------------------
    spill = Image.new("RGB", (w, h), (0, 0, 0))
    ImageDraw.Draw(spill).polygon(
        [(d_l, d_b), (d_r, d_b), (vx + door_w * 2.3, h), (vx - door_w * 2.3, h)],
        fill=(112, 68, 33))
    spill = spill.filter(ImageFilter.GaussianBlur(radius=w * 0.08))
    img = ImageChops.add(img, spill)

    # --- vignette ------------------------------------------------------------------------
    vignette = Image.new("L", (w, h), 0)
    vdraw = ImageDraw.Draw(vignette)
    steps = 64
    for i in range(steps):
        t = i / steps
        pad_x = -w * 0.30 + t * w * 0.62
        pad_y = -h * 0.30 + t * h * 0.62
        vdraw.ellipse([pad_x, pad_y, w - pad_x, h - pad_y], fill=int(255 * (t ** 0.55)))
    vignette = vignette.filter(ImageFilter.GaussianBlur(radius=w * 0.04))
    img = Image.composite(img, Image.new("RGB", (w, h), (0, 0, 0)), vignette)

    return img


def ImageChopsScreen(a: Image.Image, b: Image.Image) -> Image.Image:
    """Screen blend: keeps highlights from b without washing out a."""
    from PIL import ImageChops
    return ImageChops.screen(a, b)


def _grain(img: Image.Image, amount: float = 0.06) -> Image.Image:
    """Film grain. Fine and low-contrast: heavy grain turns to mud after downsampling."""
    w, h = img.size
    rng = random.Random(1337)
    noise = Image.new("L", (w // 2, h // 2))
    noise.putdata([rng.randint(96, 160) for _ in range((w // 2) * (h // 2))])
    noise = noise.resize((w, h), Image.BILINEAR)
    return Image.blend(img, Image.merge("RGB", (noise, noise, noise)), amount)


def _distressed_marks(img: Image.Image, seed: int = 7) -> Image.Image:
    """Scratches and dust: the small imperfections that stop the art reading as a gradient."""
    w, h = img.size
    rng = random.Random(seed)
    draw = ImageDraw.Draw(img, "RGBA")
    for _ in range(int(w * h / 90000)):
        x = rng.uniform(0, w)
        y = rng.uniform(0, h)
        length = rng.uniform(w * 0.01, w * 0.09)
        shade = rng.randint(150, 220)
        alpha = rng.randint(6, 22)
        draw.line([(x, y), (x + length, y + rng.uniform(-2, 2))],
                  fill=(shade, shade - 10, shade - 25, alpha), width=1)
    return img


# --------------------------------------------------------------------------------------
# Wordmark
# --------------------------------------------------------------------------------------
def _font(px: int) -> ImageFont.FreeTypeFont:
    packed = pathlib.Path(__file__).resolve().parents[2] / "assets" / "fonts" / "NotoSans.ttf"
    try:
        return ImageFont.truetype(str(packed), px)
    except OSError:
        return ImageFont.load_default()


def _wordmark(size: tuple[int, int], height_frac: float, seed: int = 3) -> Image.Image:
    """Transparent RGBA 'P.T.' wordmark, worn but legible.

    Drawn as four separate glyphs ("P", ".", "T", ".") rather than one `draw.text("P.T.")` call,
    for a reason that cost several iterations: NotoSans' period is a fat round blob that looks
    like a stray bullet at tile scale, and no per-glyph text-bbox arithmetic proved reliable for
    overlaying it. Placing each part explicitly means the periods are exactly the size and height
    the logotype wants, and the tracking is a single tunable.
    """
    from PIL import ImageChops

    w, h = size
    layer = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    draw = ImageDraw.Draw(layer)

    target_h = h * height_frac
    px = 8
    while px < h * 3:
        font = _font(px)
        box = draw.textbbox((0, 0), "PT", font=font)
        if (box[3] - box[1]) >= target_h:
            break
        px += 2
    font = _font(px)

    cap = draw.textbbox((0, 0), "PT", font=font)
    cap_h = cap[3] - cap[1]
    p_box = draw.textbbox((0, 0), "P", font=font)
    t_box = draw.textbbox((0, 0), "T", font=font)
    p_w, t_w = p_box[2] - p_box[0], t_box[2] - t_box[0]

    dot = cap_h * 0.135            # period size: a square, sized to the stroke weight
    track = cap_h * 0.115          # gap between the letters and their periods
    total = p_w + track + dot + track + t_w + track + dot

    x = (w - total) / 2
    baseline = (h - cap_h) / 2 + cap_h
    top = baseline - cap_h

    # Ink body: warm bone white, the colour of lit plaster.
    ink = (247, 242, 231, 255)
    text_y = baseline - cap_h - cap[1]
    draw.text((x - p_box[0], text_y), "P", font=font, fill=ink)
    x += p_w + track
    draw.rectangle([x, baseline - dot, x + dot, baseline], fill=ink)
    x += dot + track
    draw.text((x - t_box[0], text_y), "T", font=font, fill=ink)
    x += t_w + track
    draw.rectangle([x, baseline - dot, x + dot, baseline], fill=ink)

    # Speckle: knock a few percent out of the face so the surface reads as rough plaster. Kept
    # light on purpose -- the earlier heavy version looked like corrupted scan lines.
    alpha = layer.split()[3]
    rng = random.Random(seed)
    holes = Image.new("L", (w, h), 0)
    hdraw = ImageDraw.Draw(holes)
    for _ in range(max(20, int(w * h * 0.000030))):
        px_x = rng.uniform(x - t_w, x)
        px_y = rng.uniform(top, baseline)
        r = rng.uniform(w * 0.0012, w * 0.0040)
        hdraw.ellipse([px_x, px_y, px_x + r, px_y + r], fill=255)
    holes = holes.filter(ImageFilter.GaussianBlur(radius=max(0.6, w * 0.0010)))
    layer.putalpha(ImageChops.subtract(alpha, holes))

    return layer


def _compose_key_art(size: tuple[int, int], *, wordmark_frac: float | None, seed: int = 7) -> Image.Image:
    """Hallway background, optionally with the wordmark composited on top."""
    w, h = size
    big = (w * SUPERSAMPLE, h * SUPERSAMPLE)
    art = _hallway(big)
    art = _grain(art, 0.05)
    art = _distressed_marks(art, seed)
    art = art.resize(size, Image.LANCZOS)

    if wordmark_frac:
        mark = _wordmark(size, wordmark_frac, seed + 1)
        # Soft drop shadow: blur the glyph alpha itself. Compositing a flat colour through the
        # mask and *then* blurring (the earlier approach) spread dark into the glyph gaps and
        # produced a visible pale box behind the letters.
        from PIL import ImageChops
        base = art.convert("RGBA")
        shadow = Image.new("RGBA", size, (0, 0, 0, 0))
        shadow.putalpha(ImageChops.multiply(mark.split()[3], Image.new("L", size, 150)))
        shadow = shadow.filter(ImageFilter.GaussianBlur(radius=max(2, h * 0.010)))
        base.alpha_composite(shadow)
        base.alpha_composite(mark)
        art = base.convert("RGB")
    return art


def _monogram(size: tuple[int, int], pad_frac: float = 0.15) -> Image.Image:
    """Clean 'P.T.' mark for the tiny square assets, centred with the required padding."""
    w, h = size
    img = Image.new("RGBA", (w, h), (*THEME_BG, 255))
    draw = ImageDraw.Draw(img)
    # A restrained warm wash behind the mark, kept clear of the tile edges.
    wash = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    wdraw = ImageDraw.Draw(wash)
    wdraw.ellipse([w * 0.1, h * 0.1, w * 0.9, h * 0.9], fill=(*AMBER_RIM, 70))
    wash = wash.filter(ImageFilter.GaussianBlur(radius=w * 0.10))
    img.alpha_composite(wash)

    mark = _wordmark((w, h), (1.0 - pad_frac * 2) * 0.46)
    # The mark's own shadow is wasted at this size; draw it plain.
    img.alpha_composite(mark)
    return img


# --------------------------------------------------------------------------------------
# Output set
# --------------------------------------------------------------------------------------
# (filename stem, base size, scale-200 size, composition)
ASSETS = [
    ("Square44x44Logo", (44, 44), (88, 88), "monogram"),
    ("Square150x150Logo", (150, 150), (300, 300), "square_key"),
    ("Wide310x150Logo", (310, 150), (620, 300), "wide_key"),
    ("LargeTile", (310, 310), (620, 620), "large_key"),
    ("StoreLogo", (50, 50), (100, 100), "monogram"),
]


def _render(stem: str, size: tuple[int, int], kind: str) -> Image.Image:
    w, h = size
    if kind == "monogram":
        return _monogram(size)
    if kind == "square_key":
        # Wordmark smaller than the tile so the rounded corner and the bottom-left title badge
        # never clip it: 38% of height keeps it well inside the inner safe area.
        return _compose_key_art(size, wordmark_frac=0.30, seed=11)
    if kind == "large_key":
        return _compose_key_art(size, wordmark_frac=0.26, seed=13)
    if kind == "wide_key":
        # Wide tiles put the title bottom-left over the art; keep the mark centred and compact.
        return _compose_key_art(size, wordmark_frac=0.42, seed=17)
    raise ValueError(kind)


def _splash(size: tuple[int, int]) -> Image.Image:
    """Transparent splash: wordmark plus a glow that reaches alpha 0 well before the edges."""
    w, h = size
    big = (w * SUPERSAMPLE, h * SUPERSAMPLE)
    # Warm doorway glow, radially faded so there is no rectangular boundary anywhere.
    glow = Image.new("RGBA", big, (0, 0, 0, 0))
    gdraw = ImageDraw.Draw(glow)
    gdraw.ellipse([big[0] * 0.18, big[1] * 0.02, big[0] * 0.82, big[1] * 0.98],
                  fill=(*DOOR_GLOW, 120))
    glow = glow.filter(ImageFilter.GaussianBlur(radius=big[1] * 0.16))
    # Force the corners to full transparency: the fade must be complete before the edge.
    fade = Image.new("L", big, 0)
    fdraw = ImageDraw.Draw(fade)
    fdraw.ellipse([big[0] * 0.06, big[1] * 0.04, big[0] * 0.94, big[1] * 0.96], fill=255)
    fade = fade.filter(ImageFilter.GaussianBlur(radius=big[1] * 0.13))
    glow.putalpha(ImageChopsMultiply(glow.split()[3], fade))
    glow = glow.resize(size, Image.LANCZOS)

    mark = _wordmark(size, 0.34)
    out = Image.new("RGBA", size, (0, 0, 0, 0))
    out.alpha_composite(glow)
    out.alpha_composite(mark)
    # Final safety: guarantee the outer 4% of the image is *exactly* transparent so the splash can
    # never show a box edge against BackgroundColor. Measured, not assumed -- the earlier version
    # multiplied by a blurred guard and still left border alpha at 5/255, which is a faint edge on
    # a dark TV. Clamp the frame to hard zero after the fade.
    alpha = out.split()[3]
    guard = Image.new("L", size, 0)
    ImageDraw.Draw(guard).rectangle(
        [size[0] * 0.04, size[1] * 0.04, size[0] * 0.96, size[1] * 0.96], fill=255)
    guard = guard.filter(ImageFilter.GaussianBlur(radius=size[1] * 0.03))
    faded = ImageChopsMultiply(alpha, guard)

    hard = Image.new("L", size, 0)
    ImageDraw.Draw(hard).rectangle(
        [size[0] * 0.035, size[1] * 0.035, size[0] * 0.965, size[1] * 0.965], fill=255)
    out.putalpha(ImageChopsMultiply(faded, hard))
    return out


def ImageChopsMultiply(a: Image.Image, b: Image.Image) -> Image.Image:
    from PIL import ImageChops
    return ImageChops.multiply(a, b)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", type=pathlib.Path, default=pathlib.Path("uwp/Assets"))
    args = ap.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)

    written = []
    for stem, base, scaled, kind in ASSETS:
        for suffix, size in (("", base), (".scale-200", scaled)):
            img = _render(stem, size, kind)
            path = args.out / f"{stem}{suffix}.png"
            img.save(path, "PNG", optimize=True)
            written.append((path.name, img.size))

    for suffix, size in (("", (620, 300)), (".scale-200", (1240, 600))):
        img = _splash(size)
        path = args.out / f"SplashScreen{suffix}.png"
        img.save(path, "PNG", optimize=True)
        written.append((path.name, img.size))

    for name, size in written:
        print(f"{name:38} {size[0]}x{size[1]}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
