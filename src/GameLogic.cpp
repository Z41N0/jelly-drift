#include "GameLogic.hpp"
#include "ResourceManager.hpp"
#include <algorithm>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <fstream>

using namespace sf;
using namespace std;

namespace {
    constexpr float TAU = 6.2831853f;
    constexpr float SPAWN_X = 880.0f;
    constexpr float PUFFER_CYCLE = 2.6f;
    constexpr float SQUID_BURST = 0.88f;

    // Pufferfish rhythm inside one cycle: relaxed -> gulping (warning) -> puffed -> gulping -> relaxed
    constexpr float PUFF_GULP_START = 1.05f;
    constexpr float PUFF_START = 1.3f;
    constexpr float PUFF_END = 2.35f;
    constexpr float PUFF_GULP_END = 2.55f;

    // Seabed fixtures (vent + moray den) sit on the ground; the seabed strip is drawn in
    // front of them, so their base tucks a little below the ground line.
    constexpr float FIXTURE_BASE_Y = GameLogic::GROUND_Y + 6.0f;
    // vent.png is 16x22 art, moray_den.png 26x15, moray.png 13x44 per frame (all shown x PX)
    constexpr float VENT_ART_W = 16.0f, VENT_ART_H = 22.0f;
    constexpr float DEN_ART_W = 26.0f, DEN_ART_H = 15.0f;
    constexpr float EEL_ART_W = 13.0f, EEL_ART_H = 44.0f;
    float ventMouthY() { return FIXTURE_BASE_Y - VENT_ART_H * PX + 3.0f * PX; }
    float denHoleY() { return FIXTURE_BASE_Y - DEN_ART_H * PX + 4.5f * PX; }
    constexpr float VENT_IDLE = 2.2f, VENT_WARN = 0.8f, VENT_ERUPT = 1.0f;
    constexpr float VENT_PLUME_MAX = 168.0f;
    constexpr float MORAY_PEEK = 28.0f, MORAY_MAX = 172.0f;

    // Anglerfish lure zap: the lure (art pixel ~(2.5, 4.5) of a 24x16 frame drawn with origin (12, 8))
    // flickers while it charges, then fires a straight bolt ahead of the fish.
    constexpr float LURE_DX = -38.0f, LURE_DY = -14.0f;
    constexpr float ZAP_TILE = 12.0f * PX;            // angler_zap.png tiles are 12x8 art
    constexpr float ZAP_LEN = 4.0f * ZAP_TILE;        // 192 px ahead of the lure
    constexpr float ZAP_CHARGE = 0.75f, ZAP_FIRE = 0.4f;

    // Stingray: 36x24 art frames drawn with origin (12, 12). When the jelly passes low over
    // its back it cocks its tail (the warning), then whips it up over its back.
    constexpr float RAY_WAVE = 1.5f;                       // rad/s of the glide wave
    constexpr float RAY_COCK = 0.42f, RAY_STRIKE = 0.45f, RAY_REST = 1.3f;

    // Anchor: 20x22 art, h.y is the top of the ring. It lands upright with its arms a little
    // way into the sand, which the seabed strip covers.
    constexpr float ANCHOR_ART_H = 22.0f;
    constexpr float ANCHOR_START_Y = -ANCHOR_ART_H * PX + 8.0f;          // only the crown shows at first
    constexpr float ANCHOR_REST_Y = GameLogic::GROUND_Y - 21.0f * PX + 12.0f;

    // spacing inside groups (falling mines and anchors, a school of squids)
    constexpr float DROP_SPACING = 200.0f;
    constexpr float SQUID_SPACING = 160.0f;

    // Draws one frame of a horizontal sprite strip at PX scale. The origin is in art pixels.
    void drawFrame(RenderWindow& window, const Texture& tex, int frame, int frames,
        float x, float y, float originX, float originY, Uint8 alpha = 255) {
        int w = static_cast<int>(tex.getSize().x) / frames;
        int h = static_cast<int>(tex.getSize().y);
        Sprite s(tex, IntRect(frame * w, 0, w, h));
        s.setOrigin(originX, originY);
        s.setScale(PX, PX);
        s.setPosition(round(x), round(y));
        s.setColor(Color(255, 255, 255, alpha));
        window.draw(s);
    }
}

GameLogic::GameLogic()
    : score(0), highScore(0), newBest(false),
    pos(JELLY_X, JELLY_START_Y), velocity(0.0f), jetOffsetX(0.0f), jetVelX(0.0f),
    strokeTimer(1.0f), strokeCooldown(0.0f), tapBuffer(0.0f), scrollSpeed(BASE_SPEED),
    flowTime(0.0f), runTime(0.0f), hoverTime(0.0f), strokeCount(0),
    dead(false), deadTimer(0.0f), shakeTimer(0.0f),
    encounters(0), lastType(-1), spawnTimer(0.0f), nextSpawn(1.0f), lastSpawnY(320.0f),
    pearlDelay(-1.0f), anchorShown(false), rng(static_cast<unsigned>(time(nullptr))) {
    const string dir = "assets/sprites/";
    ResourceManager::loadTexture(jellyTex, dir + "jellyfish.png");
    ResourceManager::loadTexture(pufferTex, dir + "pufferfish.png");
    ResourceManager::loadTexture(anglerTex, dir + "anglerfish.png");
    ResourceManager::loadTexture(squidTex, dir + "squid.png");
    ResourceManager::loadTexture(mineTex, dir + "mine.png");
    ResourceManager::loadTexture(netTex, dir + "ghost_net.png");
    ResourceManager::loadTexture(pearlTex, dir + "pearl.png");
    ResourceManager::loadTexture(ventTex, dir + "vent.png");
    ResourceManager::loadTexture(morayDenTex, dir + "moray_den.png");
    ResourceManager::loadTexture(morayTex, dir + "moray.png");
    ResourceManager::loadTexture(bubbleTex, dir + "bubble.png");
    ResourceManager::loadTexture(zapTex, dir + "angler_zap.png");
    ResourceManager::loadTexture(rayTex, dir + "stingray.png");
    ResourceManager::loadTexture(anchorTex, dir + "anchor.png");
    loadHighScore();
}

