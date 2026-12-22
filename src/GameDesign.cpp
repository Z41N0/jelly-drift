#include "GameDesign.hpp"
#include "GameLogic.hpp"
#include "ResourceManager.hpp"
#include <algorithm>
#include <cmath>

using namespace sf;
using namespace std;

namespace {
    const string FONT_ORDER = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ!:-";
    constexpr int GLYPH_W = 7, GLYPH_H = 9, GLYPH_ADVANCE = 6, SPACE_ADVANCE = 4;
    constexpr float SEABED_TOP = 596.0f;     // the 26 px seabed strip sits on the bottom edge

    const Color PINK(255, 116, 196);
    const Color CYAN(140, 255, 216);
    const Color PANEL(20, 24, 58);
    const Color PINK_HOVER(52, 30, 86);
    const Color CYAN_HOVER(22, 62, 74);
    const Color BORDER(120, 140, 220);
    const Color UI_OUTLINE(8, 10, 28);       // same dark 1-art-pixel outline the sprites have
    const Color DIVIDER(58, 70, 132);
    const Color GOLD(255, 226, 106);
    const Color DIM(6, 10, 30, 120);

    // the on-screen keyboard, ten keys to a row; the delete key fills the rest of the last one
    const string KEYS = "1234567890QWERTYUIOPASDFGHJKL-ZXCVBNM\b";

    void fillRect(RenderWindow& window, float x, float y, float w, float h, Color c) {
        RectangleShape r(Vector2f(w, h));
        r.setPosition(x, y);
        r.setFillColor(c);
        window.draw(r);
    }

    // A pixel-art box on the 4 px art grid: dark outline one art pixel outside, a one-pixel
    // border, and the corner pixels cut so the box reads rounded like the sprites.
    void drawPixelBox(RenderWindow& window, const FloatRect& r, Color fill, Color border) {
        fillRect(window, r.left, r.top - PX, r.width, r.height + 2 * PX, UI_OUTLINE);
        fillRect(window, r.left - PX, r.top, r.width + 2 * PX, r.height, UI_OUTLINE);
        fillRect(window, r.left + PX, r.top, r.width - 2 * PX, r.height, border);
        fillRect(window, r.left, r.top + PX, r.width, r.height - 2 * PX, border);
        fillRect(window, r.left + PX, r.top + PX, r.width - 2 * PX, r.height - 2 * PX, fill);
    }
}

GameDesign::GameDesign() : bgScroll(0.0f), seabedScroll(0.0f), clock(0.0f), rng(1337u), hovered(BTN_NONE) {
    const string dir = "assets/sprites/";
    ResourceManager::loadTexture(backgroundTex, dir + "background.png");
    ResourceManager::loadTexture(seabedTex, dir + "seabed.png");
    ResourceManager::loadTexture(bubbleTex, dir + "bubble.png");
    ResourceManager::loadTexture(fontTex, dir + "font.png");
    ResourceManager::loadTexture(speakerTex, dir + "speaker.png");
    ResourceManager::loadTexture(pearlTex, dir + "pearl.png");
    backgroundTex.setRepeated(true);
    seabedTex.setRepeated(true);
    for (int i = 0; i < 3; ++i) seepTimer[i] = 0.4f * i;
}

