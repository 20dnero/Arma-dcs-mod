#pragma once
// Canopy's own cockpit display pages, drawn on the CPU into a small premultiplied BGRA image.
// The compositor lays the image over the Arma camera video on the right MFCD.
// Portable C++ only, so Check.exe can test the drawing on any platform.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace canopy {

struct Color { float r=1,g=1,b=1; };
constexpr Color White{1,1,1}, Black{0,0,0}, Green{.46f,1,.56f}, Amber{1,.65f,.2f};

// 5 x 7 glyphs, one row per entry, most significant of the five bits on the left.
struct Glyph { char c; uint8_t rows[7]; };
inline const Glyph* glyph(char c) {
    static const Glyph font[] = {
        {'A',{14,17,17,31,17,17,17}},{'B',{30,17,17,30,17,17,30}},{'C',{14,17,16,16,16,17,14}},
        {'D',{28,18,17,17,17,18,28}},{'E',{31,16,16,30,16,16,31}},{'F',{31,16,16,30,16,16,16}},
        {'G',{14,17,16,23,17,17,15}},{'H',{17,17,17,31,17,17,17}},{'I',{14,4,4,4,4,4,14}},
        {'J',{7,2,2,2,2,18,12}},{'K',{17,18,20,24,20,18,17}},{'L',{16,16,16,16,16,16,31}},
        {'M',{17,27,21,21,17,17,17}},{'N',{17,17,25,21,19,17,17}},{'O',{14,17,17,17,17,17,14}},
        {'P',{30,17,17,30,16,16,16}},{'Q',{14,17,17,17,21,18,13}},{'R',{30,17,17,30,20,18,17}},
        {'S',{15,16,16,14,1,1,30}},{'T',{31,4,4,4,4,4,4}},{'U',{17,17,17,17,17,17,14}},
        {'V',{17,17,17,17,17,10,4}},{'W',{17,17,17,21,21,21,10}},{'X',{17,17,10,4,10,17,17}},
        {'Y',{17,17,17,10,4,4,4}},{'Z',{31,1,2,4,8,16,31}},
        {'0',{14,17,19,21,25,17,14}},{'1',{4,12,4,4,4,4,14}},{'2',{14,17,1,2,4,8,31}},
        {'3',{31,2,4,2,1,17,14}},{'4',{2,6,10,18,31,2,2}},{'5',{31,16,30,1,1,17,14}},
        {'6',{6,8,16,30,17,17,14}},{'7',{31,1,2,4,8,8,8}},{'8',{14,17,17,14,17,17,14}},
        {'9',{14,17,17,15,1,2,12}},
        {'.',{0,0,0,0,0,12,12}},{'-',{0,0,0,31,0,0,0}},{':',{0,12,12,0,12,12,0}},
        {'/',{0,1,2,4,8,16,0}},{'+',{0,4,4,31,4,4,0}},{' ',{0,0,0,0,0,0,0}},
    };
    for (auto& g : font) if (g.c == c) return &g;
    return nullptr;
}

struct Canvas {
    int w, h;
    std::vector<float> rgba; // premultiplied
    Canvas(int width, int height) : w(width), h(height), rgba(size_t(width) * height * 4, 0.f) {}
    void clear() { std::fill(rgba.begin(), rgba.end(), 0.f); }
    void put(int x, int y, Color c, float cover) {
        if (x < 0 || y < 0 || x >= w || y >= h || cover <= 0) return;
        cover = std::min(cover, 1.f);
        float* p = &rgba[(size_t(y) * w + x) * 4];
        p[0] = c.r * cover + p[0] * (1 - cover);
        p[1] = c.g * cover + p[1] * (1 - cover);
        p[2] = c.b * cover + p[2] * (1 - cover);
        p[3] = cover + p[3] * (1 - cover);
    }
    // Premultiplied B8G8R8A8, the compositor's texture format.
    void pack(std::vector<uint32_t>& out) const {
        out.resize(size_t(w) * h);
        for (size_t i = 0; i < out.size(); ++i) {
            auto q = [&](int k) { return uint32_t(std::lround(std::clamp(rgba[i * 4 + k], 0.f, 1.f) * 255)); };
            out[i] = q(3) << 24 | q(0) << 16 | q(1) << 8 | q(2);
        }
    }
    float alpha(int x, int y) const { return rgba[(size_t(y) * w + x) * 4 + 3]; }
    float red(int x, int y) const { return rgba[(size_t(y) * w + x) * 4]; }
};