float GameLogic::rand01() {
    return uniform_real_distribution<float>(0.0f, 1.0f)(rng);
}

void GameLogic::triggerThrust() {
    if (!dead) tapBuffer = 0.11f;
}

// ---------------------------------------------------------------------------
// Jellyfish
// ---------------------------------------------------------------------------
void GameLogic::swim(float dt) {
    flowTime += dt;
    strokeCooldown = max(0.0f, strokeCooldown - dt);
    tapBuffer = max(0.0f, tapBuffer - dt);

    if (tapBuffer > 0.0f && strokeCooldown <= 0.0f) {
        tapBuffer = 0.0f;
        strokeTimer = 0.0f;
        strokeCooldown = MIN_STROKE_CADENCE;
        strokeCount++;
        soundManager.playFlapSound(74.0f, 0.98f + 0.05f * sin(strokeCount * 1.6f));
    }
    strokeTimer += dt;

    float jet = 0.0f;
    if (strokeTimer < STROKE_DURATION) {
        jet = sin(strokeTimer / STROKE_DURATION * 3.14159265f);
        if (velocity > 0.0f) velocity *= exp(-CATCH_DRAG * dt);   // the bell catches the fall
    }

    // the current runs a little faster the deeper you get (up to +15%)
    float pace = 1.0f + 0.15f * difficulty();
    float targetSpeed = (BASE_SPEED + JET_SURGE_SPEED * jet) * pace;
    float rate = (targetSpeed > scrollSpeed) ? 16.0f : 2.8f;
    scrollSpeed += (targetSpeed - scrollSpeed) * (1.0f - exp(-rate * dt));

    velocity += (GRAVITY_SINK - JET_THRUST_ACCEL * jet) * dt;
    velocity *= exp(-WATER_DRAG * dt);
    velocity = max(-MAX_RISE_SPEED, min(MAX_SINK_SPEED, velocity));

    jetVelX += (1180.0f * jet - 9.0f * jetOffsetX) * dt;
    jetVelX *= exp(-4.0f * dt);
    jetOffsetX = max(-8.0f, min(34.0f, jetOffsetX + jetVelX * dt));

    pos.x = JELLY_X + jetOffsetX;
    pos.y += velocity * dt;
    if (pos.y < CEILING_Y) {
        pos.y = CEILING_Y;
        if (velocity < 0.0f) velocity *= 0.2f;
    }
}

void GameLogic::updateHover(float dt) {
    hoverTime += dt;
    flowTime += dt;
    pos = Vector2f(JELLY_X, JELLY_START_Y + sin(hoverTime * 2.2f) * 10.0f);
    scrollSpeed = BASE_SPEED;
}

Vector2f GameLogic::bellCentre() const {
    return Vector2f(pos.x, pos.y - 12.0f);
}

void GameLogic::drawJelly(RenderWindow& window) const {
    // Frames: 0/1 bell open (tentacles sway), 2 half closed, 3 squeezed.
    // A stroke closes the bell, holds it squeezed while the jet pushes, then opens it again.
    int frame = (static_cast<int>(flowTime * 3.2f) % 2 == 0) ? 0 : 1;
    if (!dead) {
        if (strokeCount > 0) {
            if (strokeTimer < 0.04f) frame = 2;
            else if (strokeTimer < 0.19f) frame = 3;
            else if (strokeTimer < 0.32f) frame = 2;
        }
        else {
            // waiting to start: it bobs, and squeezes on the way up like a real stroke
            float rise = -cos(hoverTime * 2.2f);
            if (rise > 0.75f) frame = 3;
            else if (rise > 0.35f) frame = 2;
        }
    }
    else frame = 0;
    Uint8 alpha = 255;
    if (dead) {
        if (deadTimer < 0.5f) alpha = (static_cast<int>(deadTimer * 16.0f) % 2) ? 90 : 255;   // hit blink
        else alpha = static_cast<Uint8>(255.0f * max(0.0f, 1.0f - (deadTimer - 0.5f) / 0.9f));
    }
    drawFrame(window, jellyTex, frame, 4, pos.x, pos.y, 8.0f, 7.0f, alpha);
}

// ---------------------------------------------------------------------------
// Hazards
// ---------------------------------------------------------------------------
int GameLogic::pufferStage(const Hazard& h) const {
    float c = fmod(h.t + h.timer, PUFFER_CYCLE);
    if (c >= PUFF_START && c < PUFF_END) return 2;
    if (c >= PUFF_GULP_START && c < PUFF_GULP_END) return 1;
    return 0;
}

float GameLogic::difficulty() const {
    // smoothstep over the first ~50 encounters: eases in, ramps through the middle, levels off
    float t = min(1.0f, encounters / 50.0f);
    return t * t * (3.0f - 2.0f * t);
}

