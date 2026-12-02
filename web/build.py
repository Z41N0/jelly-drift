"""Builds the browser version of Jelly Drift into build/web.

Needs Emscripten (em++ on PATH, for example after running emsdk_env) and ffmpeg.
To try it locally:  python -m http.server 8000 --directory build/web
"""

import json
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "build" / "web"


def tool(name):
    path = shutil.which(name)
    if not path:
        sys.exit(f"{name} not found on PATH")
    return path


def main():
    emxx = tool("em++")
    ffmpeg = tool("ffmpeg")

    shutil.rmtree(OUT, ignore_errors=True)
    (OUT / "assets" / "sprites").mkdir(parents=True)
    (OUT / "assets" / "audio").mkdir()

    sources = [p.relative_to(ROOT).as_posix() for p in sorted((ROOT / "src").glob("*.cpp"))]
    subprocess.run([
        emxx, "-std=c++17", "-O2",
        "-Iinclude", "-Iweb/sfml",
        *sources, "web/sfml.cpp",
        "--pre-js", "web/runtime.js",
        "--shell-file", "web/shell.html",
        "-sENVIRONMENT=web",
        "-sALLOW_MEMORY_GROWTH",
        "-o", "build/web/index.html",
    ], cwd=ROOT, check=True)

    images = []
    for png in sorted((ROOT / "assets" / "sprites").glob("*.png")):
        shutil.copy2(png, OUT / "assets" / "sprites" / png.name)
        images.append(f"assets/sprites/{png.name}")

    sounds = []
    for wav in sorted((ROOT / "assets" / "audio").glob("*.wav")):
        out = OUT / "assets" / "audio"
        subprocess.run([ffmpeg, "-v", "error", "-y", "-i", str(wav),
                        "-c:a", "libvorbis", "-q:a", "5", str(out / f"{wav.stem}.ogg")], check=True)
        shutil.copy2(wav, out / wav.name)
        sounds.append(f"assets/audio/{wav.stem}")

    (OUT / "assets.json").write_text(json.dumps({"images": images, "sounds": sounds}))
    print(f"Built {OUT}")


if __name__ == "__main__":
    main()