void GameDesign::update(float dt, float worldSpeed) {
    dt = min(dt, 0.05f);
    clock += dt;
    // each strip wraps after its full painted width, so the loop is as long as the art
    bgScroll = fmod(bgScroll + worldSpeed * 0.08f * dt, backgroundTex.getSize().x * PX);
    seabedScroll = fmod(seabedScroll + worldSpeed * dt, seabedTex.getSize().x * PX);

    // Gas seeps in the sand (art x of the little craters in seabed.png, and the sand row there).
    // Each one lets out a short string of bubbles, rests, then bubbles again. A released bubble
    // stays in the same water, so it drifts past at the seabed's speed while it rises.
    static const float SEEP_X[3] = { 84.0f, 124.0f, 178.0f };
    static const float SEEP_ROW[3] = { 8.0f, 10.0f, 7.0f };
    uniform_real_distribution<float> u(0.0f, 1.0f);
    const float stripW = seabedTex.getSize().x * PX;
    for (int i = 0; i < 3; ++i) {
        seepTimer[i] -= dt;
        if (seepTimer[i] > 0.0f) continue;
        float sx = SEEP_X[i] * PX - seabedScroll;
        if (sx < -10.0f) sx += stripW;
        bool burstEnds = u(rng) < 0.22f;
        seepTimer[i] = burstEnds ? 1.6f + u(rng) * 2.2f : 0.22f + u(rng) * 0.2f;
        if (sx > 820.0f) continue;
        // 4x4 art bubble, centred on the 1 px hole, starting just inside the crater
        bubbles.push_back({ sx - 1.5f * PX, SEABED_TOP + (SEEP_ROW[i] - 3.0f) * PX, 55.0f + u(rng) * 25.0f, u(rng) * 6.28f });
    }
    for (auto& b : bubbles) {
        b.y -= b.speed * dt;
        b.x -= worldSpeed * dt;
    }
    bubbles.erase(remove_if(bubbles.begin(), bubbles.end(),
        [](const Bubble& b) { return b.y < -20.0f || b.x < -20.0f; }), bubbles.end());
}

// Draws a repeating 4x strip scrolled by `scroll` screen pixels. The strip moves one screen pixel
// at a time (not one 4 px art pixel at a time), so it glides at the same smooth rate as the hazards.
static void drawScrollingStrip(RenderWindow& window, const Texture& tex, float scroll, float y) {
    float s = round(scroll);
    int start = static_cast<int>(floor(s / PX));
    float sub = s - start * PX;                       // 0..3 screen px into the first art pixel
    int cols = static_cast<int>(800.0f / PX) + 1;     // one extra column to cover the shifted edge
    Sprite spr(tex, IntRect(start, 0, cols, static_cast<int>(tex.getSize().y)));
    spr.setScale(PX, PX);
    spr.setPosition(-sub, y);
    window.draw(spr);
}

void GameDesign::drawBackground(RenderWindow& window) const {
    drawScrollingStrip(window, backgroundTex, bgScroll, 0.0f);

    // bubbles from the seeps rise out from behind the seabed strip
    for (const auto& b : bubbles) {
        Sprite s(bubbleTex);
        s.setScale(PX, PX);
        s.setPosition(round(b.x + sin(clock * 3.0f + b.phase) * 3.0f), round(b.y));
        s.setColor(Color(150, 190, 235, 130));
        window.draw(s);
    }
}

void GameDesign::drawSeabed(RenderWindow& window) const {
    drawScrollingStrip(window, seabedTex, seabedScroll, SEABED_TOP);
}

// ---------------------------------------------------------------------------
// Pixel font
// ---------------------------------------------------------------------------
float GameDesign::textWidth(const string& text, float scale) const {
    float w = 0.0f;
    for (char ch : text) w += (ch == ' ') ? SPACE_ADVANCE : GLYPH_ADVANCE;
    return (w + (GLYPH_W - GLYPH_ADVANCE)) * scale;
}

void GameDesign::drawText(RenderWindow& window, const string& text, float x, float y,
    float scale, Color tint, bool centred) const {
    float cx = centred ? x - textWidth(text, scale) * 0.5f : x;
    float top = centred ? y - GLYPH_H * scale * 0.5f : y;
    cx = round(cx);
    top = round(top);
    for (char ch : text) {
        if (ch == ' ') { cx += SPACE_ADVANCE * scale; continue; }
        size_t idx = FONT_ORDER.find(static_cast<char>(toupper(static_cast<unsigned char>(ch))));
        if (idx != string::npos) {
            Sprite g(fontTex, IntRect(static_cast<int>(idx) * GLYPH_W, 0, GLYPH_W, GLYPH_H));
            g.setScale(scale, scale);
            g.setPosition(cx, top);
            g.setColor(tint);
            window.draw(g);
        }
        cx += GLYPH_ADVANCE * scale;
    }
}