int GameLogic::groupSize(int two, int three) {
    int n = 1;
    if (encounters >= two && rand01() < min(0.8f, 0.35f + (encounters - two) * 0.04f)) n = 2;
    if (n == 2 && encounters >= three && rand01() < min(0.6f, 0.2f + (encounters - three) * 0.03f)) n = 3;
    return n;
}

void GameLogic::spawn(float dt) {
    spawnTimer += dt;
    if (spawnTimer < nextSpawn) return;
    spawnTimer = 0.0f;

    enum { T_PUFFER, T_ANGLER, T_SQUID, T_DROP, T_NET_PUFFER, T_NET, T_VENT, T_MORAY, T_RAY };
    // Each one joins the mix at its own point in the run, and the first time it shows up it
    // comes on its own, so the player meets every hazard before it is mixed with the rest.
    struct Unlock { int at; int type; };
    static const Unlock UNLOCKS[] = {
        { 0, T_PUFFER }, { 0, T_ANGLER }, { 2, T_DROP }, { 4, T_NET }, { 6, T_SQUID },
        { 8, T_VENT }, { 10, T_RAY }, { 14, T_MORAY }, { 18, T_NET_PUFFER },
    };
    vector<int> pool;
    int type = -1;
    for (const auto& u : UNLOCKS) {
        if (encounters >= u.at) pool.push_back(u.type);
        if (encounters == u.at && u.at > 0) type = u.type;
    }
    if (type < 0) {
        type = pool[rng() % pool.size()];
        for (int i = 0; i < 6 && type == lastType; ++i) type = pool[rng() % pool.size()];
    }
    lastType = type;
    const float diff = difficulty();
    float extraGap = 0.0f;   // wide groups need more room before the next encounter

    auto make = [&](HazardKind k, float x, float y) {
        Hazard h{};
        h.kind = k;
        h.x = x;
        h.y = h.baseY = y;
        h.phase = range(0.0f, TAU);
        h.dir = 1;
        return h;
    };
    auto pickY = [&](float lo, float hi) {
        float y = range(lo, hi);
        for (int i = 0; i < 4 && fabs(y - lastSpawnY) < 90.0f; ++i) y = range(lo, hi);
        lastSpawnY = y;
        return y;
    };
    auto puffer = [&](float y, float amp) {
        Hazard h = make(HZ_PUFFER, SPAWN_X, y);
        h.vx = -12.0f;
        h.amp = amp;
        h.timer = range(0.0f, PUFFER_CYCLE);
        return h;
    };
    auto net = [&]() {
        Hazard h = make(HZ_NET, SPAWN_X + 20.0f, range(-36.0f, 0.0f));
        return h;
    };

    switch (type) {
    case T_PUFFER:
        hazards.push_back(puffer(pickY(160.0f, 460.0f), range(40.0f, 70.0f) + 15.0f * diff));
        break;
    case T_ANGLER: {
        Hazard h = make(HZ_ANGLER, SPAWN_X, pickY(110.0f, 500.0f));
        h.vx = -range(30.0f, 60.0f);
        h.amp = range(10.0f, 18.0f);
        h.state = 0;
        h.timer = range(0.3f, 0.9f);   // first charge starts soon after it swims on screen
        hazards.push_back(h);
        break;
    }
    case T_SQUID: {
        // A school: one at first, then two, then up to three. Each one starts in a different
        // lane and at a different point in its jet rhythm, so they weave instead of moving as a wall.
        int n = groupSize(16, 30);
        bool high = rand01() < 0.5f;
        for (int i = 0; i < n; ++i) {
            float y = high ? range(150.0f, 230.0f) : range(370.0f, 450.0f);
            Hazard h = make(HZ_SQUID, SPAWN_X + i * SQUID_SPACING, y);
            h.timer = range(0.05f, 0.25f) + i * SQUID_BURST * 0.5f;
            h.dir = high ? 1 : -1;
            h.amp = 60.0f;                  // how far its zig-zag strays (keeps pearls out of its lane)
            hazards.push_back(h);
            high = !high;
        }
        lastSpawnY = 300.0f;
        extraGap = (n - 1) * SQUID_SPACING / BASE_SPEED;
        break;
    }
    case T_DROP: {
        // Things falling from the wreck and the ships above: one at a time early on, then two,
        // then up to three, spaced out so there is always a way through. Old mines sink all the
        // way and roll on the sand; an anchor sinks the same way and lands upright.
        int n = groupSize(12, 26);
        bool anchorsIn = encounters >= 12;
        for (int i = 0; i < n; ++i) {
            float x = 620.0f + i * DROP_SPACING + range(-20.0f, 20.0f);
            bool anchor = anchorsIn && (!anchorShown || rand01() < 0.5f);
            if (!anchorShown && anchor) { anchorShown = true; n = 1; }   // the first one comes alone
            if (anchor) {
                Hazard h = make(HZ_ANCHOR, x, ANCHOR_START_Y);
                h.vy = range(120.0f, 160.0f) + 30.0f * diff;   // a touch heavier than a mine
                h.state = 0;
                hazards.push_back(h);
            }
            else {
                // later on, some mines have already come down and rest on the sand
                bool resting = i > 0 && rand01() < 0.3f;
                Hazard h = make(HZ_MINE, x, resting ? GROUND_Y - 20.0f : -30.0f);
                h.vy = range(110.0f, 150.0f) + 30.0f * diff;   // heavy iron sinks steadily
                h.angle = range(0.0f, 45.0f);
                h.spin = range(50.0f, 90.0f) * ((rng() & 1) ? 1.0f : -1.0f);
                h.timer = range(0.0f, 1.0f);                     // lamp blink offset
                if (resting) h.state = 2;
                hazards.push_back(h);
            }
        }
        lastSpawnY = 140.0f;
        extraGap = (n - 1) * DROP_SPACING / BASE_SPEED;
        break;
    }
    case T_NET_PUFFER: {
        // Net above, puffer below: thread the gap
        hazards.push_back(net());
        Hazard low = puffer(range(440.0f, 500.0f), 20.0f);
        low.x += 20.0f;
        hazards.push_back(low);
        lastSpawnY = 300.0f;
        break;
    }
    case T_NET:
        hazards.push_back(net());
        lastSpawnY = 90.0f;
        break;
    case T_VENT: {   // hydrothermal vent on the seabed
        Hazard h = make(HZ_VENT, SPAWN_X, FIXTURE_BASE_Y);
        h.state = 0;
        h.timer = range(0.3f, 1.2f);
        h.ext = 0.0f;
        hazards.push_back(h);
        lastSpawnY = 540.0f;
        break;
    }
    case T_MORAY: {   // moray eel in its den
        Hazard h = make(HZ_MORAY, SPAWN_X, FIXTURE_BASE_Y);
        h.state = 0;
        h.timer = range(0.3f, 1.0f);
        h.ext = 0.0f;
        hazards.push_back(h);
        lastSpawnY = 540.0f;
        break;
    }
    case T_RAY: {    // stingray gliding in on a slow wave
        Hazard h = make(HZ_RAY, SPAWN_X + 40.0f, pickY(190.0f, 440.0f));
        h.vx = -35.0f;
        h.amp = range(45.0f, 75.0f);
        h.state = 0;
        hazards.push_back(h);
        break;
    }
    }
    encounters++;

    // Gaps shrink as the run goes on. Every 10th encounter is followed by a breather: a
    // longer gap that always has a pearl in it.
    bool breather = encounters % 10 == 0;
    nextSpawn = (1.4f - 0.45f * diff) + rand01() * 0.25f + extraGap + (breather ? 1.0f : 0.0f);

    if (breather || rand01() < PEARL_CHANCE) pearlDelay = nextSpawn * 0.5f + extraGap * 0.5f;
}

