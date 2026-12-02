#pragma once

#include <SFML/Audio.hpp>
#include <array>
#include <string>

// Every sound is synthesised by tools/gen_audio.py.

enum class MusicTrack { None, Menu, Gameplay };

enum class Sfx {
    Flap,        // jellyfish bell contraction
    Pearl,       // pearl chime
    Milestone,   // every 10 pearls
    Crash,       // soft gel impact
    GameOver,    // descending glass sting
    UiClick,     // bubble pop
    UiHover,     // water-drop bloop
    Start,       // sonar ping and dive
    Puffer,      // pufferfish inflates
    Squid,       // squid jet, also the stingray's tail whip
    Debris,      // a mine or anchor lands on the seabed
    Count
};

class SoundManager {
public:
    SoundManager();
    SoundManager(const SoundManager&) = delete;
    SoundManager& operator=(const SoundManager&) = delete;

    // Once per frame: music cross-fades and the slow-down after a crash.
    void update(float dt);
    void setMusic(MusicTrack track, float fadeSeconds = 1.2f, float delaySeconds = 0.0f);

    void playFlapSound(float volume, float pitch);
    void playPearlSound(int score);
    void playCollisionSound();
    void playGameOverSting();
    void playUiClick();
    void playUiHover();
    void playStartSound();
    // Panned by screen position; silent for sources well off screen.
    void playHazardSound(Sfx sfx, float screenX);

    bool isMuted() const { return muted; }
    void toggleMute();

private:
    static constexpr int VOICES = 4;

    struct Channel {
        sf::SoundBuffer buffer;
        std::array<sf::Sound, VOICES> voices;   // after buffer, so the sounds are destroyed first
        int next = 0;
        bool loaded = false;
    };

    struct Fade {
        float level = 0.0f;
        float target = 0.0f;
        float rate = 1.0f;   // level per second
        float delay = 0.0f;
    };

    std::array<Channel, static_cast<size_t>(Sfx::Count)> channels;
    sf::Music menuMusic;
    sf::Music gameMusic;
    bool menuLoaded;
    bool gameLoaded;
    Fade menuFade;
    Fade gameFade;

    float musicPitch;
    float musicPitchTarget;
    float duck;
    float duckTarget;
    bool muted;

    void load(Sfx sfx, const std::string& file);
    void play(Sfx sfx, float volume, float pitch = 1.0f, float pan = 0.0f);
    void stepFade(Fade& f, sf::Music& music, bool loaded, float baseVolume, float dt);
};
