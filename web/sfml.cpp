// Web build only: the SFML calls the game makes, handed to the Web object in web/runtime.js.

#include <SFML/Audio.hpp>
#include <SFML/Graphics.hpp>
#include <cmath>
#include <emscripten.h>

EM_JS_DEPS(sfml, "$UTF8ToString");

EM_JS(void, js_open, (int width, int height), { Web.open(width, height); });
EM_JS(int, js_poll_event, (int* out), {
    const e = Web.events.shift();
    if (!e) return 0;
    HEAP32.set(e, out >> 2);
    return 1;
});
EM_JS(int, js_has_focus, (), { return document.hasFocus() ? 1 : 0; });
EM_JS(int, js_mouse_x, (), { return Web.mouse[0]; });
EM_JS(int, js_mouse_y, (), { return Web.mouse[1]; });

EM_JS(int, js_load_texture, (const char* path), { return Web.loadTexture(UTF8ToString(path)); });
EM_JS(int, js_texture_width, (int id), { return Web.textures[id].width; });
EM_JS(int, js_texture_height, (int id), { return Web.textures[id].height; });
EM_JS(void, js_set_repeated, (int id, int repeated), { Web.textures[id].repeated = !!repeated; });

EM_JS(void, js_clear, (int r, int g, int b), { Web.clear(r, g, b); });
EM_JS(void, js_fill_rect, (float x, float y, float w, float h, int r, int g, int b, int a), {
    Web.fillRect(x, y, w, h, r, g, b, a);
});
EM_JS(void, js_draw_sprite, (int tex, int sx, int sy, int sw, int sh, float x, float y,
    float ox, float oy, float kx, float ky, int r, int g, int b, int a), {
    Web.drawSprite(tex, sx, sy, sw, sh, x, y, ox, oy, kx, ky, r, g, b, a);
});

EM_JS(int, js_load_sound, (const char* path), { return Web.loadSound(UTF8ToString(path)); });
EM_JS(int, js_new_voice, (), { return Web.newVoice(); });
EM_JS(void, js_play_voice, (int voice, int buffer, float volume, float pitch, float pan), {
    Web.playVoice(voice, buffer, volume, pitch, pan);
});
EM_JS(void, js_stop_voice, (int voice), { Web.stopVoice(voice); });
EM_JS(int, js_voice_playing, (int voice), { return Web.voices[voice] ? 1 : 0; });

EM_JS(int, js_open_music, (const char* path), { return Web.openMusic(UTF8ToString(path)); });
EM_JS(void, js_music_loop, (int id, int loop), { Web.tracks[id].loop = !!loop; });
EM_JS(void, js_music_volume, (int id, float volume), { Web.setMusicVolume(id, volume); });
EM_JS(void, js_music_pitch, (int id, float pitch), { Web.setMusicPitch(id, pitch); });
EM_JS(void, js_music_play, (int id), { Web.playMusic(id); });
EM_JS(void, js_music_halt, (int id, int status), { Web.haltMusic(id, status); });
EM_JS(int, js_music_status, (int id), { return Web.tracks[id].status; });