// ---------------------------------------------------------------------------
// Pearls
// ---------------------------------------------------------------------------
void GameLogic::spawnPearl() {
    // pick a height that is clear of every hazard nearby, so a pearl is never bait in a trap
    static vector<Circle> circles;
    static vector<Rect> rects;
    const float clearance = PEARL_RADIUS + 34.0f;
    for (int attempt = 0; attempt < 14; ++attempt) {
        float y = range(110.0f, GROUND_Y - 90.0f);
        bool clear = true;
        for (const auto& h : hazards) {
            if (fabs(h.x - SPAWN_X) > 220.0f) continue;
            hitShapes(h, circles, rects);
            for (const auto& c : circles) {
                float dx = SPAWN_X - c.x, dy = y - c.y, rr = c.r + clearance;
                if (dx * dx + dy * dy < rr * rr) clear = false;
            }
            for (const auto& r : rects) {
                if (SPAWN_X > r.l - clearance && SPAWN_X < r.r + clearance && y < r.b + clearance) clear = false;
            }
            // pufferfish bob and squids dart up and down, so keep out of their whole lane
            if ((h.kind == HZ_SQUID || h.kind == HZ_PUFFER) && fabs(h.x - SPAWN_X) < 140.0f
                && fabs(h.baseY - y) < h.amp + 140.0f) clear = false;
            // nor in a stingray's glide, or under a sinking mine or anchor
            if (h.kind == HZ_RAY && fabs(h.x - SPAWN_X) < 200.0f && fabs(h.baseY - y) < h.amp + 120.0f) clear = false;
            if ((h.kind == HZ_MINE || h.kind == HZ_ANCHOR) && h.state == 0 && fabs(h.x - SPAWN_X) < 70.0f) clear = false;
            if (!clear) break;
        }
        if (clear) {
            Pearl p{};
            p.x = SPAWN_X;
            p.y = p.baseY = y;
            p.phase = range(0.0f, TAU);
            pearls.push_back(p);
            return;
        }
    }
}

void GameLogic::updatePearls(float dt, float scroll) {
    if (pearlDelay >= 0.0f) {
        pearlDelay -= dt;
        if (pearlDelay < 0.0f) spawnPearl();
    }
    Vector2f c = bellCentre();
    const float rr = BELL_RADIUS + PEARL_RADIUS;
    for (auto& p : pearls) {
        p.t += dt;
        p.x -= scroll;
        p.y = p.baseY + sin(p.t * 2.0f + p.phase) * 6.0f;   // drifts gently in the current
        if (p.taken) {
            p.popTimer -= dt;
            continue;
        }
        float dx = c.x - p.x, dy = c.y - p.y;
        if (dx * dx + dy * dy < rr * rr) {
            p.taken = true;
            p.popTimer = 0.25f;
            ++score;
            soundManager.playPearlSound(score);
        }
    }
    pearls.erase(remove_if(pearls.begin(), pearls.end(), [](const Pearl& p) {
        return p.x < -40.0f || (p.taken && p.popTimer <= 0.0f);
    }), pearls.end());
}

void GameLogic::drawPearls(RenderWindow& window) const {
    for (const auto& p : pearls) {
        int f = p.taken ? 2 : (fmod(p.t + p.phase, 1.6f) < 0.25f ? 1 : 0);
        drawFrame(window, pearlTex, f, 3, p.x, p.y, 5.0f, 5.0f);
    }
}

