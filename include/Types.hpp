#pragma once

enum GameState {
    MAIN_MENU,
    CLICK_TO_PLAY,
    PLAYING,
    GAME_OVER,
    LEADERBOARD,
    NAME_ENTRY
};

// Sprites are drawn small in Piskel (see art/) and shown this many times bigger.
constexpr float PX = 4.0f;

// A browser tab has nothing to quit to, so the web build has no Quit button.
#ifdef __EMSCRIPTEN__
constexpr bool CAN_QUIT = false;
#else
constexpr bool CAN_QUIT = true;
#endif

enum HazardKind {
    HZ_PUFFER,   // bobs up and down, puffs into a spiky ball on a rhythm
    HZ_ANGLER,   // swims toward you; its lure charges, then fires a bolt ahead
    HZ_SQUID,    // jets in diagonal zig-zag bursts
    HZ_MINE,     // sinks tumbling, rolls to rest on the sand, lamp blinking
    HZ_NET,      // ghost net hanging from the surface
    HZ_VENT,     // seabed chimney: bubbles, then a tall plume
    HZ_MORAY,    // eel in a seabed den: peeks, then lunges straight up
    HZ_RAY,      // stingray: glides on a wave, whips its tail up when you pass over it
    HZ_ANCHOR    // sinks like a mine and lands upright
};

struct Hazard {
    HazardKind kind;
    float x;          // screen position of the sprite origin (net: middle of the top edge)
    float y;
    float baseY;      // centre line for creatures that bob or glide
    float vx;
    float vy;
    float t;          // age in seconds
    float phase;      // random phase so no two move in sync
    float amp;        // bob / glide amplitude; mines and anchors reuse it as a landing clock
    float timer;      // countdown for the current state (puffer: cycle offset, mine: lamp offset)
    int dir;          // squid: direction of the next jet
    int state;        // per-kind state machine, see GameLogic::updateHazard
    float angle;      // mine rotation in degrees
    float spin;       // mine tumble speed in degrees per second
    float ext;        // vent plume height, moray reach, angler bolt length (px)
};

struct Pearl {
    float x;
    float y;
    float baseY;
    float t;
    float phase;
    float popTimer;   // sparkle time left after it is taken
    bool taken;
};

struct Bubble {
    float x;
    float y;
    float speed;
    float phase;
};
