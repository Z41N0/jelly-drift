#pragma once

// The part of SFML 2.6's audio module that Jelly Drift uses, played through Web Audio by
// web/runtime.js. Only the web build includes this.

#include <string>

namespace sf {

class SoundSource {
public:
    enum Status { Stopped, Paused, Playing };
};

class SoundBuffer {
public:
    bool loadFromFile(const std::string& path);
    int handle() const { return id; }
private:
    int id = -1;
};

class Sound : public SoundSource {
public:
    Sound();
    ~Sound();
    Sound(const Sound&) = delete;
    Sound& operator=(const Sound&) = delete;

    void setBuffer(const SoundBuffer& buffer) { bufferId = buffer.handle(); }
    void setRelativeToListener(bool) {}
    void setAttenuation(float) {}
    // With the listener at the origin and the sound one unit ahead, x only pans it.
    void setPosition(float x, float y, float z);
    void setVolume(float volume) { this->volume = volume; }
    void setPitch(float pitch) { this->pitch = pitch; }

    void play();
    void stop();
    Status getStatus() const;

private:
    int voice;
    int bufferId = -1;
    float volume = 100.0f;
    float pitch = 1.0f;
    float pan = 0.0f;
};

class Music : public SoundSource {
public:
    bool openFromFile(const std::string& path);
    void setLoop(bool loop);
    void setVolume(float volume);
    void setPitch(float pitch);

    void play();
    void pause();
    void stop();
    Status getStatus() const;

private:
    int id = -1;
};

}