namespace sf {

const Color Color::White(255, 255, 255);

// ---------------------------------------------------------------------------
// System and window
// ---------------------------------------------------------------------------
Clock::Clock() : startMs(emscripten_get_now()) {}

Time Clock::getElapsedTime() const {
    return Time(static_cast<float>((emscripten_get_now() - startMs) / 1000.0));
}

Time Clock::restart() {
    double now = emscripten_get_now();
    Time elapsed(static_cast<float>((now - startMs) / 1000.0));
    startMs = now;
    return elapsed;
}

Vector2i Mouse::getPosition(const RenderWindow&) {
    return Vector2i(js_mouse_x(), js_mouse_y());
}

RenderWindow::RenderWindow(VideoMode mode, const std::string&, unsigned)
    : defaultView(Vector2f(mode.width * 0.5f, mode.height * 0.5f)) {
    js_open(static_cast<int>(mode.width), static_cast<int>(mode.height));
}

bool RenderWindow::pollEvent(Event& event) {
    int raw[4];
    if (!js_poll_event(raw)) return false;
    event.type = static_cast<Event::EventType>(raw[0]);
    if (event.type == Event::KeyPressed)
        event.key.code = static_cast<Keyboard::Key>(raw[1]);
    if (event.type == Event::TextEntered)
        event.text.unicode = static_cast<std::uint32_t>(raw[1]);
    if (event.type == Event::MouseButtonPressed)
        event.mouseButton = { static_cast<Mouse::Button>(raw[1]), raw[2], raw[3] };
    return true;
}

bool RenderWindow::hasFocus() const {
    return js_has_focus() != 0;
}

void RenderWindow::setView(const View& view) {
    offset = defaultView.getCenter() - view.getCenter();
}

void RenderWindow::clear(const Color& c) {
    js_clear(c.r, c.g, c.b);
}

void RenderWindow::draw(const Sprite& s) {
    if (!s.texture || s.texture->handle() < 0) return;
    js_draw_sprite(s.texture->handle(), s.rect.left, s.rect.top, s.rect.width, s.rect.height,
        s.position.x + offset.x, s.position.y + offset.y, s.origin.x, s.origin.y,
        s.scale.x, s.scale.y, s.color.r, s.color.g, s.color.b, s.color.a);
}

void RenderWindow::draw(const RectangleShape& r) {
    js_fill_rect(r.position.x + offset.x, r.position.y + offset.y, r.size.x, r.size.y,
        r.fill.r, r.fill.g, r.fill.b, r.fill.a);
}

// ---------------------------------------------------------------------------
// Textures
// ---------------------------------------------------------------------------
bool Texture::loadFromFile(const std::string& path) {
    id = js_load_texture(path.c_str());
    if (id < 0) return false;
    size = Vector2u(static_cast<unsigned>(js_texture_width(id)), static_cast<unsigned>(js_texture_height(id)));
    return true;
}

void Texture::setRepeated(bool repeated) {
    if (id >= 0) js_set_repeated(id, repeated);
}

Sprite::Sprite(const Texture& texture)
    : texture(&texture), rect(0, 0, static_cast<int>(texture.getSize().x), static_cast<int>(texture.getSize().y)) {}

// ---------------------------------------------------------------------------
// Audio. SFML volumes run 0 to 100, Web Audio gains 0 to 1.
// ---------------------------------------------------------------------------
bool SoundBuffer::loadFromFile(const std::string& path) {
    id = js_load_sound(path.c_str());
    return id >= 0;
}

Sound::Sound() : voice(js_new_voice()) {}

Sound::~Sound() {
    js_stop_voice(voice);
}

void Sound::setPosition(float x, float, float z) {
    pan = x / std::sqrt(x * x + z * z);
}

void Sound::play() {
    if (bufferId >= 0) js_play_voice(voice, bufferId, volume / 100.0f, pitch, pan);
}

void Sound::stop() {
    js_stop_voice(voice);
}

Sound::Status Sound::getStatus() const {
    return js_voice_playing(voice) ? Playing : Stopped;
}

bool Music::openFromFile(const std::string& path) {
    id = js_open_music(path.c_str());
    return id >= 0;
}

void Music::setLoop(bool loop) {
    if (id >= 0) js_music_loop(id, loop);
}

void Music::setVolume(float volume) {
    if (id >= 0) js_music_volume(id, volume / 100.0f);
}

void Music::setPitch(float pitch) {
    if (id >= 0) js_music_pitch(id, pitch);
}

void Music::play() {
    if (id >= 0) js_music_play(id);
}

void Music::pause() {
    if (id >= 0) js_music_halt(id, Paused);
}

void Music::stop() {
    if (id >= 0) js_music_halt(id, Stopped);
}

Music::Status Music::getStatus() const {
    return id >= 0 ? static_cast<Status>(js_music_status(id)) : Stopped;
}

}
