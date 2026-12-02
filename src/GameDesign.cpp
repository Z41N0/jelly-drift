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
FloatRect GameDesign::buttonRect(ButtonId id) const {
    switch (id) {
    case BTN_PLAY:  return FloatRect(280.0f, 340.0f, 240.0f, 72.0f);
    case BTN_QUIT:  return FloatRect(280.0f, 436.0f, 240.0f, 72.0f);
    case BTN_RETRY: return FloatRect(184.0f, 472.0f, 200.0f, 68.0f);
    case BTN_MENU:  return FloatRect(416.0f, 472.0f, 200.0f, 68.0f);
    case BTN_SOUND: return FloatRect(736.0f, 16.0f, 48.0f, 40.0f);
    default:        return FloatRect();
    }
}

ButtonId GameDesign::buttonAt(GameState state, Vector2f p) const {
    if (buttonRect(BTN_SOUND).contains(p)) return BTN_SOUND;
    if (state == MAIN_MENU) {
        if (buttonRect(BTN_PLAY).contains(p)) return BTN_PLAY;
        if (CAN_QUIT && buttonRect(BTN_QUIT).contains(p)) return BTN_QUIT;
    }
    if (state == GAME_OVER) {
        if (buttonRect(BTN_RETRY).contains(p)) return BTN_RETRY;
        if (buttonRect(BTN_MENU).contains(p)) return BTN_MENU;
    }
    return BTN_NONE;
}

void GameDesign::drawButton(RenderWindow& window, ButtonId id, const string& label, Color accent) {
    FloatRect r = buttonRect(id);
    Vector2i m = Mouse::getPosition(window);
    bool over = window.hasFocus() && r.contains(static_cast<float>(m.x), static_cast<float>(m.y));
    if (over) hovered = id;

    // white at rest; on hover the fill, border and label take the accent colour
    drawPixelBox(window, r, over ? (accent == CYAN ? CYAN_HOVER : PINK_HOVER) : PANEL, over ? accent : BORDER);
    drawText(window, label, r.left + r.width * 0.5f, r.top + r.height * 0.5f, PX, over ? accent : Color::White);
}

// ---------------------------------------------------------------------------
// Screens
// ---------------------------------------------------------------------------
void GameDesign::drawMenu(RenderWindow& window) {
    float bob = round(sin(clock * 1.8f) * 1.5f) * PX;
    drawText(window, "JELLY", 400.0f, 150.0f + bob, 10.0f, PINK);
    drawText(window, "DRIFT", 400.0f, 246.0f + bob, 10.0f, CYAN);
    drawButton(window, BTN_PLAY, "PLAY", CYAN);
    if (CAN_QUIT) drawButton(window, BTN_QUIT, "QUIT", PINK);
}

void GameDesign::drawPrompt(RenderWindow& window) const {
    if (static_cast<int>(clock * 2.5f) % 2 == 0)
        drawText(window, "TAP TO SWIM", 400.0f, 180.0f, 2.0f * PX);
}

void GameDesign::drawPaused(RenderWindow& window) const {
    fillRect(window, 0.0f, 0.0f, 800.0f, 700.0f, Color(6, 10, 30, 120));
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
    fillRect(window, 0.0f, 0.0f, 800.0f, 700.0f, Color(6, 10, 30, 120));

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
            static_cast<int>(clock * 3.0f) % 2 == 0 ? Color(255, 226, 106) : PINK);
    }
    else {
        const string b = to_string(best);
        const float lw = textWidth("BEST", PX), nw = textWidth(b, PX), sp = 4.0f * PX;
        const float x0 = round((400.0f - (lw + sp + nw) * 0.5f) / PX) * PX;
        drawText(window, "BEST", x0, 380.0f, PX, PINK, false);                       // 380..416
        drawText(window, b, x0 + lw + sp, 380.0f, PX, Color::White, false);
    }

    drawButton(window, BTN_RETRY, "RETRY", CYAN);
    drawButton(window, BTN_MENU, "MENU", PINK);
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
