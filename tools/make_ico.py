"""Chroma-key the generated icon and write PNG + multi-size ICO."""
from __future__ import annotations

from collections import deque
from pathlib import Path

from PIL import Image, ImageFilter

ROOT = Path(__file__).resolve().parents[1]
OUT_DIR = ROOT / "res"
SRC = OUT_DIR / "source.jpg"
SIZES = [(16, 16), (20, 20), (24, 24), (32, 32), (48, 48), (256, 256)]


def is_magenta(r: int, g: int, b: int) -> bool:
    return r > 130 and b > 130 and g < 190 and (r - g) > 20 and (b - g) > 20


def flood_key(img: Image.Image) -> Image.Image:
    img = img.convert("RGBA")
    pixels = img.load()
    w, h = img.size
    seen = bytearray(w * h)
    q: deque[tuple[int, int]] = deque()

    def idx(x: int, y: int) -> int:
        return y * w + x

    for x, y in ((0, 0), (w - 1, 0), (0, h - 1), (w - 1, h - 1)):
        q.append((x, y))
        seen[idx(x, y)] = 1

    killed: list[tuple[int, int]] = []
    while q:
        x, y = q.popleft()
        r, g, b, _a = pixels[x, y]
        if not is_magenta(r, g, b):
            continue
        killed.append((x, y))
        for nx, ny in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
            if 0 <= nx < w and 0 <= ny < h and not seen[idx(nx, ny)]:
                seen[idx(nx, ny)] = 1
                nr, ng, nb, _ = pixels[nx, ny]
                if is_magenta(nr, ng, nb):
                    q.append((nx, ny))

    for x, y in killed:
        pixels[x, y] = (0, 0, 0, 0)

    # Eat the magenta fringe: any remaining magenta-tinted pixel next to
    # transparency becomes transparent.
    fringe: list[tuple[int, int]] = []
    for y in range(h):
        for x in range(w):
            r, g, b, a = pixels[x, y]
            if a == 0:
                continue
            if not is_magenta(r, g, b):
                continue
            for nx, ny in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
                if 0 <= nx < w and 0 <= ny < h and pixels[nx, ny][3] == 0:
                    fringe.append((x, y))
                    break
    for x, y in fringe:
        pixels[x, y] = (0, 0, 0, 0)

    alpha = img.getchannel("A").filter(ImageFilter.MinFilter(5)).filter(ImageFilter.GaussianBlur(0.7))
    img.putalpha(alpha)
    source = img.copy()
    src_px = source.load()
    pixels = img.load()
    cx, cy = w // 2, h // 2
    for y in range(h):
        for x in range(w):
            r, g, b, a = src_px[x, y]
            if a == 0:
                continue
            if r > g + 8 and b > g + 8:
                dx, dy = cx - x, cy - y
                length = max(1.0, (dx * dx + dy * dy) ** 0.5)
                nx = int(x + 10 * dx / length)
                ny = int(y + 10 * dy / length)
                nx = min(w - 1, max(0, nx))
                ny = min(h - 1, max(0, ny))
                nr, ng, nb, na = src_px[nx, ny]
                if na > 200 and not (nr > ng + 8 and nb > ng + 8):
                    pixels[x, y] = (nr, ng, nb, a)
                else:
                    pixels[x, y] = (0, 0, 0, 0)
    return img


def crop_opaque(img: Image.Image, pad: int = 4) -> Image.Image:
    bbox = img.getbbox()
    if not bbox:
        return img
    left, top, right, bottom = bbox
    left = max(0, left - pad)
    top = max(0, top - pad)
    right = min(img.width, right + pad)
    bottom = min(img.height, bottom + pad)
    cropped = img.crop((left, top, right, bottom))
    side = max(cropped.width, cropped.height)
    canvas = Image.new("RGBA", (side, side), (0, 0, 0, 0))
    canvas.paste(cropped, ((side - cropped.width) // 2, (side - cropped.height) // 2), cropped)
    return canvas


def main() -> None:
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    keyed = crop_opaque(flood_key(Image.open(SRC)))
    png_path = OUT_DIR / "cliphist.png"
    png512 = keyed.resize((512, 512), Image.Resampling.LANCZOS)
    png512.save(png_path, "PNG")
    png512.resize((128, 128), Image.Resampling.LANCZOS).save(OUT_DIR / "cliphist-128.png", "PNG")

    ico_src = keyed.resize((256, 256), Image.Resampling.LANCZOS)
    ico_path = OUT_DIR / "cliphist.ico"
    ico_src.save(ico_path, format="ICO", sizes=SIZES)
    print(f"Wrote {png_path} ({png_path.stat().st_size} bytes)")
    print(f"Wrote {ico_path} ({ico_path.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