// ---------------------------------------------------------------------------
// Buttons
// ---------------------------------------------------------------------------
FloatRect GameDesign::buttonRect(ButtonId id, GameState state) const {
    switch (id) {
    // three buttons sit a little closer together than two
    case BTN_PLAY:   return FloatRect(280.0f, CAN_QUIT ? 328.0f : 340.0f, 240.0f, 72.0f);
    case BTN_SCORES:
        if (state == GAME_OVER) return FloatRect(300.0f, 472.0f, 200.0f, 68.0f);
        return FloatRect(280.0f, CAN_QUIT ? 416.0f : 436.0f, 240.0f, 72.0f);
    case BTN_QUIT:   return FloatRect(280.0f, 504.0f, 240.0f, 72.0f);
    case BTN_RETRY:  return FloatRect(68.0f, 472.0f, 200.0f, 68.0f);
    case BTN_MENU:   return FloatRect(532.0f, 472.0f, 200.0f, 68.0f);
    case BTN_NAME:
    case BTN_CANCEL: return FloatRect(184.0f, 584.0f, 200.0f, 68.0f);
    case BTN_BACK:
    case BTN_SAVE:   return FloatRect(416.0f, 584.0f, 200.0f, 68.0f);
    case BTN_RELOAD: return FloatRect(120.0f, 128.0f, 560.0f, 424.0f);   // the whole card
    case BTN_SOUND: return FloatRect(736.0f, 16.0f, 48.0f, 40.0f);
    default: break;
    }
    const int key = id - BTN_KEY;
    if (key < 0 || key >= static_cast<int>(KEYS.size())) return FloatRect();
    const float w = KEYS[key] == '\b' ? 184.0f : 56.0f;
    return FloatRect(84.0f + (key % 10) * 64.0f, 252.0f + (key / 10) * 64.0f, w, 56.0f);
}

char GameDesign::keyChar(ButtonId id) {
    const int key = id - BTN_KEY;
    return key >= 0 && key < static_cast<int>(KEYS.size()) ? KEYS[key] : '\0';
}

ButtonId GameDesign::buttonAt(GameState state, Vector2f p) const {
    auto hit = [&](ButtonId id) { return buttonRect(id, state).contains(p); };
    if (hit(BTN_SOUND)) return BTN_SOUND;
    if (state == MAIN_MENU) {
        if (hit(BTN_PLAY)) return BTN_PLAY;
        if (hit(BTN_SCORES)) return BTN_SCORES;
        if (CAN_QUIT && hit(BTN_QUIT)) return BTN_QUIT;
    }
    if (state == GAME_OVER) {
        if (hit(BTN_RETRY)) return BTN_RETRY;
        if (hit(BTN_SCORES)) return BTN_SCORES;
        if (hit(BTN_MENU)) return BTN_MENU;
    }
    if (state == LEADERBOARD) {
        if (hit(BTN_NAME)) return BTN_NAME;
        if (hit(BTN_BACK)) return BTN_BACK;
        if (hit(BTN_RELOAD)) return BTN_RELOAD;
    }
    if (state == NAME_ENTRY) {
        if (hit(BTN_CANCEL)) return BTN_CANCEL;
        if (hit(BTN_SAVE)) return BTN_SAVE;
        for (size_t i = 0; i < KEYS.size(); ++i) {
            ButtonId key = static_cast<ButtonId>(BTN_KEY + i);
            if (hit(key)) return key;
        }
    }
    return BTN_NONE;
}

void GameDesign::drawButton(RenderWindow& window, ButtonId id, const string& label, Color accent,
    GameState state, bool enabled) {
    FloatRect r = buttonRect(id, state);
    Vector2i m = Mouse::getPosition(window);
    bool over = enabled && window.hasFocus() && r.contains(static_cast<float>(m.x), static_cast<float>(m.y));
    if (over) hovered = id;

    // white at rest; on hover the fill, border and label take the accent colour
    drawPixelBox(window, r, over ? (accent == CYAN ? CYAN_HOVER : PINK_HOVER) : PANEL, over ? accent : (enabled ? BORDER : DIVIDER));
    drawText(window, label, r.left + r.width * 0.5f, r.top + r.height * 0.5f, PX,
        over ? accent : (enabled ? Color::White : BORDER));
}

// ---------------------------------------------------------------------------
// Screens
// ---------------------------------------------------------------------------
void GameDesign::drawMenu(RenderWindow& window) {
    float bob = round(sin(clock * 1.8f) * 1.5f) * PX;
    drawText(window, "JELLY", 400.0f, 150.0f + bob, 10.0f, PINK);
    drawText(window, "DRIFT", 400.0f, 246.0f + bob, 10.0f, CYAN);
    drawButton(window, BTN_PLAY, "PLAY", CYAN);
    drawButton(window, BTN_SCORES, "SCORES", CYAN);
    if (CAN_QUIT) drawButton(window, BTN_QUIT, "QUIT", PINK);
}

