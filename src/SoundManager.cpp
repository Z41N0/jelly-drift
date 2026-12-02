#include "SoundManager.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>

namespace {
    constexpr float MENU_MUSIC_VOLUME = 60.0f;
    constexpr float GAME_MUSIC_VOLUME = 52.0f;

    float approach(float v, float target, float step) {
        if (v < target) return std::min(target, v + step);
        return std::max(target, v - step);
    }

    float jitter(float amount) {
        return 1.0f + amount * (static_cast<float>(std::rand()) / RAND_MAX * 2.0f - 1.0f);
    }
}

SoundManager::SoundManager()
    : menuLoaded(false), gameLoaded(false),
      musicPitch(1.0f), musicPitchTarget(1.0f), duck(1.0f), duckTarget(1.0f), muted(false) {
    const std::string dir = "assets/audio/";
    load(Sfx::Flap, dir + "sfx_flap.wav");
    load(Sfx::Pearl, dir + "sfx_pearl.wav");
    load(Sfx::Milestone, dir + "sfx_milestone.wav");
    load(Sfx::Crash, dir + "sfx_crash.wav");
    load(Sfx::GameOver, dir + "sfx_gameover.wav");
    load(Sfx::UiClick, dir + "sfx_ui_click.wav");
    load(Sfx::UiHover, dir + "sfx_ui_hover.wav");
    load(Sfx::Start, dir + "sfx_start.wav");
    load(Sfx::Puffer, dir + "sfx_puffer.wav");
    load(Sfx::Squid, dir + "sfx_squid.wav");
    load(Sfx::Debris, dir + "sfx_debris.wav");

    menuLoaded = menuMusic.openFromFile(dir + "music_menu.wav");
    gameLoaded = gameMusic.openFromFile(dir + "music_deep_sea.wav");
    if (!menuLoaded || !gameLoaded) std::cerr << "Could not load the music in " << dir << std::endl;
    menuMusic.setLoop(true);
    gameMusic.setLoop(true);
    menuMusic.setVolume(0.0f);
    gameMusic.setVolume(0.0f);
}

void SoundManager::load(Sfx sfx, const std::string& file) {
    Channel& ch = channels[static_cast<size_t>(sfx)];
    ch.loaded = ch.buffer.loadFromFile(file);
    if (!ch.loaded) {
        std::cerr << "Could not load " << file << std::endl;
        return;
    }
    for (sf::Sound& s : ch.voices) {
        s.setBuffer(ch.buffer);
        // relative to the listener with no falloff: the position only pans left/right
        s.setRelativeToListener(true);
        s.setAttenuation(0.0f);
        s.setPosition(0.0f, 0.0f, -1.0f);
    }
}

void SoundManager::play(Sfx sfx, float volume, float pitch, float pan) {
    if (muted) return;
    Channel& ch = channels[static_cast<size_t>(sfx)];
    if (!ch.loaded) return;

    // a free voice if there is one, otherwise the oldest
    sf::Sound* voice = nullptr;
    for (int i = 0; i < VOICES; ++i) {
        sf::Sound& s = ch.voices[(ch.next + i) % VOICES];
        if (s.getStatus() != sf::Sound::Playing) { voice = &s; break; }
    }
    if (!voice) voice = &ch.voices[ch.next];
    ch.next = (ch.next + 1) % VOICES;

    voice->stop();
    voice->setVolume(std::clamp(volume, 0.0f, 100.0f));
    voice->setPitch(pitch);
    voice->setPosition(std::clamp(pan, -1.0f, 1.0f), 0.0f, -1.0f);
    voice->play();
}

