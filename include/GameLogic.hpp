#pragma once

#include <SFML/Graphics.hpp>
#include <random>
#include <vector>
#include "Types.hpp"
#include "SoundManager.hpp"

// The run itself: the jellyfish, the hazards, pearls, collisions and score.
class GameLogic {
public:
    // World
    static constexpr float GROUND_Y = 624.0f;          // top of the seabed
    static constexpr float BASE_SPEED = 200.0f;        // cruise speed through the water (px/s)
    static constexpr float JET_SURGE_SPEED = 150.0f;   // extra forward speed while jetting
    static constexpr float JELLY_X = 260.0f;
    static constexpr float JELLY_START_Y = 320.0f;
    static constexpr float CEILING_Y = 30.0f;

    // Swimming: contract, jet, relax
    static constexpr float STROKE_DURATION = 0.26f;
    static constexpr float MIN_STROKE_CADENCE = 0.18f;
    static constexpr float JET_THRUST_ACCEL = 3780.0f;
    static constexpr float GRAVITY_SINK = 665.0f;
    static constexpr float WATER_DRAG = 1.18f;
    static constexpr float CATCH_DRAG = 19.0f;
    static constexpr float MAX_RISE_SPEED = 385.0f;
    static constexpr float MAX_SINK_SPEED = 295.0f;
    static constexpr float BELL_RADIUS = 22.0f;        // round, slightly forgiving hitbox on the bell

    // Pearls
    static constexpr float PEARL_CHANCE = 0.8f;        // chance of a pearl in each gap between encounters
    static constexpr float PEARL_RADIUS = 14.0f;       // pickup radius

    SoundManager soundManager;

    GameLogic();

    void update(float dt);
    void updateHover(float dt);    // bobbing in place before the first tap
    void resetGame();
    void triggerThrust();

    void drawHazards(sf::RenderWindow& window) const;
    void drawJelly(sf::RenderWindow& window) const;

    int getScore() const { return score; }
    float getRunTime() const { return runTime; }   // seconds swum in this run
    int getBest() const { return highScore; }
    bool isNewBest() const { return newBest; }
    bool showGameOver() const { return dead && deadTimer > 1.1f; }
    float getScrollSpeed() const { return dead ? 0.0f : scrollSpeed; }
    sf::Vector2f shakeOffset() const;

private:
    struct Circle { float x, y, r; };
    struct Rect { float l, t, r, b; };

    sf::Texture jellyTex;    // open (sway A), open (sway B), half closed, squeezed
    sf::Texture pufferTex;   // relaxed, gulping, puffed
    sf::Texture anglerTex;   // tail up + lure dim, tail down + lure bright
    sf::Texture squidTex;    // jetting (arms together), gliding (arms flared)
    sf::Texture mineTex;     // 4 tumble angles 11.25 degrees apart, lamp off then lamp on
    sf::Texture netTex;
    sf::Texture pearlTex;    // pearl, twinkle, pop sparkle
    sf::Texture ventTex;
    sf::Texture morayDenTex;
    sf::Texture morayTex;    // mouth closed, mouth open (eel standing up, head at the top)
    sf::Texture bubbleTex;
    sf::Texture zapTex;      // two frames of a lightning tile
    sf::Texture rayTex;      // wings up, level, down, tail cocked, tail strike
    sf::Texture anchorTex;

    std::vector<Hazard> hazards;
    std::vector<Pearl> pearls;
    int score;
    int highScore;
    bool newBest;

    // Jellyfish
    sf::Vector2f pos;
    float velocity;
    float jetOffsetX;
    float jetVelX;
    float strokeTimer;
    float strokeCooldown;
    float tapBuffer;
    float scrollSpeed;
    float flowTime;
    float runTime;
    float hoverTime;
    int strokeCount;

    // Death
    bool dead;
    float deadTimer;
    float shakeTimer;

    // Spawning
    int encounters;
    int lastType;
    float spawnTimer;
    float nextSpawn;
    float lastSpawnY;
    float pearlDelay;     // time until the next pearl; negative when none is due
    bool anchorShown;     // the first anchor always drops on its own
    std::mt19937 rng;

    float difficulty() const;            // 0 at the start, easing up to 1 around the 50th encounter
    int groupSize(int two, int three);   // 1, sometimes 2 from encounter `two`, up to 3 from `three`

    void swim(float dt);
    void spawn(float dt);
    void updateHazard(Hazard& h, float dt, float scroll);
    void collide();
    void spawnPearl();
    void updatePearls(float dt, float scroll);
    void drawPearls(sf::RenderWindow& window) const;
    void kill();
    int pufferStage(const Hazard& h) const;   // 0 relaxed, 1 gulping, 2 puffed
    void hitShapes(const Hazard& h, std::vector<Circle>& circles, std::vector<Rect>& rects) const;
    sf::Vector2f bellCentre() const;
    float rand01();
    float range(float a, float b) { return a + (b - a) * rand01(); }
    void saveHighScore() const;
    void loadHighScore();
};
