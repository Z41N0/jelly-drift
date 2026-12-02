<h1 align="center">
  <img src="docs/media/title.png" width="248" alt="Jelly Drift">
</h1>

<p align="center">
  A small pixel-art arcade game about a jellyfish swimming through the deep sea.<br>
  Written in C++17 with SFML 2.6.
</p>

<p align="center">
  <a href="https://github.com/Gr33nOps/jelly-drift/releases/latest/download/JellyDrift-windows.zip"><b>Download for Windows</b></a>
  &nbsp;·&nbsp;
  <a href="https://gr33nops.github.io/jelly-drift/">Website</a>
</p>

<p align="center">
  <img src="docs/media/gameplay.gif" width="800" alt="Jelly Drift gameplay: the jellyfish swims past an anglerfish, squid and a vent while collecting pearls">
</p>

## How to play

Tap to squeeze the bell and the jellyfish pushes up and a little forward. Let go and it sinks.
Touch anything, the seabed included, and the run is over.

| Key | Does |
|---|---|
| `Space`, `W`, `Up` or left click | Swim |
| `M` or the speaker icon | Sound on or off |
| `Esc` | Back to the menu, or quit from the menu |

Pearls are the score: one pearl, one point, and every tenth one plays its own chime. Your best
score is saved to `data/best.txt` next to the game. Click away from the window and the run
pauses until you come back.

## What lives down there

New creatures join in as you go. The number is the encounter where each one first turns up.

| | | |
|---|---|---|
| <img src="docs/media/pufferfish.gif" width="120" alt=""> | **Pufferfish** · 0 | Hangs in the water and every so often swells into a spiky ball twice its size. |
| <img src="docs/media/anglerfish.gif" width="120" alt=""> | **Anglerfish** · 0 | Its lure flickers while it charges, then it fires a bolt of lightning straight ahead. |
| <img src="docs/media/mine.gif" width="120" alt=""> | **Sea mine** · 2 | Sinks from the surface, bounces once on the sand and rolls to a stop. |
| <img src="docs/media/ghost_net.gif" width="120" alt=""> | **Ghost net** · 4 | A lost fishing net hanging from the floats above. Go under it. |
| <img src="docs/media/squid.gif" width="120" alt=""> | **Squid** · 6 | Jets up and down in a wide zig-zag. Later they come in twos and threes. |
| <img src="docs/media/vent.gif" width="120" alt=""> | **Vent** · 8 | Bubbles build up in the chimney, then a tall plume shoots out. |
| <img src="docs/media/stingray.gif" width="120" alt=""> | **Stingray** · 10 | Glides along low. Pass right over its back and it lifts its tail and strikes. |
| <img src="docs/media/anchor.gif" width="120" alt=""> | **Anchor** · 12 | Drops like a mine but heavier, and digs into the sand where it lands. |
| <img src="docs/media/moray.gif" width="120" alt=""> | **Moray eel** · 14 | Peeks out of its den first, then lunges straight up. |

The difficulty follows a smooth curve over the first 50 encounters. Gaps get shorter, squid and
drops start arriving in groups of two and then three, and the current speeds up by up to 15%.
Every tenth encounter leaves a longer gap to catch your breath.

<p align="center">
  <img src="docs/media/menu.png" width="390" alt="Title screen">
  <img src="docs/media/gameover.png" width="390" alt="Game over screen with score and best">
</p>

## Running it

Download `JellyDrift-windows.zip` from the [latest release](https://github.com/Gr33nOps/jelly-drift/releases/latest),
unzip it anywhere and run `JellyDrift.exe`. Keep the `assets` folder next to the exe.

The exe isn't signed, so Windows SmartScreen may stop it the first time. Choose
**More info**, then **Run anyway**.

## Building from source

You need Visual Studio 2022 or newer with the *Desktop development with C++* workload, and
[SFML 2.6.1](https://www.sfml-dev.org/download/sfml/2.6.1/) for Visual C++ 17 (2022), **32-bit**.

1. Unzip SFML into `external/SFML-2.6.1`, so that `external/SFML-2.6.1/include/SFML` exists.
   If you keep SFML somewhere else, set an environment variable `SFML_DIR` to that folder instead.
2. Open `JellyDrift.sln`, pick `Release` and `x86`, and build.
3. The exe lands in `bin/Release/` with the SFML DLLs copied next to it. Run it from there.

From a Developer PowerShell:

```powershell
msbuild JellyDrift.sln /p:Configuration=Release /p:Platform=x86
```

The project uses the v145 toolset. On Visual Studio 2022 that may be missing: right-click
the project, choose *Retarget Projects* and pick v143. The Debug build opens a console window
for log output, and Release doesn't.

## Project layout

```
include/, src/
  main.cpp             window, input, game states, music changes
  GameLogic            the jellyfish, spawning, every hazard, collisions, score
  GameDesign           background, seabed, menus, HUD and the pixel font
  SoundManager         sound effects with panning, music fades
  ResourceManager      finds the assets folder and loads textures
  Types.hpp            hazard data and the art scale
assets/sprites/        the PNG sprite sheets the game loads
assets/audio/          WAV sound effects and music
art/                   Piskel source files for every sprite
tools/gen_audio.py     generates all the sound effects
docs/                  the GitHub Pages site and the README media
```

## Art and sound

Every sprite is drawn small in [Piskel](https://www.piskelapp.com/) and shown at 4x in the
game (`PX` in `include/Types.hpp`). To edit one, open its `.piskel` file from `art/`, change it,
and export a PNG sprite sheet over the matching file in `assets/sprites/`. Frames sit side by
side in one row.

There are no recorded samples. Both music loops and every sound effect are synthesised by
`tools/gen_audio.py` (Python 3 and NumPy), and running it rewrites all the WAVs in `assets/audio/`.