// ---------------------------------------------------------------------------
// Music
// ---------------------------------------------------------------------------
void SoundManager::setMusic(MusicTrack track, float fadeSeconds, float delaySeconds) {
    float rate = 1.0f / std::max(0.05f, fadeSeconds);

    if (track == MusicTrack::Gameplay) {
        // every dive starts the gameplay track from the top, at normal speed
        if (gameLoaded && (gameFade.level <= 0.0f || gameMusic.getStatus() != sf::Music::Playing)) {
            gameMusic.stop();
            gameFade.level = 0.0f;
        }
        musicPitch = musicPitchTarget = 1.0f;
        duck = duckTarget = 1.0f;
        gameMusic.setPitch(1.0f);
    }

    if (track == MusicTrack::None) {
        menuFade.target = gameFade.target = 0.0f;
        menuFade.rate = gameFade.rate = rate;
        menuFade.delay = gameFade.delay = 0.0f;
        return;
    }

    Fade& in = (track == MusicTrack::Menu) ? menuFade : gameFade;
    Fade& out = (track == MusicTrack::Menu) ? gameFade : menuFade;
    in.target = 1.0f;
    in.rate = rate;
    in.delay = delaySeconds;
    out.target = 0.0f;
    out.rate = std::max(rate, 1.0f / 1.6f);
    out.delay = 0.0f;
}

void SoundManager::stepFade(Fade& f, sf::Music& music, bool loaded, float baseVolume, float dt) {
    if (!loaded) return;
    if (f.delay > 0.0f) f.delay -= dt;
    else f.level = approach(f.level, f.target, f.rate * dt);

    bool playing = music.getStatus() == sf::Music::Playing;
    if (f.target > 0.0f && !playing && f.delay <= 0.0f) music.play();
    else if (f.target <= 0.0f && f.level <= 0.0f && playing) music.pause();

    // squared so the fade sounds even to the ear
    music.setVolume(muted ? 0.0f : baseVolume * f.level * f.level);
}

void SoundManager::update(float dt) {
    dt = std::min(dt, 0.1f);
    musicPitch = approach(musicPitch, musicPitchTarget, 0.16f * dt);
    duck = approach(duck, duckTarget, 0.6f * dt);
    if (gameLoaded) gameMusic.setPitch(musicPitch);

    stepFade(menuFade, menuMusic, menuLoaded, MENU_MUSIC_VOLUME, dt);
    stepFade(gameFade, gameMusic, gameLoaded, GAME_MUSIC_VOLUME * duck, dt);
}

// ---------------------------------------------------------------------------
// Effects
// ---------------------------------------------------------------------------
void SoundManager::playFlapSound(float volume, float pitch) {
    play(Sfx::Flap, volume * 0.95f, pitch * jitter(0.03f));
}

void SoundManager::playPearlSound(int score) {
    if (score > 0 && score % 10 == 0) play(Sfx::Milestone, 70.0f);
    else play(Sfx::Pearl, 60.0f, 2.0f);
}

void SoundManager::playCollisionSound() {
    play(Sfx::Crash, 92.0f);
    // the music slows and sinks with the jelly
    musicPitchTarget = 0.84f;
    duckTarget = 0.4f;
}

void SoundManager::playGameOverSting() {
    play(Sfx::GameOver, 80.0f);
}

void SoundManager::playUiClick() {
    play(Sfx::UiClick, 70.0f, jitter(0.04f));
}

void SoundManager::playUiHover() {
    play(Sfx::UiHover, 38.0f, jitter(0.05f));
}

void SoundManager::playStartSound() {
    play(Sfx::Start, 72.0f);
}

void SoundManager::playHazardSound(Sfx sfx, float screenX) {
    if (screenX < -40.0f || screenX > 840.0f) return;
    float volume = 50.0f;
    float pitchJitter = 0.04f;
    switch (sfx) {
    case Sfx::Puffer: volume = 40.0f; break;
    case Sfx::Squid:  volume = 22.0f; pitchJitter = 0.1f; break;
    case Sfx::Debris: volume = 52.0f; pitchJitter = 0.08f; break;
    default: break;
    }
    float pan = (screenX - 400.0f) / 400.0f * 0.8f;
    play(sfx, volume, jitter(pitchJitter), pan);
}

void SoundManager::toggleMute() {
    muted = !muted;
    if (!muted) return;
    for (Channel& ch : channels)
        for (sf::Sound& s : ch.voices) s.stop();
    menuMusic.setVolume(0.0f);
    gameMusic.setVolume(0.0f);
}
