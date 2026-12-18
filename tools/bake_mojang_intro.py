#!/usr/bin/env python3
"""
Bake the Windows build's Mojang Studios intro assets into sizes a phone GPU can hold.

Sources (resources/textures/animated_mojang/intro/source/, copied from the Windows build):
  mojang_animation.png   6000x1032, 10x8 cells of 600x129, 79 logo frames (each cropped to 540x83 at +31,+31)
  studios.png            560x90, the STUDIOS text is the 506x56 region at +30,+18
  loading_screen-100.png 3840x2160 RGB, the picture shown while the game loads
  mojang_card.png        3840x2160 RGBA, the finished Mojang card the opening flight dives past

Output (resources/textures/animated_mojang/intro/baked/):
  mojang_logo_<n>.png    the 79 cropped frames packed 3 columns x 23 rows per page (GLES guarantees 2048x2048),
                         premultiplied alpha, 2 px transparent gutter around each frame. Layout constants live in
                         src/animation/MojangIntro.h (IntroAtlas) and MUST match the ones below.
  studios.png            the cropped STUDIOS text, premultiplied
  loading_screen.png     1920x1080 (3840x2160 does not fit every device's max texture size)
  mojang_card.png        1920x1080, straight alpha

Usage: python3 tools/bake_mojang_intro.py        Requires: Pillow
"""
import os, sys
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "resources/textures/animated_mojang/intro/source")
OUT = os.path.join(ROOT, "resources/textures/animated_mojang/intro/baked")

FRAME_COUNT = 79
CELL_W, CELL_H, CELL_ORIGIN = 600, 129, 31      # source atlas cell, crop origin inside a cell
LOGO_W, LOGO_H = 540, 83
GUTTER = 2
COLS, ROWS_PER_PAGE = 3, 23
SLOT_W, SLOT_H = LOGO_W + 2 * GUTTER, LOGO_H + 2 * GUTTER
FRAMES_PER_PAGE = COLS * ROWS_PER_PAGE


def premultiplied_png(image):
    """Keep the premultiplied channel values: reinterpret the RGBa bytes as plain RGBA (no un-premultiply)."""
    return Image.frombytes("RGBA", image.size, image.tobytes())


def check(cond, message):
    if not cond:
        sys.exit(message)


def main():
    os.makedirs(OUT, exist_ok=True)
    atlas = Image.open(os.path.join(SRC, "mojang_animation.png")).convert("RGBA")
    check(atlas.size == (6000, 1032), f"unexpected mojang_animation.png size {atlas.size}")
    pages = (FRAME_COUNT + FRAMES_PER_PAGE - 1) // FRAMES_PER_PAGE
    for page in range(pages):
        count = min(FRAMES_PER_PAGE, FRAME_COUNT - page * FRAMES_PER_PAGE)
        rows = (count + COLS - 1) // COLS
        image = Image.new("RGBa", (COLS * SLOT_W, rows * SLOT_H), (0, 0, 0, 0))
        for local in range(count):
            frame = page * FRAMES_PER_PAGE + local
            x0 = frame % 10 * CELL_W + CELL_ORIGIN
            y0 = frame // 10 * CELL_H + CELL_ORIGIN
            crop = atlas.crop((x0, y0, x0 + LOGO_W, y0 + LOGO_H)).convert("RGBa")
            image.paste(crop, (local % COLS * SLOT_W + GUTTER, local // COLS * SLOT_H + GUTTER))
        path = os.path.join(OUT, f"mojang_logo_{page}.png")
        premultiplied_png(image).save(path, optimize=True)
        print(path, image.size)

    studios = Image.open(os.path.join(SRC, "studios.png")).convert("RGBA").crop((30, 18, 30 + 506, 18 + 56))
    premultiplied_png(studios.convert("RGBa")).save(os.path.join(OUT, "studios.png"), optimize=True)

    loading = Image.open(os.path.join(SRC, "loading_screen-100.png")).convert("RGB")
    loading.resize((1920, 1080), Image.LANCZOS).save(os.path.join(OUT, "loading_screen.png"), optimize=True)
    card = Image.open(os.path.join(SRC, "mojang_card.png")).convert("RGBA")
    card.convert("RGBa").resize((1920, 1080), Image.LANCZOS).convert("RGBA").save(
        os.path.join(OUT, "mojang_card.png"), optimize=True)
    print("done")


if __name__ == "__main__":
    main()