// Every symbol is drawn twice: a dark outline pass for contrast on any video, then the color pass.
struct Pen {
    Canvas& c;
    bool outline;
    static constexpr float Halo = 1.5f;
    void line(float ax, float ay, float bx, float by, Color col, float width = 2.4f) {
        float r = width / 2 + (outline ? Halo : 0);
        Color use = outline ? Black : col;
        int x0 = int(std::floor(std::min(ax, bx) - r - 1)), x1 = int(std::ceil(std::max(ax, bx) + r + 1));
        int y0 = int(std::floor(std::min(ay, by) - r - 1)), y1 = int(std::ceil(std::max(ay, by) + r + 1));
        float dx = bx - ax, dy = by - ay, len2 = dx * dx + dy * dy;
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                float px = x + .5f - ax, py = y + .5f - ay;
                float t = len2 > 0 ? std::clamp((px * dx + py * dy) / len2, 0.f, 1.f) : 0.f;
                float ex = px - t * dx, ey = py - t * dy;
                c.put(x, y, use, r + .5f - std::sqrt(ex * ex + ey * ey));
            }
    }
    void box(float x0, float y0, float x1, float y1, Color col, float width = 2.f) {
        line(x0, y0, x1, y0, col, width); line(x1, y0, x1, y1, col, width);
        line(x1, y1, x0, y1, col, width); line(x0, y1, x0, y0, col, width);
    }
    void fill(float x0, float y0, float x1, float y1, Color col) {
        float grow = outline ? Halo : 0;
        Color use = outline ? Black : col;
        for (int y = int(std::floor(y0 - grow)); y < int(std::ceil(y1 + grow)); ++y)
            for (int x = int(std::floor(x0 - grow)); x < int(std::ceil(x1 + grow)); ++x) c.put(x, y, use, 1);
    }
    static float textWidth(std::string_view s, float scale) { return s.empty() ? 0 : (s.size() * 6 - 1) * scale; }
    // align: -1 left edge at x, 0 centered on x, 1 right edge at x. y is the top of the text.
    void text(float x, float y, std::string_view s, Color color, float scale = 2, int align = -1) {
        float left = x - (align == 0 ? textWidth(s, scale) / 2 : align > 0 ? textWidth(s, scale) : 0);
        left = std::round(left); y = std::round(y);
        for (size_t i = 0; i < s.size(); ++i) {
            auto g = glyph(s[i]);
            if (!g) continue;
            for (int row = 0; row < 7; ++row)
                for (int bit = 0; bit < 5; ++bit)
                    if (g->rows[row] >> (4 - bit) & 1) {
                        float gx = left + (i * 6 + bit) * scale, gy = y + row * scale;
                        fill(gx, gy, gx + scale, gy + scale, color);
                    }
        }
    }
};

// Everything the TGP page shows. Canopy fills it from its own camera and Arma's feedback.
struct TgpPage {
    int mode = 0;               // 0 WHOT, 1 BHOT, 2 CCD
    int zoom = 1;               // 1, 2, 4 or 8
    bool narrow = false;
    bool online = true;         // throttle readable
    bool area = false;          // holding a surface point
    bool aimed = false;         // the direction below is current
    bool reticleConfirmed = false; // presentation-only button feedback
    int reticleStep = 0;         // 0..12, cosmetic closing animation
    bool bindTms = false;        // waiting for joystick button calibration
    double heading = 0;         // camera direction, degrees clockwise from grid north
    double azimuth = 0, elevation = 0; // camera direction relative to the aircraft nose, degrees
    double range = -1;          // slant range to the held point, metres
    double height = 0;          // held point above sea level, metres
    double east = 0, north = 0; // held point in Arma grid metres
    bool operator==(const TgpPage&) const = default;
};

inline std::string format(const char* f, double a, double b = 0) {
    char out[64]; snprintf(out, sizeof out, f, a, b); return out;
}
inline std::string rangeText(double metres) {
    return metres < 0 ? "--.-NM" : format("%.1fNM", std::min(metres / 1852, 99.9));
}
inline std::string gridText(double east, double north) {
    auto clamp = [](double v) { return std::clamp(std::round(v), 0., 99999.); };
    return format("E%05.0f N%05.0f", clamp(east), clamp(north));
}
inline std::string heightText(double metres) {
    return format("EL %.0fFT", std::round(metres * 3.28084));
}

