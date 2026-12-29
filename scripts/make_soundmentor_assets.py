#!/usr/bin/env python3
"""Build the SoundMentor brand assets embedded in the app (Pass 3: intro + lobby).

Sources are Mauricio's approved view assets (vistas/assets/ in the soundmentor-daw
workspace: sm-mark.png, lobby-world.webp and the eight portal renders in
portales/*.webp). JUCE loads PNG/JPEG natively but not WebP, so the photographic
plates are converted to high-quality JPEG here; the mark keeps its alpha as PNG.

Usage:
    python3 scripts/make_soundmentor_assets.py [vistas-assets-dir]

Default source: ../../vistas/assets relative to this repo (the workspace layout
~/workspace/soundmentor-daw/{fork-*,vistas}). Output: resources/soundmentor/.
The converted files are committed; rerun only when the approved art changes.
"""
import shutil
import sys
from pathlib import Path

from PIL import Image

REPO = Path(__file__).resolve().parent.parent
SRC = Path(sys.argv[1]) if len(sys.argv) > 1 else REPO.parent.parent / "vistas" / "assets"
OUT = REPO / "resources" / "soundmentor"
PORTALS = ["studio", "vocal", "artwork", "branding", "photoshoot", "weapons", "filter", "marketing"]


def to_jpeg(src: Path, dst: Path, quality: int) -> None:
    with Image.open(src) as im:
        im.convert("RGB").save(dst, "JPEG", quality=quality, optimize=True)
    print(f"{dst.relative_to(REPO)}  {dst.stat().st_size // 1024} KB  (from {src.name})")


def main() -> None:
    (OUT / "portales").mkdir(parents=True, exist_ok=True)
    shutil.copyfile(SRC / "sm-mark.png", OUT / "sm-mark.png")
    print(f"resources/soundmentor/sm-mark.png  {(OUT / 'sm-mark.png').stat().st_size // 1024} KB  (PNG, alpha kept)")
    to_jpeg(SRC / "lobby-world.webp", OUT / "lobby-world.jpg", 88)
    for name in PORTALS:
        to_jpeg(SRC / "portales" / f"{name}.webp", OUT / "portales" / f"{name}.jpg", 87)


if __name__ == "__main__":
    main()