void GameLogic::updateHazard(Hazard& h, float dt, float scroll) {
    h.t += dt;
    switch (h.kind) {
    case HZ_PUFFER: {
        Hazard prev = h;
        prev.t -= dt;
        bool before = pufferStage(prev) == 2;
        h.x += h.vx * dt - scroll;
        h.y = h.baseY + sin(h.t * 1.55f + h.phase) * h.amp;
        if (!before && pufferStage(h) == 2) soundManager.playHazardSound(Sfx::Puffer, h.x);
        break;
    }
    case HZ_ANGLER:
        h.x += h.vx * dt - scroll;
        h.y = h.baseY + sin(h.t * 2.3f + h.phase) * h.amp;
        // lure: glow normally -> flicker as it charges (warning) -> zap a bolt straight ahead
        if (h.x > 780.0f) break;
        h.timer -= dt;
        if (h.state == 0 && h.timer <= 0.0f) { h.state = 1; h.timer = ZAP_CHARGE; }
        else if (h.state == 1 && h.timer <= 0.0f) { h.state = 2; h.timer = ZAP_FIRE; h.ext = 0.0f; }
        else if (h.state == 2) {
            h.ext = min(ZAP_LEN, h.ext + 3000.0f * dt);
            // deeper in, the lure recharges a little sooner
            if (h.timer <= 0.0f) { h.state = 0; h.timer = range(1.6f, 2.4f) - 0.4f * difficulty(); h.ext = 0.0f; }
        }
        break;
    case HZ_RAY: {
        h.x += h.vx * dt - scroll;
        h.y = h.baseY + sin(h.t * RAY_WAVE + h.phase) * h.amp;
        if (h.x > 800.0f) break;
        h.timer -= dt;
        if (h.state == 0) {
            // the jelly is passing low over its back: lift the tail
            Vector2f c = bellCentre();
            float ahead = h.x - c.x, above = h.y - c.y;
            if (ahead > -30.0f && ahead < 130.0f && above > 10.0f && above < 150.0f) {
                h.state = 1;
                h.timer = RAY_COCK;
            }
        }
        else if (h.state == 1 && h.timer <= 0.0f) {
            h.state = 2;
            h.timer = RAY_STRIKE;
            soundManager.playHazardSound(Sfx::Squid, h.x);
        }
        else if (h.state == 2 && h.timer <= 0.0f) { h.state = 3; h.timer = RAY_REST; }
        else if (h.state == 3 && h.timer <= 0.0f) h.state = 0;
        break;
    }
    case HZ_ANCHOR:
        // Sinks steadily with a slight sway, like the mines. On the sand it gives one small
        // hop as the arms bite in, then stays put (an anchor doesn't roll).
        h.x -= scroll;
        if (h.state == 0) {
            if (h.x > 790.0f) break;                    // later ones in a group wait until on screen
            h.y += h.vy * dt;
            h.x += sin(h.t * 2.0f + h.phase) * 10.0f * dt;
            if (h.y >= ANCHOR_REST_Y) {
                h.y = ANCHOR_REST_Y;
                h.state = 1;
                h.amp = 0.0f;                           // landing clock
                soundManager.playHazardSound(Sfx::Debris, h.x);
            }
        }
        else if (h.state == 1) {
            const float hop = 0.25f;
            h.amp += dt;
            h.y = ANCHOR_REST_Y - sin(min(1.0f, h.amp / hop) * 3.14159265f) * 6.0f;
            if (h.amp >= hop) { h.state = 2; h.y = ANCHOR_REST_Y; }
        }
        break;
    case HZ_SQUID:
        h.timer -= dt;
        if (h.timer <= 0.0f) {
            h.timer += SQUID_BURST;
            if (h.y < 130.0f) h.dir = 1;
            if (h.y > 490.0f) h.dir = -1;
            h.vx = -150.0f;
            h.vy = 320.0f * h.dir;      // each jet carries it ~95 px up or down: a wide zig-zag
            h.dir = -h.dir;
            soundManager.playHazardSound(Sfx::Squid, h.x);
        }
        h.vx *= exp(-3.1f * dt);
        h.vy *= exp(-3.1f * dt);
        h.x += h.vx * dt - scroll;
        h.y = max(80.0f, min(GROUND_Y - 70.0f, h.y + h.vy * dt));
        break;
    case HZ_MINE: {
        // Sinks slowly turning, swaying a little in the water. When it hits the sand it bounces
        // once and rolls a short way before friction stops it (a ball rolls, it doesn't tip).
        const float restY = GROUND_Y - 20.0f;   // the shell sits on the sand, lower horns sink in
        h.x -= scroll;
        if (h.state == 0) {
            if (h.x > 790.0f && h.y < 0.0f) break;      // later ones in a group wait above until on screen
            h.y += h.vy * dt;
            h.x += sin(h.t * 2.2f + h.phase) * 12.0f * dt;
            h.angle = fmod(h.angle + h.spin * dt + 360.0f, 360.0f);
            if (h.y >= restY) {
                h.y = restY;
                h.state = 1;
                h.vx = h.spin * 0.5f;                   // carry its spin into a roll
                h.amp = 0.0f;                           // bounce clock
                soundManager.playHazardSound(Sfx::Debris, h.x);
            }
        }
        else if (h.state == 1) {
            const float bounce = 0.3f;
            h.amp += dt;
            h.y = restY - sin(min(1.0f, h.amp / bounce) * 3.14159265f) * 9.0f;
            h.x += h.vx * dt;
            // rolling without slipping: distance / radius -> degrees
            h.angle = fmod(h.angle + h.vx * dt / 20.0f * 57.2958f + 360.0f, 360.0f);
            h.vx *= exp(-3.5f * dt);
            if (h.amp >= bounce && fabs(h.vx) < 4.0f) {
                h.state = 2;
                h.y = restY;
            }
        }
        break;
    }
    case HZ_NET:
        h.x -= scroll;
        break;
    case HZ_VENT:
        // Bubbles trickle, then build (warning), then a tall plume erupts straight up.
        h.x -= scroll;
        if (h.x > 820.0f) break;
        h.timer -= dt;
        switch (h.state) {
        case 0: h.ext = max(0.0f, h.ext - 300.0f * dt);
                if (h.timer <= 0.0f) { h.state = 1; h.timer = VENT_WARN; } break;
        case 1: h.ext += (34.0f - h.ext) * (1.0f - exp(-8.0f * dt));
                if (h.timer <= 0.0f) { h.state = 2; h.timer = VENT_ERUPT; } break;
        case 2: h.ext = min(VENT_PLUME_MAX, h.ext + 720.0f * dt);
                if (h.timer <= 0.0f) { h.state = 3; } break;
        default: h.ext = max(0.0f, h.ext - 420.0f * dt);
                if (h.ext <= 0.0f) { h.state = 0; h.timer = VENT_IDLE + range(0.0f, 1.2f); } break;
        }
        break;
    case HZ_MORAY:
        // Hidden -> peek (warning) -> lunge straight up -> hold -> slide back down.
        h.x -= scroll;
        if (h.x > 820.0f) break;
        h.timer -= dt;
        switch (h.state) {
        case 0: h.ext = max(0.0f, h.ext - 220.0f * dt);
                if (h.timer <= 0.0f) { h.state = 1; h.timer = 0.5f; } break;
        case 1: h.ext += (MORAY_PEEK - h.ext) * (1.0f - exp(-14.0f * dt));
                if (h.timer <= 0.0f) { h.state = 2; } break;
        case 2: h.ext = min(MORAY_MAX, h.ext + 820.0f * dt);
                if (h.ext >= MORAY_MAX) { h.state = 3; h.timer = 0.45f; } break;
        case 3: if (h.timer <= 0.0f) h.state = 4; break;
        default: h.ext = max(0.0f, h.ext - 320.0f * dt);
                if (h.ext <= 0.0f) { h.state = 0; h.timer = 0.5f + range(0.0f, 0.5f); } break;
        }
        break;
    }
}