// Draws the A-10C II style TGP page into a square canvas. Text in the outer band is the OSB row.
inline void drawTgp(Canvas& c, const TgpPage& p) {
    c.clear();
    const float S = float(c.w), mid = S / 2, k = S / 512;
    const char* polarity[] = {"WHOT", "BHOT", "CCD"};
    for (bool outline : {true, false}) {
        Pen pen{c, outline};
        auto label = [&](float x, float y, std::string_view s, bool boxed, Color col = White, int align = 0) {
            pen.text(x, y, s, col, 2 * k, align);
            if (boxed) {
                float w = Pen::textWidth(s, 2 * k), left = align == 0 ? x - w / 2 : align > 0 ? x - w : x;
                pen.box(left - 4 * k, y - 4 * k, left + w + 4 * k, y + 18 * k, col, 1.6f * k);
            }
        };
        // OSB labels: five across the top and bottom, four down each side.
        float columns[] = {S * .17f, S * .335f, S * .5f, S * .665f, S * .83f};
        label(columns[0], 8 * k, "STBY", false);
        label(columns[1], 8 * k, "A-G", true);
        label(columns[2], 8 * k, "A-A", false);
        label(columns[4], 8 * k, polarity[std::clamp(p.mode, 0, 2)], false);
        label(columns[0], S - 22 * k, "STAT", false);
        label(columns[1], S - 22 * k, "DSMS", false);
        label(columns[2], S - 22 * k, "TGP", true);
        label(columns[3], S - 22 * k, "TAD", false);
        label(columns[4], S - 22 * k, "MSG", false);
        label(S - 8 * k, S * .3f, p.narrow ? "NARO" : "WIDE", false, White, 1);
        label(S - 8 * k, S * .42f, format("%.0fX", p.zoom), false, White, 1);
        label(8 * k, S * .3f, "FOCUS", false, White, -1);
        label(8 * k, S * .42f, "GAIN", false, White, -1);

        // Crosshair with an open centre.
        float closure = p.reticleConfirmed ? float(std::clamp(p.reticleStep, 0, 12)) / 12 : 0;
        // Close the open centre and shorten the arms as a visual confirmation.
        float gap = (18 - 12 * closure) * k, arm = (118 - 62 * closure) * k;
        pen.line(mid - arm, mid, mid - gap, mid, White);
        pen.line(mid + gap, mid, mid + arm, mid, White);
        pen.line(mid, mid - arm, mid, mid - gap, White);
        pen.line(mid, mid + gap, mid, mid + arm, White);
        // Area track brackets.
        if (p.area || p.reticleConfirmed) {
            float b = (40 - 18 * closure) * k, l = (14 - 4 * closure) * k;
            for (int sx : {-1, 1})
                for (int sy : {-1, 1}) {
                    pen.line(mid + sx * b, mid + sy * b, mid + sx * (b - l), mid + sy * b, White);
                    pen.line(mid + sx * b, mid + sy * b, mid + sx * b, mid + sy * (b - l), White);
                }
        }
        // Track mode and status, top left of the video.
        label(48 * k, 44 * k, p.area ? "AREA" : "INR", false, White, -1);
        if (p.reticleConfirmed) label(mid, 44 * k, "LOCK", false);
        if (p.bindTms) label(mid, mid + 120 * k, "BIND TMS", false, Amber);
        if (!p.online) label(mid, mid + 150 * k, "HOTAS OFF", false, Amber);

        if (p.aimed) {
            // North arrow, top right of the video. The display's up is the camera direction.
            const double deg = 3.14159265358979 / 180;
            float cx = S - 80 * k, cy = 86 * k, L = 22 * k;
            float vx = float(-std::sin(p.heading * deg)), vy = float(-std::cos(p.heading * deg));
            pen.line(cx - vx * L, cy - vy * L, cx + vx * L, cy + vy * L, White, 2 * k);
            float hx = cx + vx * L, hy = cy + vy * L, side = 8 * k;
            pen.line(hx, hy, hx - vx * side - vy * side * .6f, hy - vy * side + vx * side * .6f, White, 2 * k);
            pen.line(hx, hy, hx - vx * side + vy * side * .6f, hy - vy * side - vx * side * .6f, White, 2 * k);
            pen.text(cx + vx * (L + 14 * k), cy + vy * (L + 14 * k) - 7 * k, "N", White, 2 * k, 0);

            // Pod position: the box spans 180 degrees left and right and 90 down to 30 up.
            float bx0 = 44 * k, bx1 = 140 * k, by0 = S - 140 * k, by1 = S - 84 * k;
            float ax = bx0 + (bx1 - bx0) * float((0 + 180) / 360.), ay = by0 + (by1 - by0) * float(30 / 120.);
            pen.box(bx0, by0, bx1, by1, White, 1.6f * k);
            pen.line(ax - 7 * k, ay, ax + 7 * k, ay, White, 1.6f * k);
            pen.line(ax, ay - 4 * k, ax, ay + 4 * k, White, 1.6f * k);
            float px = bx0 + (bx1 - bx0) * float((std::clamp(p.azimuth, -180., 180.) + 180) / 360.);
            float py = by0 + (by1 - by0) * float((30 - std::clamp(p.elevation, -90., 30.)) / 120.);
            pen.fill(px - 3 * k, py - 3 * k, px + 3 * k, py + 3 * k, White);
        }
        // Held point: slant range, grid and height, along the bottom of the video.
        float row = S - 64 * k;
        pen.text(mid, row, p.area ? gridText(p.east, p.north) : "E----- N-----", White, 2 * k, 0);
        pen.text(S - 48 * k, row - 24 * k, p.area ? rangeText(p.range) : rangeText(-1), White, 2 * k, 1);
        pen.text(S - 48 * k, row, p.area ? heightText(p.height) : "EL ----FT", White, 2 * k, 1);
    }
}
}
