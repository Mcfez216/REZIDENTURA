// mapdata.h - the real world map: pieces of land (a country, a few merged, or one cut in two along a historical
// line) as triangles for filling and rings for borders. Generated into mapdata.cpp by tools/make_map.py.
#pragma once

namespace gs { namespace geo {

struct Piece {
    const char* id;          // "GER", "GDR"... or "_n" for land outside the game
    const char* name;        // the modern countries it is made of
    float lx, ly;            // where its name goes (map units: 0..MAP_W across, 0..MAP_H down)
    float area, mainArea;    // all of it, and its largest part
    int v0, nv;              // vertices in VX (pairs, quantised to 0..65535 of MAP_W and MAP_H)
    int i0, ni;              // triangle indices in IDX (into VX, absolute)
    int r0, nr;              // rings in RINGS (pairs: first vertex, count)
    int playable;
};
extern const float MAP_W, MAP_H;
extern const int NPIECES;
extern const Piece PIECES[];
extern const unsigned short VX[];
extern const unsigned int IDX[];
extern const int RINGS[];
extern const char* const ADJ[];       // pairs of neighbouring pieces, ending with nullptr

}}  // namespace gs::geo
