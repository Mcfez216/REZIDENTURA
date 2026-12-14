// art.h - pictures made by the program itself: file photographs, covert street photographs, and the
// textures of paper, wood and worn ink. Everything is drawn from a seed, so the same person always
// has the same face. No photograph of any real person is used for a character. Street photographs of the
// period, from public archives, are loaded from the photos folder when it is there (see fromPhoto).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

/** An image in memory: RGBA, one byte each, packed as ImGui and DirectX expect (0xAABBGGRR). */
struct Img {
    int w = 0, h = 0;
    std::vector<uint32_t> px;
};

namespace art {

/** How pictures are drawn: as pixel art (the default) or as old grainy prints. Change it, then forget
 *  the textures made so far, so that they are drawn again. */
enum Style { STYLE_PIXEL, STYLE_PHOTO };
extern int style;
/** The city of the posting (a theatre number), for the look of its streets; -1 for any. */
extern int city;

enum Era { ERA_60S, ERA_70S, ERA_80S };

/** What a person looks like. Filled in from the game's data; the seed decides everything else. */
struct Face {
    uint32_t seed = 1;
    bool female = false;
    int age = 40;
    float skin = 0.74f;          // grey value of the skin in a black-and-white print
    bool uniform = false;        // a Soviet officer's file photograph, in uniform
    int era = ERA_60S;
};

/** A head-and-shoulders file photograph (3:4). */
Img portrait(const Face& f, int w, int h);

enum Scene { SC_MEET, SC_DROP, SC_SIGNAL, SC_ROUTE, SC_CANDID, SC_WATCHERS, SC_ARREST, SC_FLAT };
/** A covert photograph taken from a car or a window: grainy, long lens, somebody in the way. */
Img street(uint32_t seed, int scene, int era, int w, int h);

/** A real photograph from a JPEG file, made to match the rest: grey, cropped to W x H at a place the seed
 *  chooses, with the grain, tint and vignette of the era. Empty (w == 0) if the file cannot be read. */
Img fromPhoto(const std::vector<uint8_t>& jpeg, uint32_t seed, int era, int w, int h, float zoom = 1.0f);
/** A photograph of a thing on the desk (a camera, a cassette, banknotes): the whole of it, centred, in black and white. */
Img fromObject(const std::vector<uint8_t>& jpeg, uint32_t seed, int w, int h);

/** Tileable textures. */
Img paperGrain(int size, uint32_t seed);   // brown fibres and specks, mostly transparent
Img wood(int size, uint32_t seed);         // the desk
Img wear(int size, uint32_t seed);         // white specks: laid over a stamp, they read as missing ink

/** The pixel-art versions, which portrait() and street() call when style is STYLE_PIXEL. */
Img pixelPortrait(const Face& f, int w, int h);
Img pixelStreet(uint32_t seed, int scene, int era, int w, int h);

/** One passer-by for the scenes played by hand, standing on the bottom of a 17 x 32 pixel sprite
 *  (scaled up `scale` times), facing right, on a transparent ground. hat: -1 chosen from the seed, 0 none,
 *  1 trilby, 2 flat cap, 3 headscarf; carry: -1 chosen, 0 nothing, 1 a newspaper under the arm, 2 a
 *  briefcase, 3 a parcel, 4 a handbag; pose 0 standing, 1 walking (phase 0 or 1, the step). */
struct Walker { uint32_t seed = 1; uint32_t coat = 0x4A4A50; bool female = false; int hat = -1, carry = -1, pose = 1, phase = 0; };
Img pixelWalker(const Walker& w, int era, int scale);
/** Wide backgrounds for the scenes played by hand, w x h pixels (made four times larger): shop fronts over a
 *  pavement, a park wall with its loose brick in the middle, an embassy's reception room. */
enum { BD_STREET, BD_PARK, BD_SALON };
Img pixelBackdrop(int kind, uint32_t seed, int era, int w, int h);

/** For the test tools. */
bool saveRaw(const Img& im, const std::string& path);

}  // namespace art