void GameLogic::hitShapes(const Hazard& h, vector<Circle>& circles, vector<Rect>& rects) const {
    circles.clear();
    rects.clear();
    auto add = [&](float dx, float dy, float r) { circles.push_back({ h.x + dx, h.y + dy, r }); };
    switch (h.kind) {
    // Offsets are in screen px from the sprite origin; they follow the drawn body, not the
    // lure, spines or trailing arms, so a near miss that looks like a miss is one.
    case HZ_PUFFER:
        switch (pufferStage(h)) {
        case 2:  add(-4.0f, 0.0f, 36.0f); break;   // fully puffed: a much bigger spiky ball
        case 1:  add(-4.0f, 0.0f, 21.0f); break;
        default: add(-12.0f, 0.0f, 15.0f); add(2.0f, 0.0f, 15.0f); break;
        }
        break;
    case HZ_ANGLER:
        add(-16.0f, 12.0f, 10.0f); add(2.0f, 8.0f, 16.0f); add(22.0f, 8.0f, 8.0f);
        if (h.state == 2)                                    // the bolt while it crackles
            for (float d = 10.0f; d < h.ext; d += 20.0f) add(LURE_DX - d, LURE_DY, 10.0f);
        break;
    case HZ_SQUID:
        add(-32.0f, 0.0f, 8.0f); add(-18.0f, 0.0f, 11.0f); add(-2.0f, 0.0f, 12.0f);
        add(12.0f, 0.0f, 11.0f); add(26.0f, 0.0f, 6.0f);
        break;
    case HZ_MINE:
        add(0.0f, 0.0f, 23.0f);   // the iron shell plus the horn shafts; tips forgiven
        break;
    case HZ_NET:
        rects.push_back({ h.x - 34.0f, -200.0f, h.x + 34.0f, h.y + 118.0f });
        break;
    case HZ_RAY:
        // the disc (wing tips forgiven) and the tail root; the raised tail while it threatens/strikes
        add(-2.0f, 2.0f, 24.0f); add(-28.0f, 2.0f, 12.0f); add(24.0f, 2.0f, 12.0f); add(44.0f, 2.0f, 7.0f);
        if (h.state == 1) { add(60.0f, -14.0f, 6.0f); add(72.0f, -26.0f, 6.0f); }
        if (h.state == 2) { add(60.0f, -16.0f, 8.0f); add(58.0f, -32.0f, 8.0f); add(46.0f, -42.0f, 8.0f); add(34.0f, -44.0f, 8.0f); }
        break;
    case HZ_ANCHOR:
        // ring, stock, shank, the curved arms with their flukes
        add(0.0f, 16.0f, 10.0f); add(-20.0f, 34.0f, 6.0f); add(20.0f, 34.0f, 6.0f); add(0.0f, 46.0f, 8.0f);
        add(-28.0f, 54.0f, 10.0f); add(28.0f, 54.0f, 10.0f);
        add(-16.0f, 72.0f, 9.0f); add(16.0f, 72.0f, 9.0f); add(0.0f, 80.0f, 8.0f);
        break;
    case HZ_VENT: {
        // the rock chimney (fly over it), plus the plume column while it erupts
        float mouthY = ventMouthY();
        add(0.0f, mouthY + 6.0f - h.y, 15.0f);
        add(0.0f, mouthY + 30.0f - h.y, 21.0f);
        add(0.0f, mouthY + 54.0f - h.y, 25.0f);
        if (h.state == 2 && h.ext > 26.0f)
            rects.push_back({ h.x - 12.0f, mouthY - h.ext, h.x + 12.0f, mouthY + 4.0f });
        break;
    }
    case HZ_MORAY: {
        // the den mound, plus the eel's body once it is out past a peek
        add(0.0f, FIXTURE_BASE_Y - 28.0f - h.y, 26.0f);
        add(0.0f, FIXTURE_BASE_Y - 48.0f - h.y, 15.0f);
        add(-26.0f, FIXTURE_BASE_Y - 22.0f - h.y, 14.0f);
        add(26.0f, FIXTURE_BASE_Y - 22.0f - h.y, 14.0f);
        if (h.ext > MORAY_PEEK * 0.6f) {
            float holeY = denHoleY();
            add(0.0f, holeY - h.ext + 10.0f - h.y, 13.0f);          // head
            for (float e = 26.0f; e < h.ext; e += 18.0f)
                add(0.0f, holeY - e - h.y, 10.0f);                  // body
        }
        break;
    }
    }
}