void GameDesign::drawPrompt(RenderWindow& window) const {
    if (static_cast<int>(clock * 2.5f) % 2 == 0)
        drawText(window, "TAP TO SWIM", 400.0f, 180.0f, 2.0f * PX);
}

void GameDesign::drawPaused(RenderWindow& window) const {
    fillRect(window, 0.0f, 0.0f, 800.0f, 700.0f, DIM);
    drawText(window, "PAUSED", 400.0f, 300.0f, 2.0f * PX, CYAN);
    drawText(window, "CLICK TO GO ON", 400.0f, 372.0f, PX);
}

void GameDesign::drawHud(RenderWindow& window, int score) const {
    // pearl icon and count in the top-left corner
    const float x = 16.0f, y = 16.0f;
    Sprite icon(pearlTex, IntRect(0, 0, 10, 10));
    icon.setScale(PX, PX);
    icon.setPosition(x, y);
    window.draw(icon);

    // 36 px tall glyphs next to the 40 px icon
    drawText(window, to_string(score), x + 10.0f * PX + 12.0f, y + 2.0f, PX, Color::White, false);
}

void GameDesign::drawGameOver(RenderWindow& window, int score, int best, bool newBest) {
    // dim the frozen scene behind the results
    fillRect(window, 0.0f, 0.0f, 800.0f, 700.0f, DIM);

    // Title, card and buttons are stacked with the same 28 px gap between their outlines.
    // Text is drawn at 4x or 8x so it sits on the same pixel grid as the sprites.
    drawText(window, "GAME OVER", 400.0f, 148.0f, 2.0f * PX, PINK);

    const FloatRect card(260.0f, 216.0f, 280.0f, 220.0f);
    drawPixelBox(window, card, PANEL, BORDER);

    drawText(window, "SCORE", 400.0f, 254.0f, PX, CYAN);                            // 236..272
    const string s = to_string(score);
    const float iconW = 10.0f * PX, gap = 3.0f * PX;
    const float rowW = iconW + gap + textWidth(s, 2.0f * PX);
    const float rowX = round((400.0f - rowW * 0.5f) / PX) * PX;
    Sprite icon(pearlTex, IntRect(0, 0, 10, 10));
    icon.setScale(PX, PX);
    icon.setPosition(rowX, 296.0f);
    window.draw(icon);
    drawText(window, s, rowX + iconW + gap, 280.0f, 2.0f * PX, Color::White, false); // 280..352

    fillRect(window, card.left + 5.0f * PX, 364.0f, card.width - 10.0f * PX, PX, DIVIDER);

    // a new record flashes in place of the best score
    if (newBest) {
        drawText(window, "NEW BEST!", 400.0f, 398.0f, PX,
            static_cast<int>(clock * 3.0f) % 2 == 0 ? GOLD : PINK);
    }
    else {
        const string b = to_string(best);
        const float lw = textWidth("BEST", PX), nw = textWidth(b, PX), sp = 4.0f * PX;
        const float x0 = round((400.0f - (lw + sp + nw) * 0.5f) / PX) * PX;
        drawText(window, "BEST", x0, 380.0f, PX, PINK, false);                       // 380..416
        drawText(window, b, x0 + lw + sp, 380.0f, PX, Color::White, false);
    }

    drawButton(window, BTN_RETRY, "RETRY", CYAN);
    drawButton(window, BTN_SCORES, "SCORES", CYAN, GAME_OVER);
    drawButton(window, BTN_MENU, "MENU", PINK);
}

