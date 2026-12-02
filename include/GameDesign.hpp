#pragma once

#include <SFML/Graphics.hpp>
#include <random>
#include <string>
#include <vector>
#include "Types.hpp"

enum ButtonId { BTN_NONE = -1, BTN_PLAY, BTN_QUIT, BTN_RETRY, BTN_MENU, BTN_SOUND };

// Everything that isn't the jellyfish or a hazard: backdrop, seabed, text and buttons.
class GameDesign {
public:
    GameDesign();

    void update(float dt, float worldSpeed);
    void drawBackground(sf::RenderWindow& window) const;
    void drawSeabed(sf::RenderWindow& window) const;

    void drawMenu(sf::RenderWindow& window);
    void drawPrompt(sf::RenderWindow& window) const;
    void drawPaused(sf::RenderWindow& window) const;
    void drawHud(sf::RenderWindow& window, int score) const;
    void drawGameOver(sf::RenderWindow& window, int score, int best, bool newBest);
    void drawSoundButton(sf::RenderWindow& window, bool muted);

    // Which button (on the given screen) is under p, or BTN_NONE
    ButtonId buttonAt(GameState state, sf::Vector2f p) const;
    // Button under the cursor during this frame's draw; resets on read.
    ButtonId takeHovered() { ButtonId h = hovered; hovered = BTN_NONE; return h; }

    // Pixel-font text. scale = screen pixels per font pixel.
    void drawText(sf::RenderWindow& window, const std::string& text, float x, float y,
        float scale, sf::Color tint = sf::Color::White, bool centred = true) const;
    float textWidth(const std::string& text, float scale) const;

private:
    sf::Texture backgroundTex;
    sf::Texture seabedTex;
    sf::Texture bubbleTex;
    sf::Texture fontTex;
    sf::Texture speakerTex;
    sf::Texture pearlTex;          // score icon

    float bgScroll;
    float seabedScroll;
    float clock;
    std::vector<Bubble> bubbles;   // rise from the seeps drawn in seabed.png
    float seepTimer[3];
    std::mt19937 rng;
    ButtonId hovered;

    sf::FloatRect buttonRect(ButtonId id) const;
    void drawButton(sf::RenderWindow& window, ButtonId id, const std::string& label, sf::Color accent);
};
