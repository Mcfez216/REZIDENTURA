// pixel.cpp - the pictures as pixel art: file photographs and street scenes drawn small, in a
// limited palette, shaded by hand-written rules, outlined, and scaled up with hard edges.
// A face is put together from parts (head, ears, hair, brows, eyes, nose, mouth, lines of age,
// moustache or beard, glasses, collar and tie, uniform and cap), each chosen from the seed, so a
// person always looks the same. A street is put together from facades, shop signs in the local
// language, lamps, trees, cars and people, for the city of the posting. See art.h.
#include "art.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <initializer_list>
#include <string>

namespace art {

int style = STYLE_PIXEL;
int city = -1;

namespace {

// ---------------------------------------------------------------------------- randomness
struct Rn {
    uint64_t s;
    explicit Rn(uint64_t seed) : s(seed * 0x9E3779B97F4A7C15ull + 0x2545F4914F6CDD1Dull) {}
    uint64_t next() {
        uint64_t z = (s += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    float f() { return (float)((next() >> 40) / 16777216.0); }
    int n(int k) { return k <= 0 ? 0 : (int)(next() % (uint64_t)k); }
    int in(int a, int b) { return a + n(b - a + 1); }
    bool pct(int c) { return n(100) < c; }
    template <class T, size_t N> const T& pick(const T (&a)[N]) { return a[n((int)N)]; }
};
inline uint32_t pk(Rn& r, std::initializer_list<uint32_t> l) { return l.begin()[r.n((int)l.size())]; }
inline uint32_t hh(int x, int y, uint32_t s) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
inline float h01(int x, int y, uint32_t s) { return (hh(x, y, s) & 0xFFFF) / 65536.f; }

// ---------------------------------------------------------------------------- colours
using Col = uint32_t;   // 0xRRGGBB
inline int cr(Col c) { return (c >> 16) & 255; }
inline int cg(Col c) { return (c >> 8) & 255; }
inline int cb(Col c) { return c & 255; }
inline Col mk(int r, int g, int b) {
    r = std::clamp(r, 0, 255); g = std::clamp(g, 0, 255); b = std::clamp(b, 0, 255);
    return (Col)((r << 16) | (g << 8) | b);
}
inline Col mixc(Col a, Col b, float t) {
    return mk((int)std::lround(cr(a) + (cr(b) - cr(a)) * t), (int)std::lround(cg(a) + (cg(b) - cg(a)) * t), (int)std::lround(cb(a) + (cb(b) - cb(a)) * t));
}
inline Col mul(Col a, float k) { return mk((int)(cr(a) * k), (int)(cg(a) * k), (int)(cb(a) * k)); }
/** An outline colour for a pixel: the same hue, much darker, a little towards blue-black. */
inline Col edge(Col a) { return mixc(mul(a, 0.38f), 0x14101C, 0.35f); }

const float BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
inline float bay(int x, int y) { return (BAYER[y & 3][x & 3] + 0.5f) / 16.f; }

/** Five shades of one material, darkest first. */
struct Ramp {
    Col c[5];
    /** t from 0 (darkest) to 1 (lightest), dithered between neighbouring shades. */
    Col at(float t, int x, int y) const {
        float v = std::clamp(t, 0.f, 1.f) * 4;
        int i = (int)v;
        float fr = v - i;                         // solid bands, dithered only where they meet
        float th = 0.3f + bay(x, y) * 0.4f;
        if (fr > th) i++;
        return c[std::clamp(i, 0, 4)];
    }
    Col operator[](int i) const { return c[std::clamp(i, 0, 4)]; }
};
template <class T> T pkr(Rn& r, std::initializer_list<T> l) { return l.begin()[r.n((int)l.size())]; }
/** A ramp made from one middle colour. */
Ramp rampOf(Col m) {
    Ramp r;
    r.c[0] = mixc(mul(m, 0.42f), 0x1A1426, 0.25f);
    r.c[1] = mixc(mul(m, 0.68f), 0x2A2238, 0.12f);
    r.c[2] = m;
    r.c[3] = mixc(m, 0xFFF4DC, 0.22f);
    r.c[4] = mixc(m, 0xFFF8E8, 0.45f);
    return r;
}

// ---------------------------------------------------------------------------- the canvas
struct Pix {
    int w, h;
    std::vector<Col> c;
    std::vector<uint8_t> id;    // what each pixel belongs to: 0 is the background (or transparent, in a sprite)
    std::vector<uint8_t> glow;  // a light source: kept bright at night
    Pix(int W, int H, Col bg = 0) : w(W), h(H), c((size_t)W * H, bg), id((size_t)W * H, 0), glow((size_t)W * H, 0) {}
    bool in(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h; }
    void set(int x, int y, Col v, uint8_t i = 1) { if (in(x, y)) { c[(size_t)y * w + x] = v; id[(size_t)y * w + x] = i; } }
    void lit(int x, int y, Col v, uint8_t i = 1) { if (in(x, y)) { set(x, y, v, i); glow[(size_t)y * w + x] = 1; } }
    Col get(int x, int y) const { return in(x, y) ? c[(size_t)y * w + x] : 0; }
    uint8_t who(int x, int y) const { return in(x, y) ? id[(size_t)y * w + x] : 0; }
    void rect(int x0, int y0, int x1, int y1, Col v, uint8_t i = 1) {     // inclusive
        for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) set(x, y, v, i);
    }
    void hline(int x0, int x1, int y, Col v, uint8_t i = 1) { for (int x = std::min(x0, x1); x <= std::max(x0, x1); x++) set(x, y, v, i); }
    void vline(int x, int y0, int y1, Col v, uint8_t i = 1) { for (int y = std::min(y0, y1); y <= std::max(y0, y1); y++) set(x, y, v, i); }
    void line(int x0, int y0, int x1, int y1, Col v, uint8_t i = 1) {
        int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1, e = dx + dy;
        for (;;) {
            set(x0, y0, v, i);
            if (x0 == x1 && y0 == y1) break;
            int e2 = 2 * e;
            if (e2 >= dy) { e += dy; x0 += sx; }
            if (e2 <= dx) { e += dx; y0 += sy; }
        }
    }
    void ellipse(float cx, float cy, float rx, float ry, Col v, uint8_t i = 1) {
        for (int y = (int)std::floor(cy - ry); y <= (int)std::ceil(cy + ry); y++)
            for (int x = (int)std::floor(cx - rx); x <= (int)std::ceil(cx + rx); x++) {
                float dx = (x + 0.5f - cx) / rx, dy = (y + 0.5f - cy) / ry;
                if (dx * dx + dy * dy <= 1) set(x, y, v, i);
            }
    }
    /** A shaded ball of one material, lit from the upper left. */
    void ball(float cx, float cy, float rx, float ry, const Ramp& r, uint8_t i = 1, float bias = 0) {
        for (int y = (int)std::floor(cy - ry); y <= (int)std::ceil(cy + ry); y++)
            for (int x = (int)std::floor(cx - rx); x <= (int)std::ceil(cx + rx); x++) {
                float dx = (x + 0.5f - cx) / rx, dy = (y + 0.5f - cy) / ry, d2 = dx * dx + dy * dy;
                if (d2 > 1) continue;
                float nz = std::sqrt(1 - d2), l = -0.55f * dx - 0.5f * dy + 0.67f * nz;
                set(x, y, r.at(0.2f + 0.75f * l + bias, x, y), i);
            }
    }
};

/** Outline every non-transparent pixel of a sprite that touches a transparent one, outside it. */
void outlineOut(Pix& s) {
    std::vector<Col> add((size_t)s.w * s.h, 0);
    std::vector<uint8_t> has((size_t)s.w * s.h, 0);
    for (int y = 0; y < s.h; y++)
        for (int x = 0; x < s.w; x++) {
            if (s.who(x, y)) continue;
            const int D[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            for (auto& d : D)
                if (s.who(x + d[0], y + d[1])) { add[(size_t)y * s.w + x] = edge(s.get(x + d[0], y + d[1])); has[(size_t)y * s.w + x] = 1; break; }
        }
    for (size_t k = 0; k < add.size(); k++) if (has[k]) { s.c[k] = add[k]; s.id[k] = 255; }
}
/** Lay a sprite on the canvas with its top-left at (x, y), mirrored if asked. */
void blit(Pix& dst, const Pix& s, int x, int y, bool flip = false, uint8_t id = 1) {
    for (int j = 0; j < s.h; j++)
        for (int i = 0; i < s.w; i++) {
            int si = flip ? s.w - 1 - i : i;
            size_t k = (size_t)j * s.w + si;
            if (!s.id[k]) continue;
            dst.set(x + i, y + j, s.c[k], id);
            if (s.glow[k] && dst.in(x + i, y + j)) dst.glow[(size_t)(y + j) * dst.w + x + i] = 1;
        }
}

/** Scale up with hard edges to W x H, then pack as the platform wants it. */
Img toImg(const Pix& p, int W, int H, bool alpha = false) {
    Img im;
    im.w = W; im.h = H;
    im.px.resize((size_t)W * H);
    for (int y = 0; y < H; y++) {
        int sy = std::min(p.h - 1, y * p.h / H);
        for (int x = 0; x < W; x++) {
            int sx = std::min(p.w - 1, x * p.w / W);
            Col c = p.c[(size_t)sy * p.w + sx];
            uint32_t a = (alpha && !p.id[(size_t)sy * p.w + sx]) ? 0u : 0xFF000000u;
            im.px[(size_t)y * W + x] = a ? (a | ((uint32_t)cb(c) << 16) | ((uint32_t)cg(c) << 8) | (uint32_t)cr(c)) : 0u;
        }
    }
    return im;
}
/** The colour of the period's prints: the sixties a little faded and warm, the eighties nearly true. */
void eraGrade(Pix& p, int era) {
    float fade = era == ERA_60S ? 0.30f : era == ERA_70S ? 0.16f : 0.05f;
    for (auto& c : p.c) {
        int l = (cr(c) * 30 + cg(c) * 59 + cb(c) * 11) / 100;
        Col sep = mk(l + 18, l + 6, l - 12);
        c = mixc(c, sep, fade);
    }
}

// ---------------------------------------------------------------------------- the palettes
const Ramp SKIN_FAIR = {{0x5A3428, 0x9C6450, 0xC98E74, 0xE3B194, 0xF4D2B8}};
const Ramp SKIN_PALE = {{0x5E3E36, 0xA27466, 0xD0A08C, 0xE8C2AC, 0xF7DECE}};
const Ramp SKIN_RUDDY = {{0x5A2C24, 0x9A5444, 0xC67C66, 0xDDA088, 0xEEC2A8}};
const Ramp SKIN_OLIVE = {{0x4A3020, 0x86583A, 0xB07C58, 0xCC9C76, 0xE0BC98}};
const Ramp SKIN_BROWN = {{0x2E1A12, 0x5A3422, 0x84543A, 0xA27050, 0xBC8E6A}};
const Ramp SKIN_DARK = {{0x22140E, 0x432818, 0x643E28, 0x825638, 0x9C7050}};

const Ramp HAIR_BLACK = {{0x0C0A10, 0x18151C, 0x26222C, 0x3A3540, 0x544E5A}};
const Ramp HAIR_DKBROWN = {{0x150D09, 0x2A1A12, 0x40281A, 0x5C3C28, 0x7A5438}};
const Ramp HAIR_BROWN = {{0x24160E, 0x46301E, 0x684629, 0x8A6238, 0xA88050}};
const Ramp HAIR_AUBURN = {{0x2E120A, 0x5A2414, 0x86381E, 0xA8522C, 0xC4703E}};
const Ramp HAIR_BLOND = {{0x4E3818, 0x86663A, 0xB39458, 0xD2B676, 0xE8D49C}};
const Ramp HAIR_GREY = {{0x34343A, 0x5C5C62, 0x86868C, 0xAAAAAE, 0xCACACC}};
const Ramp HAIR_WHITE = {{0x6A6A70, 0x9A9A9E, 0xC0C0C2, 0xDCDCDC, 0xF0F0EE}};

const Col EYE_COL[] = {0x3A2A1E, 0x4A3420, 0x2E4A6A, 0x3E5A4A, 0x50606A, 0x2A2420};
const Col BACKDROPS[] = {0xA7B2B6, 0xBDB59E, 0xA9B49C, 0x9AA2AA, 0xB8AFA2, 0x9EAEB8, 0xC4BBA8};

Col jacketCol(Rn& r, int era) {
    static const Col J60[] = {0x3C4048, 0x2E3442, 0x4A4640, 0x55504A, 0x2A2C30, 0x3E4A5A, 0x5A5244};
    static const Col J70[] = {0x5A4430, 0x6A5236, 0x3E4A3A, 0x4A3A30, 0x7A6040, 0x34404E, 0x5E5A50, 0x6E4A2E};
    static const Col J80[] = {0x3A4458, 0x2C3040, 0x5A5A62, 0x4A4E5A, 0x6A6458, 0x30384A, 0x544A44};
    return era == ERA_60S ? r.pick(J60) : era == ERA_70S ? r.pick(J70) : r.pick(J80);
}
Col tieCol(Rn& r, int era) {
    static const Col T60[] = {0x22262E, 0x5A1E22, 0x1E2E4E, 0x3A3A3A, 0x4A2A3A};
    static const Col T70[] = {0x8A3A1E, 0x9A6A1E, 0x2E5A4A, 0x6A2A4A, 0xA0502A, 0x3A4A8A};
    static const Col T80[] = {0x8A1E2A, 0x1E3A7A, 0x4A4A52, 0x6A1E3A, 0x2A5A5A};
    return era == ERA_60S ? r.pick(T60) : era == ERA_70S ? r.pick(T70) : r.pick(T80);
}
Col dressCol(Rn& r, int era) {
    static const Col D60[] = {0x5A6A8A, 0x8A4A4A, 0x4A6A5A, 0x6A5A7A, 0x8A7A5A, 0x2E3A5A, 0x7A3A44};
    static const Col D70[] = {0xA0602A, 0x7A8A3A, 0x8A3A2A, 0xB08A3A, 0x5A7A8A, 0x9A5A6A, 0x6A4A2A};
    static const Col D80[] = {0xB03A5A, 0x3A6AAA, 0x2A8A8A, 0x7A3A8A, 0xC0C0C8, 0x2A2A3A, 0xA03A3A};
    return era == ERA_60S ? r.pick(D60) : era == ERA_70S ? r.pick(D70) : r.pick(D80);
}

// ---------------------------------------------------------------------------- the face
// ids in the portrait: what an edge is drawn between
enum { P_BG, P_BODY, P_SKIN, P_HAIR, P_SHIRT, P_TIE, P_DETAIL, P_CAP };

struct Head {
    float cx, cy, rx, ry, p;    // p: the jaw, 1.6 pointed to 3.5 square
    float half(float y) const {
        float dy = (y - cy) / ry;
        if (dy < -1 || dy > 1) return -1;
        if (dy < 0) return rx * std::sqrt(1 - dy * dy);
        return rx * std::pow(std::max(0.f, 1 - std::pow(dy, p)), 1 / p);
    }
    bool inside(int x, int y) const {
        float hw = half(y + 0.5f);
        return hw > 0 && std::fabs(x + 0.5f - cx) <= hw;
    }
};

}  // namespace

Img pixelPortrait(const Face& f, int W, int H) {
    const int PW = 60, PH = 80;
    Rn r(f.seed * 2654435761u + 17);
    // ---- who: colouring, build, the choices of the period
    int era = f.era;
    int age = std::clamp(f.age, 18, 80);
    bool man = !f.female;
    Ramp skin;
    if (f.skin < 0.6f) skin = r.pct(55) ? SKIN_BROWN : (r.pct(50) ? SKIN_DARK : SKIN_OLIVE);
    else { int k = r.n(10); skin = k < 4 ? SKIN_FAIR : k < 6 ? SKIN_PALE : k < 8 ? SKIN_RUDDY : SKIN_OLIVE; }
    Ramp hairBase;
    {
        int k = r.n(20);
        hairBase = f.skin < 0.6f ? (k < 15 ? HAIR_BLACK : HAIR_DKBROWN)
                 : k < 4 ? HAIR_BLACK : k < 9 ? HAIR_DKBROWN : k < 14 ? HAIR_BROWN : k < 16 ? HAIR_AUBURN : HAIR_BLOND;
    }
    float grey = std::clamp((age - 38 + r.in(-8, 8)) / 26.f, 0.f, 1.f);
    if (!man) grey *= 0.6f;                                          // a dye bottle
    Ramp hair = hairBase;
    if (grey > 0.85f) hair = HAIR_WHITE;
    else if (grey > 0.55f) hair = HAIR_GREY;
    Col eyeC = r.pick(EYE_COL);
    if (f.skin < 0.6f) eyeC = 0x2A1E16;

    Pix p(PW, PH);
    // ---- the backdrop: a plain screen, lighter behind the head
    Col bd = f.uniform ? (r.pct(50) ? 0x8E9AA6 : 0xA0A8AC) : r.pick(BACKDROPS);
    Ramp bdr = {{mul(bd, 0.80f), mul(bd, 0.88f), bd, mixc(bd, 0xFFFFFF, 0.08f), mixc(bd, 0xFFFFFF, 0.16f)}};
    for (int y = 0; y < PH; y++)
        for (int x = 0; x < PW; x++) {
            float dx = (x - 24.f) / 44.f, dy = (y - 26.f) / 60.f;
            float t = 0.95f - std::sqrt(dx * dx + dy * dy) * 1.2f;
            p.c[(size_t)y * PW + x] = bdr.at(t, x, y);
        }

    // ---- the head's shape
    Head hd;
    hd.cx = 30 + (float)r.in(-1, 1) * 0.5f;
    hd.rx = (man ? 12.2f : 11.2f) + r.f() * 1.6f;
    hd.ry = (man ? 16.2f : 15.2f) + r.f() * 1.6f;
    hd.cy = 33 + r.f() * 2;
    hd.p = man ? 1.9f + r.f() * 1.6f : 1.6f + r.f() * 0.6f;
    if (age > 55) hd.p = std::min(hd.p + 0.4f, 3.6f);               // the jowls
    int cx = (int)std::floor(hd.cx);
    int eyeY = (int)std::lround(hd.cy - 0.5f);
    int headTop = (int)std::floor(hd.cy - hd.ry), chin = (int)std::ceil(hd.cy + hd.ry) - 1;

    // ---- the hair style, chosen now: long hair falls behind the shoulders
    enum { H_SHORT, H_SIDE, H_SLICK, H_CREW, H_RECEDE, H_BALD, H_LONG70, H_CURLY,
           F_BOB, F_BUN, F_BEEHIVE, F_LONG, F_PERM, F_SHORT, F_FLICK };
    int style;
    if (man) {
        int k = r.n(100);
        if (era == ERA_60S) style = k < 30 ? H_SIDE : k < 50 ? H_SLICK : k < 65 ? H_SHORT : k < 78 ? H_CREW : H_SHORT;
        else if (era == ERA_70S) style = k < 25 ? H_LONG70 : k < 45 ? H_SIDE : k < 60 ? H_CURLY : k < 75 ? H_SHORT : H_SLICK;
        else style = k < 30 ? H_SHORT : k < 50 ? H_SIDE : k < 62 ? H_CURLY : k < 75 ? H_CREW : H_LONG70;
        int bald = r.n(100);
        if (age > 40 && bald < (age - 38) * 2) style = H_RECEDE;
        if (age > 48 && bald < (age - 46)) style = H_BALD;
        if (f.uniform && (style == H_LONG70 || style == H_CURLY)) style = H_SIDE;
    } else {
        int k = r.n(100);
        if (era == ERA_60S) style = k < 25 ? F_BEEHIVE : k < 45 ? F_BOB : k < 65 ? F_BUN : k < 82 ? F_FLICK : F_SHORT;
        else if (era == ERA_70S) style = k < 35 ? F_LONG : k < 55 ? F_FLICK : k < 70 ? F_BOB : k < 85 ? F_SHORT : F_BUN;
        else style = k < 35 ? F_PERM : k < 55 ? F_SHORT : k < 75 ? F_LONG : k < 88 ? F_BOB : F_BUN;
        if (age > 50 && style == F_LONG) style = F_BUN;
    }
    int part = r.pct(50) ? -1 : 1;
    auto hairShade = [&](int x, int y, float base) {
        float streak = (h01(x / 1, y / 3, f.seed + 7) - 0.5f) * 0.35f;
        if (style == H_CURLY || style == F_PERM) {
            // little curls: a lit pixel at the top-left of each, a shadow at the bottom-right
            int cx3 = ((x + (y / 3) * 2) % 3 + 3) % 3, cy3 = ((y % 3) + 3) % 3;
            streak = (cx3 == 0 && cy3 == 0) ? 0.22f : (cx3 == 2 && cy3 == 2) ? -0.25f : 0;
        }
        Col c = hair.at(base + streak, x, y);
        if (grey > 0.25f && grey <= 0.55f && man) {
            float ax = std::fabs(x + 0.5f - hd.cx) / hd.rx;
            if ((ax > 1.05f - grey && y > hd.cy - hd.ry * 0.55f) || (y % 3 == 0 && h01(x, y / 3, f.seed + 11) < grey * 0.6f)) c = HAIR_GREY.at(base + streak, x, y);
        }
        return c;
    };

    // long hair behind the shoulders
    if (style == F_LONG) {
        for (int y = eyeY; y < PH - 6; y++) {
            float w = hd.rx + 4 + (y - eyeY) * 0.12f;
            for (int x = (int)(hd.cx - w); x <= (int)(hd.cx + w); x++) {
                float nx = (x - hd.cx) / w;
                p.set(x, y, hairShade(x, y, 0.35f - nx * 0.25f - (y - eyeY) * 0.006f), P_HAIR);
            }
        }
    }

    // ---- the shoulders and clothes
    int sy = chin + 3;                                               // where the collar meets the shoulders
    Col jac = f.uniform ? 0x56603C : man ? jacketCol(r, era) : dressCol(r, era);
    Ramp jr = rampOf(jac);
    bool tweed = !f.uniform && man && r.pct(18);
    for (int y = sy - 4; y < PH; y++)
        for (int x = 0; x < PW; x++) {
            float ax = std::fabs(x + 0.5f - hd.cx), dx = (x + 0.5f - hd.cx) / 27.f;
            float top = ax < 8 ? sy - 1 : ax < 21 ? sy - 1 + (ax - 8) * 0.30f : sy + 2.9f + (ax - 21) * (ax - 21) * 0.22f;
            if (y < top) continue;
            float t = 0.6f - dx * 0.5f;
            if (std::fabs(ax - 20) < 0.8f && y > sy + 9) t -= 0.3f;     // where the arm meets the body
            if (ax > 20 && y < top + 2) t += 0.15f;                     // the top of the shoulder catches the light
            Col c = jr.at(t, x, y);
            if (tweed && ((x + y) % 4 == 0 || (x - y + 64) % 4 == 0) && y > top + 1) c = mixc(c, jr[1], 0.5f);
            p.set(x, y, c, P_BODY);
        }
    // the neck
    float nw = man ? 5.2f : 4.2f;
    for (int y = chin - 4; y <= sy + 3; y++)
        for (int x = (int)(hd.cx - nw); x <= (int)(hd.cx + nw); x++) {
            float t = 0.42f - (x - hd.cx) / nw * 0.18f;
            if (y < chin + 3) t -= 0.18f;                             // under the jaw
            p.set(x, y, skin.at(t, x, y), P_SKIN);
        }
    int vb = sy + (man ? 15 : 8);                                    // the bottom of the opening
    if (f.uniform) {
        // a Soviet officer's service tunic: open collar, khaki shirt, dark tie, gold buttons, shoulder boards
        Ramp shirt = rampOf(0x9A9A72), tie = rampOf(0x3A3E2A), gold = {{0x5A3E0E, 0x94701C, 0xC89A30, 0xE6C25E, 0xF6E2A0}};
        for (int y = sy - 2; y <= vb; y++) {
            float hw = 6.5f * (1 - (float)(y - (sy - 2)) / (vb - sy + 2));
            for (int x = (int)(hd.cx - hw); x <= (int)(hd.cx + hw); x++) p.set(x, y, shirt.at(0.55f - (x - hd.cx) * 0.03f, x, y), P_SHIRT);
        }
        for (int y = sy - 1; y <= vb - 1; y++) {
            int w = y < sy + 2 ? 1 : (y < vb - 4 ? 1 : 0);
            for (int x = cx - w; x <= cx + w; x++) p.set(x, y, tie.at(y < sy + 2 ? 0.7f : 0.45f, x, y), P_TIE);
        }
        // lapels: a lighter strip along the opening, and gold buttons below it
        for (int y = sy - 1; y <= vb + 2; y++) {
            float hw = 6.5f * (1 - (float)(y - (sy - 2)) / (vb - sy + 2));
            int xl = (int)(hd.cx - hw) - 1, xr = (int)(hd.cx + hw) + 1;
            p.set(xl, y, jr[1], P_BODY); p.set(xl - 1, y, jr[3], P_BODY);
            p.set(xr, y, jr[1], P_BODY); p.set(xr + 1, y, jr[2], P_BODY);
        }
        for (int b = 0; b < 2; b++) { p.set(cx, vb + 4 + b * 6, gold[3], P_DETAIL); p.set(cx, vb + 5 + b * 6, gold[1], P_DETAIL); }
        // shoulder boards with stars of rank
        int stars = std::clamp((age - 26) / 7, 1, 4);
        for (int s = -1; s <= 1; s += 2) {
            int x0 = s < 0 ? cx - 25 : cx + 14, x1 = x0 + 10, y0 = sy + 2 + (s < 0 ? 2 : 2);
            for (int y = y0; y <= y0 + 3; y++)
                for (int x = x0; x <= x1; x++) p.set(x, y + (int)(std::fabs(x - hd.cx) > 20 ? 1 : 0), gold.at(y == y0 ? 0.85f : 0.5f, x, y), P_DETAIL);
            for (int k = 0; k < stars; k++) {
                int sx = s < 0 ? x0 + 3 + k * 2 : x1 - 3 - k * 2;
                p.set(sx, y0 + 1 + (k % 2), 0xF2E2B0, P_DETAIL);
            }
            p.hline(x0, x1, y0 + 2, 0x7A1E1E, P_DETAIL);            // the stripe
        }
        // collar tabs
        p.set(cx - 9, sy + 1, 0x1E3A8A, P_DETAIL); p.set(cx - 8, sy + 1, 0x1E3A8A, P_DETAIL);
        p.set(cx + 8, sy + 1, 0x1E3A8A, P_DETAIL); p.set(cx + 9, sy + 1, 0x1E3A8A, P_DETAIL);
    } else if (man) {
        // a suit: shirt, collar wings, tie, lapels; now and then a cardigan or a polo neck
        int kind = r.n(100);
        Col shirtC = r.pct(70) ? 0xE8E6DE : (r.pct(50) ? 0xC8D4E2 : 0xE2D8C0);
        Ramp sh = rampOf(shirtC);
        if (era == ERA_70S && kind < 12) {
            // a polo neck
            Ramp pn = rampOf(r.pct(50) ? 0x2A2A30 : 0x6A5A40);
            for (int y = chin + 1; y <= sy + 4; y++)
                for (int x = (int)(hd.cx - nw - 1); x <= (int)(hd.cx + nw + 1); x++)
                    p.set(x, y, pn.at(((y - chin) % 2 ? 0.4f : 0.6f) - (x - hd.cx) * 0.03f, x, y), P_SHIRT);
        } else {
            for (int y = sy - 3; y <= vb; y++) {
                float hw = 6.5f * (1 - (float)(y - (sy - 3)) / (vb - sy + 3)) + 0.5f;
                for (int x = (int)(hd.cx - hw); x <= (int)(hd.cx + hw); x++) p.set(x, y, sh.at(0.62f - (x - hd.cx) * 0.03f, x, y), P_SHIRT);
            }
            // collar wings
            for (int k = 0; k < 4; k++) {
                for (int x = cx - 6 + k; x <= cx - 1; x++) p.set(x, sy - 3 + k, sh.at(0.8f, x, k), P_SHIRT);
                for (int x = cx + 1; x <= cx + 6 - k; x++) p.set(x, sy - 3 + k, sh.at(0.55f, x, k), P_SHIRT);
            }
            // the tie: knot, then a blade that widens; the seventies' wide and patterned
            Col tc = tieCol(r, era);
            Ramp tr = rampOf(tc);
            int pat = r.n(3);
            int wide = era == ERA_70S ? 2 : 1;
            for (int y = sy - 2; y <= vb + 1; y++) {
                int w = y <= sy ? 1 : (y < sy + 4 ? 1 : wide);
                for (int x = cx - w; x <= cx + w; x++) {
                    Col c = tr.at(y <= sy ? 0.72f : 0.5f - (x - cx) * 0.1f, x, y);
                    if (y > sy && pat == 1 && (x + y) % 3 == 0) c = tr[4];
                    if (y > sy && pat == 2 && (x + y * 2) % 5 == 0) c = tr[0];
                    p.set(x, y, c, P_TIE);
                }
            }
            // lapels
            for (int y = sy - 2; y <= vb + 1; y++) {
                float hw = 6.5f * (1 - (float)(y - (sy - 3)) / (vb - sy + 3)) + 0.5f;
                int xl = (int)(hd.cx - hw) - 1, xr = (int)(hd.cx + hw) + 1;
                p.set(xl, y, jr[0], P_BODY); p.set(xl - 1, y, jr[3], P_BODY); p.set(xl - 2, y, jr[3], P_BODY);
                p.set(xr, y, jr[0], P_BODY); p.set(xr + 1, y, jr[2], P_BODY);
                if (y == sy + 3) { p.set(xl - 3, y, jr[0], P_BODY); p.set(xr + 2, y, jr[0], P_BODY); }     // the notch
            }
            if (r.pct(25)) { p.set(cx + 13, vb - 1, 0xF0F0F0, P_DETAIL); p.set(cx + 14, vb - 1, 0xE0E0E0, P_DETAIL); p.set(cx + 14, vb - 2, 0xF8F8F8, P_DETAIL); }
        }
    } else {
        // a dress or a blouse: a round or V neck, a white collar, a cardigan; pearls or a brooch
        int kind = r.n(4);
        if (kind == 0 || kind == 1) {
            // the neckline shows skin
            for (int y = sy - 2; y <= sy + (kind == 0 ? 4 : 8); y++) {
                float hw = kind == 0 ? std::sqrt(std::max(0.f, 1 - (float)((y - sy + 2) * (y - sy + 2)) / 49.f)) * 7.5f
                                     : 7.5f * (1 - (float)(y - (sy - 2)) / 11.f);
                for (int x = (int)(hd.cx - hw); x <= (int)(hd.cx + hw); x++) p.set(x, y, skin.at(0.5f - (x - hd.cx) * 0.03f, x, y), P_SKIN);
            }
        } else if (kind == 2) {
            // a white collar over a dress
            Ramp sh = rampOf(0xEEEAE0);
            for (int k = 0; k < 4; k++) {
                for (int x = cx - 8 + k; x <= cx - 1; x++) p.set(x, sy - 2 + k, sh.at(0.8f - k * 0.1f, x, k), P_SHIRT);
                for (int x = cx + 1; x <= cx + 8 - k; x++) p.set(x, sy - 2 + k, sh.at(0.55f - k * 0.1f, x, k), P_SHIRT);
            }
        } else {
            // a polo neck
            Ramp pn = rampOf(mixc(jac, 0x202020, 0.2f));
            for (int y = chin + 2; y <= sy + 3; y++)
                for (int x = (int)(hd.cx - nw - 1); x <= (int)(hd.cx + nw + 1); x++)
                    p.set(x, y, pn.at(((y - chin) % 2 ? 0.4f : 0.6f) - (x - hd.cx) * 0.03f, x, y), P_SHIRT);
        }
        if (kind != 3 && r.pct(45)) {
            // pearls
            for (int k = -5; k <= 5; k++) {
                int x = cx + k * 1, y = sy - 1 + (int)(k * k * 0.12f) + (kind == 1 ? 1 : 0);
                if (k % 1 == 0 && (k & 1) == 0) { p.set(x, y, 0xF4F0E6, P_DETAIL); p.set(x + 1, y, 0xB8B0A4, P_DETAIL); }
            }
        } else if (r.pct(40)) {
            p.set(cx + 12, sy + 7, 0xE6C25E, P_DETAIL); p.set(cx + 13, sy + 7, 0xC89A30, P_DETAIL);
            p.set(cx + 12, sy + 8, 0x94701C, P_DETAIL); p.set(cx + 13, sy + 8, 0xE6C25E, P_DETAIL);
        }
        if (r.pct(25)) {
            // a cardigan's edges and buttons
            Ramp cd = rampOf(mixc(jac, 0xC8B89A, 0.5f));
            for (int y = sy + 3; y < PH; y++) {
                for (int s = -1; s <= 1; s += 2) for (int k = 0; k < 3; k++) p.set(cx + s * (9 + k + (y - sy) / 4), y, cd.at(0.5f - s * 0.15f, k, y), P_BODY);
                if ((y - sy) % 5 == 0) p.set(cx - 9 - (y - sy) / 4, y, 0xE8E0D0, P_DETAIL);
            }
        }
    }

    // ---- ears, then the head over them
    float earY = hd.cy + 1.5f;
    for (int s = -1; s <= 1; s += 2) {
        float ex = hd.cx + s * (hd.rx + 0.2f);
        p.ball(ex, earY, 2.2f, 3.6f, skin, P_SKIN, s > 0 ? -0.15f : 0.05f);
        p.set((int)ex, (int)earY, skin[1], P_SKIN);
        p.set((int)ex, (int)earY + 1, skin[1], P_SKIN);
    }
    for (int y = headTop; y <= chin; y++)
        for (int x = (int)(hd.cx - hd.rx) - 1; x <= (int)(hd.cx + hd.rx) + 1; x++) {
            if (!hd.inside(x, y)) continue;
            float hw = hd.half(y + 0.5f);
            float nx = (x + 0.5f - hd.cx) / std::max(hw, 1.f), ny = (y + 0.5f - hd.cy) / hd.ry;
            float nz = std::sqrt(std::max(0.f, 1 - nx * nx * 0.85f - ny * ny * 0.45f));
            float l = -0.55f * nx - 0.38f * ny + 0.72f * nz;
            float t = 0.12f + 0.82f * l;
            if (y > hd.cy + hd.ry * 0.55f) t -= 0.08f;                 // under the chin turns away
            p.set(x, y, skin.at(t, x, y), P_SKIN);
        }

    // ---- the hair
    bool capOn = f.uniform && r.pct(55);
    {
        float top = hd.cy - hd.ry;
        float vol = 1.5f, side = 1.0f;     // how far it stands off the head on top and at the sides
        float fringe = hd.cy - hd.ry * 0.52f;   // the hairline in the middle of the forehead
        float sideTo = hd.cy - 3;          // how far down the sides it reaches
        float recede = 0;
        bool bald = false, bun = false, fringeStraight = false;
        switch (style) {
            case H_SHORT: vol = 1.2f; side = 0.6f; sideTo = hd.cy - 3; break;
            case H_SIDE: vol = 2.0f; side = 0.8f; sideTo = hd.cy - 2; break;
            case H_SLICK: vol = 1.6f; side = 0.5f; sideTo = hd.cy - 3; fringe -= 1; break;
            case H_CREW: vol = 0.6f; side = 0.3f; sideTo = hd.cy - 4; fringe -= 1; break;
            case H_RECEDE: vol = 0.9f; side = 0.5f; sideTo = hd.cy - 3; recede = 4; break;
            case H_BALD: vol = 0.4f; side = 0.6f; sideTo = hd.cy + 1; bald = true; break;
            case H_LONG70: vol = 2.4f; side = 1.6f; sideTo = hd.cy + 6; fringe += 1; break;
            case H_CURLY: vol = 3.0f; side = 1.8f; sideTo = hd.cy - 1; break;
            case F_BOB: vol = 2.4f; side = 2.2f; sideTo = hd.cy + hd.ry * 0.65f; fringeStraight = r.pct(50); break;
            case F_BUN: vol = 1.4f; side = 0.8f; sideTo = hd.cy - 2; bun = true; break;
            case F_BEEHIVE: vol = 7.5f; side = 1.6f; sideTo = hd.cy - 1; break;
            case F_LONG: vol = 2.0f; side = 2.0f; sideTo = hd.cy + hd.ry + 4; break;
            case F_PERM: vol = 4.5f; side = 4.0f; sideTo = hd.cy + hd.ry * 0.5f; break;
            case F_SHORT: vol = 2.2f; side = 1.4f; sideTo = hd.cy; break;
            case F_FLICK: vol = 3.0f; side = 2.6f; sideTo = hd.cy + hd.ry * 0.55f; break;
        }
        if (fringeStraight) fringe = hd.cy - hd.ry * 0.3f;
        if (!man && style != F_BUN && style != F_BEEHIVE) { side += 1.8f; vol += 1.0f; }
        if (capOn) { vol = std::min(vol, 1.f); }
        float orx = hd.rx + side, ory = hd.ry + vol, ocy = hd.cy;
        for (int y = (int)(top - vol) - 1; y <= (int)sideTo + 4; y++)
            for (int x = (int)(hd.cx - orx) - 4; x <= (int)(hd.cx + orx) + 4; x++) {
                float dx = (x + 0.5f - hd.cx) / orx;
                float dy = (y + 0.5f - ocy) / ory;
                bool inOuter = y < hd.cy ? (dx * dx + dy * dy <= 1) : (std::fabs(x + 0.5f - hd.cx) <= orx && y <= sideTo);
                if (style == F_BEEHIVE && y < top) {
                    float bw = hd.rx * 0.95f;
                    inOuter = std::fabs(x + 0.5f - hd.cx) < bw * std::sqrt(std::max(0.f, 1 - std::pow((top - y) / (vol + 1.5f), 2.f))) + 0.5f;
                }
                if (!inOuter) continue;
                float ax = std::fabs(x + 0.5f - hd.cx) / hd.rx;
                // the face, below the hairline, stays clear
                float hl = fringe + ax * ax * ax * (hd.cy - fringe) * 0.9f;
                if (part != 0 && !fringeStraight) hl += (x - hd.cx) * part * 0.12f;
                if (recede > 0) hl -= recede * std::exp(-std::pow((ax - 0.55f) / 0.25f, 2.f));
                bool face = hd.inside(x, y) && y >= hl && ax < 0.98f;
                if (face) continue;
                if (y > hd.cy - 3 && ax < 1.02f && hd.inside(x, y)) continue;     // no hair over the cheeks
                if (bald && y < hd.cy - hd.ry * 0.25f && ax < 0.85f) continue;
                if (y > hd.cy - 2 && !man && std::fabs(x + 0.5f - hd.cx) < hd.rx - 0.5f) continue;
                float nx = (x + 0.5f - hd.cx) / orx, ny = (y + 0.5f - (ocy - ory * 0.3f)) / ory;
                float t = 0.5f - nx * 0.38f - ny * 0.25f;
                float shine = std::fabs(ny + 0.55f - nx * 0.25f);
                if (shine < 0.12f && !bald) t += 0.35f;
                if (part != 0 && !bald && style != F_BEEHIVE && std::fabs((x + 0.5f) - (hd.cx + part * hd.rx * 0.42f)) < 0.6f && y < top + 3 && y > top - vol + 1) t = 0.05f;
                p.set(x, y, hairShade(x, y, t), P_HAIR);
            }
        if (bun) p.ball(hd.cx + part * 2.f, top - 2.5f, 4.5f, 3.5f, hair, P_HAIR, -0.1f);
        if (bald) {
            // the shine on the crown
            p.set(cx - 4, headTop + 3, skin[4], P_SKIN); p.set(cx - 3, headTop + 2, skin[4], P_SKIN); p.set(cx - 2, headTop + 2, skin[4], P_SKIN);
        }
    }
    // earrings
    if (!man && r.pct(45) && style != F_LONG && style != F_PERM) {
        for (int s = -1; s <= 1; s += 2) {
            int ex = (int)(hd.cx + s * (hd.rx + 0.5f)), ey = (int)earY + 3;
            p.set(ex, ey, 0xE6C25E, P_DETAIL); p.set(ex, ey + 1, 0x94701C, P_DETAIL);
        }
    }

    // ---- beard and sideburns go in before the outline
    int mouthY = eyeY + (int)std::lround(hd.ry * 0.62f);
    int noseY = eyeY + (int)std::lround(hd.ry * 0.36f);
    int mw = (man ? 3 : 2) + (r.pct(40) ? 1 : 0);
    int beard = 0, tache = 0;
    if (man && !f.uniform) {
        int k = r.n(100);
        int odds = era == ERA_60S ? 8 : era == ERA_70S ? 22 : 14;
        if (k < odds / 2) beard = 1 + r.n(2);                         // 1 full, 2 short
        k = r.n(100);
        int to = era == ERA_60S ? 18 : era == ERA_70S ? 38 : 26;
        if (k < to) tache = 1 + r.n(3);                              // 1 clipped, 2 thick, 3 pencil
        if (beard == 1 && !tache) tache = 2;
    } else if (man && r.pct(15)) tache = 1;
    if (beard) {
        for (int y = noseY + 1; y <= chin + (beard == 1 ? 2 : 0); y++)
            for (int x = (int)(hd.cx - hd.rx) - 1; x <= (int)(hd.cx + hd.rx) + 1; x++) {
                bool on = hd.inside(x, y) || (beard == 1 && y > chin - 2 && std::fabs(x + 0.5f - hd.cx) < hd.rx * 0.6f);
                if (!on) continue;
                float ax = std::fabs(x + 0.5f - hd.cx) / hd.rx;
                if (y < mouthY - 1 && ax < 0.62f) continue;            // the cheeks above the mouth
                if (y >= mouthY - 1 && y <= mouthY + 1 && std::fabs(x - cx) <= mw) continue;
                p.set(x, y, hairShade(x, y, 0.42f - (x - hd.cx) / hd.rx * 0.25f), P_HAIR);
            }
    }
    if (man && (style == H_LONG70 || (era == ERA_70S && r.pct(40)) || beard)) {
        for (int s = -1; s <= 1; s += 2)
            for (int y = eyeY - 3; y <= eyeY + 4; y++) {
                int x0 = (int)std::floor(hd.cx + s * (hd.half(y + 0.5f) - 1.5f));
                p.set(x0, y, hairShade(x0, y, 0.35f), P_HAIR);
                p.set(x0 + s, y, hairShade(x0 + s, y, 0.3f), P_HAIR);
            }
    }

    // ---- outlines: round the figure against the backdrop, and the hair against the face
    {
        Pix q = p;
        for (int y = 0; y < PH; y++)
            for (int x = 0; x < PW; x++) {
                uint8_t a = q.who(x, y);
                if (!a) continue;
                const int D[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                bool bg = false, hairFace = false;
                for (auto& d : D) {
                    int nx = x + d[0], ny = y + d[1];
                    if (!q.in(nx, ny)) continue;
                    uint8_t b = q.who(nx, ny);
                    if (b == P_BG) bg = true;
                    if (a == P_HAIR && b == P_SKIN) hairFace = true;
                    if (a == P_SKIN && b == P_BODY && d[1] == 1 && y < sy + 2) hairFace = true;
                    if (a == P_SHIRT && b == P_SKIN && d[1] == -1) hairFace = true;
                }
                if (bg) p.set(x, y, edge(q.get(x, y)), a);
                else if (hairFace) p.set(x, y, mixc(q.get(x, y), edge(q.get(x, y)), 0.5f), a);
            }
    }

    // ---- the features
    int es = (int)std::lround(hd.rx * 0.42f) + (r.pct(30) ? 1 : 0);   // eyes apart
    bool squint = r.pct(20);
    Col lash = mixc(skin[0], 0x100808, 0.6f);
    Col white = mixc(0xECE6DC, skin[3], 0.25f);
    for (int s = -1; s <= 1; s += 2) {
        int ex = cx + s * es + (s > 0 ? 1 : 0);
        // the socket's shadow, the white, the iris and its glint, the lid
        p.set(ex - 1, eyeY - 1, skin.at(0.3f, ex, eyeY), P_SKIN); p.set(ex, eyeY - 1, skin.at(0.3f, ex + 1, eyeY), P_SKIN); p.set(ex + 1, eyeY - 1, skin.at(0.3f, ex, eyeY), P_SKIN);
        p.set(ex - 1, eyeY, s < 0 ? white : eyeC, P_DETAIL);
        p.set(ex, eyeY, s < 0 ? eyeC : eyeC, P_DETAIL);
        p.set(ex + 1, eyeY, s < 0 ? eyeC : white, P_DETAIL);
        if (s < 0) p.set(ex - 1, eyeY, white, P_DETAIL); else p.set(ex + 1, eyeY, white, P_DETAIL);
        p.set(ex, eyeY, mixc(eyeC, 0x000000, 0.4f), P_DETAIL);
        p.hline(ex - 1, ex + 1, eyeY - 1, lash, P_DETAIL);
        if (!man) { p.set(ex + 2 * s, eyeY - 1, lash, P_DETAIL); p.set(ex - 1, eyeY - 2, skin.at(0.75f, ex, eyeY), P_SKIN); }
        if (squint) p.set(s < 0 ? ex - 1 : ex + 1, eyeY, skin[2], P_SKIN);
        // below the eye
        p.set(ex, eyeY + 1, skin.at(age > 45 ? 0.3f : 0.45f, ex, eyeY + 1), P_SKIN);
        if (age > 50) { p.set(ex - 1, eyeY + 1, skin.at(0.35f, ex, eyeY), P_SKIN); p.set(ex + 1, eyeY + 1, skin.at(0.35f, ex, eyeY), P_SKIN); }
        // the brow: thick or thin, level or arched
        int by = eyeY - 3;
        bool thick = man && r.pct(50);
        Ramp br = (grey > 0.55f && man) ? HAIR_GREY : hairBase;
        int arch = r.n(3) - 1;
        for (int k = -2; k <= 2; k++) {
            int x = ex + k * (s < 0 ? 1 : 1);
            int yy = by + ((k == 0 && arch > 0) ? -1 : 0) + ((s < 0 ? k == 2 : k == -2) && arch < 0 ? 1 : 0);
            if (!man && std::abs(k) == 2 && k * s > 0) yy += 1;
            p.set(x, yy, br.at(0.3f, x, yy), P_DETAIL);
            if (thick && std::abs(k) < 2) p.set(x, yy + 1, br.at(0.2f, x, yy), P_DETAIL);
        }
    }
    // the nose: a light bridge, a shadow down the far side, the nostrils
    int nlen = noseY - eyeY;
    for (int y = eyeY; y <= noseY; y++) {
        p.set(cx - 1, y, skin.at(0.8f, cx, y), P_SKIN);
        if (y > eyeY + 1) p.set(cx + 1, y, skin.at(0.28f, cx, y), P_SKIN);
    }
    bool broad = r.pct(35);
    p.set(cx, noseY, skin[3], P_SKIN);
    p.set(cx - 2 - (broad ? 1 : 0), noseY, skin[1], P_SKIN);
    p.set(cx + 2 + (broad ? 1 : 0), noseY, skin[1], P_SKIN);
    p.set(cx - 1, noseY + 1, skin[1], P_SKIN); p.set(cx, noseY + 1, skin[1], P_SKIN); p.set(cx + 1, noseY + 1, skin[1], P_SKIN);
    if (nlen > 5) p.set(cx + 2, noseY - 1, skin[1], P_SKIN);
    // lines of age: forehead, the folds from nose to mouth, crow's feet
    if (age >= 42) {
        int n = age >= 55 ? 2 : 1;
        for (int k = 0; k < n; k++) {
            int y = eyeY - 6 - k * 2;
            for (int x = cx - 4; x <= cx + 4; x++)
                if (hd.inside(x, y) && p.who(x, y) == P_SKIN && (x + k) % 4 != 0) p.set(x, y, skin.at(0.35f, x, y), P_SKIN);
        }
    }
    if (age >= 48) {
        for (int s = -1; s <= 1; s += 2) {
            p.set(cx + s * 3, noseY + 1, skin.at(0.25f, cx, noseY), P_SKIN);
            p.set(cx + s * 4, noseY + 2, skin.at(0.25f, cx, noseY), P_SKIN);
            p.set(cx + s * (mw + 2), mouthY, skin.at(0.25f, cx, noseY), P_SKIN);
            int ex = cx + s * (es + 3);
            p.set(ex, eyeY + 1, skin.at(0.3f, ex, eyeY), P_SKIN);
        }
    }
    // stubble
    if (man && !beard && r.pct(25)) {
        for (int y = mouthY - 2; y <= chin; y++)
            for (int x = cx - 9; x <= cx + 9; x++)
                if (p.who(x, y) == P_SKIN && hd.inside(x, y) && y > noseY && ((x * 3 + y * 5) % 4 == 0))
                    p.set(x, y, mixc(p.get(x, y), 0x40404A, 0.35f), P_SKIN);
    }
    // the mouth
    Col lipLine = mixc(skin[0], 0x4A1A1A, 0.35f);
    bool lipstick = !man && r.pct(70);
    Ramp lips = lipstick ? rampOf(era == ERA_80S ? 0xB0303E : era == ERA_70S ? 0xA0483E : 0xA83038) : skin;
    int mood = r.n(3);   // 0 level, 1 a slight smile, 2 stern
    for (int x = cx - mw; x <= cx + mw; x++) {
        int y = mouthY;
        if (mood == 1 && std::abs(x - cx) == mw) y -= 1;
        if (mood == 2 && std::abs(x - cx) == mw) y += 1;
        p.set(x, y, lipLine, P_DETAIL);
        if (std::abs(x - cx) < mw) {
            p.set(x, mouthY - 1, lipstick ? lips.at(0.45f, x, mouthY) : skin.at(0.35f, x, mouthY), P_SKIN);
            p.set(x, mouthY + 1, lipstick ? lips.at(0.75f, x, mouthY) : skin.at(0.7f, x, mouthY), P_SKIN);
        }
    }
    p.set(cx, mouthY + 3, skin.at(0.3f, cx, mouthY), P_SKIN);          // the shadow under the lip
    // the moustache
    if (tache) {
        Ramp th = (grey > 0.4f) ? HAIR_GREY : hairBase;
        int w = tache == 2 ? mw + 1 : mw;
        for (int x = cx - w; x <= cx + w; x++) {
            if (tache == 3) { if (std::abs(x - cx) > 0) p.set(x, mouthY - 1, th.at(0.2f, x, mouthY), P_DETAIL); continue; }
            p.set(x, mouthY - 1, th.at(0.3f, x, mouthY), P_DETAIL);
            p.set(x, mouthY - 2, th.at(0.45f, x, mouthY), P_DETAIL);
            if (tache == 2 && std::abs(x - cx) == w) p.set(x, mouthY, th.at(0.2f, x, mouthY), P_DETAIL);
        }
    }
    // a mole, a scar
    if (r.pct(15)) { int s = r.pct(50) ? -1 : 1; p.set(cx + s * (es + 1), noseY + 2, skin[0], P_DETAIL); }
    if (man && r.pct(5)) { p.line(cx + 5, eyeY + 3, cx + 7, eyeY + 6, skin.at(0.85f, 0, 0), P_SKIN); }
    // cheeks
    if (!man) for (int s = -1; s <= 1; s += 2) p.set(cx + s * (es + 1), noseY, mixc(skin[3], 0xD06060, 0.25f), P_SKIN);

    // ---- glasses
    int gk = r.n(100);
    int glasses = gk < (age > 45 ? 45 : 25) ? 1 + r.n(era == ERA_60S ? 2 : 3) : 0;   // 1 horn-rimmed, 2 wire, 3 large
    if (glasses) {
        Col frame = glasses == 1 ? (r.pct(50) ? 0x18141A : 0x4A2A1A) : glasses == 2 ? 0xB8A060 : (r.pct(50) ? 0x2A2228 : 0x8A6A4A);
        int gw = glasses == 3 ? 3 : 2, gh0 = glasses == 3 ? -2 : -2, gh1 = glasses == 3 ? 3 : 2;
        bool tinted = glasses == 3 && r.pct(30);
        for (int s = -1; s <= 1; s += 2) {
            int ex = cx + s * es + (s > 0 ? 1 : 0);
            for (int y = eyeY + gh0; y <= eyeY + gh1; y++)
                for (int x = ex - gw - 1; x <= ex + gw; x++) {
                    bool border = y == eyeY + gh0 || y == eyeY + gh1 || x == ex - gw - 1 || x == ex + gw;
                    bool corner = (y == eyeY + gh0 || y == eyeY + gh1) && (x == ex - gw - 1 || x == ex + gw);
                    if (corner && glasses != 1) continue;
                    if (border) { if (glasses == 2 && y == eyeY + gh0 && (x + y) % 2) continue; p.set(x, y, frame, P_DETAIL); }
                    else {
                        Col c = p.get(x, y);
                        c = tinted ? mixc(c, 0x4A3A2A, 0.55f) : mixc(c, 0xD8E8EE, 0.18f);
                        p.set(x, y, c, p.who(x, y));
                    }
                }
            p.set(ex - gw, eyeY + gh0 + 1, 0xFFFFFF, P_DETAIL);       // the glint
            // the arm back to the ear
            int ax0 = s < 0 ? (int)(hd.cx - hd.rx) : ex + gw + 1, ax1 = s < 0 ? ex - gw - 2 : (int)(hd.cx + hd.rx);
            p.hline(ax0, ax1, eyeY + gh0 + 1, frame, P_DETAIL);
        }
        p.hline(cx - es + gw + 1, cx + es - gw, eyeY - 1, frame, P_DETAIL);  // the bridge
    }

    // ---- the cap: a KGB officer's, with the royal-blue band
    if (capOn) {
        Ramp crown = rampOf(0x5E6844), band = rampOf(0x1E3A9A), visor = {{0x060608, 0x101014, 0x1C1C22, 0x34343C, 0x6A6A74}};
        float cw = hd.rx + 4.5f;
        int ctop = headTop - 3, cbase = headTop + 7;
        for (int y = ctop; y <= cbase; y++)
            for (int x = (int)(hd.cx - cw) - 1; x <= (int)(hd.cx + cw) + 1; x++) {
                float dx = (x + 0.5f - hd.cx) / cw;
                if (y < ctop + 4) {   // the crown, wider than the band, a little tipped
                    float yy = (y - ctop) / 4.f;
                    if (std::fabs(dx) > 0.75f + yy * 0.28f) continue;
                    p.set(x, y, crown.at(0.7f - dx * 0.35f - yy * 0.1f, x, y), P_CAP);
                } else {
                    if (std::fabs(dx) > 0.86f) continue;
                    bool piping = y == ctop + 4;
                    p.set(x, y, piping ? 0xB02020 : band.at(0.55f - dx * 0.3f, x, y), P_CAP);
                }
            }
        // the peak
        for (int y = cbase + 1; y <= cbase + 3; y++) {
            float w = hd.rx + 1 - (y - cbase - 1) * 1.6f;
            for (int x = (int)(hd.cx - w); x <= (int)(hd.cx + w); x++) p.set(x, y, visor.at(y == cbase + 1 ? 0.5f : 0.2f - (x - hd.cx) * 0.02f, x, y), P_CAP);
        }
        p.set(cx - 4, cbase + 1, visor[4], P_CAP);
        // the badge: a gold wreath with a red star
        p.set(cx, ctop + 6, 0xD02020, P_CAP); p.set(cx - 1, ctop + 6, 0xE6C25E, P_CAP); p.set(cx + 1, ctop + 6, 0xE6C25E, P_CAP);
        p.set(cx, ctop + 5, 0xE6C25E, P_CAP); p.set(cx, ctop + 7, 0xE6C25E, P_CAP);
        p.set(cx, ctop + 2, 0xE6C25E, P_CAP); p.set(cx, ctop + 3, 0xD02020, P_CAP);
        // its outline against the backdrop
        Pix q = p;
        for (int y = ctop - 1; y <= cbase + 4; y++)
            for (int x = 0; x < PW; x++) {
                if (q.who(x, y) != P_CAP) continue;
                if (q.who(x, y - 1) == P_BG || q.who(x - 1, y) == P_BG || q.who(x + 1, y) == P_BG) p.set(x, y, edge(q.get(x, y)), P_CAP);
            }
    }

    eraGrade(p, era);
    return toImg(p, W, H);
}

// ============================================================================ street scenes
namespace {

// ---------------------------------------------------------------------------- a small font for shop signs
// Lower-case letters stand for the Cyrillic ones that have no Latin twin: f Ф, l Л, b Б, p П, g Г, i И, y Ы.
const char* glyph(char ch) {
    switch (ch) {
        case 'A': return ".#./#.#/###/#.#/#.#";
        case 'B': return "##./#.#/##./#.#/##.";
        case 'C': return ".##/#../#../#../.##";
        case 'D': return "##./#.#/#.#/#.#/##.";
        case 'E': return "###/#../##./#../###";
        case 'F': return "###/#../##./#../#..";
        case 'G': return ".##/#../#.#/#.#/.##";
        case 'H': return "#.#/#.#/###/#.#/#.#";
        case 'I': return "###/.#./.#./.#./###";
        case 'J': return "..#/..#/..#/#.#/.#.";
        case 'K': return "#.#/#.#/##./#.#/#.#";
        case 'L': return "#../#../#../#../###";
        case 'M': return "#...#/##.##/#.#.#/#...#/#...#";
        case 'N': return "#..#/##.#/#.##/#..#/#..#";
        case 'O': return ".#./#.#/#.#/#.#/.#.";
        case 'P': return "##./#.#/##./#../#..";
        case 'Q': return ".#./#.#/#.#/##./.##";
        case 'R': return "##./#.#/##./#.#/#.#";
        case 'S': return ".##/#../.#./..#/##.";
        case 'T': return "###/.#./.#./.#./.#.";
        case 'U': return "#.#/#.#/#.#/#.#/###";
        case 'V': return "#.#/#.#/#.#/#.#/.#.";
        case 'W': return "#...#/#...#/#.#.#/##.##/#...#";
        case 'X': return "#.#/#.#/.#./#.#/#.#";
        case 'Y': return "#.#/#.#/.#./.#./.#.";
        case 'Z': return "###/..#/.#./#../###";
        case 'f': return ".#./###/#.#/###/.#.";
        case 'l': return ".##/#.#/#.#/#.#/#.#";
        case 'b': return "###/#../##./#.#/##.";
        case 'p': return "###/#.#/#.#/#.#/#.#";
        case 'g': return "###/#../#../#../#..";
        case 'i': return "#..#/#.##/##.#/#..#/#..#";
        case 'y': return "#..#/#..#/##.#/#.##/##.#";
        case ' ': return "./././././.";
        case '\'': return "#/#/./././.";
        default: return nullptr;
    }
}
int glyphW(const char* g) { int w = 0; while (g[w] && g[w] != '/') w++; return w; }
int textW(const std::string& s) {
    int w = 0;
    for (char ch : s) if (const char* g = glyph(ch)) w += glyphW(g) + 1;
    return w ? w - 1 : 0;
}
void text(Pix& p, int x, int y, const std::string& s, Col c, uint8_t id = 1, bool lit = false) {
    for (char ch : s) {
        const char* g = glyph(ch);
        if (!g) continue;
        int gw = glyphW(g), row = 0, col = 0;
        for (const char* q = g; *q; q++) {
            if (*q == '/') { row++; col = 0; continue; }
            if (*q == '#') { if (lit) p.lit(x + col, y + row, c, id); else p.set(x + col, y + row, c, id); }
            col++;
        }
        x += gw + 1;
    }
}

// what the shops are called, in the language of the street
const char* const SIGNS_EN[] = {"CAFE", "BAKER", "BOOKS", "HOTEL", "BANK", "CHEMIST", "TOBACCO", "NEWS", "PUB", "TEA ROOM", "GROCER", "BUTCHER"};
const char* const SIGNS_DE[] = {"CAFE", "TABAK", "APOTHEKE", "BANK", "HOTEL", "BIER", "KONDITOREI", "BUCHER", "BACKEREI", "BLUMEN"};
const char* const SIGNS_FR[] = {"CAFE", "TABAC", "PHARMACIE", "HOTEL", "BAR", "LIBRAIRIE", "BOULANGERIE", "BISTRO"};
const char* const SIGNS_IT[] = {"BAR", "CAFFE", "TABACCHI", "FARMACIA", "ALBERGO", "PANETTERIA", "TRATTORIA"};
const char* const SIGNS_FI[] = {"KAHVILA", "APTEEKKI", "HOTELLI", "PANKKI", "BAARI", "KIRJAT", "LEIPOMO"};
const char* const SIGNS_RU[] = {"KAfE", "XlEb", "MOlOKO", "ApTEKA", "KHigi", "gACTPOHOM", "piBO", "COK", "OBOli"};
const char* const SIGNS_IN[] = {"CHAI", "CAFE", "CLOTH", "HOTEL", "BANK", "SWEETS", "BOOKS", "TAILOR"};
const char* const SIGNS_US[] = {"DINER", "DRUGS", "BOOKS", "HOTEL", "BANK", "DELI", "BAR", "LIQUOR", "SHOES"};
std::string signFor(int c, Rn& r, bool cafe) {
    switch (c) {
        case 0: return cafe ? "KAfE" : r.pick(SIGNS_RU);
        case 2: case 5: case 6: case 7: return cafe ? "CAFE" : r.pick(SIGNS_DE);
        case 3: return cafe ? (r.pct(50) ? "CHAI" : "CAFE") : r.pick(SIGNS_IN);
        case 4: return cafe ? (r.pct(50) ? "DINER" : "COFFEE") : r.pick(SIGNS_US);
        case 8: return cafe ? "KAHVILA" : r.pick(SIGNS_FI);
        case 9: return cafe ? (r.pct(50) ? "BAR" : "CAFFE") : r.pick(SIGNS_IT);
        case 10: return cafe ? (r.pct(50) ? "CAFE" : "BISTRO") : r.pick(SIGNS_FR);
        default: return cafe ? (r.pct(50) ? "CAFE" : "TEA ROOM") : r.pick(SIGNS_EN);
    }
}

// ---------------------------------------------------------------------------- the city
enum { MAT_BRICK, MAT_YBRICK, MAT_STUCCO, MAT_STONE, MAT_PANEL, MAT_OCHRE };
enum { ROOF_FLAT, ROOF_CHIMNEY, ROOF_MANSARD, ROOF_PITCH };
struct CityLook {
    int mats[4];
    int roof[2];
    bool shutters, balconies;
    Col postBox, police, policeStripe;
    int policeHat;      // 0 peaked cap, 1 helmet, 2 kepi
    Col policeCoat;
    Col bus, bus2; bool doubleDecker, trolley;
};
CityLook lookOf(int c) {
    CityLook L{};
    L.postBox = 0xB8261E; L.police = 0xE8E8E4; L.policeStripe = 0x2A4A9A; L.policeHat = 0; L.policeCoat = 0x232A44;
    L.bus = 0xC8A83A; L.bus2 = 0xE8E0C8; L.doubleDecker = false; L.trolley = false; L.shutters = false; L.balconies = false;
    switch (c) {
        case 0:   // Moscow
            L.mats[0] = MAT_STONE; L.mats[1] = MAT_PANEL; L.mats[2] = MAT_STUCCO; L.mats[3] = MAT_PANEL;
            L.roof[0] = ROOF_FLAT; L.roof[1] = ROOF_PITCH; L.postBox = 0x2A4A9A; L.police = 0xD8C84A; L.policeStripe = 0x2A4A9A;
            L.policeCoat = 0x4A5468; L.bus = 0xD8C090; L.bus2 = 0x3A6AAA; L.trolley = true; break;
        case 1:   // London
            L.mats[0] = MAT_YBRICK; L.mats[1] = MAT_STUCCO; L.mats[2] = MAT_BRICK; L.mats[3] = MAT_STUCCO;
            L.roof[0] = ROOF_CHIMNEY; L.roof[1] = ROOF_FLAT; L.policeHat = 1; L.police = 0x1E2230; L.policeStripe = 0xE8E8E8;
            L.policeCoat = 0x1A1E2E; L.bus = 0xB81E1E; L.bus2 = 0xE8E0C8; L.doubleDecker = true; break;
        case 2:   // Vienna
            L.mats[0] = MAT_STUCCO; L.mats[1] = MAT_STONE; L.mats[2] = MAT_STUCCO; L.mats[3] = MAT_STONE;
            L.roof[0] = ROOF_MANSARD; L.roof[1] = ROOF_PITCH; L.postBox = 0xE0B020; L.police = 0xE8E8E4; L.policeStripe = 0x2E6A3A;
            L.policeCoat = 0x3A4A3A; L.bus = 0xC02A2A; L.bus2 = 0xE8E4D8; L.balconies = true; break;
        case 3:   // Delhi
            L.mats[0] = MAT_STUCCO; L.mats[1] = MAT_OCHRE; L.mats[2] = MAT_STUCCO; L.mats[3] = MAT_BRICK;
            L.roof[0] = ROOF_FLAT; L.roof[1] = ROOF_FLAT; L.postBox = 0xB8261E; L.police = 0xC8B890; L.policeStripe = 0x8A3A1A;
            L.policeCoat = 0xA89670; L.bus = 0x3A7A4A; L.bus2 = 0xD8C060; L.balconies = true; break;
        case 4:   // Washington
            L.mats[0] = MAT_BRICK; L.mats[1] = MAT_STONE; L.mats[2] = MAT_BRICK; L.mats[3] = MAT_YBRICK;
            L.roof[0] = ROOF_FLAT; L.roof[1] = ROOF_PITCH; L.postBox = 0x2A4A8A; L.police = 0xE8E8E4; L.policeStripe = 0x1E3A7A;
            L.policeCoat = 0x1E2A44; L.bus = 0xE8E4D8; L.bus2 = 0x2A4A8A; break;
        case 8:   // Helsinki
            L.mats[0] = MAT_STUCCO; L.mats[1] = MAT_STONE; L.mats[2] = MAT_STUCCO; L.mats[3] = MAT_PANEL;
            L.roof[0] = ROOF_PITCH; L.roof[1] = ROOF_FLAT; L.postBox = 0xE0B020; L.police = 0xE8E8E4; L.policeStripe = 0x1E3A8A;
            L.policeCoat = 0x2A3448; L.bus = 0x2A5A9A; L.bus2 = 0xE8E4D8; break;
        case 9:   // Rome
            L.mats[0] = MAT_OCHRE; L.mats[1] = MAT_STUCCO; L.mats[2] = MAT_OCHRE; L.mats[3] = MAT_STONE;
            L.roof[0] = ROOF_PITCH; L.roof[1] = ROOF_FLAT; L.postBox = 0xB8261E; L.police = 0x2A2A34; L.policeStripe = 0xB02020;
            L.policeCoat = 0x1E1E28; L.bus = 0xD87A2A; L.bus2 = 0xE8E0C8; L.shutters = true; break;
        case 10:  // Paris
            L.mats[0] = MAT_STONE; L.mats[1] = MAT_STONE; L.mats[2] = MAT_STUCCO; L.mats[3] = MAT_STONE;
            L.roof[0] = ROOF_MANSARD; L.roof[1] = ROOF_MANSARD; L.postBox = 0xE0B020; L.police = 0xE8E8E4; L.policeStripe = 0x1E2A6A;
            L.policeHat = 2; L.policeCoat = 0x1E2440; L.bus = 0x3A6A4A; L.bus2 = 0xE8E0C8; L.shutters = true; L.balconies = true; break;
        default:  // Berlin, Bonn
            L.mats[0] = MAT_STUCCO; L.mats[1] = MAT_STONE; L.mats[2] = MAT_PANEL; L.mats[3] = MAT_STUCCO;
            L.roof[0] = ROOF_PITCH; L.roof[1] = ROOF_FLAT; L.postBox = 0xE0B020; L.police = c == 7 ? 0xD8C84A : 0xE8E8E4;
            L.policeStripe = c == 7 ? 0x2A4A9A : 0x2E6A3A; L.policeCoat = c == 7 ? 0x4A5468 : 0x3A4A3A; L.bus = 0xE0C02A; L.bus2 = 0xE8E4D8;
            L.doubleDecker = c == 5; break;
    }
    return L;
}

Ramp matRamp(int m, Rn& r) {
    switch (m) {
        case MAT_BRICK: return r.pct(50) ? Ramp{{0x3E1C14, 0x6A2E20, 0x8E4130, 0xA95A44, 0xC07A62}} : Ramp{{0x3A2018, 0x60362A, 0x804C3A, 0x9A6450, 0xB48068}};
        case MAT_YBRICK: return Ramp{{0x463826, 0x726044, 0x958060, 0xAE9A78, 0xC6B492}};
        case MAT_STUCCO: {
            static const Col ST[] = {0xD8D0BA, 0xE0C8A0, 0xC8D0C0, 0xE0C0B0, 0xC8CCD4, 0xE4D8B0, 0xD8D8D0, 0xE8E0CC};
            return rampOf(mixc(r.pick(ST), 0x808080, 0.1f));
        }
        case MAT_STONE: return r.pct(50) ? Ramp{{0x48463F, 0x6F6C62, 0x8F8B7F, 0xADA99C, 0xC8C4B7}} : Ramp{{0x4E4638, 0x7A6E5A, 0x9C907A, 0xB8AE98, 0xD0C8B4}};
        case MAT_PANEL: return Ramp{{0x4A4D50, 0x6C7073, 0x8A8E90, 0xA4A8A9, 0xBFC2C2}};
        default: {
            static const Col OC[] = {0xC08040, 0xB86A3A, 0xD0A050, 0xC89060, 0xA85A34};
            return rampOf(r.pick(OC));
        }
    }
}

enum { SKY_CLEAR, SKY_GREY, SKY_DUSK, SKY_NIGHT };
struct Street {
    Pix p;
    Rn r;
    int era, city, sky;
    bool rain = false, snow = false;
    int pave = 100, kerb = 113, groundY = 132;
    CityLook L;
    std::vector<std::pair<int, int>> lamps;   // lanterns, for the glow at night
    Street(uint32_t seed, int e, int c, int w = 176, int h = 132) : p(w, h), r(seed), era(e), city(c), sky(SKY_CLEAR) { L = lookOf(c); }
};
const Ramp GLASS = {{0x141C26, 0x22303E, 0x3A5066, 0x5E7C96, 0x9AB4C8}};
const Ramp LITWIN = {{0x5C3A10, 0x9A6A20, 0xD6A440, 0xF0CC70, 0xFFEEB0}};

// ---- the sky, and far off, the city's landmark
void skyAndSkyline(Street& s) {
    Pix& p = s.p;
    Col top, bot;
    switch (s.sky) {
        case SKY_CLEAR: top = 0x5A8ABE; bot = 0xB8D0E0; break;
        case SKY_GREY: top = 0x8A929A; bot = 0xC4C8CA; break;
        case SKY_DUSK: top = 0x3A3A6A; bot = 0xE08A5A; break;
        default: top = 0x0A0E1E; bot = 0x1E2A44; break;
    }
    for (int y = 0; y < s.pave; y++)
        for (int x = 0; x < p.w; x++) {
            float t = std::clamp(y / 70.f, 0.f, 1.f) + (bay(x, y) - 0.5f) * 0.12f;
            t = std::floor(t * 6) / 6;
            p.c[(size_t)y * p.w + x] = mixc(top, bot, t);
        }
    if (s.sky == SKY_CLEAR || s.sky == SKY_GREY) {
        // a few clouds
        int n = s.sky == SKY_GREY ? 6 : 3;
        for (int k = 0; k < n; k++) {
            float cx = s.r.in(0, 176), cy = s.r.in(4, 30);
            Col cc = s.sky == SKY_GREY ? 0xA8ACB0 : 0xE8EEF2;
            for (int b = 0; b < 4; b++) {
                float bx = cx + b * 5 - 8, by = cy - (b == 1 || b == 2 ? 2 : 0);
                for (int y = (int)(by - 3); y <= (int)(by + 3); y++)
                    for (int x = (int)(bx - 5); x <= (int)(bx + 5); x++) {
                        float dx = (x - bx) / 5, dy = (y - by) / 3;
                        if (dx * dx + dy * dy <= 1 && y <= cy + 1 && p.in(x, y)) p.c[(size_t)y * p.w + x] = (y >= cy && (x + y) % 2) ? mixc(cc, 0x808890, 0.25f) : cc;
                    }
            }
        }
    }
    if (s.sky == SKY_NIGHT)
        for (int k = 0; k < 30; k++) { int x = s.r.n(176), y = s.r.n(40); p.set(x, y, k % 5 ? 0x5A6080 : 0xC8D0E0, 0); }
    // the landmark, in haze
    Col haze = s.sky == SKY_NIGHT ? 0x161E32 : s.sky == SKY_DUSK ? 0x6A4A6A : mixc(bot, 0x6A7480, 0.35f);
    int bx = s.r.in(20, 140), base = 70;
    auto col = [&](int x0, int x1, int y0) { for (int x = x0; x <= x1; x++) for (int y = y0; y < base; y++) p.set(x, y, haze, 0); };
    auto dome = [&](int cx, int y, int rr) { for (int dy = -rr; dy <= 0; dy++) for (int dx = -rr; dx <= rr; dx++) if (dx * dx + dy * dy <= rr * rr) p.set(cx + dx, y + dy, haze, 0); };
    switch (s.city) {
        case 0: // onion domes and a tall tower with a spire
            for (int k = 0; k < 3; k++) { int x = bx + k * 9 - 9; col(x - 2, x + 2, 48 - k * 3); dome(x, 46 - k * 3, 3); p.vline(x, 38 - k * 3, 42 - k * 3, haze, 0); }
            col(bx + 22, bx + 30, 34); col(bx + 24, bx + 28, 26); col(bx + 25, bx + 27, 20); p.vline(bx + 26, 10, 20, haze, 0); break;
        case 1: // a clock tower and a dome
            col(bx, bx + 5, 22); for (int k = 0; k < 6; k++) p.hline(bx + k / 2, bx + 5 - k / 2, 21 - k, haze, 0); p.vline(bx + 2, 12, 15, haze, 0);
            p.set(bx + 2, 26, s.sky == SKY_NIGHT ? 0xE8D890 : mixc(haze, 0xFFFFFF, 0.3f), 0); p.set(bx + 3, 26, mixc(haze, 0xFFFFFF, 0.3f), 0);
            col(bx + 30, bx + 46, 50); dome(bx + 38, 50, 7); p.vline(bx + 38, 38, 43, haze, 0); break;
        case 4: // a dome and an obelisk
            col(bx, bx + 22, 52); dome(bx + 11, 52, 8); col(bx + 8, bx + 14, 40); dome(bx + 11, 40, 3);
            for (int y = 16; y < base; y++) { int w = y < 20 ? (y - 16) / 2 : 2; p.hline(bx + 40 - w, bx + 40 + w, y, haze, 0); } break;
        case 5: case 7: // a television tower
            p.vline(bx, 12, base, haze, 0); p.vline(bx + 1, 22, base, haze, 0); dome(bx, 30, 4); for (int dy = 1; dy <= 3; dy++) p.hline(bx - 4 + dy, bx + 4 - dy, 30 + dy, haze, 0); break;
        case 10: // a lattice tower
            for (int y = 14; y < base; y++) {
                int w = (int)std::pow((y - 14) / 56.f, 2.2f) * 14 + 1;
                p.set(bx - w, y, haze, 0); p.set(bx + w, y, haze, 0);
                if (y % 6 == 0) p.hline(bx - w, bx + w, y, haze, 0);
                if (y > 56) { p.set(bx - w + 1, y, haze, 0); p.set(bx + w - 1, y, haze, 0); }
            }
            break;
        case 9: case 8: // a great dome
            col(bx, bx + 28, 50); dome(bx + 14, 50, 11); col(bx + 12, bx + 16, 34); dome(bx + 14, 34, 2); p.vline(bx + 14, 28, 31, haze, 0); break;
        case 2: case 6: // a cathedral spire
            col(bx, bx + 10, 40); for (int y = 14; y < 40; y++) { int w = (y - 14) / 5; p.hline(bx + 5 - w, bx + 5 + w, y, haze, 0); } col(bx + 14, bx + 30, 50); break;
        case 3: // domes and an arch
            col(bx, bx + 30, 50); dome(bx + 8, 50, 5); dome(bx + 22, 50, 5); dome(bx + 15, 46, 6); p.vline(bx + 15, 36, 40, haze, 0);
            col(bx + 40, bx + 52, 40); for (int y = 52; y < base; y++) for (int x = bx + 44; x <= bx + 48; x++) if ((x - 46) * (x - 46) + (y - 56) * (y - 56) <= 9 || y > 56) p.set(x, y, s.sky == SKY_NIGHT ? 0x0A0E1E : mixc(bot, haze, 0.3f), 0); break;
    }
}

// ---- a window
void window(Street& s, int x, int y, int w, int h, bool lit, const Ramp& wall, bool shutters) {
    Pix& p = s.p;
    Col frame = mixc(wall[4], 0xF0F0EA, 0.5f);
    p.rect(x - 1, y - 1, x + w, y + h, frame, 2);
    for (int yy = y; yy < y + h; yy++)
        for (int xx = x; xx < x + w; xx++) {
            float t = lit ? 0.75f - (float)(yy - y) / h * 0.3f : 0.62f - (float)(yy - y) / h * 0.5f + (((xx - x) + (yy - y)) == w / 2 ? 0.35f : 0);
            if (lit) p.lit(xx, yy, LITWIN.at(t, xx, yy), 2); else p.set(xx, yy, GLASS.at(t, xx, yy), 2);
        }
    // the frame's cross
    p.vline(x + w / 2, y, y + h - 1, frame, 2);
    p.hline(x, x + w - 1, y + h * 2 / 5, frame, 2);
    // curtains, or a figure at a lit window
    if (s.r.pct(30)) {
        Col cc = pk(s.r, {0xA04A3A, 0xC8B080, 0x4A6A8A, 0x7A8A4A, 0xE8E0D0});
        if (lit) cc = mixc(cc, 0xFFE0A0, 0.4f);
        for (int yy = y; yy < y + h; yy++) { if (lit) { p.lit(x, yy, cc, 2); p.lit(x + w - 1, yy, cc, 2); } else { p.set(x, yy, cc, 2); p.set(x + w - 1, yy, cc, 2); } }
    } else if (lit && s.r.pct(12)) {
        int fx = x + s.r.in(1, w - 2);
        p.set(fx, y + h - 4, 0x3A2A1A, 2); p.rect(fx - 1, y + h - 3, fx + 1, y + h - 1, 0x3A2A1A, 2);
    }
    // the sill and its shadow
    p.hline(x - 2, x + w + 1, y + h + 1, wall[4], 2);
    p.hline(x - 1, x + w, y + h + 2, wall[1], 2);
    p.hline(x - 1, x + w, y - 2, wall[1], 2);
    if (shutters) {
        Ramp sh = rampOf(s.r.pct(60) ? 0x3A6A4A : 0x6A4A2A);
        for (int yy = y - 1; yy <= y + h; yy++) {
            for (int k = 0; k < 3; k++) { p.set(x - 2 - k, yy, sh.at((yy % 2) ? 0.6f : 0.35f, k, yy), 2); p.set(x + w + 1 + k, yy, sh.at((yy % 2) ? 0.5f : 0.3f, k, yy), 2); }
        }
    }
}

// ---- a shop front: sign, display window, door; or a cafe with its awning
void shopFront(Street& s, int x0, int x1, int top, int bot, const Ramp& wall, bool cafe) {
    Pix& p = s.p;
    Rn& r = s.r;
    bool night = s.sky == SKY_NIGHT || s.sky == SKY_DUSK;
    static const Col SIGNC[] = {0x2A3A5A, 0x5A1E1E, 0x1E4A3A, 0x2A2A2E, 0x6A4A1E, 0x3A2A4A, 0x8A2A1E};
    Col sc = r.pick(SIGNC);
    // the fascia
    p.rect(x0, top, x1, top + 6, sc, 2);
    p.hline(x0, x1, top, mixc(sc, 0xFFFFFF, 0.3f), 2);
    p.hline(x0, x1, top + 6, mul(sc, 0.6f), 2);
    std::string word = signFor(s.city, r, cafe);
    int tw = textW(word);
    if (tw <= x1 - x0 - 2) {
        Col tc = r.pct(50) ? 0xF0E6C8 : 0xE6C25E;
        text(p, x0 + (x1 - x0 + 1 - tw) / 2, top + 1, word, tc, 2, night);
    }
    int wy0 = top + 8, wy1 = bot - 1;
    // the door at one end
    bool doorLeft = r.pct(50);
    int dw = 7, dx0 = doorLeft ? x0 + 2 : x1 - 2 - dw;
    Ramp wood = rampOf(pk(r, {0x5A3A22, 0x2A3A2A, 0x3A2A1E, 0x4A1E1E, 0x2A2A3A}));
    for (int y = wy0; y <= bot; y++)
        for (int x = dx0; x < dx0 + dw; x++) {
            bool glass = y > wy0 + 2 && y < wy0 + 10 && x > dx0 && x < dx0 + dw - 1;
            if (glass) { if (night) p.lit(x, y, LITWIN.at(0.6f, x, y), 2); else p.set(x, y, GLASS.at(0.5f, x, y), 2); }
            else p.set(x, y, wood.at(0.5f - (x - dx0) * 0.05f, x, y), 2);
        }
    p.set(doorLeft ? dx0 + dw - 2 : dx0 + 1, (wy0 + bot) / 2 + 2, 0xE6C25E, 2);
    // the display window
    int gx0 = doorLeft ? dx0 + dw + 2 : x0 + 2, gx1 = doorLeft ? x1 - 2 : dx0 - 2;
    if (gx1 - gx0 > 4) {
        p.rect(gx0 - 1, wy0 - 1, gx1 + 1, wy1, wood[2], 2);
        for (int y = wy0; y < wy1 - 3; y++)
            for (int x = gx0; x <= gx1; x++) {
                float t = 0.55f - (float)(y - wy0) / (wy1 - wy0) * 0.35f + ((x - gx0 + y - wy0) % 11 == 0 ? 0.3f : 0);
                if (night || cafe) p.lit(x, y, LITWIN.at(cafe ? t + 0.05f : t, x, y), 2); else p.set(x, y, GLASS.at(t, x, y), 2);
            }
        // goods on a shelf, or people at the tables inside
        if (cafe) {
            for (int x = gx0 + 3; x < gx1 - 2; x += r.in(6, 9)) {
                int hy = wy1 - 9;
                Col sil = 0x4A2E1A;
                p.lit(x, hy, sil, 2); p.lit(x + 1, hy, sil, 2); p.lit(x, hy + 1, sil, 2); p.lit(x + 1, hy + 1, sil, 2);
                p.rect(x - 1, hy + 2, x + 2, wy1 - 5, sil, 2); p.glow[(size_t)(hy + 2) * p.w + x] = 1;
            }
            p.hline(gx0, gx1, wy1 - 5, wood[3], 2);
        } else {
            int shelf = wy1 - 6;
            p.hline(gx0, gx1, shelf, wood[1], 2);
            for (int x = gx0 + 1; x < gx1 - 1; x += r.in(3, 5)) {
                Col g = pk(r, {0xC84A3A, 0xE8D8A0, 0x3A6A9A, 0xE0A040, 0x5A8A4A, 0xF0F0F0, 0x8A5A3A});
                int hgt = r.in(2, 4);
                for (int k = 0; k < hgt; k++) { p.set(x, shelf - 1 - k, g, 2); p.set(x + 1, shelf - 1 - k, mul(g, 0.8f), 2); }
            }
        }
        p.rect(gx0 - 1, wy1 - 3, gx1 + 1, wy1, wall[1], 2);     // the stall riser
    }
    // the awning
    if (cafe || r.pct(30)) {
        Col a1 = pk(r, {0xB02A2A, 0x2A6A3A, 0x2A3A7A, 0xC07A2A, 0x6A2A4A}), a2 = 0xE8E0CC;
        int ay = top + 7;
        for (int y = ay; y < ay + 5; y++) {
            int over = (y - ay);
            for (int x = x0 - over / 2; x <= x1 + over / 2; x++) {
                Col c = ((x - x0) / 3) % 2 ? a1 : a2;
                c = mixc(c, 0x000000, y == ay ? 0 : (float)over * 0.05f);
                p.set(x, y, c, 3);
            }
        }
        for (int x = x0 - 2; x <= x1 + 2; x++) if (((x - x0) / 3) % 2 == 0 || x % 3 == 1) p.set(x, ay + 5, mul(((x - x0) / 3) % 2 ? a1 : a2, 0.75f), 3);
        for (int x = x0 - 2; x <= x1 + 2; x++) p.set(x, ay + 6, mixc(p.get(x, ay + 6), 0x000000, 0.35f), p.who(x, ay + 6));
    }
}

// ---- a building's facade
void facade(Street& s, int x0, int x1, int top, int mat, int roof, bool shop, bool cafe, bool tall = false) {
    Pix& p = s.p;
    Rn& r = s.r;
    Ramp wall = matRamp(mat, r);
    int bot = s.pave - 1;
    bool night = s.sky == SKY_NIGHT;
    bool dusk = s.sky == SKY_DUSK;
    // the wall and its texture
    for (int y = top; y <= bot; y++)
        for (int x = x0; x <= x1; x++) {
            float t = 0.55f - (x - x0 < 2 ? 0.1f : 0) + (x1 - x < 1 ? -0.2f : 0);
            Col c = wall.at(t, x, y);
            int ry = y - top;
            if (mat == MAT_BRICK || mat == MAT_YBRICK) {
                int course = ry / 3, off = (course % 2) * 3;
                if (ry % 3 == 2 || (x + off) % 6 == 0) c = wall[1];
                else if (hh((x + off) / 6, course, (uint32_t)x0) % 5 == 0) c = wall[3];
                else if (hh((x + off) / 6, course, (uint32_t)x0 + 1) % 7 == 0) c = wall[1];
            } else if (mat == MAT_STONE) {
                int course = ry / 5, off = (course % 2) * 5;
                if (ry % 5 == 4 || (x + off) % 10 == 0) c = wall.at(0.38f, x, y);
            } else if (mat == MAT_PANEL) {
                if (ry % 14 == 13 || (x - x0) % 16 == 15) c = wall[1];
                else if (hh(x / 3, y / 3, 7) % 9 == 0) c = wall[2];
            } else if (mat == MAT_OCHRE || mat == MAT_STUCCO) {
                if (hh(x / 2, y / 2, (uint32_t)x0) % 17 == 0) c = wall.at(0.42f, x, y);    // weathering
            }
            p.set(x, y, c, 2);
        }
    int groundH = shop ? 22 : 0;
    // the cornice, and the roof above it
    p.hline(x0 - 1, x1 + 1, top, wall[4], 2);
    p.hline(x0 - 1, x1 + 1, top + 1, wall[3], 2);
    p.hline(x0, x1, top + 2, wall[0], 2);
    if (roof == ROOF_CHIMNEY) {
        for (int k = 0; k < 2; k++) {
            int cx = x0 + 4 + r.n(std::max(1, x1 - x0 - 12));
            Ramp br = matRamp(MAT_BRICK, r);
            p.rect(cx, top - 7, cx + 6, top - 1, br[2], 2);
            p.hline(cx - 1, cx + 7, top - 7, br[3], 2);
            for (int q = 0; q < 3; q++) { p.rect(cx + 1 + q * 2, top - 10, cx + 1 + q * 2, top - 8, 0xB0603A, 2); }
            p.vline(cx + 6, top - 6, top - 1, br[1], 2);
        }
    } else if (roof == ROOF_MANSARD) {
        Ramp slate = {{0x1E2228, 0x2E343C, 0x434B55, 0x5A646E, 0x76808A}};
        int rh = 9;
        for (int y = top - rh; y < top; y++) {
            int in = (top - y) / 2;
            for (int x = x0 + in; x <= x1 - in; x++) p.set(x, y, slate.at(0.45f + ((y % 2) ? 0.1f : 0) - (x - x0) * 0.002f, x, y), 2);
        }
        for (int x = x0 + 8; x < x1 - 8; x += 14) {   // dormers
            p.rect(x, top - rh + 2, x + 4, top - 1, wall[3], 2);
            p.rect(x + 1, top - rh + 4, x + 3, top - 2, night && r.pct(40) ? LITWIN[3] : GLASS[2], 2);
            p.hline(x - 1, x + 5, top - rh + 1, slate[1], 2);
        }
    } else if (roof == ROOF_PITCH) {
        Ramp tile = mat == MAT_OCHRE || s.city == 9 ? Ramp{{0x5A2414, 0x8A3A22, 0xA8523A, 0xC06A4A, 0xD08A6A}} : Ramp{{0x2A2A2E, 0x3E3E46, 0x55555E, 0x6E6E78, 0x8A8A94}};
        int rh = std::min(10, (x1 - x0) / 4);
        for (int y = top - rh; y < top; y++) {
            int in = (top - y) * 2;
            for (int x = x0 + in - 2; x <= x1 - in + 2; x++) p.set(x, y, tile.at(0.5f + ((y % 2) ? 0.08f : -0.05f) - (x - x0) * 0.003f, x, y), 2);
        }
    } else {
        // a parapet, and on the flats of the East a television aerial or a water tank
        p.hline(x0, x1, top - 1, wall[2], 2);
        if (r.pct(40)) { int ax = x0 + r.n(std::max(1, x1 - x0)); p.vline(ax, top - 8, top - 1, 0x3A3A40, 2); p.hline(ax - 3, ax + 3, top - 7, 0x3A3A40, 2); p.hline(ax - 2, ax + 2, top - 5, 0x3A3A40, 2); }
    }
    // the storeys and their windows
    int storeyH = tall ? 16 : 20;
    int winW = s.city == 0 && mat == MAT_PANEL ? 8 : 6, winH = tall ? 9 : 11;
    int span = x1 - x0 + 1;
    int cols = std::max(1, (span - 4) / (winW + (s.L.shutters ? 9 : 6)));
    int gap = (span - cols * winW) / (cols + 1);
    for (int y = top + 6; y + winH + 3 < bot - groundH; y += storeyH) {
        bool bal = s.L.balconies && y > top + 6 && r.pct(50);
        for (int c = 0; c < cols; c++) {
            int wx = x0 + gap + c * (winW + gap);
            bool lit = night ? r.pct(45) : dusk ? r.pct(25) : false;
            window(s, wx, y, winW, winH, lit, wall, s.L.shutters);
            if (bal) {
                for (int x = wx - 2; x <= wx + winW + 1; x++) {
                    p.set(x, y + winH + 1, 0x1E1E22, 2);
                    if (x % 2 == 0) { p.set(x, y + winH - 1, 0x1E1E22, 2); p.set(x, y + winH, 0x1E1E22, 2); }
                }
                p.hline(wx - 2, wx + winW + 1, y + winH - 2, 0x2A2A30, 2);
            }
        }
        // a string course between storeys
        if (mat == MAT_STONE || mat == MAT_STUCCO) p.hline(x0, x1, y + storeyH - 4, wall[3], 2);
    }
    // the ground floor
    if (shop) shopFront(s, x0 + 1, x1 - 1, bot - groundH + 1, bot, wall, cafe);
    else {
        // a front door with a step
        int dx = x0 + span / 2 - 3;
        Ramp wood = rampOf(pk(r, {0x1E1E24, 0x2A3A6A, 0x6A1E1E, 0x1E4A2A, 0x5A3A22}));
        p.rect(dx - 1, bot - 15, dx + 6, bot, wall[4], 2);
        for (int y = bot - 14; y <= bot - 1; y++) for (int x = dx; x <= dx + 5; x++) p.set(x, y, wood.at(0.5f - (x - dx) * 0.06f, x, y), 2);
        p.rect(dx + 1, bot - 13, dx + 4, bot - 11, night ? LITWIN[3] : GLASS[2], 2);
        p.set(dx + 4, bot - 6, 0xE6C25E, 2);
        p.hline(dx - 2, dx + 7, bot, wall[3], 2);
    }
    // a shadow down the right-hand side
    for (int y = top; y <= bot; y++) p.set(x1 + 1, y, mixc(p.get(x1 + 1, y), 0x000000, 0.25f), p.who(x1 + 1, y));
}

// ---- the pavement, the kerb, the road
void ground(Street& s) {
    Pix& p = s.p;
    Ramp slab = {{0x4A4A4C, 0x6A6A6C, 0x8A8A8A, 0xA2A2A0, 0xB8B6B2}};
    Ramp tar = {{0x1C1C20, 0x28282C, 0x34343A, 0x424248, 0x54545A}};
    for (int y = s.pave; y < s.kerb; y++)
        for (int x = 0; x < p.w; x++) {
            Col c = slab.at(0.58f - (y - s.pave) * 0.008f, x, y);
            if ((x + (y - s.pave) / 6 * 5) % 12 == 0 || (y - s.pave) % 6 == 5) c = slab[1];
            if (s.snow) c = ((x + y * 3) % 17 == 0) ? 0xB8C2CC : mixc(0xECF0F4, 0xD4DAE2, (float)((x / 4 + y) % 2));
            p.set(x, y, c, 4);
        }
    for (int x = 0; x < p.w; x++) {
        p.set(x, s.kerb, slab[4], 4);
        p.set(x, s.kerb + 1, slab[2], 4);
        p.set(x, s.kerb + 2, slab[0], 4);
    }
    for (int y = s.kerb + 3; y < p.h; y++)
        for (int x = 0; x < p.w; x++) {
            Col c = tar.at(0.45f + (h01(x, y, 3) - 0.5f) * 0.25f + (y - s.kerb) * 0.005f, x, y);
            if (s.rain && (hh(x / 4, y, 9) % 7 == 0)) c = tar[4];
            if (s.snow) {
                int dy = y - s.kerb - 3;
                bool track = (dy >= 4 && dy <= 5) || (dy >= 11 && dy <= 12);
                c = track ? mixc(c, 0x8A929C, 0.5f) : mixc(0xD8DEE6, 0xC0C8D2, (float)((x / 3 + dy) % 3) / 3.f);
            }
            p.set(x, y, c, 4);
        }
    // the lane line
    int ly = s.kerb + 13;
    if (ly < p.h) for (int x = 0; x < p.w; x++) if ((x / 6) % 2 == 0) p.set(x, ly, 0xC8C8C0, 4);
}

// ---------------------------------------------------------------------------- people
enum { HAT_NONE, HAT_TRILBY, HAT_CAP, HAT_SCARF, HAT_FUR, HAT_HELMET, HAT_PEAKED, HAT_KEPI, HAT_BERET };
enum { POSE_STAND, POSE_WALK, POSE_SIT, POSE_CROUCH, POSE_HELD };
enum { CARRY_NONE, CARRY_CASE, CARRY_PAPER, CARRY_BAG, CARRY_UMBRELLA, CARRY_PAPER_ARM, CARRY_PARCEL };
struct Look {
    Ramp coat, legs, skin, hair;
    Col hatC = 0;
    int hat = HAT_NONE;
    bool female = false, longCoat = true;
    int carry = CARRY_NONE;
    Col band = 0;
};
Look randomLook(Street& s, bool female) {
    Rn& r = s.r;
    Look L;
    L.female = female;
    static const Col COATS60[] = {0x4A4A50, 0x5A5040, 0x3A3E4A, 0x6A6050, 0x2A2A30, 0x7A6A50, 0x4A3A30};
    static const Col COATS70[] = {0x7A5A3A, 0x5A6A3A, 0x8A6A3A, 0x4A3A2A, 0x9A7A4A, 0x3A4A5A, 0x6A3A2A};
    static const Col COATS80[] = {0x3A4A6A, 0x8A8A90, 0x2A2A3A, 0x6A2A3A, 0xA09070, 0x3A6A6A, 0x4A4A50};
    static const Col FCOATS[] = {0x8A3A3A, 0x3A5A7A, 0xA08050, 0x5A3A5A, 0x2E4A3A, 0xB06A3A, 0x6A6A7A};
    Col cc = female ? r.pick(FCOATS) : s.era == ERA_60S ? r.pick(COATS60) : s.era == ERA_70S ? r.pick(COATS70) : r.pick(COATS80);
    L.coat = rampOf(cc);
    L.legs = female ? rampOf(r.pct(50) ? 0xC8A088 : 0x4A3A3A) : rampOf(pk(r, {0x2A2A30, 0x3A3A42, 0x4A4034, 0x2E3442}));
    int sk = r.n(10);
    L.skin = s.city == 3 ? (sk < 7 ? SKIN_BROWN : SKIN_OLIVE) : (sk < 6 ? SKIN_FAIR : sk < 8 ? SKIN_RUDDY : SKIN_OLIVE);
    L.hair = pkr(r, {HAIR_BLACK, HAIR_DKBROWN, HAIR_BROWN, HAIR_BLOND, HAIR_GREY});
    int hk = r.n(100);
    if (female) { L.hat = hk < 20 ? HAT_SCARF : hk < 30 ? HAT_BERET : HAT_NONE; L.hatC = pk(r, {0xC84A3A, 0x3A6A9A, 0xE0C080, 0x6A4A7A}); }
    else {
        int trilby = s.era == ERA_60S ? 55 : s.era == ERA_70S ? 25 : 10;
        L.hat = hk < trilby ? HAT_TRILBY : hk < trilby + 10 ? HAT_CAP : HAT_NONE;
        L.hatC = pk(r, {0x2A2A2E, 0x4A4032, 0x3A3A44, 0x5A4A3A});
    }
    if ((s.city == 0 || s.city == 8) && (s.snow || r.pct(30))) { L.hat = HAT_FUR; L.hatC = pk(r, {0x3A2A1E, 0x5A4A3A, 0x2A2A2A}); }
    if (s.rain && r.pct(45)) L.carry = CARRY_UMBRELLA;
    else { int c = r.n(100); L.carry = c < 20 ? CARRY_CASE : c < 30 ? CARRY_PAPER : (female && c < 60) ? CARRY_BAG : CARRY_NONE; }
    L.longCoat = !female || r.pct(60);
    return L;
}

/** A figure about twenty pixels tall, standing on (x, feet), facing right unless flipped. */
void figure(Pix& dst, int x, int feet, const Look& L, int pose, bool flip, int phase = 0) {
    const int SW = 15, SH = 30;
    Pix sp(SW, SH);
    int cx = 7, fy = SH - 2;     // the feet, in the sprite
    int drop = pose == POSE_SIT ? 4 : pose == POSE_CROUCH ? 7 : 0;
    int top = fy - 20 + drop;    // the top of the head
    // legs
    Ramp legs = L.legs;
    Col shoe = 0x1A1414;
    if (pose == POSE_SIT) {
        for (int x = cx - 2; x <= cx + 3; x++) { sp.set(x, fy - 8, legs.at(0.6f, x, 0)); sp.set(x, fy - 7, legs.at(0.4f, x, 0)); }
        for (int y = fy - 7; y < fy; y++) { sp.set(cx + 3, y, legs.at(0.5f, 0, y)); sp.set(cx + 4, y, legs.at(0.35f, 0, y)); }
        sp.set(cx + 3, fy, shoe); sp.set(cx + 4, fy, shoe); sp.set(cx + 5, fy, shoe);
    } else if (pose == POSE_CROUCH) {
        for (int x = cx - 1; x <= cx + 3; x++) sp.set(x, fy - 3, legs.at(0.55f, x, 0));
        for (int y = fy - 3; y < fy; y++) { sp.set(cx - 2, y, legs.at(0.4f, 0, y)); sp.set(cx + 3, y, legs.at(0.5f, 0, y)); }
        sp.set(cx - 3, fy, shoe); sp.set(cx - 2, fy, shoe); sp.set(cx + 3, fy, shoe); sp.set(cx + 4, fy, shoe);
    } else {
        int spread = pose == POSE_WALK ? (phase % 2 ? 2 : 1) : 0;
        int legTop = L.female && !L.longCoat ? fy - 6 : fy - 7;
        for (int y = legTop; y < fy; y++) {
            int k = y - legTop, off = spread * k / 6;
            if (L.female) {
                sp.set(cx - 1 - off, y, legs.at(0.6f, 0, y));
                sp.set(cx + 1 + off, y, legs.at(0.45f, 0, y));
            } else {
                sp.set(cx - 2 - off, y, legs.at(0.6f, 0, y)); sp.set(cx - 1 - off, y, legs.at(0.5f, 0, y));
                sp.set(cx + 1 + off, y, legs.at(0.4f, 0, y)); sp.set(cx + 2 + off, y, legs.at(0.3f, 0, y));
            }
        }
        int off = spread;
        sp.set(cx - 2 - off, fy, shoe); sp.set(cx - 1 - off, fy, shoe); sp.set(cx - 3 - off, fy, shoe);
        sp.set(cx + 1 + off, fy, shoe); sp.set(cx + 2 + off, fy, shoe); sp.set(cx + 3 + off, fy, shoe);
    }
    // the coat or the dress
    int bodyTop = top + 6, hem = pose == POSE_SIT ? fy - 8 : pose == POSE_CROUCH ? fy - 3 : (L.longCoat ? fy - 6 : fy - 8);
    if (L.female && !L.longCoat && pose != POSE_SIT && pose != POSE_CROUCH) hem = fy - 6;
    for (int y = bodyTop; y <= hem; y++) {
        int k = y - bodyTop;
        int hw = k == 0 ? 2 : 3;
        if (L.female && y > hem - 4) hw = 3 + (y - (hem - 4)) / 2;
        for (int x = cx - hw; x <= cx + hw; x++) {
            float t = 0.62f - (x - cx) * 0.09f - k * 0.01f;
            if (std::abs(x - cx) == hw && k > 1) t -= 0.18f;   // the arms
            sp.set(x, y, L.coat.at(t, x, y));
        }
    }
    // a belt, the lapels, the buttons
    if (hem - bodyTop > 6) sp.hline(cx - 3, cx + 3, bodyTop + 6, L.coat[1]);
    sp.set(cx, bodyTop + 1, L.coat[4]); sp.set(cx, bodyTop + 3, L.coat[1]); sp.set(cx, bodyTop + 5, L.coat[1]);
    // hands
    if (pose == POSE_HELD) { sp.set(cx - 4, bodyTop + 3, L.coat[1]); }
    else { sp.set(cx - 3, bodyTop + 8 > hem ? hem : bodyTop + 8, L.skin[2]); sp.set(cx + 3, bodyTop + 8 > hem ? hem : bodyTop + 8, L.skin[1]); }
    // the head
    for (int y = top + 1; y <= top + 5; y++)
        for (int x = cx - 2; x <= cx + 1; x++) {
            float t = 0.65f - (x - cx) * 0.15f - (y - top) * 0.04f;
            sp.set(x, y, L.skin.at(t, x, y));
        }
    sp.set(cx - 1, top + 6, L.skin[1]); sp.set(cx, top + 6, L.skin[1]);     // the neck
    sp.set(cx + 1, top + 3, 0x1E1418);                                       // the eye, looking ahead
    // hair
    for (int x = cx - 2; x <= cx + 1; x++) sp.set(x, top + 1, L.hair.at(0.5f, x, 0));
    sp.set(cx - 2, top + 2, L.hair[2]); sp.set(cx - 2, top + 3, L.hair[1]);
    if (L.female) for (int y = top + 2; y <= top + 6; y++) { sp.set(cx - 3, y, L.hair.at(0.4f, 0, y)); sp.set(cx - 2, y, L.hair.at(0.5f, 0, y)); }
    // the hat
    Ramp hr = rampOf(L.hatC ? L.hatC : 0x2A2A2E);
    switch (L.hat) {
        case HAT_TRILBY:
            sp.hline(cx - 4, cx + 3, top + 1, hr[2]); sp.hline(cx - 2, cx + 1, top, hr[3]); sp.hline(cx - 2, cx + 1, top - 1, hr[2]);
            sp.set(cx - 2, top, hr[1]); sp.hline(cx - 2, cx + 1, top + 0, hr.at(0.5f, 0, 0)); sp.set(cx - 1, top, 0x1A1A1A); sp.set(cx, top, 0x1A1A1A); break;
        case HAT_CAP: sp.hline(cx - 2, cx + 2, top, hr[2]); sp.hline(cx - 2, cx + 1, top + 1, hr[3]); sp.set(cx + 2, top + 1, hr[1]); break;
        case HAT_SCARF:
            for (int y = top; y <= top + 4; y++) { sp.set(cx - 3, y, hr[2]); sp.set(cx - 2, y, hr[3]); }
            sp.hline(cx - 2, cx + 1, top, hr[3]); sp.hline(cx - 1, cx + 1, top + 1, hr[2]); sp.set(cx, top + 6, hr[2]); break;
        case HAT_BERET: sp.hline(cx - 3, cx + 2, top + 1, hr[2]); sp.hline(cx - 2, cx + 1, top, hr[3]); break;
        case HAT_FUR:
            for (int y = top - 1; y <= top + 1; y++) for (int x = cx - 3; x <= cx + 2; x++) sp.set(x, y, hr.at(0.4f + ((x + y) % 2) * 0.2f, x, y));
            sp.set(cx - 3, top + 2, hr[2]); sp.set(cx - 3, top + 3, hr[1]); break;
        case HAT_HELMET:
            for (int y = top - 3; y <= top + 1; y++) { int w = y < top - 1 ? 1 : 2; for (int x = cx - w - 1; x <= cx + w; x++) sp.set(x, y, hr.at(0.5f - (x - cx) * 0.1f, x, y)); }
            sp.hline(cx - 3, cx + 2, top + 1, hr[1]); sp.set(cx - 1, top - 1, 0xC8C8C8); break;
        case HAT_PEAKED:
            sp.hline(cx - 3, cx + 2, top - 1, hr[3]); sp.hline(cx - 2, cx + 1, top, L.band ? L.band : hr[1]); sp.hline(cx - 1, cx + 3, top + 1, 0x101012); break;
        case HAT_KEPI:
            sp.hline(cx - 2, cx + 1, top - 2, hr[2]); sp.hline(cx - 2, cx + 1, top - 1, hr[2]); sp.hline(cx - 2, cx + 1, top, L.band ? L.band : 0xB02020); sp.hline(cx - 1, cx + 3, top + 1, 0x101012); break;
    }
    // what they carry
    switch (L.carry) {
        case CARRY_CASE: sp.rect(cx + 3, hem - 1, cx + 6, hem + 2, 0x4A2E1A); sp.set(cx + 4, hem - 2, 0x2A1A10); sp.hline(cx + 3, cx + 6, hem - 1, 0x6A4428); break;
        case CARRY_BAG: sp.rect(cx - 6, bodyTop + 6, cx - 4, bodyTop + 9, 0x6A3A2A); sp.set(cx - 5, bodyTop + 5, 0x4A2A1A); break;
        case CARRY_PAPER:
            sp.rect(cx + 1, top + 3, cx + 5, top + 9, 0xE4E0D4);
            sp.hline(cx + 2, cx + 4, top + 4, 0x8A8A84); sp.hline(cx + 2, cx + 4, top + 6, 0x8A8A84); sp.hline(cx + 2, cx + 3, top + 8, 0x8A8A84); break;
        case CARRY_PAPER_ARM:
            sp.rect(cx + 2, bodyTop + 3, cx + 5, bodyTop + 6, 0xECE8DC); sp.hline(cx + 3, cx + 4, bodyTop + 4, 0x8A8A84); sp.set(cx + 5, bodyTop + 6, 0xB0ACA0); break;
        case CARRY_PARCEL:
            sp.rect(cx - 6, bodyTop + 5, cx - 3, bodyTop + 8, 0xC9B48A); sp.hline(cx - 6, cx - 3, bodyTop + 6, 0x7A5A3A); sp.vline(cx - 5, bodyTop + 5, bodyTop + 8, 0x7A5A3A); break;
        case CARRY_UMBRELLA: {
            Col uc = 0x1A1A20;
            for (int k = -6; k <= 6; k++) { int y = top - 4 + (k * k) / 12; sp.set(cx + k, y, uc); if (std::abs(k) < 6) sp.set(cx + k, y - 1, k < 0 ? 0x3A3A44 : 0x2A2A30); }
            sp.vline(cx + 1, top - 4, top + 7, 0x3A3A3A); break;
        }
    }
    outlineOut(sp);
    blit(dst, sp, x - cx, feet - fy, flip, 5);
}

// ---- a chair and a cafe table
void table(Pix& p, int x, int feet) {
    Col top = 0xD8D0C0, leg = 0x3A3A3E;
    p.hline(x - 4, x + 4, feet - 9, top, 6); p.hline(x - 4, x + 4, feet - 8, 0x8A8478, 6);
    p.vline(x, feet - 8, feet, leg, 6); p.hline(x - 2, x + 2, feet, leg, 6);
}
void chair(Pix& p, int x, int feet, bool flip) {
    Col c = 0x5A3A22;
    int b = flip ? x + 3 : x - 3;
    p.vline(b, feet - 12, feet, c, 6);
    p.hline(x - 3, x + 3, feet - 6, c, 6);
    p.vline(flip ? x - 3 : x + 3, feet - 6, feet, c, 6);
}

// ---------------------------------------------------------------------------- vehicles
/** A car seen from the side, length about forty, its wheels resting on `ground`. */
void car(Street& s, int x, int ground, Col body, bool flip, int kind = 0, int heads = 0) {
    // kind: 0 saloon, 1 police
    const int L = s.era == ERA_60S ? 42 : 40, SH = 18;
    Pix sp(L + 2, SH + 6);
    Ramp b = rampOf(body);
    int by = 6;           // the top of the body
    int wheelY = SH - 1;  // the bottom of the wheels
    int c0 = s.era == ERA_80S ? 13 : 11, c1 = s.era == ERA_80S ? 30 : 29;     // the cabin, front at the right
    // the cabin
    for (int y = 1; y <= by; y++) {
        int in = (by - y) * (s.era == ERA_60S ? 1 : 1);
        int a0 = c0 + std::max(0, (int)(in * 0.6f)), a1 = c1 - in - (s.era == ERA_80S ? 1 : 0);
        if (s.era == ERA_60S && y == 1) { a0++; a1--; }
        for (int x2 = a0; x2 <= a1; x2++) sp.set(x2, y, b.at(0.62f, x2, y));
    }
    // the windows, divided by the pillar
    for (int y = 2; y <= by; y++) {
        int in = (by - y);
        int a0 = c0 + 1 + (int)(in * 0.6f), a1 = c1 - 1 - in;
        for (int x2 = a0; x2 <= a1; x2++) {
            if (x2 == (c0 + c1) / 2) continue;
            bool lit = s.sky == SKY_NIGHT;
            Col g = lit ? GLASS.at(0.25f, x2, y) : GLASS.at(0.55f + (x2 - a0 == y ? 0.35f : 0), x2, y);
            sp.set(x2, y, g);
        }
    }
    // the occupants: heads in the windows
    for (int k = 0; k < heads; k++) {
        int hx = (k == 0 ? (c0 + c1) / 2 + 4 : (c0 + c1) / 2 - 5);
        sp.set(hx, 3, 0x2A2026); sp.set(hx + 1, 3, 0x2A2026); sp.set(hx, 4, 0xB08A70); sp.set(hx + 1, 4, 0x8A6A58); sp.set(hx, 5, 0x6A5048); sp.set(hx + 1, 5, 0x5A4038);
        if (k == 0) sp.hline(hx - 1, hx + 2, 2, 0x2A2A2E);       // a hat
    }
    // the body
    for (int y = by + 1; y <= by + 7; y++) {
        int in = (y == by + 1) ? 2 : (y == by + 7 ? 1 : 0);
        if (s.era == ERA_80S && y <= by + 2) in = 0;
        for (int x2 = in; x2 <= L - 1 - in; x2++) {
            float t = y == by + 1 ? 0.85f : y < by + 4 ? 0.55f : 0.38f;
            Col c = b.at(t, x2, y);
            if (kind == 1 && y == by + 4) c = s.L.policeStripe;
            sp.set(x2, y, c);
        }
    }
    if (s.era == ERA_60S) { sp.set(1, by, b[3]); sp.set(2, by, b[3]); }      // fins
    // the chrome, the lights, the door
    sp.hline(1, L - 2, by + 5, kind == 1 ? s.L.policeStripe : mixc(body, 0xE0E0E0, 0.6f));
    sp.rect(0, by + 5, 1, by + 7, 0xC8C8CC); sp.rect(L - 2, by + 5, L - 1, by + 7, 0xC8C8CC);
    sp.lit(L - 1, by + 2, 0xFFF4C0); sp.lit(L - 1, by + 3, 0xF0E0A0);
    sp.lit(0, by + 2, 0xC02020);
    sp.vline((c0 + c1) / 2, by + 1, by + 6, b[1]);
    sp.set((c0 + c1) / 2 + 2, by + 3, mixc(body, 0xFFFFFF, 0.5f));
    // the wheels in their arches
    for (int w = 0; w < 2; w++) {
        int wx = w == 0 ? 8 : L - 9;
        for (int y = by + 5; y <= wheelY; y++)
            for (int x2 = wx - 4; x2 <= wx + 4; x2++) {
                float d = std::sqrt((float)((x2 - wx) * (x2 - wx) + (y - (wheelY - 3)) * (y - (wheelY - 3))));
                if (d <= 3.6f) sp.set(x2, y, d < 1.5f ? 0xA8A8B0 : (d < 2.2f ? 0x4A4A50 : 0x141416));
                else if (d <= 4.6f && y <= wheelY - 2) sp.set(x2, y, 0x0E0E10);
            }
    }
    if (kind == 1) {
        // the roof light
        sp.lit((c0 + c1) / 2, 0, 0x4A8AFF); sp.lit((c0 + c1) / 2 + 1, 0, 0x6AA0FF);
        s.lamps.push_back({x + (flip ? L - (c0 + c1) / 2 : (c0 + c1) / 2), ground - SH + 1});
    }
    outlineOut(sp);
    blit(s.p, sp, x, ground - wheelY, flip, 7);
    // its shadow
    for (int x2 = x + 2; x2 < x + L - 1; x2++) s.p.set(x2, ground + 1, mixc(s.p.get(x2, ground + 1), 0x000000, 0.4f), s.p.who(x2, ground + 1));
}

/** A bus or a trolleybus, long, with its windows. */
void bus(Street& s, int x, int ground, bool flip) {
    bool dd = s.L.doubleDecker;
    const int L = 74, H = dd ? 38 : 24;
    Pix sp(L + 2, H + 4);
    Ramp b = rampOf(s.L.bus), b2 = rampOf(s.L.bus2);
    for (int y = 1; y < H - 3; y++)
        for (int x2 = 0; x2 < L; x2++) {
            if ((y == 1 && (x2 < 2 || x2 > L - 3))) continue;
            Col c = b.at(0.6f - (y > H - 8 ? 0.2f : 0), x2, y);
            if (!dd && y >= 3 && y <= 5) c = b2.at(0.6f, x2, y);
            sp.set(x2, y, c);
        }
    auto row = [&](int y0, int h) {
        for (int x2 = 4; x2 < L - 6; x2 += 9)
            for (int y = y0; y < y0 + h; y++)
                for (int k = 0; k < 7; k++) sp.set(x2 + k, y, s.sky == SKY_NIGHT ? LITWIN.at(0.6f, x2 + k, y) : GLASS.at(0.5f + (k == y - y0 ? 0.3f : 0), x2 + k, y));
    };
    if (dd) { row(4, 7); row(19, 7); sp.hline(0, L - 1, 15, b2[3]); sp.hline(0, L - 1, 16, b2[2]); }
    else row(7, 7);
    // the windscreen and the door
    for (int y = dd ? 19 : 7; y < H - 6; y++) { sp.set(L - 2, y, GLASS[3]); sp.set(L - 3, y, GLASS[2]); }
    for (int y = (dd ? 19 : 7); y < H - 4; y++) { sp.set(L - 12, y, b[0]); sp.set(L - 7, y, b[0]); }
    sp.lit(L - 1, H - 7, 0xFFF4C0);
    for (int w = 0; w < 2; w++) {
        int wx = w == 0 ? 12 : L - 16;
        for (int y = H - 8; y <= H - 1; y++)
            for (int x2 = wx - 5; x2 <= wx + 5; x2++) {
                float d = std::sqrt((float)((x2 - wx) * (x2 - wx) + (y - (H - 4)) * (y - (H - 4))));
                if (d <= 3.6f) sp.set(x2, y, d < 1.5f ? 0xA8A8B0 : 0x141416);
                else if (d <= 4.8f && y < H - 3) sp.set(x2, y, 0x0E0E10);
            }
    }
    outlineOut(sp);
    blit(s.p, sp, x, ground - (H - 1), flip, 7);
    if (s.L.trolley) {
        // the poles up to the wires
        int px0 = x + (flip ? L - 20 : 20);
        s.p.line(px0, ground - H + 1, px0 + 12, ground - H - 18, 0x1A1A1E, 7);
        s.p.line(px0 + 3, ground - H + 1, px0 + 16, ground - H - 18, 0x1A1A1E, 7);
    }
}

// ---------------------------------------------------------------------------- street furniture
void lamp(Street& s, int x, int ground) {
    Pix& p = s.p;
    Col pole = s.city == 1 ? 0x1E2A22 : 0x2A2A30;
    int topY = ground - 40;
    p.rect(x - 1, ground - 2, x + 1, ground, pole, 6);
    p.vline(x, topY, ground, pole, 6);
    p.set(x + 1, topY + 2, mixc(pole, 0x808080, 0.3f), 6);
    if (s.city == 1 || s.city == 2 || s.city == 10) {
        // a lantern on a bracket
        p.hline(x - 2, x + 2, topY - 1, pole, 6);
        bool on = s.sky == SKY_NIGHT || s.sky == SKY_DUSK;
        for (int y = topY - 6; y <= topY - 2; y++) for (int k = -2; k <= 2; k++) {
            int w = y == topY - 6 ? 1 : 2;
            if (std::abs(k) > w) continue;
            if (std::abs(k) == w || y == topY - 6) p.set(x + k, y, pole, 6);
            else if (on) p.lit(x + k, y, 0xFFE8A0, 6); else p.set(x + k, y, 0xC8D0C8, 6);
        }
        s.lamps.push_back({x, topY - 4});
    } else {
        // a modern arm
        p.hline(x, x + 7, topY, pole, 6);
        bool on = s.sky == SKY_NIGHT || s.sky == SKY_DUSK;
        for (int k = 5; k <= 9; k++) { if (on) p.lit(x + k, topY + 1, 0xFFF0C0, 6); else p.set(x + k, topY + 1, 0xC8CCD0, 6); }
        s.lamps.push_back({x + 7, topY + 2});
    }
}
void tree(Street& s, int x, int ground, int hgt) {
    Pix& p = s.p;
    Ramp bark = {{0x1E140E, 0x3A2A1E, 0x5A4230, 0x6E5440, 0x8A6E58}};
    bool bare = s.snow || s.r.pct(25);
    for (int y = ground - hgt / 2; y <= ground; y++) { p.set(x, y, bark[2], 6); p.set(x + 1, y, bark[1], 6); }
    // a grate round it
    p.hline(x - 3, x + 4, ground, 0x2A2A2E, 6);
    if (bare) {
        for (int k = 0; k < 7; k++) {
            int bx = x + s.r.in(-1, 1), by = ground - hgt / 2 - s.r.n(hgt / 3);
            int ex = bx + s.r.in(-10, 10), ey = by - s.r.in(6, 16);
            p.line(bx, by, ex, ey, bark[1], 6);
            if (s.snow) p.set(ex, ey, 0xF0F4F8, 6);
        }
        return;
    }
    Ramp leaf = s.r.pct(70) ? Ramp{{0x14281A, 0x234A2A, 0x3A6A34, 0x5A8A44, 0x84A85C}} : Ramp{{0x3A2410, 0x6A4418, 0x9A6A24, 0xC08A34, 0xD8AC5A}};
    float cy = ground - hgt * 0.68f, rr = hgt * 0.32f;
    for (int k = 0; k < 7; k++) {
        float bx = x + s.r.in(-(int)rr, (int)rr) * 0.8f, by = cy + s.r.in(-(int)(rr * 0.7f), (int)(rr * 0.6f));
        float br = rr * (0.45f + s.r.f() * 0.25f);
        for (int y = (int)(by - br); y <= (int)(by + br); y++)
            for (int xx = (int)(bx - br); xx <= (int)(bx + br); xx++) {
                float dx = (xx - bx) / br, dy = (y - by) / br;
                float d2 = dx * dx + dy * dy;
                if (d2 > 1) continue;
                if (d2 > 0.7f && (hh(xx, y, 3) & 1)) continue;          // a ragged edge
                float l = -0.5f * dx - 0.6f * dy + 0.4f;
                float t = 0.4f + l * 0.4f + (h01(xx / 2, y / 2, 11) - 0.5f) * 0.35f;
                p.set(xx, y, leaf.at(t, xx, y), 6);
            }
    }
}
void postBox(Street& s, int x, int ground, bool chalk) {
    Pix& p = s.p;
    Ramp b = rampOf(s.L.postBox);
    if (s.city == 1) {
        // a round pillar box
        for (int y = ground - 14; y <= ground; y++) {
            int w = y < ground - 12 ? 2 : 3;
            for (int k = -w; k <= w; k++) p.set(x + k, y, b.at(0.62f - k * 0.13f, x + k, y), 6);
        }
        p.hline(x - 3, x + 3, ground - 11, b[0], 6); p.hline(x - 2, x + 1, ground - 9, 0x141414, 6);
        p.hline(x - 4, x + 4, ground, b[1], 6);
    } else {
        // a box on a post, or on the wall
        for (int y = ground - 16; y <= ground - 8; y++) for (int k = -3; k <= 3; k++) p.set(x + k, y, b.at(0.6f - k * 0.1f - (y == ground - 16 ? -0.2f : 0), x + k, y), 6);
        p.hline(x - 2, x + 1, ground - 13, 0x141414, 6);
        p.vline(x, ground - 7, ground, 0x2A2A30, 6);
        p.set(x - 1, ground - 11, s.L.postBox == 0xE0B020 ? 0x1A1A1A : 0xE0E0E0, 6);
    }
    if (chalk) {
        // the signal: a short stroke of chalk, at the height of a passing hand
        p.set(x + 2, ground - 6, 0xF8F8F4, 6); p.set(x + 3, ground - 5, 0xF0F0EC, 6); p.set(x + 1, ground - 7, 0xF8F8F4, 6);
    }
}
void phoneBox(Street& s, int x, int ground) {
    Pix& p = s.p;
    Col c = s.city == 1 ? 0xB8261E : s.city == 0 ? 0xA8A8A0 : s.city == 4 ? 0x5A6A7A : 0xE0B020;
    Ramp b = rampOf(c);
    for (int y = ground - 24; y <= ground; y++)
        for (int k = 0; k < 10; k++) {
            bool pane = y > ground - 19 && y < ground - 2 && k > 0 && k < 9 && k != 3 && k != 6 && (y - ground) % 4 != 0;
            if (pane) { if (s.sky == SKY_NIGHT) p.lit(x + k, y, LITWIN[3], 6); else p.set(x + k, y, GLASS.at(0.55f, x + k, y), 6); }
            else p.set(x + k, y, b.at(0.62f - k * 0.05f, x + k, y), 6);
        }
    if (s.city == 1) { p.hline(x, x + 9, ground - 25, b[3], 6); p.hline(x + 1, x + 8, ground - 26, b[2], 6); p.hline(x + 2, x + 7, ground - 22, 0xE8E8E0, 6); }
}
void kiosk(Street& s, int x, int ground) {
    Pix& p = s.p;
    Ramp g = rampOf(s.city == 0 ? 0x3A6A9A : 0x2E5A3A);
    for (int y = ground - 22; y <= ground; y++) for (int k = 0; k < 16; k++) p.set(x + k, y, g.at(0.6f - k * 0.02f, x + k, y), 6);
    for (int k = -1; k < 17; k++) { p.set(x + k, ground - 23, g[3], 6); p.set(x + k, ground - 24, g[2], 6); }
    // the papers and magazines in the window
    for (int y = ground - 18; y <= ground - 10; y++) for (int k = 2; k < 14; k++) p.set(x + k, y, s.sky == SKY_NIGHT ? LITWIN[2] : GLASS[2], 6);
    for (int k = 2; k < 14; k += 3) {
        Col m = pk(s.r, {0xE8E0D0, 0xC84A3A, 0xE0C040, 0x4A7AB0, 0xF0F0F0});
        p.rect(x + k, ground - 16, x + k + 1, ground - 11, m, 6);
    }
    p.rect(x + 1, ground - 8, x + 14, ground - 7, 0xE8E0D0, 6);
    text(p, x + 2, ground - 22 + 1, s.city == 0 ? "gAZETy" : s.city == 9 ? "EDICOLA" : s.city == 10 ? "PRESSE" : (s.city == 2 || s.city == 5 || s.city == 6 || s.city == 7) ? "ZEITUNG" : "NEWS", 0xF0E6C8, 6);
}
void bench(Pix& p, int x, int ground) {
    Col w = 0x6A4428, ir = 0x1E1E22;
    p.hline(x, x + 14, ground - 5, w, 6); p.hline(x, x + 14, ground - 4, mul(w, 0.7f), 6);
    p.hline(x, x + 14, ground - 9, w, 6); p.hline(x, x + 14, ground - 8, mul(w, 0.7f), 6);
    p.vline(x + 1, ground - 9, ground, ir, 6); p.vline(x + 13, ground - 9, ground, ir, 6);
}
void railings(Street& s, int y0, int ground) {
    for (int x = 0; x < s.p.w; x++) {
        if (x % 3 == 0) { s.p.vline(x, y0, ground, 0x1A1A1E, 6); s.p.set(x, y0 - 1, 0x2A2A30, 6); }
    }
    s.p.hline(0, s.p.w - 1, y0 + 1, 0x1A1A1E, 6);
    s.p.hline(0, s.p.w - 1, ground - 2, 0x1A1A1E, 6);
}

// ---------------------------------------------------------------------------- light and weather
void finishStreet(Street& s) {
    Pix& p = s.p;
    if (s.sky == SKY_NIGHT || s.sky == SKY_DUSK) {
        float k = s.sky == SKY_NIGHT ? 0.42f : 0.75f;
        Col tint = s.sky == SKY_NIGHT ? 0x1A2440 : 0x4A2A4A;
        for (size_t i = 0; i < p.c.size(); i++) {
            if (p.glow[i]) continue;
            p.c[i] = mixc(mul(p.c[i], k), tint, s.sky == SKY_NIGHT ? 0.25f : 0.12f);
        }
        // pools of light under the lamps
        for (auto& l : s.lamps) {
            int R = 14;
            for (int y = l.second - R; y <= l.second + R + 18; y++)
                for (int x = l.first - R; x <= l.first + R; x++) {
                    if (!p.in(x, y)) continue;
                    size_t i = (size_t)y * p.w + x;
                    if (p.glow[i]) continue;
                    float dx = (float)(x - l.first) / R, dy = (float)(y - l.second) / (R + (y > l.second ? 18 : 0));
                    float d = std::sqrt(dx * dx + dy * dy);
                    if (d > 1) continue;
                    float a = (1 - d) * (s.sky == SKY_NIGHT ? 0.55f : 0.3f);
                    a = std::floor(a * 4 + bay(x, y) * 1.0f) / 4;
                    p.c[i] = mixc(p.c[i], mixc(p.c[i], 0xFFD890, 0.5f) | 0, a);
                    p.c[i] = mk((int)(cr(p.c[i]) * (1 + a * 0.6f)), (int)(cg(p.c[i]) * (1 + a * 0.5f)), (int)(cb(p.c[i]) * (1 + a * 0.2f)));
                }
        }
    } else if (s.sky == SKY_GREY) {
        for (auto& c : p.c) c = mixc(c, 0x8A9098, 0.12f);
    }
    if (s.rain) {
        for (int k = 0; k < 220; k++) {
            int x = s.r.n(p.w + 20) - 10, y = s.r.n(p.h);
            for (int j = 0; j < 3; j++) if (p.in(x + j, y + j * 2)) { size_t i = (size_t)(y + j * 2) * p.w + x + j; p.c[i] = mixc(p.c[i], 0xC8D4E0, 0.45f); }
        }
    }
    if (s.snow) {
        // flakes, and snow along the tops of things
        Pix q = p;
        for (int x = 0; x < p.w; x++)
            for (int y = 1; y < s.kerb; y++) {
                if (q.who(x, y) && !q.who(x, y - 1) && q.who(x, y) != 5) { p.c[(size_t)y * p.w + x] = 0xEEF2F6; if (y + 1 < p.h && q.who(x, y + 1) == q.who(x, y)) p.c[(size_t)(y + 1) * p.w + x] = 0xD0D8E0; }
                else if (q.who(x, y) == 2 && q.who(x, y - 1) == 2 && q.get(x, y) != q.get(x, y - 1) && cr(q.get(x, y - 1)) > 200 && cb(q.get(x, y - 1)) > 200) {}
            }
        for (int k = 0; k < 160; k++) { int x = s.r.n(p.w), y = s.r.n(p.h); p.set(x, y, k % 3 ? 0xE8EEF4 : 0xFFFFFF, p.who(x, y)); }
    }
}

void row(Street& s, int fromX, bool cafeMiddle, bool allowShops = true) {
    int x = fromX;
    int k = 0;
    while (x < s.p.w + 2) {
        int w = s.r.in(36, 58);
        int top = s.r.in(8, 34);
        int mat = s.L.mats[s.r.n(4)];
        int roof = s.L.roof[s.r.n(2)];
        if (mat == MAT_PANEL) roof = ROOF_FLAT;
        bool cafe = cafeMiddle && x + w > 60 && x < 100 && k >= 0;
        if (cafe) cafeMiddle = false;
        bool shop = cafe || (allowShops && s.r.pct(65));
        facade(s, x, x + w - 1, top, mat, roof, shop, cafe);
        x += w + (s.r.pct(20) ? s.r.in(1, 3) : 0);
        k++;
    }
}

}  // namespace

Img pixelStreet(uint32_t seed, int scene, int era, int W, int H) {
    int c = city >= 0 && city < 11 ? city : 1;
    Street s(seed * 2246822519u + (uint32_t)scene * 3266489917u + 5, era, c);
    Rn& r = s.r;
    int wk = r.n(100);
    s.sky = scene == SC_ARREST ? (wk < 70 ? SKY_NIGHT : SKY_DUSK) : wk < 40 ? SKY_GREY : wk < 70 ? SKY_CLEAR : wk < 85 ? SKY_DUSK : SKY_NIGHT;
    int weather = r.n(100);
    bool cold = c == 0 || c == 8;
    s.snow = s.sky != SKY_CLEAR && weather < (cold ? 30 : 6);
    s.rain = !s.snow && s.sky != SKY_CLEAR && weather < (c == 1 ? 45 : 25);
    if (scene == SC_FLAT) s.pave = 108;
    skyAndSkyline(s);
    Pix& p = s.p;

    switch (scene) {
        case SC_DROP: {
            // a park or a churchyard: trees behind a wall, a path, a bench
            s.kerb = 124;
            for (int x = 0; x < p.w; x += r.in(30, 50)) facade(s, x, x + r.in(26, 40), r.in(30, 50), s.L.mats[r.n(4)], s.L.roof[r.n(2)], false, false);
            bool church = r.pct(45);
            if (church) {
                // the church: stone, an arched door, a spire
                Ramp st = matRamp(MAT_STONE, r);
                int cx0 = r.in(70, 110);
                for (int y = 30; y < s.pave; y++) for (int x = cx0; x < cx0 + 40; x++) p.set(x, y, st.at(0.55f - (x - cx0) * 0.005f + ((y % 5 == 4 || (x + (y / 5) * 4) % 8 == 0) ? -0.15f : 0), x, y), 2);
                for (int y = 4; y < 30; y++) { int w = (y - 4) / 3; p.hline(cx0 + 8 - w, cx0 + 8 + w, y, st.at(0.5f, cx0, y), 2); }
                for (int y = 20; y < 30; y++) p.hline(cx0 + 2, cx0 + 14, y, st.at(0.6f, cx0, y), 2);
                for (int y = 60; y < s.pave; y++) for (int x = cx0 + 22; x < cx0 + 32; x++) { int dx = x - (cx0 + 27); if (y > 65 || dx * dx + (y - 65) * (y - 65) <= 25) p.set(x, y, 0x3A2418, 2); }
                for (int k = 0; k < 2; k++) for (int y = 40; y < 54; y++) for (int x = 0; x < 4; x++) { int wx = cx0 + 4 + k * 26 + x; int dx = x - 1; if (y > 42 || dx * dx + (y - 42) * (y - 42) <= 4) p.set(wx, y, s.sky == SKY_NIGHT ? LITWIN[2] : 0x4A3A6A, 2); }
            }
            // the ground: grass, a gravel path
            Ramp grass = {{0x1E3A1A, 0x2E5224, 0x426A2E, 0x5A843A, 0x7AA050}};
            for (int y = s.pave; y < p.h; y++)
                for (int x = 0; x < p.w; x++) {
                    Col cc = grass.at(0.5f + (h01(x, y / 2, 5) - 0.5f) * 0.5f, x, y);
                    if (y > 112 && y < 122) cc = mixc(0xA89878, 0x8A7A5A, h01(x, y, 2) * 0.6f);
                    if (s.snow) cc = mixc(0xE8EEF2, 0xC8D0DA, h01(x, y, 4) * 0.5f);
                    p.set(x, y, cc, 4);
                }
            // the wall, with the loose brick (or, in a park, railings in front of the hedge)
            if (r.pct(30)) railings(s, s.pave - 12, s.pave + 2);
            Ramp wall = matRamp(r.pct(50) ? MAT_BRICK : MAT_STONE, r);
            int wy = s.pave - 2, wh = 14;
            for (int y = wy; y < wy + wh; y++)
                for (int x = 0; x < p.w; x++) {
                    int course = (y - wy) / 3, off = (course % 2) * 3;
                    Col cc = wall.at(0.55f, x, y);
                    if ((y - wy) % 3 == 2 || (x + off) % 6 == 0) cc = wall[1];
                    p.set(x, y, cc, 2);
                }
            p.hline(0, p.w - 1, wy, wall[4], 2); p.hline(0, p.w - 1, wy + 1, wall[3], 2);
            int lb = r.in(60, 110), ly = wy + 6;
            p.rect(lb, ly, lb + 4, ly + 1, wall[0], 2); p.hline(lb, lb + 4, ly + 2, 0x0A0A0A, 2);
            for (int k = 0; k < 3; k++) tree(s, r.in(5, 170), wy - 1, r.in(44, 64));
            bench(p, r.pct(50) ? 20 : 130, 120);
            // the officer at the wall, crouched, as if tying a lace
            Look L = randomLook(s, false);
            L.carry = CARRY_NONE;
            figure(p, lb + 2, wy + wh + 4, L, POSE_CROUCH, r.pct(50));
            if (r.pct(60)) { Look L2 = randomLook(s, r.pct(40)); figure(p, r.in(10, 50), 121, L2, POSE_WALK, true, 1); }
            if (s.sky == SKY_NIGHT || s.sky == SKY_DUSK) lamp(s, r.in(140, 168), 118);
            break;
        }
        case SC_FLAT: {
            // a block of flats filling the frame
            int mat = (c == 0 || c == 7) ? MAT_PANEL : s.L.mats[r.n(4)];
            facade(s, -4, 120, 2, mat, ROOF_FLAT, false, false, true);
            facade(s, 122, 180, r.in(10, 30), s.L.mats[r.n(4)], s.L.roof[r.n(2)], r.pct(50), false);
            ground(s);
            // one window lit, on the third floor: the flat
            if (s.sky != SKY_NIGHT) {
                int wx = r.in(10, 90), wy = 40;
                for (int y = 0; y < 9; y++) for (int x = 0; x < 6; x++) if (p.who(wx + x, wy + y) == 2) {}
            }
            lamp(s, r.in(130, 160), s.kerb - 1);
            if (r.pct(70)) { Look L = randomLook(s, r.pct(40)); figure(p, r.in(40, 110), r.in(110, 112), L, POSE_WALK, r.pct(50)); }
            car(s, r.in(10, 90), s.kerb + 12, pk(r, {0xC8C0A8, 0x3A5A3A, 0x6A2A2A, 0x2A3A5A, 0xD0B040}), r.pct(50));
            break;
        }
        default: {
            // a street: a row of buildings, the pavement, the road
            row(s, -r.in(0, 20), scene == SC_MEET);
            ground(s);
            // street furniture
            int lx = r.in(10, 160);
            lamp(s, lx, s.kerb - 1);
            if (scene != SC_MEET && r.pct(40)) tree(s, (lx + 60) % 170 + 3, s.kerb - 1, r.in(36, 56));
            if (scene == SC_SIGNAL) {
                int bx = r.in(60, 110);
                postBox(s, bx, s.kerb - 2, true);
                if (r.pct(40)) phoneBox(s, bx + 14, s.kerb - 3);
                Look L = randomLook(s, r.pct(30));
                figure(p, bx - 12 + r.n(6), s.kerb - 4, L, POSE_WALK, false, 1);
            } else if (r.pct(35)) {
                int what = r.n(3);
                int px = r.in(110, 160);
                if (what == 0) postBox(s, px, s.kerb - 2, false);
                else if (what == 1) phoneBox(s, px, s.kerb - 3);
                else kiosk(s, px - 8, s.kerb - 2);
            }
            if (scene == SC_MEET) {
                // tables on the pavement; at one of them, the meeting
                int tx = r.in(60, 100);
                chair(p, tx - 7, s.kerb - 4, false);
                chair(p, tx + 7, s.kerb - 4, true);
                Look a = randomLook(s, false), b = randomLook(s, r.pct(30));
                a.carry = b.carry = CARRY_NONE;
                if (a.hat == HAT_FUR) a.hat = HAT_TRILBY;
                figure(p, tx - 6, s.kerb - 4, a, POSE_SIT, false);
                figure(p, tx + 6, s.kerb - 4, b, POSE_SIT, true);
                table(p, tx, s.kerb - 4);
                p.set(tx - 2, s.kerb - 14, 0xF0F0F0, 6); p.set(tx - 2, s.kerb - 15, 0xB08060, 6);
                p.set(tx + 2, s.kerb - 14, 0xF0F0F0, 6); p.set(tx + 2, s.kerb - 15, 0xB08060, 6);
                if (r.pct(50)) { table(p, tx + 30, s.kerb - 4); chair(p, tx + 37, s.kerb - 4, true); }
            }
            // the people on the pavement
            int n = scene == SC_ROUTE ? r.in(4, 6) : scene == SC_CANDID ? r.in(2, 4) : r.in(1, 3);
            if (scene == SC_ARREST) n = r.in(1, 2);
            std::vector<int> xs;
            for (int k = 0; k < n; k++) xs.push_back(r.in(4, 172));
            std::sort(xs.begin(), xs.end());
            for (int k = 0; k < n; k++) {
                Look L = randomLook(s, r.pct(40));
                int feet = s.pave + 5 + r.n(s.kerb - s.pave - 6);
                figure(p, xs[k], feet, L, r.pct(70) ? POSE_WALK : POSE_STAND, r.pct(50), k);
            }
            if (scene == SC_CANDID) {
                // the one the camera was pointed at, in the middle, near
                Look L = randomLook(s, r.pct(35));
                figure(p, r.in(80, 100), s.kerb - 2, L, r.pct(50) ? POSE_STAND : POSE_WALK, r.pct(50), 1);
            }
            if (scene == SC_WATCHERS) {
                // a parked car with two men sitting in it, and one at the corner with a newspaper
                car(s, r.in(20, 70), s.kerb + 9, pk(r, {0x3A3A40, 0x4A4A3A, 0x2A3442, 0x5A4A3A}), r.pct(50), 0, 2);
                Look L = randomLook(s, false);
                L.carry = CARRY_PAPER;
                if (L.hat == HAT_NONE) L.hat = HAT_TRILBY;
                figure(p, r.in(120, 150), s.kerb - 3, L, POSE_STAND, r.pct(30));
            } else if (scene == SC_ARREST) {
                // the police car, its light; two policemen with the man between them
                int px = r.in(70, 110);
                car(s, px, s.kerb + 9, s.L.police, false, 1);
                Look cop;
                cop.coat = rampOf(s.L.policeCoat); cop.legs = rampOf(mul(s.L.policeCoat, 0.8f)); cop.skin = SKIN_FAIR; cop.hair = HAIR_DKBROWN;
                cop.hat = s.L.policeHat == 1 ? HAT_HELMET : s.L.policeHat == 2 ? HAT_KEPI : HAT_PEAKED;
                cop.hatC = s.L.policeCoat; cop.band = c == 0 ? 0xB02020 : 0;
                Look man = randomLook(s, false);
                man.carry = CARRY_NONE; man.hat = HAT_NONE;
                int mx = r.in(30, 60);
                figure(p, mx - 7, s.kerb - 3, cop, POSE_STAND, false);
                figure(p, mx, s.kerb - 3, man, POSE_HELD, true);
                figure(p, mx + 7, s.kerb - 3, cop, POSE_STAND, true);
            } else if (scene == SC_ROUTE) {
                if (r.pct(55)) bus(s, r.in(-10, 90), s.kerb + 12, r.pct(50));
                else car(s, r.in(10, 120), s.kerb + 12, pk(r, {0xC8C0A8, 0x8A2A2A, 0x2A4A6A, 0xD0B040, 0x3A5A3A}), r.pct(50));
            } else if (r.pct(70)) {
                car(s, r.in(-10, 130), s.kerb + 12, pk(r, {0xC8C0A8, 0x8A2A2A, 0x2A4A6A, 0xD0B040, 0x3A5A3A, 0x1A1A1E, 0xE8E8E0}), r.pct(50));
            }
            if (scene == SC_MEET && r.pct(50)) car(s, r.in(-10, 130), s.kerb + 12, pk(r, {0xC8C0A8, 0x8A2A2A, 0x2A4A6A}), r.pct(50));
            break;
        }
    }
    finishStreet(s);
    eraGrade(p, era);
    return toImg(p, W, H);
}

// ============================================================================ people and rooms for the scenes played by hand
Img pixelWalker(const Walker& w, int era, int scale) {
    Rn r(w.seed * 2654435761u + 99);
    Look L;
    L.female = w.female;
    L.coat = rampOf(w.coat);
    L.legs = w.female ? rampOf(r.pct(50) ? 0xC8A088 : 0x4A3A3A) : rampOf(pk(r, {0x2A2A30, 0x3A3A42, 0x4A4034, 0x2E3442}));
    int sk = r.n(10);
    L.skin = city == 3 ? (sk < 7 ? SKIN_BROWN : SKIN_OLIVE) : (sk < 6 ? SKIN_FAIR : sk < 8 ? SKIN_RUDDY : SKIN_OLIVE);
    L.hair = pkr(r, {HAIR_BLACK, HAIR_DKBROWN, HAIR_BROWN, HAIR_BLOND, HAIR_GREY});
    int hat = w.hat;
    if (hat < 0) hat = w.female ? (r.pct(25) ? 3 : 0) : (r.pct(era == ERA_60S ? 50 : 20) ? 1 : 0);
    L.hat = hat == 1 ? HAT_TRILBY : hat == 2 ? HAT_CAP : hat == 3 ? HAT_SCARF : HAT_NONE;
    L.hatC = hat == 2 ? 0x6A5E4A : hat == 3 ? pk(r, {0xC84A3A, 0x3A6A9A, 0xE0C080}) : 0x2A2622;
    int carry = w.carry;
    if (carry < 0) carry = r.pct(25) ? 2 : 0;
    L.carry = carry == 1 ? CARRY_PAPER_ARM : carry == 2 ? CARRY_CASE : carry == 3 ? CARRY_PARCEL : carry == 4 ? CARRY_BAG : CARRY_NONE;
    L.longCoat = true;
    Pix sp(17, 32);
    figure(sp, 8, 30, L, w.pose == 1 ? POSE_WALK : POSE_STAND, false, w.phase);
    eraGrade(sp, era);
    return toImg(sp, 17 * scale, 32 * scale, true);
}

Img pixelBackdrop(int kind, uint32_t seed, int era, int w, int h) {
    int c = city >= 0 && city < 11 ? city : 1;
    Street s(seed * 747796405u + (uint32_t)kind + 1, era, c, w, h);
    Rn& r = s.r;
    Pix& p = s.p;
    s.sky = SKY_GREY;
    if (kind == BD_STREET) {
        // shop fronts along the top, the pavement, the kerb
        s.pave = (int)(h * 0.45f);
        s.kerb = h - 5;
        s.sky = r.pct(70) ? SKY_CLEAR : SKY_GREY;
        int x = -r.in(0, 20);
        while (x < w + 2) {
            int bw = r.in(36, 58);
            facade(s, x, x + bw - 1, s.pave - 60, s.L.mats[r.n(4)], ROOF_FLAT, true, r.pct(20));
            x += bw;
        }
        ground(s);
        for (int k = 0; k < w / 70 + 1; k++) lamp(s, r.in(10, w - 10), s.pave + 2);
    } else if (kind == BD_PARK) {
        // trees over a wall, a path in front; the loose brick in the middle
        s.pave = (int)(h * 0.52f);
        s.sky = r.pct(60) ? SKY_GREY : SKY_CLEAR;
        skyAndSkyline(s);
        int wallTop = (int)(h * 0.42f);
        for (int k = 0; k < w / 22 + 2; k++) tree(s, r.in(-4, w + 4), wallTop + 2, r.in(h / 2, h * 3 / 4));
        Ramp grass = {{0x1E3A1A, 0x2E5224, 0x426A2E, 0x5A843A, 0x7AA050}};
        for (int y = s.pave; y < h; y++)
            for (int x = 0; x < w; x++) {
                Col cc = mixc(0xA89878, 0x8A7A5A, h01(x, y, 2) * 0.6f);
                if (y < s.pave + 3 || y > h - 4) cc = grass.at(0.5f + (h01(x, y / 2, 5) - 0.5f) * 0.5f, x, y);
                p.set(x, y, cc, 4);
            }
        Ramp wall = matRamp(MAT_STONE, r);
        for (int y = wallTop; y < s.pave; y++)
            for (int x = 0; x < w; x++) {
                int course = (y - wallTop) / 3, off = (course % 2) * 4;
                Col cc = wall.at(0.55f, x, y);
                if ((y - wallTop) % 3 == 2 || (x + off) % 8 == 0) cc = wall[1];
                p.set(x, y, cc, 2);
            }
        p.hline(0, w - 1, wallTop, wall[4], 2);
        int bx = w / 2, by = (int)(h * 0.46f);
        p.rect(bx - 3, by, bx + 3, by + 2, 0x2A241E, 2);
        p.hline(bx - 3, bx + 3, by, wall[3], 2);
        bench(p, r.pct(50) ? w / 5 : w * 3 / 4, s.pave + 2);
    } else {
        // a salon: panelled walls, tall windows with the night in them, a chandelier, the carpet
        Ramp panel = {{0x2A1C14, 0x3E2A1E, 0x553A28, 0x6E4E36, 0x8A6848}};
        Ramp damask = rampOf(pk(r, {0x6A2A2A, 0x2E4A3A, 0x5A4A2A}));
        int carpet = (int)(h * 0.70f), dado = (int)(h * 0.55f);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                Col cc;
                if (y < dado) cc = ((x / 3 + y / 3) % 4 == 0 && (x + y) % 2 == 0) ? damask[3] : damask.at(0.45f - (float)y / h * 0.2f, x, y);
                else if (y < carpet) cc = ((x % 24) == 0 || y == dado || y == dado + 1) ? panel[1] : panel.at(0.5f - (y - dado) * 0.02f, x, y);
                else {
                    cc = (y == carpet + 1 || y == h - 2 || ((x + y) % 6 == 0 && (x - y + 600) % 6 == 0)) ? 0xA07A3A : mixc(0x5A2A22, 0x4A221C, (float)((x / 2 + y) % 2));
                }
                p.set(x, y, cc, 1);
            }
        // the windows, with curtains
        int nwin = std::max(3, w / 55);
        for (int k = 0; k < nwin; k++) {
            int x0 = (int)((k + 0.5f) * w / nwin) - 6, y0 = 5, y1 = dado - 4;
            for (int y = y0; y <= y1; y++) for (int x = x0; x < x0 + 12; x++) {
                bool fr = x == x0 || x == x0 + 11 || y == y0 || y == y1 || x == x0 + 6 || (y - y0) % 7 == 0;
                p.set(x, y, fr ? 0xC8A050 : mixc(0x1A2440, 0x2A3A60, (float)(y - y0) / (y1 - y0)), 1);
            }
            if (r.pct(70)) p.set(x0 + 3, y0 + 3, 0xE8E0C0, 1);       // a star, or a lit window across the street
            Ramp cur = rampOf(0x8A2222);
            for (int y = y0 - 2; y <= y1 + 2; y++) for (int q = 0; q < 3; q++) {
                p.set(x0 - 3 + q, y, cur.at((q == 1 ? 0.7f : 0.35f) - (y > y1 - 4 ? 0.1f : 0), q, y), 1);
                p.set(x0 + 12 + q, y, cur.at((q == 1 ? 0.6f : 0.3f), q, y), 1);
            }
            p.hline(x0 - 4, x0 + 15, y0 - 3, 0xC8A050, 1);
        }
        // a portrait in a gilt frame between two windows, and the chandelier
        if (nwin >= 2) {
            int px0 = (int)(1.0f * w / nwin) - 5;
            p.rect(px0, 10, px0 + 9, 22, 0xC8A050, 1);
            p.rect(px0 + 1, 11, px0 + 8, 21, 0x3A2A1E, 1);
            p.ball(px0 + 4.5f, 15, 2, 2.5f, SKIN_FAIR, 1);
            p.rect(px0 + 2, 18, px0 + 7, 21, 0x1E1E24, 1);
        }
        int chx = w / 2;
        p.vline(chx, 0, 4, 0xC8A050, 1);
        for (int k = -6; k <= 6; k++) { int y = 6 + std::abs(k) / 3; p.set(chx + k, y, 0xC8A050, 1); if (k % 2 == 0) { p.lit(chx + k, y - 1, 0xFFF0B0, 1); } }
        for (int k = -3; k <= 3; k++) if (k % 2) p.lit(chx + k, 9, 0xFFE8A0, 1);
        p.set(chx, 10, 0xE8C060, 1);
        // its light on the walls
        for (int y = 0; y < dado; y++)
            for (int x = chx - 40; x <= chx + 40; x++) {
                if (!p.in(x, y) || p.glow[(size_t)y * w + x]) continue;
                float d = std::sqrt((float)((x - chx) * (x - chx)) + (float)(y - 7) * (y - 7) * 2.f) / 40.f;
                if (d > 1) continue;
                float a = std::floor((1 - d) * 3 + bay(x, y)) / 3 * 0.25f;
                p.c[(size_t)y * w + x] = mixc(p.c[(size_t)y * w + x], 0xFFD890, a);
            }
        // a buffet table at one end
        int tx = r.pct(50) ? 4 : w - 40;
        p.rect(tx, carpet - 6, tx + 34, carpet + 2, 0xEEEAE0, 1);
        p.hline(tx, tx + 34, carpet + 3, 0xB8B0A0, 1);
        for (int k = 0; k < 6; k++) { p.set(tx + 3 + k * 5, carpet - 7, 0xD8E0E8, 1); p.set(tx + 3 + k * 5, carpet - 8, 0xC8A050, 1); }
        eraGrade(p, era);
        return toImg(p, w * 4, h * 4);
    }
    finishStreet(s);
    eraGrade(p, era);
    return toImg(p, w * 4, h * 4);
}

}  // namespace art