void GameDesign::drawLeaderboard(RenderWindow& window, const Leaderboard& board) {
    fillRect(window, 0.0f, 0.0f, 800.0f, 700.0f, DIM);
    drawText(window, "TOP SCORES", 400.0f, 72.0f, 2.0f * PX, PINK);

    const FloatRect card = buttonRect(BTN_RELOAD);
    const float left = card.left + 5.0f * PX, right = card.left + card.width - 5.0f * PX;
    drawPixelBox(window, card, PANEL, BORDER);

    // text drawn so that it ends at x
    auto drawRight = [&](const string& text, float x, float y, Color tint) {
        drawText(window, text, x - textWidth(text, PX), y, PX, tint, false);
    };

    const auto& places = board.getPlaces();
    const Leaderboard::Status status = board.getStatus();
    const bool trouble = status == Leaderboard::OFFLINE || status == Leaderboard::NAME_REFUSED;
    if (trouble) {
        const bool offline = status == Leaderboard::OFFLINE;
        drawText(window, offline ? "NO CONNECTION" : "NAME NOT ALLOWED", 400.0f, 288.0f, PX, PINK);
        drawText(window, offline ? "TAP TO TRY AGAIN" : "TAP TO GO ON", 400.0f, 340.0f, PX);
    }
    else if (places.empty()) {
        drawText(window, status == Leaderboard::LOADING ? "LOADING" : "NO SCORES YET", 400.0f, 312.0f, PX, CYAN);
    }
    else {
        // ten rows of 36 px glyphs fill the card down to the divider; your own row is gold
        float y = card.top + 2.0f * PX;
        for (const auto& p : places) {
            drawRight(to_string(p.rank), left + 13.0f * PX, y, p.me ? GOLD : CYAN);
            drawText(window, p.name, left + 18.0f * PX, y, PX, p.me ? GOLD : Color::White, false);
            drawRight(to_string(p.score), right, y, p.me ? GOLD : Color::White);
            y += 9.0f * PX;
        }
    }

    fillRect(window, left, card.top + 94.0f * PX, right - left, PX, DIVIDER);
    const float y = card.top + 96.0f * PX;
    drawText(window, board.getName(), left, y, PX, PINK, false);
    drawRight(board.getRank() > 0 ? "RANK " + to_string(board.getRank()) : "NO RANK", right, y, Color::White);

    drawButton(window, BTN_NAME, "NAME", CYAN);
    drawButton(window, BTN_BACK, "BACK", PINK);
}

void GameDesign::drawNameEntry(RenderWindow& window, const string& name) {
    fillRect(window, 0.0f, 0.0f, 800.0f, 700.0f, DIM);
    drawText(window, "YOUR NAME", 400.0f, 72.0f, 2.0f * PX, PINK);

    const FloatRect field(240.0f, 144.0f, 320.0f, 68.0f);
    drawPixelBox(window, field, PANEL, CYAN);
    const float cy = field.top + field.height * 0.5f;
    drawText(window, name, 400.0f, cy, PX);
    if (name.size() < Leaderboard::MAX_NAME && static_cast<int>(clock * 2.5f) % 2 == 0) {
        const float end = name.empty() ? 400.0f - 2.0f * PX : round(400.0f + textWidth(name, PX) * 0.5f) + PX;
        fillRect(window, end, cy + 2.0f * PX, 4.0f * PX, PX, CYAN);
    }

    for (size_t i = 0; i < KEYS.size(); ++i) {
        const bool del = KEYS[i] == '\b';
        drawButton(window, static_cast<ButtonId>(BTN_KEY + i), del ? "DELETE" : string(1, KEYS[i]), del ? PINK : CYAN);
    }

    const bool ready = name.size() >= Leaderboard::MIN_NAME;
    if (!ready) drawText(window, "2 TO 10 LETTERS", 400.0f, 540.0f, PX, CYAN);
    drawButton(window, BTN_CANCEL, "CANCEL", PINK);
    drawButton(window, BTN_SAVE, "SAVE", CYAN, NAME_ENTRY, ready);
}

void GameDesign::drawSoundButton(RenderWindow& window, bool muted) {
    FloatRect r = buttonRect(BTN_SOUND);
    Vector2i m = Mouse::getPosition(window);
    bool over = window.hasFocus() && r.contains(static_cast<float>(m.x), static_cast<float>(m.y));
    if (over) hovered = BTN_SOUND;
    Sprite s(speakerTex, IntRect(muted ? 10 : 0, 0, 10, 8));
    s.setScale(PX, PX);
    s.setPosition(r.left + 4.0f, r.top + 4.0f);
    s.setColor(Color(255, 255, 255, over ? 255 : 170));
    window.draw(s);
}
