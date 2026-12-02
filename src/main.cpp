#include "GameDesign.hpp"
#include "GameLogic.hpp"
#include "ResourceManager.hpp"
#include <algorithm>
#include <cstdlib>
#include <ctime>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

using namespace sf;
using namespace std;

static bool isSwimKey(Keyboard::Key k) {
    return k == Keyboard::Space || k == Keyboard::Up || k == Keyboard::W;
}

static void updateMusic(SoundManager& sound, GameState state, GameState& lastState) {
    if (state == lastState) return;
    switch (state) {
    case MAIN_MENU:     sound.setMusic(MusicTrack::Menu, 2.0f); break;
    case CLICK_TO_PLAY: sound.setMusic(MusicTrack::Gameplay, 1.2f); break;
    case PLAYING:       if (lastState != CLICK_TO_PLAY) sound.setMusic(MusicTrack::Gameplay, 1.2f); break;
    case GAME_OVER:     sound.setMusic(MusicTrack::Menu, 4.0f, 2.4f); break;
    }
    lastState = state;
}

int main() {
    ResourceManager::ensureWorkingDirectory();

    RenderWindow window(VideoMode(800, 700), "Jelly Drift", Style::Titlebar | Style::Close);
    window.setVerticalSyncEnabled(true);
    window.setKeyRepeatEnabled(false);
    Image icon;
    if (icon.loadFromFile("assets/sprites/icon.png"))
        window.setIcon(icon.getSize().x, icon.getSize().y, icon.getPixelsPtr());
    srand(static_cast<unsigned>(time(nullptr)));

    GameLogic game;
    GameDesign design;
    GameState state = MAIN_MENU;
    GameState musicState = GAME_OVER;   // differs from state so the first frame picks a track
    ButtonId lastHovered = BTN_NONE;
    Clock clock;
    Clock focusClock;
    float smoothDt = 1.0f / 60.0f;

    auto startRun = [&]() {
        game.soundManager.playStartSound();
        game.resetGame();
        state = CLICK_TO_PLAY;
    };

    auto frame = [&]() {
        float rawDt = min(clock.restart().asSeconds(), 1.0f / 30.0f);
        smoothDt += (rawDt - smoothDt) * 0.35f;
        float dt = smoothDt;

        Event event;
        while (window.pollEvent(event)) {
            if (event.type == Event::Closed) window.close();
            if (event.type == Event::GainedFocus) focusClock.restart();

            if (event.type == Event::KeyPressed) {
                Keyboard::Key key = event.key.code;
                if (key == Keyboard::M) {
                    game.soundManager.toggleMute();
                    game.soundManager.playUiClick();
                    continue;
                }
                if (key == Keyboard::Escape) {
                    if (state == MAIN_MENU && CAN_QUIT) window.close();
                    else if (state == GAME_OVER && game.showGameOver()) {
                        game.soundManager.playUiClick();
                        state = MAIN_MENU;
                    }
                    continue;
                }
            }

            bool swimPress = event.type == Event::KeyPressed && isSwimKey(event.key.code);
            if (event.type == Event::MouseButtonPressed && event.mouseButton.button == Mouse::Left) {
                // the click that brings the window back into focus only resumes the game
                if (focusClock.getElapsedTime().asSeconds() < 0.15f) continue;
                Vector2f p(static_cast<float>(event.mouseButton.x), static_cast<float>(event.mouseButton.y));
                ButtonId b = design.buttonAt(state, p);
                if (b == BTN_SOUND) {
                    game.soundManager.toggleMute();
                    game.soundManager.playUiClick();
                }
                else if (b == BTN_PLAY || b == BTN_RETRY) startRun();
                else if (b == BTN_QUIT) window.close();
                else if (b == BTN_MENU) { game.soundManager.playUiClick(); state = MAIN_MENU; }
                else swimPress = true;
            }

            if (swimPress) {
                if (state == CLICK_TO_PLAY) { state = PLAYING; game.triggerThrust(); }
                else if (state == PLAYING) game.triggerThrust();
                else if (state == GAME_OVER && event.type == Event::KeyPressed && game.showGameOver()) startRun();
            }
        }

        // the run waits while the window is in the background
        bool paused = state == PLAYING && !window.hasFocus();

        float worldSpeed = 60.0f;
        if (state == CLICK_TO_PLAY) { game.updateHover(dt); worldSpeed = GameLogic::BASE_SPEED; }
        if (state == PLAYING) {
            if (paused) worldSpeed = 0.0f;
            else {
                game.update(dt);
                worldSpeed = game.getScrollSpeed();
                if (game.showGameOver()) state = GAME_OVER;
            }
        }
        if (state == GAME_OVER) { game.update(dt); worldSpeed = 0.0f; }
        design.update(paused ? 0.0f : dt, worldSpeed);

        window.clear(Color(10, 25, 60));
        View view = window.getDefaultView();
        if (state == PLAYING) view.move(-game.shakeOffset());
        window.setView(view);

        design.drawBackground(window);
        if (state == PLAYING || state == GAME_OVER) game.drawHazards(window);
        design.drawSeabed(window);
        if (state == CLICK_TO_PLAY || state == PLAYING) game.drawJelly(window);

        window.setView(window.getDefaultView());
        switch (state) {
        case MAIN_MENU:     design.drawMenu(window); break;
        case CLICK_TO_PLAY: design.drawPrompt(window); design.drawHud(window, 0); break;
        case PLAYING:       design.drawHud(window, game.getScore()); break;
        case GAME_OVER:     design.drawGameOver(window, game.getScore(), game.getBest(), game.isNewBest()); break;
        }
        if (paused) design.drawPaused(window);
        design.drawSoundButton(window, game.soundManager.isMuted());

        ButtonId hovered = design.takeHovered();
        if (hovered != BTN_NONE && hovered != lastHovered) game.soundManager.playUiHover();
        lastHovered = hovered;

        updateMusic(game.soundManager, state, musicState);
        game.soundManager.update(dt);
        window.display();
    };

#ifdef __EMSCRIPTEN__
    // the browser calls frame() once per screen refresh; main never returns
    emscripten_set_main_loop_arg([](void* f) { (*static_cast<decltype(frame)*>(f))(); }, &frame, 0, true);
#else
    while (window.isOpen()) frame();
#endif
    return 0;
}