void GameLogic::collide() {
    Vector2f c = bellCentre();
    if (c.y + BELL_RADIUS >= GROUND_Y) { kill(); return; }

    static vector<Circle> circles;
    static vector<Rect> rects;
    const float r = BELL_RADIUS - 2.0f;
    for (const auto& h : hazards) {
        // most hazards only matter close by; an anglerfish's bolt reaches well ahead of it
        if (fabs(h.x - c.x) > ((h.kind == HZ_ANGLER) ? 280.0f : 120.0f)) continue;
        hitShapes(h, circles, rects);
        for (const auto& hc : circles) {
            float dx = c.x - hc.x, dy = c.y - hc.y, rr = r + hc.r;
            if (dx * dx + dy * dy < rr * rr) { kill(); return; }
        }
        for (const auto& rc : rects) {
            float nx = max(rc.l, min(c.x, rc.r)), ny = max(rc.t, min(c.y, rc.b));
            float dx = c.x - nx, dy = c.y - ny;
            if (dx * dx + dy * dy < r * r) { kill(); return; }
        }
    }
}

void GameLogic::kill() {
    if (dead) return;
    dead = true;
    deadTimer = 0.0f;
    shakeTimer = 0.2f;
    soundManager.playCollisionSound();
    if (score > highScore) {
        highScore = score;
        newBest = true;
        saveHighScore();
    }
}

Vector2f GameLogic::shakeOffset() const {
    if (shakeTimer <= 0.0f) return Vector2f(0.0f, 0.0f);
    // whole art pixels only, so the shake stays crisp
    float a = PX * (shakeTimer > 0.1f ? 2.0f : 1.0f);
    return Vector2f(round(sin(shakeTimer * 97.0f)) * a, round(cos(shakeTimer * 71.0f)) * a * 0.5f);
}

void GameLogic::update(float dt) {
    dt = min(dt, 1.0f / 30.0f);
    shakeTimer = max(0.0f, shakeTimer - dt);

    if (dead) {
        const float STING_AT = 0.25f;   // just after the crash, while the jelly fades out
        if (deadTimer < STING_AT && deadTimer + dt >= STING_AT) soundManager.playGameOverSting();
        deadTimer += dt;
        flowTime += dt;
        pos.y = min(GROUND_Y - 20.0f, pos.y + 70.0f * dt);   // the jelly sinks away
        for (auto& h : hazards) {                            // creatures keep bobbing in place
            if (h.kind == HZ_PUFFER || h.kind == HZ_ANGLER || h.kind == HZ_RAY) {
                h.t += dt;
                float rate = (h.kind == HZ_ANGLER) ? 2.3f : (h.kind == HZ_RAY ? RAY_WAVE : 1.55f);
                h.y = h.baseY + sin(h.t * rate + h.phase) * h.amp;
            }
        }
        return;
    }

    runTime += dt;
    swim(dt);
    spawn(dt);
    float scroll = scrollSpeed * dt;
    for (auto& h : hazards) updateHazard(h, dt, scroll);
    updatePearls(dt, scroll);

    hazards.erase(remove_if(hazards.begin(), hazards.end(),
        [](const Hazard& h) { return h.x < -150.0f; }), hazards.end());

    collide();
}

