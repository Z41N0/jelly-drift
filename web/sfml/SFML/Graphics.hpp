#pragma once

// The part of SFML 2.6's graphics, window and system modules that Jelly Drift uses, with the
// same names and behaviour. Only the web build includes this; it draws on an HTML canvas
// through web/runtime.js. The desktop build uses the real SFML.

#include <cstdint>
#include <string>

namespace sf {

using Uint8 = std::uint8_t;

template <typename T>
struct Vector2 {
    T x{};
    T y{};
    Vector2() = default;
    Vector2(T x, T y) : x(x), y(y) {}
};

template <typename T> Vector2<T> operator-(const Vector2<T>& v) { return Vector2<T>(-v.x, -v.y); }
template <typename T> Vector2<T> operator+(const Vector2<T>& a, const Vector2<T>& b) { return Vector2<T>(a.x + b.x, a.y + b.y); }
template <typename T> Vector2<T> operator-(const Vector2<T>& a, const Vector2<T>& b) { return Vector2<T>(a.x - b.x, a.y - b.y); }
template <typename T> Vector2<T> operator*(const Vector2<T>& v, T s) { return Vector2<T>(v.x * s, v.y * s); }

using Vector2f = Vector2<float>;
using Vector2i = Vector2<int>;
using Vector2u = Vector2<unsigned>;

template <typename T>
struct Rect {
    T left{};
    T top{};
    T width{};
    T height{};
    Rect() = default;
    Rect(T left, T top, T width, T height) : left(left), top(top), width(width), height(height) {}
    bool contains(T x, T y) const { return x >= left && x < left + width && y >= top && y < top + height; }
    bool contains(const Vector2<T>& p) const { return contains(p.x, p.y); }
};

using IntRect = Rect<int>;
using FloatRect = Rect<float>;

struct Color {
    Uint8 r = 0;
    Uint8 g = 0;
    Uint8 b = 0;
    Uint8 a = 255;
    Color() = default;
    Color(Uint8 r, Uint8 g, Uint8 b, Uint8 a = 255) : r(r), g(g), b(b), a(a) {}
    static const Color White;
};

inline bool operator==(const Color& l, const Color& r) { return l.r == r.r && l.g == r.g && l.b == r.b && l.a == r.a; }
inline bool operator!=(const Color& l, const Color& r) { return !(l == r); }

class Time {
public:
    explicit Time(float seconds = 0.0f) : seconds(seconds) {}
    float asSeconds() const { return seconds; }
private:
    float seconds;
};

class Clock {
public:
    Clock();
    Time getElapsedTime() const;
    Time restart();
private:
    double startMs;
};

class Texture {
public:
    bool loadFromFile(const std::string& path);
    Vector2u getSize() const { return size; }
    void setSmooth(bool) {}   // the canvas always draws pixel art unsmoothed
    void setRepeated(bool repeated);
    int handle() const { return id; }
private:
    int id = -1;
    Vector2u size;
};

// The page's favicon stands in for the window icon, so nothing is loaded here.
class Image {
public:
    bool loadFromFile(const std::string&) { return false; }
    Vector2u getSize() const { return {}; }
    const Uint8* getPixelsPtr() const { return nullptr; }
};

class Sprite {
public:
    Sprite() = default;
    explicit Sprite(const Texture& texture);
    Sprite(const Texture& texture, const IntRect& rect) : texture(&texture), rect(rect) {}

    void setPosition(float x, float y) { position = Vector2f(x, y); }
    void setOrigin(float x, float y) { origin = Vector2f(x, y); }
    void setScale(float x, float y) { scale = Vector2f(x, y); }
    void setColor(const Color& c) { color = c; }

private:
    friend class RenderWindow;
    const Texture* texture = nullptr;
    IntRect rect;
    Vector2f position;
    Vector2f origin;
    Vector2f scale{ 1.0f, 1.0f };
    Color color{ 255, 255, 255 };
};

class RectangleShape {
public:
    explicit RectangleShape(const Vector2f& size = Vector2f()) : size(size) {}
    void setPosition(float x, float y) { position = Vector2f(x, y); }
    void setFillColor(const Color& c) { fill = c; }

private:
    friend class RenderWindow;
    Vector2f size;
    Vector2f position;
    Color fill{ 255, 255, 255 };
};

class View {
public:
    View() = default;
    explicit View(const Vector2f& center) : center(center) {}
    void move(const Vector2f& offset) { center = center + offset; }
    const Vector2f& getCenter() const { return center; }
private:
    Vector2f center;
};

struct VideoMode {
    unsigned width;
    unsigned height;
    VideoMode(unsigned width, unsigned height) : width(width), height(height) {}
};

namespace Style {
    enum { None = 0, Titlebar = 1 << 0, Resize = 1 << 1, Close = 1 << 2 };
}

// Key and event numbers are shared with web/runtime.js.
struct Keyboard {
    enum Key { Unknown = -1, W, M, Escape, Space, Up };
};

class RenderWindow;

struct Mouse {
    enum Button { Left, Right, Middle };
    static Vector2i getPosition(const RenderWindow& relativeTo);
};

struct Event {
    enum EventType { Closed, LostFocus, GainedFocus, KeyPressed, MouseButtonPressed, TextEntered };

    struct KeyEvent {
        Keyboard::Key code;
    };
    struct TextEvent {
        std::uint32_t unicode;
    };
    struct MouseButtonEvent {
        Mouse::Button button;
        int x;
        int y;
    };

    EventType type;
    union {
        KeyEvent key;
        TextEvent text;
        MouseButtonEvent mouseButton;
    };
};

class RenderWindow {
public:
    RenderWindow(VideoMode mode, const std::string& title, unsigned style = Style::Titlebar | Style::Close);

    bool isOpen() const { return open; }
    void close() { open = false; }
    bool pollEvent(Event& event);
    bool hasFocus() const;

    // The browser paces frames and handles the title, the icon and key repeat.
    void setVerticalSyncEnabled(bool) {}
    void setKeyRepeatEnabled(bool) {}
    void setIcon(unsigned, unsigned, const Uint8*) {}

    const View& getDefaultView() const { return defaultView; }
    void setView(const View& view);

    void clear(const Color& color);
    void draw(const Sprite& sprite);
    void draw(const RectangleShape& shape);
    void display() {}

private:
    bool open = true;
    View defaultView;
    Vector2f offset;   // how far the current view moves everything drawn
};

}
