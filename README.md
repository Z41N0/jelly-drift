<h1 align="center">
  <img src=".github/media/title.png" width="248" alt="Jelly Drift">
</h1>

<p align="center">
  A small pixel-art arcade game about a jellyfish swimming through the deep sea.<br>
  Written in C++17 with SFML 2.6.
</p>

<p align="center">
  <a href="https://gr33nops.github.io/jelly-drift/"><b>Play in your browser</b></a>
  &nbsp;·&nbsp;
  <a href="https://github.com/Gr33nOps/jelly-drift/releases/latest/download/JellyDrift-windows.zip">Download for Windows</a>
</p>

<p align="center">
  <img src=".github/media/gameplay.gif" width="800" alt="Jelly Drift gameplay: the jellyfish swims past an anglerfish, squid and a vent while collecting pearls">
</p>

## How to play

Tap to squeeze the bell and the jellyfish pushes up and a little forward. Let go and it sinks.
Touch anything, the seabed included, and the run is over.

| Key | Does |
|---|---|
| `Space`, `W`, `Up` or left click | Swim |
| `M` or the speaker icon | Sound on or off |
| `Esc` | Back to the menu, or quit from the menu (desktop) |

Pearls are the score: one pearl, one point, and every tenth one plays its own chime. Your best
score is saved to `data/best.txt` next to the game, or in the browser's storage when you play
online. Click away from the window and the run pauses until you come back.

**Scores** opens the online top ten, which the browser and Windows versions share. You start out as
a guest with a number, and **Name** lets you pick what the board shows. Without a connection the
game plays the same, and your best unsent score goes up the next time it can.

## What lives down there

New creatures join in as you go. The number is the encounter where each one first turns up.

| | | |
|---|---|---|
| <img src=".github/media/pufferfish.gif" width="120" alt=""> | **Pufferfish** · 0 | Hangs in the water and every so often swells into a spiky ball twice its size. |
| <img src=".github/media/anglerfish.gif" width="120" alt=""> | **Anglerfish** · 0 | Its lure flickers while it charges, then it fires a bolt of lightning straight ahead. |
| <img src=".github/media/mine.gif" width="120" alt=""> | **Sea mine** · 2 | Sinks from the surface, bounces once on the sand and rolls to a stop. |
| <img src=".github/media/ghost_net.gif" width="120" alt=""> | **Ghost net** · 4 | A lost fishing net hanging from the floats above. Go under it. |
| <img src=".github/media/squid.gif" width="120" alt=""> | **Squid** · 6 | Jets up and down in a wide zig-zag. Later they come in twos and threes. |
| <img src=".github/media/vent.gif" width="120" alt=""> | **Vent** · 8 | Bubbles build up in the chimney, then a tall plume shoots out. |
| <img src=".github/media/stingray.gif" width="120" alt=""> | **Stingray** · 10 | Glides along low. Pass right over its back and it lifts its tail and strikes. |
| <img src=".github/media/anchor.gif" width="120" alt=""> | **Anchor** · 12 | Drops like a mine but heavier, and digs into the sand where it lands. |
| <img src=".github/media/moray.gif" width="120" alt=""> | **Moray eel** · 14 | Peeks out of its den first, then lunges straight up. |

The difficulty follows a smooth curve over the first 50 encounters. Gaps get shorter, squid and
drops start arriving in groups of two and then three, and the current speeds up by up to 15%.
Every tenth encounter leaves a longer gap to catch your breath.

<p align="center">
  <img src=".github/media/menu.png" width="390" alt="Title screen">
  <img src=".github/media/gameover.png" width="390" alt="Game over screen with score and best">
</p>

## Running it

The quickest way is the [browser version](https://gr33nops.github.io/jelly-drift/). It's the same
game, built from the same code.

To play offline on Windows, download `JellyDrift-windows.zip` from the [latest release](https://github.com/Gr33nOps/jelly-drift/releases/latest),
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

### Web version

The browser build compiles the same sources with [Emscripten](https://emscripten.org/). In place
of SFML it uses `web/sfml/`, which implements the handful of SFML classes the game uses on top of
an HTML canvas and Web Audio (`web/runtime.js`). With `em++` and `ffmpeg` on your PATH:

```sh
python web/build.py
python -m http.server 8000 --directory build/web
```

Then open <http://localhost:8000>. Every push to `main` runs the same build in GitHub Actions and
publishes it to GitHub Pages.

### Leaderboard server

The server is one small Cloudflare Worker in `leaderboard/`. To run your own, create a D1 database,
put its id and your account id in `wrangler.jsonc`, change `HOST` in `src/Leaderboard.cpp`, then:

```sh
cd leaderboard
npx wrangler d1 execute jelly-drift-leaderboard --remote --file=schema.sql
npx wrangler deploy
npx wrangler secret put SALT
```

## Project layout

```
include/, src/
  main.cpp             window, input, game states, music changes
  GameLogic            the jellyfish, spawning, every hazard, collisions, score
  GameDesign           background, seabed, menus, HUD and the pixel font
  Leaderboard          online top ten, player name, sending scores
  SoundManager         sound effects with panning, music fades
  ResourceManager      finds the assets folder and loads textures
  Types.hpp            hazard data and the art scale
assets/sprites/        the PNG sprite sheets the game loads
assets/audio/          WAV sound effects and music
art/                   Piskel source files for every sprite
tools/gen_audio.py     generates all the sound effects
web/                   the browser build: SFML stand-in, page and build script
leaderboard/           the leaderboard server, a Cloudflare Worker with a D1 database
.github/               the Pages workflow and the README media
```

## Art and sound

Every sprite is drawn small in [Piskel](https://www.piskelapp.com/) and shown at 4x in the
game (`PX` in `include/Types.hpp`). To edit one, open its `.piskel` file from `art/`, change it,
and export a PNG sprite sheet over the matching file in `assets/sprites/`. Frames sit side by
side in one row.

There are no recorded samples. Both music loops and every sound effect are synthesised by
`tools/gen_audio.py` (Python 3 and NumPy), and running it rewrites all the WAVs in `assets/audio/`.