void GameLogic::drawHazards(RenderWindow& window) const {
    // nets, mines and seabed fixtures behind, then pearls, creatures in front
    for (int pass = 0; pass < 2; ++pass) {
        if (pass == 1) drawPearls(window);
        for (const auto& h : hazards) {
            bool back = (h.kind == HZ_NET || h.kind == HZ_MINE || h.kind == HZ_ANCHOR
                || h.kind == HZ_VENT || h.kind == HZ_MORAY);
            if (back != (pass == 0)) continue;
            switch (h.kind) {
            case HZ_PUFFER:
                drawFrame(window, pufferTex, pufferStage(h), 3, h.x, h.y, 12.0f, 12.0f);   // 24x24 frames
                break;
            case HZ_ANGLER: {
                // tail sweeps as it swims; the lure pulses brighter on the down-stroke
                int f = (sin(h.t * 5.0f + h.phase) > 0.0f) ? 1 : 0;
                if (h.state == 1) {
                    // charging: the lure flickers dim/bright, faster just before it fires
                    float rate = (h.timer < ZAP_CHARGE * 0.35f) ? 18.0f : 8.0f;
                    f = (static_cast<int>(h.t * rate) % 2 == 0) ? 1 : 0;
                }
                else if (h.state == 2) f = 1;
                drawFrame(window, anglerTex, f, 2, h.x, h.y, 12.0f, 8.0f);
                if (h.state == 2) {
                    // the bolt is tiled ahead of the lure and crackles between two frames
                    int crackle = static_cast<int>(h.t * 20.0f) % 2;
                    float lx = h.x + LURE_DX, ly = h.y + LURE_DY;
                    for (int i = 0; i * ZAP_TILE < h.ext; ++i)
                        drawFrame(window, zapTex, (i + crackle) % 2, 2, lx - i * ZAP_TILE, ly, 12.0f, 4.0f);
                }
                break;
            }
            case HZ_SQUID: {
                // arms pressed together while the jet pushes, flared while it glides and refills
                float since = SQUID_BURST - h.timer;
                drawFrame(window, squidTex, (since < 0.35f) ? 0 : 1, 2, h.x, h.y, 11.0f, 5.5f);
                break;
            }
            case HZ_MINE: {
                // 8 horns repeat every 45 degrees, so 4 frames cover the turn; the lamp blinks
                // (a short flash once a second) on top of whichever angle it is at
                int f = static_cast<int>(floor(fmod(h.angle + 360.0f, 45.0f) / 11.25f)) % 4;
                bool lampOn = fmod(h.t + h.timer, 1.0f) < 0.22f;
                drawFrame(window, mineTex, f + (lampOn ? 4 : 0), 8, h.x, h.y, 8.0f, 8.0f);
                break;
            }
            case HZ_NET:
                drawFrame(window, netTex, 0, 1, h.x, h.y, 10.0f, 0.0f);
                break;
            case HZ_RAY: {
                // flap: wings up, level, down, level; the tail poses override while it threatens
                static const int FLAP[4] = { 0, 1, 2, 1 };
                int f = FLAP[static_cast<int>(h.t * 6.0f + h.phase) % 4];
                if (h.state == 1) f = 3;
                else if (h.state == 2) f = 4;
                drawFrame(window, rayTex, f, 5, h.x, h.y, 12.0f, 12.0f);
                break;
            }
            case HZ_ANCHOR:
                drawFrame(window, anchorTex, 0, 1, h.x, h.y, 10.0f, 0.0f);
                break;
            case HZ_VENT: {
                // plume of rising bubbles (slow trickle -> dense warning -> fast tall eruption)
                float mouthY = ventMouthY();
                float col = max(26.0f, h.ext);
                int n = (h.state == 2) ? 20 : (h.state == 1 ? 8 : 3);
                float rise = (h.state == 2) ? 240.0f : (h.state == 1 ? 110.0f : 60.0f);
                for (int i = 0; i < n; ++i) {
                    float yo = fmod(h.t * rise + i * 37.0f, col);
                    float bx = h.x + sin(h.t * 3.0f + i * 1.7f) * (2.0f + 4.0f * (yo / col));
                    drawFrame(window, bubbleTex, 0, 1, bx, mouthY - yo, 2.0f, 2.0f);
                }
                drawFrame(window, ventTex, 0, 1, h.x, FIXTURE_BASE_Y, VENT_ART_W * 0.5f, VENT_ART_H);
                break;
            }
            case HZ_MORAY: {
                drawFrame(window, morayDenTex, 0, 1, h.x, FIXTURE_BASE_Y, DEN_ART_W * 0.5f, DEN_ART_H);
                if (h.ext > 2.0f) {
                    float holeY = denHoleY();
                    int frame = (h.state == 2 || h.state == 3) ? 1 : 0;  // mouth open while lunging
                    int fw = static_cast<int>(EEL_ART_W);
                    int rows = min(static_cast<int>(EEL_ART_H), static_cast<int>(round(h.ext / PX)) + 1);
                    Sprite s(morayTex, IntRect(frame * fw, 0, fw, rows));
                    s.setOrigin(fw * 0.5f, 0.0f);
                    s.setScale(PX, PX);
                    s.setPosition(round(h.x), round(holeY - rows * PX));
                    window.draw(s);
                }
                break;
            }
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Run state
// ---------------------------------------------------------------------------
void GameLogic::resetGame() {
    pos = Vector2f(JELLY_X, JELLY_START_Y);
    velocity = 0.0f;
    jetOffsetX = jetVelX = 0.0f;
    strokeTimer = 1.0f;
    strokeCooldown = tapBuffer = 0.0f;
    scrollSpeed = BASE_SPEED;
    flowTime = runTime = hoverTime = 0.0f;
    strokeCount = 0;
    dead = false;
    deadTimer = shakeTimer = 0.0f;
    encounters = 0;
    lastType = -1;
    spawnTimer = 0.0f;
    nextSpawn = 1.0f;
    lastSpawnY = 320.0f;
    pearlDelay = -1.0f;
    anchorShown = false;
    hazards.clear();
    pearls.clear();
    score = 0;
    newBest = false;
}

void GameLogic::saveHighScore() const {
    std::error_code ec;
    std::filesystem::create_directories("data", ec);
    ofstream file("data/best.txt");
    if (file) file << highScore;
}

void GameLogic::loadHighScore() {
    ifstream file("data/best.txt");
    if (file) file >> highScore;
}
