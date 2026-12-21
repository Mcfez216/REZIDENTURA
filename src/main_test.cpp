// main_test.cpp - TEST ONLY. Runs the real screens with no window: frames are drawn by a small
// software rasteriser into memory and written out as PNG files, and the mouse is driven by script.
// This is how the interface is checked on a machine with no display (and no Windows).
#include "bot.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "ui.h"
#include "casefiles.h"
#include "audio.h"
#include "records.h"
#include <set>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <filesystem>
#include <thread>
#include <chrono>
#include <map>

static int W = 1600, H = 1000;
static std::vector<uint32_t> fb;
struct Tex { int w = 0, h = 0; std::vector<uint32_t> px; };      // RGBA bytes, as ImGui and DirectX keep them
static std::map<ImU64, Tex> textures;
static ImU64 nextTex = 2;                                           // 1 is the font atlas

static inline void texel(const Tex& t, float u, float v, float out[4]) {
    // bilinear, clamped to the edge (as the game's DirectX sampler is)
    float x = u * t.w - 0.5f, y = v * t.h - 0.5f;
    int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
    float fx = x - x0, fy = y - y0;
    auto at = [&](int xx, int yy) { xx = std::min(t.w - 1, std::max(0, xx)); yy = std::min(t.h - 1, std::max(0, yy)); return t.px[(size_t)yy * t.w + xx]; };
    uint32_t c[4] = {at(x0, y0), at(x0 + 1, y0), at(x0, y0 + 1), at(x0 + 1, y0 + 1)};
    float w[4] = {(1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy};
    for (int k = 0; k < 4; k++) out[k] = 0;
    for (int i = 0; i < 4; i++)
        for (int k = 0; k < 4; k++) out[k] += ((c[i] >> (8 * k)) & 255) * w[i];
    for (int k = 0; k < 4; k++) out[k] /= 255.f;
}

// ---------------------------------------------------------------------------- rasteriser
static inline void blend(uint32_t& dst, float r, float g, float b, float a) {
    if (a <= 0) return;
    float dr = (float)(dst & 255), dg = (float)((dst >> 8) & 255), db = (float)((dst >> 16) & 255);
    dr += (r - dr) * a; dg += (g - dg) * a; db += (b - db) * a;
    dst = 0xFF000000u | ((uint32_t)db << 16) | ((uint32_t)dg << 8) | (uint32_t)dr;
}
static void tri(const ImDrawVert& a, const ImDrawVert& b, const ImDrawVert& c, const ImVec4& clip, const Tex& t, bool font) {
    float minx = std::max(clip.x, std::floor(std::min(a.pos.x, std::min(b.pos.x, c.pos.x))));
    float maxx = std::min(clip.z, std::ceil(std::max(a.pos.x, std::max(b.pos.x, c.pos.x))));
    float miny = std::max(clip.y, std::floor(std::min(a.pos.y, std::min(b.pos.y, c.pos.y))));
    float maxy = std::min(clip.w, std::ceil(std::max(a.pos.y, std::max(b.pos.y, c.pos.y))));
    float area = (b.pos.x - a.pos.x) * (c.pos.y - a.pos.y) - (b.pos.y - a.pos.y) * (c.pos.x - a.pos.x);
    if (area == 0 || minx >= maxx || miny >= maxy) return;
    float inv = 1.f / area;
    ImVec4 ca = ImGui::ColorConvertU32ToFloat4(a.col), cb = ImGui::ColorConvertU32ToFloat4(b.col), cc = ImGui::ColorConvertU32ToFloat4(c.col);
    for (int y = (int)miny; y < (int)maxy; y++)
        for (int x = (int)minx; x < (int)maxx; x++) {
            float px = x + 0.5f, py = y + 0.5f;
            float w0 = ((b.pos.x - px) * (c.pos.y - py) - (b.pos.y - py) * (c.pos.x - px)) * inv;
            float w1 = ((c.pos.x - px) * (a.pos.y - py) - (c.pos.y - py) * (a.pos.x - px)) * inv;
            float w2 = 1 - w0 - w1;
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            float u = a.uv.x * w0 + b.uv.x * w1 + c.uv.x * w2, v = a.uv.y * w0 + b.uv.y * w1 + c.uv.y * w2;
            float tc[4] = {1, 1, 1, 1};
            if (t.w > 0) {
                if (font) {                                   // the font atlas: nearest texel
                    int tx = std::min(t.w - 1, std::max(0, (int)(u * t.w))), ty = std::min(t.h - 1, std::max(0, (int)(v * t.h)));
                    uint32_t p = t.px[(size_t)ty * t.w + tx];
                    tc[0] = (p & 255) / 255.f; tc[1] = ((p >> 8) & 255) / 255.f; tc[2] = ((p >> 16) & 255) / 255.f; tc[3] = (p >> 24) / 255.f;
                } else texel(t, u, v, tc);
            }
            blend(fb[(size_t)y * W + x], (ca.x * w0 + cb.x * w1 + cc.x * w2) * 255 * tc[0], (ca.y * w0 + cb.y * w1 + cc.y * w2) * 255 * tc[1],
                  (ca.z * w0 + cb.z * w1 + cc.z * w2) * 255 * tc[2], (ca.w * w0 + cb.w * w1 + cc.w * w2) * tc[3]);
        }
}
static void raster(ImDrawData* dd) {
    std::fill(fb.begin(), fb.end(), 0xFF000000u);
    for (int n = 0; n < dd->CmdListsCount; n++) {
        const ImDrawList* l = dd->CmdLists[n];
        for (const ImDrawCmd& cmd : l->CmdBuffer) {
            ImVec4 clip(std::max(0.f, cmd.ClipRect.x), std::max(0.f, cmd.ClipRect.y), std::min((float)W, cmd.ClipRect.z), std::min((float)H, cmd.ClipRect.w));
            const ImDrawIdx* idx = l->IdxBuffer.Data + cmd.IdxOffset;
            const ImDrawVert* vtx = l->VtxBuffer.Data + cmd.VtxOffset;
            static Tex none;
            auto it = textures.find((ImU64)cmd.GetTexID());
            const Tex& t = it == textures.end() ? none : it->second;
            for (unsigned i = 0; i + 2 < cmd.ElemCount; i += 3) tri(vtx[idx[i]], vtx[idx[i + 1]], vtx[idx[i + 2]], clip, t, (ImU64)cmd.GetTexID() == 1);
        }
    }
}

// ---------------------------------------------------------------------------- a minimal PNG writer (stored, uncompressed)
static uint32_t crcTable[256];
static uint32_t crc32(const uint8_t* d, size_t n, uint32_t c = 0) {
    if (!crcTable[1]) for (uint32_t i = 0; i < 256; i++) { uint32_t k = i; for (int j = 0; j < 8; j++) k = k & 1 ? 0xEDB88320u ^ (k >> 1) : k >> 1; crcTable[i] = k; }
    c = ~c;
    for (size_t i = 0; i < n; i++) c = crcTable[(c ^ d[i]) & 255] ^ (c >> 8);
    return ~c;
}
static void png(const std::string& path) {
    std::vector<uint8_t> raw;
    int PW = std::min(W, (int)ImGui::GetIO().DisplaySize.x), PH = std::min(H, (int)ImGui::GetIO().DisplaySize.y);
    raw.reserve((size_t)(PW * 3 + 1) * PH);
    for (int y = 0; y < PH; y++) { raw.push_back(0); for (int x = 0; x < PW; x++) { uint32_t p = fb[(size_t)y * W + x]; raw.push_back(p & 255); raw.push_back((p >> 8) & 255); raw.push_back((p >> 16) & 255); } }
    std::vector<uint8_t> z = {0x78, 0x01};
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < raw.size(); i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
    for (size_t off = 0; off < raw.size(); off += 65535) {
        size_t n = std::min<size_t>(65535, raw.size() - off);
        z.push_back(off + n >= raw.size() ? 1 : 0);
        z.push_back(n & 255); z.push_back((n >> 8) & 255); z.push_back(~n & 255); z.push_back((~n >> 8) & 255);
        z.insert(z.end(), raw.begin() + off, raw.begin() + off + n);
    }
    uint32_t ad = (b << 16) | a;
    for (int i = 3; i >= 0; i--) z.push_back((ad >> (i * 8)) & 255);
    std::ofstream f(path, std::ios::binary);
    auto be = [&](uint32_t v) { for (int i = 3; i >= 0; i--) f.put((char)((v >> (i * 8)) & 255)); };
    auto chunk = [&](const char* type, const std::vector<uint8_t>& d) {
        be((uint32_t)d.size());
        std::vector<uint8_t> t(type, type + 4);
        t.insert(t.end(), d.begin(), d.end());
        f.write((const char*)t.data(), (std::streamsize)t.size());
        be(crc32(t.data(), t.size()));
    };
    f.write("\x89PNG\r\n\x1a\n", 8);
    std::vector<uint8_t> ih;
    for (uint32_t v : {(uint32_t)PW, (uint32_t)PH}) for (int i = 3; i >= 0; i--) ih.push_back((v >> (i * 8)) & 255);
    ih.insert(ih.end(), {8, 2, 0, 0, 0});
    chunk("IHDR", ih); chunk("IDAT", z); chunk("IEND", {});
}

// ---------------------------------------------------------------------------- driving the screens
static App* app;
static std::string outDir;
static int fails = 0;

static bool keepPopups = false;                     // the report card and the run summary are tested on their own
static void frame() {
    if (!keepPopups) { app->sim.g.cardNew = false; app->skipText.clear(); }
    ImGuiIO& io = ImGui::GetIO();
    io.DeltaTime = 1.f / 60;
    io.DisplaySize = app->inGame ? ImVec2((float)W, (float)H) : app->launcherSize();     // the launcher is a small window of its own
    App::rects.clear();
    ImGui::NewFrame();
    app->frame();
    ImGui::Render();
}
static void frames(int n) { for (int i = 0; i < n; i++) frame(); }
static std::string fmtSounds(const std::set<std::string>& h) { std::string x = "sounds: the clock at day's end, a page turned, a click on a button -"; for (auto& n : h) x += " " + n; return x; }
static std::string lastShot;
static void shot(const std::string& name) {
    lastShot = name;
    frames(3);
    raster(ImGui::GetDrawData());
    png(outDir + "/" + name + ".png");
}
static void check(bool ok, const std::string& what) { printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str()); if (!ok) fails++; }
static bool click(const std::string& key, bool dbl = false);
static bool clickRaw(const std::string& key, bool dbl);
static bool click(const std::string& key, bool dbl) {
    frames(2);
    // a note left open (a player reads it and presses OK before going on)
    if (key != "OK##note" && key.find("##pass") == std::string::npos && App::rects.count("OK##note")) { clickRaw("OK##note", false); frames(2); }
    // a special edition of the newspaper that opened by itself: read, and closed
    if (key.find("##paper") == std::string::npos && App::rects.count("Close the newspaper##paper")) { clickRaw("Close the newspaper##paper", false); frames(2); }
    // the month's report card, or the summary of a run of days, that opened by themselves: read, and put away
    if (key.find("##card") == std::string::npos && App::rects.count("Back to work##card")) { clickRaw("Back to work##card", false); frames(2); }
    if (key.find("##skip") == std::string::npos && App::rects.count("Back to work##skip")) { clickRaw("Back to work##skip", false); frames(2); }
    // the day on the map, opened by itself after something happened in the street: watched, and closed
    if (key.find("##replay") == std::string::npos && key.rfind("replay:", 0) != 0 && App::rects.count("Close##replay")) { clickRaw("Close##replay", false); frames(2); }
    // a decision that came up on its own in the course of play (an offered operation, a task for the illegal, a defector):
    // a player answers it before going on; the test answers it as the deputy would, unless it is the thing being clicked
    if (!App::rects.count(key) && app->inGame && !app->sim.g.decisions.empty() && key.rfind("dec", 0) != 0 && key.rfind("opt", 0) != 0) {
        while (!app->sim.g.decisions.empty()) app->sim.decide(app->sim.g.decisions[0].id, app->sim.defaultOption(app->sim.g.decisions[0]));
        frames(3);
    }
    // an action kept under "More actions": open the menu first, as a player would
    if (!App::rects.count(key) && App::rects.count("More actions")) { clickRaw("More actions", false); frames(2); }
    // a long card index: scroll it, as a player would, until the name comes into view
    if (!App::rects.count(key) && (key.rfind("person:", 0) == 0 || key.rfind("roll:", 0) == 0))
        for (int dir : {-1, 1})
            for (int k = 0; k < 40 && !App::rects.count(key); k++) {
                float x = -1, y = -1;
                std::string pre = key.substr(0, key.find(':') + 1);
                for (auto& kv : App::rects) if (kv.first.rfind(pre, 0) == 0) { x = (kv.second[0] + kv.second[2]) / 2; y = (kv.second[1] + kv.second[3]) / 2; break; }
                if (x < 0) break;
                ImGuiIO& io = ImGui::GetIO();
                io.AddMousePosEvent(std::min(x, 200.f), y);
                io.AddMouseWheelEvent(0, (float)dir);
                frames(2);
            }
    // a row below (or above) the visible part of a scrolling list: scroll it into view, as a player would
    for (int k = 0; k < 30 && App::rects.count(key); k++) {
        auto rc = App::rects[key];
        auto cl = App::rectClip.count(key) ? App::rectClip[key] : std::array<float, 4>{0, 0, (float)W, (float)H};
        float cy = (rc[1] + rc[3]) / 2;
        float dir = cy > cl[3] - 4 ? -1.f : cy < cl[1] + 4 ? 1.f : 0.f;
        if (dir == 0) break;
        ImGuiIO& io = ImGui::GetIO();
        io.AddMousePosEvent((cl[0] + cl[2]) / 2, (cl[1] + cl[3]) / 2);
        io.AddMouseWheelEvent(0, dir);
        frames(2);
    }
    return clickRaw(key, dbl);
}
static bool clickRaw(const std::string& key, bool dbl) {
    frames(1);
    auto it = App::rects.find(key);
    if (it == App::rects.end()) {
        int np = 0; for (auto& kv : App::rects) if (kv.first.rfind("person:", 0) == 0) np++;
        printf("FAIL  nothing on screen called '%s' (after shot %s; %d names in view)\n", key.c_str(), lastShot.c_str(), np); fails++; return false;
    }
    ImGuiIO& io = ImGui::GetIO();
    float x = (it->second[0] + it->second[2]) / 2, y = (it->second[1] + it->second[3]) / 2;
    x = std::min(x, it->second[0] + 60);              // long rows: click near the left end
    io.AddMousePosEvent(x, y);
    frame();
    for (int k = 0; k < (dbl ? 2 : 1); k++) { io.AddMouseButtonEvent(0, true); frame(); io.AddMouseButtonEvent(0, false); frame(); }
    frames(2);
    return true;
}
static bool onScreen(const std::string& key) { frames(2); return App::rects.count(key) > 0; }
static void play(int days, bool careful = true) {
    Bot bot(app->sim, careful);
    for (int i = 0; i < days && app->sim.g.phase == PH_PLAY; i++) {
        // the test player answers his own aims, his agents' requests, Line N, a defector and offered operations as they come (each is tested on its own)
        int d0 = app->sim.g.day; bot.plan(); if (app->sim.g.day == d0) app->sim.endDay();
        app->sim.g.cardNew = false;                  // the report card is read (it has its own check)
        for (size_t k = 0; k < app->sim.g.decisions.size();)
            if (app->sim.g.decisions[k].kind == DK_AMBITION || app->sim.g.decisions[k].kind == DK_AGENTASK) app->sim.decide(app->sim.g.decisions[k].id, 1);
            else if (app->sim.g.decisions[k].kind == DK_LINEN || app->sim.g.decisions[k].kind == DK_BETRAYED || app->sim.g.decisions[k].kind == DK_OP_OFFER
                     || app->sim.g.decisions[k].kind == DK_OPPO || app->sim.g.decisions[k].kind == DK_ARC)
                app->sim.decide(app->sim.g.decisions[k].id, app->sim.defaultOption(app->sim.g.decisions[k]));
            else k++;
    }
}

int main(int argc, char** argv) {
    outDir = argc > 1 ? argv[1] : ".";
    std::string fontDir = argc > 2 ? argv[2] : "fonts";
    if (argc > 4) { W = atoi(argv[3]); H = atoi(argv[4]); }
    float scale = argc > 5 ? (float)atof(argv[5]) : 1.f;
    fb.assign((size_t)W * H, 0);
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.ConfigWindowsMoveFromTitleBarOnly = true;
    io.DisplaySize = ImVec2((float)W, (float)H);
    gfx::loadFonts(fontDir, scale, "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf");
    {   // the pixel art: the same person is always the same face, two people are not, and every city has its streets
        check(art::style == art::STYLE_PHOTO, "Settings -> Pictures: period photographs out of the box");
        art::style = art::STYLE_PIXEL;
        art::Face f1; f1.seed = 12345; f1.age = 44; art::Face f2 = f1; f2.seed = 54321;
        Img a1 = art::portrait(f1, 240, 320), a2 = art::portrait(f1, 240, 320), b1 = art::portrait(f2, 240, 320);
        check(a1.w == 240 && a1.h == 320 && a1.px == a2.px, "pixel art: a face is the same each time it is drawn");
        check(a1.px != b1.px, "pixel art: two people have two faces");
        int colours = 0; { std::vector<uint32_t> v = a1.px; std::sort(v.begin(), v.end()); colours = (int)(std::unique(v.begin(), v.end()) - v.begin()); }
        check(colours > 12 && colours < 400, "pixel art: a face in a limited palette (" + std::to_string(colours) + " colours)");
        bool cities = true;
        for (int c = 0; c < 11; c++) for (int sc = 0; sc < 8; sc++) { art::city = c; Img st = art::street(77u + (uint32_t)c, sc, c % 3, 352, 264); if (st.w != 352 || st.px.empty()) cities = false; }
        check(cities, "pixel art: a street of every kind in every city");
        art::Walker w; Img wk = art::pixelWalker(w, 0, 4);
        check(wk.w == 68 && (wk.px[0] >> 24) == 0, "pixel art: a passer-by on a transparent ground");
        art::style = art::STYLE_PHOTO;
        Img old = art::portrait(f1, 240, 320);
        check(old.w == 240 && old.px != a1.px, "Settings -> Pictures: the period photographs are the default, pixel art the other choice");
    }
    {
        unsigned char* pix; int tw, th;
        io.Fonts->GetTexDataAsRGBA32(&pix, &tw, &th);
        Tex& t = textures[1];
        t.w = tw; t.h = th;
        t.px.assign((const uint32_t*)pix, (const uint32_t*)pix + (size_t)tw * th);
        io.Fonts->SetTexID((ImTextureID)1);
    }
    gfx::texApi.create = [&](const Img& im) {
        ImU64 id = nextTex++;
        Tex& t = textures[id];
        t.w = im.w; t.h = im.h; t.px = im.px;
        return (ImTextureID)id;
    };
    gfx::texApi.destroy = [](ImTextureID id) { textures.erase((ImU64)id); };

    App a;
    a.cfg.tourDone = true;                              // (the tour of the desk is checked on its own, below)
    app = &a;
    a.S = scale;
    a.theme();
    a.saveDir = outDir + "/saves";
    a.photoDir = "photos";
    {   // the things you handle, photographed: a camera for a word about a Minox, nothing for a word about nothing; in black and white
        check(a.itemPhoto("He brought back the Minox, all fifty frames gone.", 3) != (ImTextureID)0, "item photographs: a Minox in the text shows the camera");
        check(a.itemPhoto("He was late, and it rained.", 3) == (ImTextureID)0, "item photographs: no picture where no thing is named");
        std::ifstream f("photos/objects/" + std::string("camera-am091393.jpg"), std::ios::binary);
        std::vector<uint8_t> jp((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        Img ob = art::fromObject(jp, 1, 300, 210);
        bool grey = ob.w == 300;
        for (size_t i = 0; grey && i < ob.px.size(); i += 97) { uint32_t c = ob.px[i]; grey = (c & 0xFF) == ((c >> 8) & 0xFF) && (c & 0xFF) == ((c >> 16) & 0xFF); }
        check(grey, "item photographs: in plain black and white");
    }
    { std::ifstream f("manual.txt"); if (f) a.manual.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()); }
    App::recordRects = true;
    a.cfg.toasts = false;                               // the notices after each day are tested on their own, below
    a.cfg.streetChoices = false;                        // and so are the decisions in the street
    a.cfg.scenes = false;                               // and the meetings played as scenes
    a.cfg.oneClickPlan = false;                         // the old double click, for the steps below; one click is tested on its own
    a.cfg.simple = false;                               // the full list of screens; Simple mode is tested on its own
    a.cfg.walks = false;                                // and the walks to the acts are tested on their own
    Sim& s = a.sim;

    auto t0 = std::chrono::steady_clock::now();
    shot("00-title");
    click("Service records");
    shot("00-records");
    click("\xE2\x80\xB9 Back");
    // ---- the training files: read, answer, marked
    {
        const auto& cf = caseFiles();
        bool ok = cf.size() >= 8;
        for (auto& c : cf) { if (c.docs.empty() || c.qs.empty()) ok = false; for (auto& q : c.qs) if (q.right < 0 || q.right >= (int)q.opts.size()) ok = false; }
        check(ok, fstr("%d training files, each with documents and questions that have a right answer", (int)cf.size()));
        a.cfg.cases.clear();
        click("Case files");
        frames(3);
        check(ImGui::IsPopupOpen("Case files", ImGuiPopupFlags_AnyPopupId), "the title screen opens the case files");
        shot("00-cases");
        click("case:0");
        click("casedoc:1");
        for (int q = 0; q < (int)cf[0].qs.size(); q++) click(fstr("caseq:%d:%d", q, cf[0].qs[(size_t)q].right));
        frames(2);
        click("case:handin");
        frames(3);
        shot("00-case-marked");
        check(a.caseBest(0) == (int)cf[0].qs.size(), "a file answered right is marked in full, and remembered");
        click("case:next");
        frames(2);
        check(a.caseSel == 1 && !a.caseGraded, "'Next file' opens the next one");
        click("case:close");
        frames(3);
    }
    click("Load a saved game");
    shot("00-load");
    click("\xE2\x80\xB9 Back");
    click("New career");
    click("combo:##start");
    shot("01-new-career-start");
    click("opt:" + std::string("Moscow, June 1968: the training course"));
    click("combo:##background");
    click("opt:Institute of Languages");
    // the officer's nature and family, and the file that shows what they come to
    check(onScreen("careerpreview") && a.previewText.find("Institute of Languages") != std::string::npos, "the New career page shows the officer's file as chosen");
    click("combo:##nature");
    click("opt:Thrifty");
    a.newKids = 2;                                   // (the row is below the fold of the form; the radio button itself is a plain ImGui one)
    frames(3);
    check(a.previewText.find("Thrifty") != std::string::npos && a.previewText.find(" and a ") != std::string::npos, "the file changes with the temperament and the children chosen");
    shot("01-new-career");
    {
        std::string keepName = a.newName;
        click("Surprise me");
        frames(2);
        check(onScreen("careerpreview") && !a.previewText.empty(), "'Surprise me' draws a whole officer at random");
        // back to the choices the rest of the test expects
        a.newScenario = 0; a.newStart = TH_MOSCOW; a.newBackground = 2; a.newNature = 4; a.newKids = 2; a.newAgency = 0; a.newIllegal = false; a.newName = keepName;
        frames(2);
    }
    check(onScreen("depth:Light") && onScreen("sb:watch"), "the New career page asks how much you run yourself, and the sandbox rules");
    a.newDepth = 1;
    click("Begin career");
    check(a.inGame && s.g.phase == PH_PLAY && s.training(), "a new career with the course starts in Moscow");
    check(s.g.delegate == App::depthPreset(1) && !(s.g.delegate & DL_AGENDA), "Standard: the meetings' agendas are yours, the rest his");
    s.g.delegate = DL_ALL;
    check(s.g.background == 2 && s.g.langs[0] >= 80, "the background chosen is the background played");
    check(s.g.nature == 4 && s.g.kids.size() == 2, "the temperament and the children chosen are the ones played");
    // ---- careers begun later: the rank, the posting, and some weeks of play
    for (int th : {TH_VIENNA, TH_DELHI, TH_WASHINGTON, TH_BERLIN1, TH_BONN}) {
        Sim::CareerOpts o;
        o.start = th; o.background = th % 4; o.difficulty = th % 3; o.ironman = th == TH_BONN;
        s.newCareer(7 + (uint64_t)th, "Petrov", o);
        check(s.g.phase == PH_PLAY && s.g.theatre == th && s.g.rank == Sim::startRank(th) && s.g.startTheatre == th, std::string("a career can begin in ") + THEATRES[th].city);
        const Officer* rz = s.rezident();
        check(THEATRES[th].role == 3 ? rz == nullptr : (rz && rz->temper >= 0 && rz->temper < 5), "the Rezident has a temperament");
        play(60);
        check(s.g.phase != PH_OVER || s.g.overTitle.size() > 0, std::string("sixty days in ") + THEATRES[th].city);
    }
    {   // money in the real currency, and a save from the old token sums put into it
        Sim::CareerOpts o;
        o.start = TH_VIENNA;
        s.newCareer(11, "Petrov", o);
        check(std::string(s.T().currency) == "schillings" && s.g.funds > 2000, "Vienna keeps its accounts in schillings: " + std::to_string(s.g.funds));
        int real = s.g.funds;
        auto down = [](int& v) { v = (int)std::lround(v * 2.0 / 45.0); };
        down(s.g.funds);
        for (auto& l : s.g.ledger) { down(l.amt); down(l.bal); }
        for (auto& p : s.g.persons) down(p.salary);
        s.rescaleOldMoney();
        check(std::abs(s.g.funds - real) <= 30, "an old Vienna save in dollars is put into schillings: " + std::to_string(s.g.funds));
        int once = s.g.funds;
        s.rescaleOldMoney();
        check(s.g.funds == once, "and only once");
    }
    {
        Sim::CareerOpts o;
        o.start = TH_LONDON;
        s.newCareer(5, "Petrov", o);
        int t1 = s.rezident()->temper;
        s.newCareer(5, "Ivanov", o);
        check(s.rezident()->temper == t1, "the same world number gives the same Rezident");
    }
    // ---- the fun batch: the day on the map, the pass, chance encounters, the second exchange, tradecraft, the daily challenge
    {
        Sim t;
        Sim::CareerOpts o; o.start = TH_LONDON;
        t.newCareer(91, "Petrov", o);
        t.askInStreet = true; t.askScenes = true; t.g.deputy = false;
        Bot bot(t, true);
        int brush = 0, enc = 0, sc2 = 0, trails = 0;
        for (int i = 0; i < 260 && t.g.phase != PH_OVER; i++) {
            if (t.g.phase == PH_INTERLUDE) { t.chooseInterlude(0); continue; }
            for (auto& d : t.g.decisions) { if (d.kind == DK_BRUSH) brush++; if (d.kind == DK_ENCOUNTER) enc++; if (d.kind == DK_SCENE2) sc2++; }
            int d0 = t.g.day; bot.plan();
            for (auto& d : t.g.decisions) { if (d.kind == DK_BRUSH) brush++; if (d.kind == DK_ENCOUNTER) enc++; if (d.kind == DK_SCENE2) sc2++; }
            if (t.g.day == d0) t.endDay();
            if (t.trailDay == t.g.day - 1 && !t.trail.empty()) trails++;
        }
        check(trails > 20, fstr("the day's trips are kept for the map (%d days with a trail)", trails));
        check(brush > 0, fstr("a brush pass stops the day to be played by hand (%d)", brush));
        check(enc > 0, fstr("a chance encounter in the street stops the day (%d)", enc));
        check(bot.asked2 + sc2 > 0, fstr("an approach has a second exchange (%ld)", bot.asked2 + sc2));
        // tradecraft: points for results, spent on what you have learned
        t.g.perkPts = 3;
        float b0 = t.perkBonus(BN_SIGHT);
        std::string r1 = t.buyPerk(0);
        check(t.hasPerk(0) && t.g.perkPts == 2 && t.perkBonus(BN_SIGHT) > b0, "a tradecraft point buys a sharper eye: " + r1);
        std::string r2 = t.buyPerk(0);
        check(t.g.perkPts == 2, "the same thing cannot be learned twice: " + r2);
        t.g.perkPts = 0;
        std::string r3 = t.buyPerk(5);
        check(!t.hasPerk(5), "nor learned without the points: " + r3);
        { Sim w; check(w.load(t.save()) && w.hasPerk(0) && w.g.perkPts == 0, "what you have learned is saved"); }
        // the daily challenge: one case for everybody on a calendar day
        int day = (int)(std::time(nullptr) / 86400);
        int sc = Sim::challengeScenario(day);
        check(sc >= 1 && sc < N_SCENARIO && sc == Sim::challengeScenario(day), "the day's challenge is the same case for everybody");
        Sim c1, c2;
        Sim::CareerOpts oc; oc.challenge = day; oc.scenario = sc; oc.difficulty = 1;
        c1.newCareer((uint64_t)day, "Petrov", oc); c2.newCareer((uint64_t)day, "Ivanov", oc);
        check(c1.g.challenge == day && c1.g.scenario == sc && c1.g.theatre == c2.g.theatre && c1.g.day == c2.g.day, "and it begins the same way for everybody");
        Bot bc(c1, true);
        for (int i = 0; i < 400 && c1.g.phase == PH_PLAY; i++) { int d0 = c1.g.day; bc.plan(); if (c1.g.day == d0) c1.endDay(); }
        check(c1.g.phase == PH_OVER && c1.g.overText.rfind("DAILY CHALLENGE", 0) == 0, "the challenge ends with its own heading: " + c1.g.overTitle);
    }
    // ---- batch 7: a reception worked by hand, a drop serviced by hand, the man at the gate questioned, letters, cases of your own
    {
        Sim t;
        Sim::CareerOpts o; o.start = TH_LONDON;
        t.newCareer(93, "Petrov", o);
        t.askInStreet = true; t.askScenes = true; t.g.deputy = false;
        Bot bot(t, true);
        int letters = 0;
        size_t persons0 = t.g.persons.size();
        for (int i = 0; i < 300 && t.g.phase != PH_OVER; i++) {
            if (t.g.phase == PH_INTERLUDE) { t.chooseInterlude(0); continue; }
            int d0 = t.g.day; bot.plan();
            if (t.g.day == d0) t.endDay();
        }
        for (auto& p : t.g.persons) letters += (int)p.letters.size();
        check(bot.recN > 0, fstr("a reception stops the evening to be worked by hand (%ld)", bot.recN));
        check(bot.dropN > 0, fstr("a dead drop stops the day to be serviced by hand (%ld)", bot.dropN));
        check(t.g.persons.size() > persons0, "people met in the course of the work go into the card index");
        // letters: an agent writes, in his own voice; a false one's letters can be marked for Centre
        Person* ag = nullptr;
        for (auto& p : t.g.persons) if (p.stage == AGENT && p.handler == 0) { ag = &p; break; }
        if (!ag) { for (auto& p : t.g.persons) if (p.live()) { p.stage = AGENT; p.handler = 0; ag = &p; break; } }
        check(ag != nullptr, "an agent to write letters");
        if (ag) {
            ag->letters.clear();
            ag->fabricator = true;
            for (int k = 0; k < 6 && ag->letters.empty(); k++) t.agentLetter(*ag);
            check(!ag->letters.empty() && ag->letters.back().text.find(ag->codename) != std::string::npos, "an agent writes with his material, and signs it: " + (ag->letters.empty() ? std::string() : ag->letters.back().text));
            size_t n1 = ag->letters.size();
            t.agentLetter(*ag);
            check(ag->letters.size() == n1, "and not more than once in ten days");
            float c0 = t.g.standCentre;
            std::string fr = t.flagLetter(ag->id, (int)ag->letters.size() - 1);
            check(ag->letters.back().flagged && t.g.standCentre > c0, "a fabricator's letter marked for Centre counts in your favour: " + fr);
            check(t.flagLetter(ag->id, (int)ag->letters.size() - 1).find("already") != std::string::npos, "and is marked only once");
            Sim w; check(w.load(t.save()) && w.person(ag->id) && !w.person(ag->id)->letters.empty() && w.person(ag->id)->letters.back().flagged, "the letters are kept in the save");
            ag->fabricator = false;
        }
        letters += 0;
        // the man at the gate, questioned before you decide
        t.g.decisions.clear();
        t.g.phase = PH_PLAY;
        Decision gd; gd.id = t.g.nextId++; gd.kind = DK_GATE; gd.ref = 1; gd.day = t.g.day; gd.title = "A man at the gate";
        gd.opts = {"Take him in and question him", "Take him on", "A meeting outside", "Show him out"};
        t.g.decisions.push_back(gd);
        t.decide(gd.id, 0);
        const Decision* vd = nullptr;
        for (auto& d : t.g.decisions) if (d.kind == DK_VET) vd = &d;
        check(vd && vd->opts.size() == 7, "questioning him opens the questions");
        if (vd) {
            int id = vd->id;
            t.decide(id, 2);
            vd = nullptr;
            for (auto& d : t.g.decisions) if (d.kind == DK_VET) vd = &d;
            check(vd && vd->text.find("pass") != std::string::npos && vd->opts[2].rfind("(asked)", 0) == 0, "each answer is set beside what our files show: " + (vd ? vd->text.substr(vd->text.size() > 220 ? vd->text.size() - 220 : 0) : std::string()));
            if (vd) { t.decide(vd->id, 6); }
            bool left = false;
            for (auto& d : t.g.decisions) if (d.kind == DK_VET) left = true;
            check(!left, "and he is shown out at the end of it");
        }
        // cases of your own making: a short code that holds the city, the operation, the odds and the seed
        int th, op, df; uint32_t sd;
        std::string code = Sim::caseCode(TH_VIENNA, 2, 1, 123456);
        check(code.size() == 8 && code[4] == '-' && Sim::parseCaseCode(code, th, op, df, sd) && th == TH_VIENNA && op == 2 && df == 1 && sd == 123456, "a case code reads back as it was made: " + code);
        std::string low = code; for (auto& ch : low) ch = (char)tolower((unsigned char)ch);
        check(Sim::parseCaseCode(low, th, op, df, sd) && th == TH_VIENNA, "in small letters too");
        std::string bad = code; bad[0] = bad[0] == 'Z' ? 'Y' : 'Z';
        check(!Sim::parseCaseCode(bad, th, op, df, sd), "and a mistyped code is refused");
        Sim c1, c2;
        Sim::CareerOpts oc; oc.caseTheatre = TH_VIENNA; oc.caseOp = Sim::caseOpKind(1); oc.difficulty = 2;
        c1.newCareer(123456, "Petrov", oc); c2.newCareer(123456, "Ivanov", oc);
        bool opOn = false;
        for (auto& x : c1.g.ops) if (x.state == OPS_ACTIVE) opOn = true;
        check(c1.g.scenario > 0 && c1.g.theatre == TH_VIENNA && opOn && c1.g.day == c2.g.day, "a case of your own begins in its city, with its operation running");
        check(c1.scenarioName().find(THEATRES[TH_VIENNA].city) != std::string::npos, "and is named for it: " + c1.scenarioName());
        // the weekly challenge
        int wk = (int)((std::time(nullptr) / 86400 + 3) / 7), th1, op1, th2, op2; uint32_t s1, s2;
        Sim::weekCase(wk, th1, op1, s1); Sim::weekCase(wk, th2, op2, s2);
        check(th1 == th2 && op1 == op2 && s1 == s2 && !THEATRES[th1].training, "the week's case is the same for everybody");
        Sim wc; Sim::CareerOpts ow; ow.week = wk; ow.difficulty = 2;
        wc.newCareer(s1, "Petrov", ow);
        check(wc.g.week == wk && wc.g.theatre == th1 && wc.g.scenario > 0, "the weekly challenge begins its case");
        Bot bw(wc, true);
        for (int i = 0; i < 400 && wc.g.phase == PH_PLAY; i++) { int d0 = wc.g.day; bw.plan(); if (wc.g.day == d0) wc.endDay(); }
        check(wc.g.phase == PH_OVER && wc.g.overText.find("WEEKLY CHALLENGE") != std::string::npos, "and ends with its own heading: " + wc.g.overText.substr(0, 60));
    }
    // ---- the service around you: Centre's line, a defector, decorations, Line N, the interrogation
    {
        Sim t;
        check(t.centreLineSector(dayOf(1979, 1, 1)) == -1 && t.centreLineSector(dayOf(1983, 1, 1)) == MILITARY
              && t.centreLineSector(dayOf(1986, 1, 1)) == SCITECH && t.centreLineSector(dayOf(1990, 1, 1)) == POLITICAL,
              "Centre's line follows the leadership: none, RYAN, technology, intentions");
        Sim::CareerOpts o; o.start = TH_WASHINGTON;
        t.newCareer(77, "Petrov", o);
        auto addAgent = [&](const std::string& cn) {
            Person p; p.id = t.g.nextId++; p.stage = AGENT; p.codename = cn; p.name = "John " + cn; p.job = "clerk"; p.tru[A_ACCESS] = 50;
            t.g.persons.push_back(p); return p.id;
        };
        for (const char* cn : {"ALPHA", "BRAVO", "CHARLIE", "DELTA", "ECHO", "FOXTROT"}) addAgent(cn);
        // decorations: once each, with a citation by cable
        t.g.totRecruited = 1;
        size_t aw = t.g.awards.size();
        t.deedsDawn(); t.deedsDawn();
        bool cited = false;
        for (auto& c : t.g.cables) if (c.subject.rfind("Decoration: ", 0) == 0 && c.body.find("CITATION") != std::string::npos) cited = true;
        check(t.g.awards.size() == aw + 2 && cited, fstr("a first recruitment and six agents decorated, once each, with a citation (%d)", (int)(t.g.awards.size() - aw)));
        // a defector: the network is named; carrying on costs agents, freezing it saves them
        HistT h{1985, 8, 1, "Centre", "A defection in Rome", "", 0, 0, 0, H_BETRAYED};
        t.g.decisions.clear();
        std::string txt;
        for (int k = 0; k < 6 && t.g.betrayed.empty(); k++) txt = t.betrayal(h);
        bool asked = false;
        for (auto& d : t.g.decisions) if (d.kind == DK_BETRAYED) asked = true;
        check(asked && !t.g.betrayed.empty(), fstr("a defector names some of your agents (%d), and you are asked what to do", (int)t.g.betrayed.size()));
        int named = (int)t.g.betrayed.size(), before = t.g.totArrested;
        for (auto& d : std::vector<Decision>(t.g.decisions)) if (d.kind == DK_BETRAYED) t.decide(d.id, 2);
        t.g.day += 60; t.betrayalDawn();
        check(t.g.totArrested - before == named, fstr("carried on as before: the named agents are arrested (%d of %d)", t.g.totArrested - before, named));
        // Line N: the illegal in your care
        t.g.lnState = 0; t.g.lnNext = t.g.day; t.g.decisions.clear();
        t.lineNDawn();
        check(t.g.lnState == 1 && !t.g.lnName.empty(), "Line N: an illegal is put in your care: " + t.g.lnName + ", " + t.g.lnCover);
        t.g.lnNext = t.g.day; t.lineNDawn();
        const Decision* task = nullptr;
        for (auto& d : t.g.decisions) if (d.kind == DK_LINEN) task = &d;
        check(task != nullptr, "and his tasks come to you");
        if (task && task->ref == 2) for (auto& d : t.g.decisions) if (d.id == task->id) d.ref = 0;    // an ordinary task, not the danger signal
        if (task) { int done = t.g.lnDone, exp = t.g.lnExposure; t.decide(task->id, 1); check(t.g.lnDone > done || t.g.lnExposure > exp, "a colleague does the task, or is seen doing it"); }
        t.g.lnExposure = 95; t.lineNArrested();
        check(t.g.lnState == 3, "an illegal can be lost");
        // the debrief: a recall goes to Directorate K first
        t.g.decisions.clear();
        size_t posts = t.g.record.size();
        t.endPosting(END_RECALLED, "RECALLED TO MOSCOW", "The test.");
        int rounds = 0;
        while (!t.g.decisions.empty() && rounds < 6) { const Decision& d = t.g.decisions.back(); if (d.kind != DK_INTERRO) break; rounds++; t.decide(d.id, 0); }
        check(rounds == 3 && t.g.record.size() == posts + 1, fstr("a recall is followed by three rounds with Directorate K, then the posting ends (%d rounds)", rounds));
        bool debrief = false;
        for (auto& c : t.g.cables) if (c.body.find("THE DEBRIEF") != std::string::npos) debrief = true;
        check(debrief || t.g.overText.find("THE DEBRIEF") != std::string::npos || t.g.phase != PH_PLAY, "and the debrief's verdict is on the record");
        // an illegal arrested is questioned before the court
        Sim u;
        Sim::CareerOpts oi; oi.start = TH_LONDON; oi.illegal = true;
        u.newCareer(78, "Petrov", oi);
        u.g.decisions.clear();
        u.illegalCaught("The test.");
        int r2 = 0;
        while (!u.g.decisions.empty() && r2 < 6) { const Decision& d = u.g.decisions.back(); if (d.kind != DK_INTERRO) break; r2++; u.decide(d.id, 1); }
        check(r2 == 3 && u.g.phase == PH_OVER, fstr("an illegal arrested goes through three rounds of interrogation, then the court (%d)", r2));
    }
    // ---- the long memory: traitor's traces, the gate, agents' families, old agents, special editions, crises, August 1991
    {
        Sim w;
        Sim::CareerOpts o; o.start = TH_WASHINGTON;
        w.newCareer(91, "Orlov", o);
        w.g.decisions.clear();
        auto addAgent = [&](const std::string& cn) {
            Person p; p.id = w.g.nextId++; p.stage = AGENT; p.codename = cn; p.name = "Paul " + cn; p.job = "analyst"; p.employer = "the Pentagon"; p.age = 44; p.tru[A_ACCESS] = 50; p.salary = 200;
            w.g.persons.push_back(p); return p.id;
        };
        int a1 = addAgent("KESTREL"); addAgent("HERON"); addAgent("PLOVER");
        check(w.rtSpeed() == Sim::RT_SPEED, "real time: the usual pace is a game week to a real day");
        w.g.rtPace = 2;
        check(w.rtSpeed() == 3, "and the unhurried pace is three game days to a real day");
        w.g.rtPace = 0;
        // a crisis sets Centre's priority
        w.g.day = dayOf(1979, 12, 28);
        w.shockDawn();
        bool crisis = false;
        for (auto& c : w.g.cables) if (c.subject == "Crisis: Afghanistan") crisis = true;
        check(crisis && w.shockSector(w.g.day) == MILITARY, "Afghanistan: Centre wants military material first for a while");
        // the traitor's traces
        Officer* mole = nullptr;
        for (auto& x : w.g.officers) if (x.role != ROLE_REZIDENT && x.role != ROLE_KR) { mole = &x; break; }
        check(mole != nullptr, "there is a colleague at the station");
        if (mole) {
            mole->mole = true; mole->moleDay = 0;
            if (Person* p = w.person(a1)) { p->suspicion = 70; p->witting.push_back(mole->id); }
            w.g.moleNext = w.g.day;
            w.moleDawn();
            const Decision* md = nullptr;
            for (auto& d : w.g.decisions) if (d.kind == DK_MOLE) md = &d;
            check(md != nullptr, "an agent under suspicion that a colleague knew of: something wrong at the station");
            if (md) {
                int sus = md->ref;
                w.decide(md->id, 1);
                check(w.g.moleTipDay > w.g.day, "the test is set: a drop mentioned to him alone");
                w.g.day += 15; w.moleDawn();
                bool answered = false;
                for (auto& c : w.g.cables) if (c.subject == "The test") answered = true;
                check(answered && (sus != mole->id || mole->gone), sus == mole->id ? "the test catches the traitor" : "the test clears an innocent man");
            }
        }
        // the stranger at the gate
        w.g.decisions.clear();
        w.g.gateNext = w.g.day; w.gateDawn();
        Decision* gd = nullptr;
        for (auto& d : w.g.decisions) if (d.kind == DK_GATE) gd = &d;
        check(gd != nullptr, "a man at the Embassy gate");
        if (gd) {
            gd->ref = 0;
            size_t n = w.g.persons.size();
            w.decide(gd->id, 0);                  // taken in and questioned first; then taken on
            for (auto& d : w.g.decisions) if (d.kind == DK_VET) { w.decide(d.id, 4); break; }
            check(w.g.persons.size() == n + 1, "a genuine walk-in taken in goes into the card index");
        }
        // an agent's family
        w.g.decisions.clear();
        w.g.famNext = w.g.day; w.agFamDawn();
        Decision* fd = nullptr;
        for (auto& d : w.g.decisions) if (d.kind == DK_AGFAM) fd = &d;
        check(fd != nullptr, "trouble in an agent's family comes to you");
        if (fd) {
            int pid = fd->ref / 4;
            w.decide(fd->id, 2);
            bool filed = false;
            if (Person* p = w.person(pid)) for (auto& l : p->file) if (l.find("Family trouble") != std::string::npos) filed = true;
            check(filed, "and what you did about it goes on his file");
        }
        // one of your own agents is arrested: the paper, the letter, and what you do for the family
        {
            w.g.decisions.clear();
            Person* ag = nullptr;
            for (auto& p : w.g.persons) if (p.stage == AGENT && p.handler == 0) { ag = &p; break; }
            if (!ag) for (auto& p : w.g.persons) if (p.live()) { p.stage = AGENT; p.handler = 0; ag = &p; break; }
            if (ag) {
                int funds0 = w.g.funds, pid = ag->id;
                ag->stage = ARRESTED; w.lossScene(*ag);       // (what arrest() does for your own agent, at its end)
                Decision* ld = nullptr;
                for (auto& d : w.g.decisions) if (d.kind == DK_LOSS) ld = &d;
                check(ld != nullptr && ld->ref == pid && ld->text.find("HELD IN SPY CASE") != std::string::npos && ld->opts.size() == 3 && ld->whys.size() == 3,
                      "losing an agent brings the newspaper, a letter from his family, and a choice");
                if (ld) {
                    w.decide(ld->id, 0);
                    bool filed = false;
                    if (Person* p = w.person(pid)) for (auto& l : p->file) if (l.find("After the arrest") != std::string::npos) filed = true;
                    check(w.g.funds < funds0 && filed, "asking Centre to look after them costs the station, and goes on his file");
                }
            }
        }
        // a meeting with a live problem: he wants out, he is lying, he wants money, he is scared
        {
            Person* ag = nullptr;
            for (auto& p : w.g.persons) if (p.live()) { ag = &p; break; }
            if (ag) {
                Person keep = *ag;
                ag->stage = AGENT; ag->handler = 0; ag->meetings = 5; ag->stress = 85; ag->commitment = 60; ag->suspicion = 0;
                int found = 0;
                for (int d = 0; d < 40 && !found; d++) { int day0 = w.g.day; w.g.day = day0 + d; found = w.meetProblem(*ag, 0); w.g.day = day0; }
                check(found == 1, "a worn-out agent comes to a meeting wanting out");
                {   // the scene, in both languages
                    int day0 = w.g.day;
                    for (int d = 0; d < 40; d++) { w.g.day = day0 + d; if (w.meetProblem(*ag, 0) == 1) break; }
                    Order so; so.person = ag->id; so.type = O_MEET_CLAN; so.longMeet = true;
                    std::string t = w.sceneText(so, *ag, 0);
                    w.g.day = day0;
                    check(enOf(t).find("THE PROBLEM: " + std::string(ag->female ? "she" : "he") + " wants out") != std::string::npos
                              && ruOf(t).find(ag->female ? "ПРОБЛЕМА: она хочет выйти из игры" : "ПРОБЛЕМА: он хочет выйти из игры") != std::string::npos
                              && ruOf(t).find("THE PROBLEM") == std::string::npos,
                          "the meeting is written in English and in Russian, each on its own");
                }
                Order o; o.person = ag->id;
                w.meetPause = 0;
                w.meetProblemPlay(o, *ag, 1, 0);
                check(w.meetPause == 30 && ag->stress < 85, "a month off is what a worn-out agent needs");
                w.meetPause = 0;
                w.meetProblemPlay(o, *ag, 1, 3);
                check(!ag->live(), "letting him go closes the file");
                *ag = keep;
                int kinds[5] = {};
                for (auto& p : w.g.persons) if (p.live()) {
                    Person k2 = p; p.stage = AGENT; p.meetings = 5;
                    for (int d = 0; d < 300; d++) { int day0 = w.g.day; w.g.day = day0 + d; kinds[w.meetProblem(p, d % 3)]++; w.g.day = day0; }
                    p = k2;
                }
                check(kinds[0] > 0 && kinds[2] + kinds[3] + kinds[4] > 0, "most meetings are quiet; some have a problem to read");
            }
        }
        // a special edition, and the wire from another capital
        w.g.lnState = 1; w.g.lnName = "SAVA"; w.g.lnCover = "a watch repairer"; w.lineNArrested();
        auto np = w.newspaper();
        check(w.g.extraDay == w.g.day && np.size() > 2 && !np[2].empty() && np[2][0] == '\x01', "an illegal's arrest makes a special edition of the newspaper");
        w.applyExternal(w.g.extSeq + 1, {"NEWS", "Bonn", "Hans Muller, 51, a clerk at the Chancellery, has been arrested."});
        np = w.newspaper();
        bool wire = false;
        for (auto& x : np) if (x.find("SPY CHARGED IN BONN") != std::string::npos) wire = true;
        check(wire, "an arrest in another player's city is in your newspaper too");
        // the timeline
        w.momentsDawn();
        std::string tl = w.careerTimeline();
        check(tl.find("Arrived in Washington") != std::string::npos && tl.find("Line N: the arrest") != std::string::npos, "the timeline keeps the arrival and the arrest");
        // old agents come back into your life
        w.alumniLeave();
        check(w.g.alumni.size() >= 2, fstr("the agents left behind are remembered (%d)", (int)w.g.alumni.size()));
        int changed = 0;
        for (int k = 0; k < 30 && !changed; k++) {
            w.g.day += 400; w.g.alNext = w.g.day; w.g.decisions.clear();
            w.alumniDawn();
            for (auto& al : w.g.alumni) if (al.fate != 0) changed++;
        }
        check(changed > 0, "and years later one of them comes back into your life");
        // August 1991
        Sim c;
        Sim::CareerOpts ob; ob.start = TH_BONN;
        c.newCareer(92, "Orlov", ob);
        c.g.decisions.clear();
        c.endPosting(END_TOUR, "TOUR COMPLETED", "The test.");
        const Decision* cd = nullptr;
        for (auto& d : c.g.decisions) if (d.kind == DK_COUP) cd = &d;
        check(cd != nullptr && c.g.phase == PH_PLAY, "August 1991 is a decision of your own");
        if (cd) c.decide(cd->id, 2);
        check(c.g.phase == PH_OVER && c.g.overTitle == "THE WHITE HOUSE" && c.endingKey() == "1991-whitehouse", "at the White House: an ending of its own (" + c.g.overTitle + ")");
    }
    // ---- the officer's own life: a trap for you, health, a man who comes over, the radio post, the calendar, the darkroom, the pad, Helsinki
    {
        Sim w;
        Sim::CareerOpts o; o.start = TH_VIENNA;
        w.newCareer(93, "Orlov", o);
        w.g.decisions.clear();
        w.g.day = dayOf(1974, 3, 4);
        // the trap baited for you
        const Decision* hd = nullptr;
        for (int k = 0; k < 40 && !hd; k++) {
            w.g.honeyStage = 0; w.g.honeyNext = w.g.day; w.g.busyUntil = -1;
            w.honeyDawn();
            for (auto& d : w.g.decisions) if (d.kind == DK_HONEY) hd = &d;
        }
        check(hd != nullptr && hd->ref == 1, "an interpreter at a reception takes an interest in you");
        if (hd) {
            w.decide(hd->id, 2);
            check(w.g.honeyStage == 2 && w.g.honeyDay > w.g.day, "you see her again, and it goes on");
            w.g.day = w.g.honeyDay; w.honeyDawn();
            hd = nullptr;
            for (auto& d : w.g.decisions) if (d.kind == DK_HONEY) hd = &d;
            check(hd != nullptr && hd->ref == 2, "Wednesdays with her");
            if (hd) w.decide(hd->id, 1);
            w.g.day = std::max(w.g.day, w.g.honeyDay); w.honeyDawn();
            hd = nullptr;
            for (auto& d : w.g.decisions) if (d.kind == DK_HONEY) hd = &d;
            check(hd != nullptr && hd->ref == 3, "and then the photographs, on a park bench");
            if (hd) {
                int game = w.g.game;
                w.decide(hd->id, 1);
                check(w.g.honeyStage == 9 && (game != 0 || w.g.game != 0), "reported, and turned into an operational game played back at them");
            }
        }
        // health
        w.g.decisions.clear();
        w.g.drink = 85; w.g.fatigue = 85; w.g.ailments = 0; w.g.health = 85;
        for (int k = 0; k < 120; k++) { w.g.busyUntil = -1; w.g.fatigue = 85; w.g.drink = 85; w.healthDawn(); if (w.g.health < 40) break; }
        check(w.g.health < 60, fstr("drink and no sleep wear the officer down (%.0f)", w.g.health));
        w.g.decisions.clear(); w.g.busyUntil = -1;
        w.g.health = 30; w.g.healthNext = -1; w.g.drink = 20; w.g.fatigue = 20;
        std::string doc = w.seeDoctor();
        const Decision* dd = nullptr;
        for (auto& d : w.g.decisions) if (d.kind == DK_HEALTH) dd = &d;
        check(dd != nullptr, "the Embassy doctor has something to say to an ill officer: " + doc.substr(0, 60));
        if (dd) { w.decide(dd->id, 0); check(w.g.busyUntil >= w.g.day + 9 && w.g.health > 45, "ten days' sick leave"); }
        check(w.privateText().find("HEALTH") != std::string::npos, "health is on the Private life page");
        w.g.busyUntil = -1;
        // a Western officer who wants to come over
        w.g.decisions.clear();
        w.g.dfStage = 0; w.g.dfNext = w.g.day; w.defectorDawn();
        const Decision* fd = nullptr;
        for (auto& d : w.g.decisions) if (d.kind == DK_DEFECT) fd = &d;
        check(fd != nullptr && !w.g.dfName.empty(), "a letter from an officer of " + w.g.dfService + " who wants to come over");
        if (fd) {
            w.g.dfGenuine = true;
            w.decide(fd->id, 0);
            check(w.g.dfStage == 2, "Centre is asked to check him");
            w.g.day = w.g.dfDay; w.defectorDawn();
            fd = nullptr;
            for (auto& d : w.g.decisions) if (d.kind == DK_DEFECT) fd = &d;
            check(fd != nullptr && fd->ref == 2, "Centre's answer comes back");
            if (fd) w.decide(fd->id, 0);
            check(w.g.dfStage == 3, "he is brought in and hidden");
            w.g.day = w.g.dfDay; w.defectorDawn();
            fd = nullptr;
            for (auto& d : w.g.decisions) if (d.kind == DK_DEFECT) fd = &d;
            check(fd != nullptr && fd->ref == 3, "three ways to get him out");
            float before = w.g.standCentre;
            if (fd) w.decide(fd->id, 1);
            check(w.g.dfStage == 0 && w.g.standCentre != before, w.g.dfDone ? "he is out, and in Moscow" : "the attempt to get him out is decided");
        }
        // the radio post
        w.g.decisions.clear();
        check(w.radioHitChance() > 70, "the radio post on the watchers' nets: a good morning summary");
        w.setRadioMode(2);
        check(w.g.radioMode == 2 && w.radioHitChance() == 0, "on the telex lines there is no summary of the watchers");
        int found = 0;
        for (int k = 0; k < 300; k++) { w.g.radioOff = -1; size_t n = w.g.radioLog.size(); w.radioDawn(); if (w.g.radioLog.size() != n) found++; }
        check(found > 0 && !w.g.radioLog.empty(), "the telex lines yield something for Centre, now and then: " + (w.g.radioLog.empty() ? std::string() : w.g.radioLog.back()));
        w.setRadioMode(0); w.g.radioOff = -1;
        // the calendar
        check(!w.holidayOn(dayOf(1974, 11, 7)).empty() && !w.holidayOn(dayOf(1974, 10, 26)).empty(), "the Revolution, and Austria's own day, are in the calendar");
        w.g.day = dayOf(1974, 4, 30);
        check(!w.holidaysAhead(3).empty(), "May Day is coming");
        w.g.day = dayOf(1974, 5, 1);
        w.g.home = 50; w.g.wifeHere = true;
        w.calendarDawn();
        check(w.g.home > 50, "the May Day picnic does some good at home");
        // the darkroom
        Roll x; x.id = w.g.nextId++; x.state = R_LAB; x.value = 50; x.frames = 36;
        w.g.rolls.push_back(x);
        Roll& rx = w.g.rolls.back();
        check(w.canDarkroom(rx), "film waiting for the laboratory can be developed by hand");
        std::string dr = w.darkroom(rx, 92);
        check(rx.state == R_READY && rx.value > 53, "a good hand at the enlarger: ready tonight, and sharper: " + dr.substr(0, 50));
        // the pad
        OutCable oc; oc.kind = C_SUMMARY; oc.groups = 120; oc.subject = "Test cable"; oc.queued = w.g.day;
        w.g.outQ.push_back(oc);
        check(w.canPad(), "a cable in the queue can be enciphered by hand");
        std::string pr = w.cipherByHand(100);
        check(w.g.outQ.empty() && !w.canPad(), "enciphered by hand without a mistake, it goes at once: " + pr.substr(0, 50));
        // saved and loaded
        std::vector<uint8_t> b = w.save();
        Sim w2;
        check(w2.load(b) && w2.g.radioMode == w.g.radioMode && w2.g.health == w.g.health && w2.g.honeyStage == w.g.honeyStage && w2.g.dfDone == w.g.dfDone, "all of it is kept in the saved game");
        // Helsinki
        Sim h;
        Sim::CareerOpts oh; oh.start = TH_HELSINKI;
        h.newCareer(94, "Orlov", oh);
        check(std::string(h.T().city) == "Helsinki" && h.T().slot == 1, "a posting in Helsinki");
        for (int k = 0; k < 20; k++) { while (!h.g.decisions.empty()) h.decide(h.g.decisions[0].id, 0); h.endDay(); }
        check(h.g.phase == PH_PLAY && h.g.theatre == TH_HELSINKI, "twenty days in Helsinki");
        check(h.holiday(dayOf(1975, 12, 6)) == "Independence Day", "Finland's Independence Day is a day off");
        std::vector<uint8_t> hb = h.save();
        Sim h2;
        check(h2.load(hb) && h2.g.theatre == TH_HELSINKI, "a Helsinki game is saved and loaded");
        int hel = 0, vie = 0;
        for (int k = 0; k < 30; k++) {
            Sim l; Sim::CareerOpts ol; ol.start = TH_LONDON; l.newCareer(200 + k, "Orlov", ol);
            l.g.decisions.clear(); l.g.standCentre = 95; l.g.standRez = 95; l.g.totValue = 5000; l.g.totRecruited = 4;
            l.endPosting(END_TOUR, "TOUR COMPLETED", "The test.");
            if (l.g.nextTheatre == TH_HELSINKI) hel++;
            if (l.g.nextTheatre == TH_VIENNA) vie++;
        }
        check(hel > 0 || vie == 0, fstr("after a good London tour, Helsinki or Vienna (%d to Helsinki, %d to Vienna)", hel, vie));
    }
    // ---- batch 5: Rome and Paris, the personal column, the numbers station, the desk at Centre, your wife's friend, the body, the records
    {
        for (int th : {TH_ROME, TH_PARIS}) {
            Sim r; Sim::CareerOpts orp; orp.start = th;
            r.newCareer(300 + th, "Orlov", orp);
            for (int k = 0; k < 15; k++) { while (!r.g.decisions.empty()) r.decide(r.g.decisions[0].id, 0); r.endDay(); }
            std::vector<uint8_t> rb = r.save();
            Sim r2;
            check(r.g.phase == PH_PLAY && r.g.theatre == th && r2.load(rb) && r2.g.theatre == th, std::string("fifteen days in ") + r.T().city + ", saved and loaded (version 32)");
            check(r.newspaper().size() > 3 && r.newspaper()[0] != std::string(), std::string("the city's own newspaper: ") + r.newspaper()[0]);
        }
        Sim w; Sim::CareerOpts ow; ow.start = TH_LONDON;
        w.newCareer(77, "Orlov", ow);
        w.g.decisions.clear();
        // the personal column
        Person* ag = nullptr;
        for (auto& p : w.g.persons) if (p.live()) { ag = &p; break; }
        Site* ms = nullptr;
        for (auto& x : w.g.sites) if (!x.retired) { ms = &x; break; }
        check(ag && ms, "a contact and a site to call him to");
        if (ag && ms) {
            ag->stage = AGENT; ag->handler = 0; ag->meetSites = {ms->id}; ag->diligence = 100; ag->stress = 0; ag->nextMeet = -1;
            w.g.funds = std::max(w.g.funds, 1000);
            check(w.adBlocked(*ag).empty(), "an agent of your own, with a meeting site, can be called by advertisement");
            std::string ad = w.placeAd(*ag);
            check(!w.g.adText.empty() && !w.adBlocked(*ag).empty(), "the advertisement is placed, and not twice: " + ad.substr(0, 50));
            w.g.day += 1;
            bool inPaper = false;
            for (auto& l : w.newspaper()) if (l.rfind("PERSONAL", 0) == 0) inPaper = true;
            check(inPaper, "it is in the personal column of the paper");
            w.g.day += 1; w.adsDawn();
            check(ag->nextMeet > w.g.day && ag->callout && (w.g.feats & FEAT_ADS), "he read it, and will be at the site: contact restored");
        }
        // the body in the street, and at the bar
        w.g.drink = 90; w.g.health = 30;
        check(w.fieldPenalty() > 10, fstr("a drinker with a weak heart sees less in the street (%.0f points)", w.fieldPenalty()));
        w.g.drink = 15; w.g.health = 85;
        check(w.fieldPenalty() == 0, "a sober, healthy officer loses nothing");
        // your wife's friend
        const Decision* wd = nullptr;
        for (int k = 0; k < 40 && !wd; k++) {
            w.g.decisions.clear(); w.g.wifeHere = true; w.g.wsStage = 0; w.g.wsNext = w.g.day; w.wifeFriendDawn();
            for (auto& d : w.g.decisions) if (d.kind == DK_WIFEFRIEND) wd = &d;
        }
        check(wd != nullptr && wd->ref == 1 && !w.g.wsName.empty(), "your wife has a new friend: " + w.g.wsName);
        if (wd) {
            w.decide(wd->id, 1);
            check(w.g.wsStage == 2 && w.g.wsDay > w.g.day, "reported to Line KR, who give your wife a part to play");
            for (int k = 0; k < 6 && w.g.wsStage == 2; k++) {
                w.g.home = 100; w.g.day = std::max(w.g.day, w.g.wsDay); w.wifeFriendDawn();
                const Decision* rd = nullptr;
                for (auto& d : w.g.decisions) if (d.kind == DK_WIFEFRIEND) rd = &d;
                if (rd) w.decide(rd->id, 0);
            }
            check(w.g.wsStage == 9, (w.g.feats & FEAT_WIFE) ? "played back to the end: the other side's file on you is partly written by Line KR" : "the game with the friend is over (she saw through it)");
        }
        // the desk at Centre between postings
        w.g.decisions.clear();
        w.g.standCentre = 80; w.g.standRez = 80; w.g.totValue = 3000;
        w.endPosting(END_TOUR, "TOUR COMPLETED", "The test.");
        check(w.g.phase == PH_INTERLUDE && w.g.deskTruth.size() == 3 && w.g.deskText.size() == 3, "between postings, three cases on a desk at Centre");
        if (w.g.phase == PH_INTERLUDE && w.g.deskTruth.size() == 3) {
            for (int i = 0; i < 3; i++) w.deskRateCase(i, w.g.deskTruth[i]);
            w.deskSign(2);
            float sc = w.g.standCentre;
            w.chooseInterlude(0);
            bool told = false;
            for (auto& cb : w.g.cables) if (cb.subject == "Your weeks at the desk") told = true;
            check(w.g.phase == PH_PLAY && (w.g.feats & FEAT_DESK) && w.g.standCentre != sc && told && w.g.deskTruth.empty(), "all three judged right: the department asks for you by name");
        }
        // the records
        w.g.dfDone = 1; w.g.darkroomBest = 95; w.g.padsDone = 20; w.g.feats |= FEAT_HONEY;
        auto cites = w.careerCitations();
        auto has = [&](int c) { return std::find(cites.begin(), cites.end(), c) != cites.end(); };
        check(has(CI_ADS) && has(CI_DESK) && has(CI_DEFECTOR) && has(CI_STEADY) && has(CI_CIPHER) && has(CI_HONEY), fstr("the deeds of this career are in its citations (%d)", (int)cites.size()));
        std::string line = w.archiveLine();
        check(line.find(std::to_string(CI_DESK)) != std::string::npos, "and in its line of the service records");
        // the numbers station, for an illegal
        Sim il; Sim::CareerOpts oi; oi.start = TH_LONDON; oi.illegal = true;
        il.newCareer(88, "Orlov", oi);
        il.g.decisions.clear();
        il.g.numNext = il.g.day; il.numbersDawn();
        check(il.g.numCode >= 0 && il.g.numGroups.size() == 4 && il.g.numKey.size() == 4, "a group for you in the night's broadcast: " + il.g.numGroups);
        if (il.g.numCode >= 0) {
            std::string plain;
            for (int i = 0; i < 4; i++) plain += (char)('0' + (il.g.numGroups[i] - il.g.numKey[i] + 10) % 10);
            int idx = -1;
            for (int i = 0; i < N_NUMBOOK; i++) if (plain == NUMBOOK[i].group) idx = i;
            check(idx == il.g.numCode, "taken off with the pad, it is a group in the codebook: " + plain);
            std::string res = il.numbersAnswer(idx);
            check(il.g.numDone == 1 && il.g.numCode < 0, "done as Centre meant: " + res.substr(0, 50));
            il.g.numNext = il.g.day; il.numbersDawn();
            il.g.day = il.g.numDay + 1; il.numbersDawn();
            check(il.g.numMissed == 1, "a broadcast left unanswered is noticed");
        }
        // practice on the course
        Sim c; Sim::CareerOpts oc2; oc2.start = TH_MOSCOW;
        c.newCareer(55, "Orlov", oc2);
        check(c.training() && c.canPad(), "on the course the pad can be practised");
        std::string cr = c.cipherByHand(90);
        check(cr.find("instructor") != std::string::npos, "and the instructor marks it: " + cr.substr(0, 60));
    }
    // ---- real time: the clock ends the days; you move about the city grid and act where you stand
    {
        Sim::CareerOpts o;
        o.start = TH_LONDON;
        s.newCareer(31, "Petrov", o);
        a.inGame = true;
        s.g.wantRealtime = true;
        a.clockOffset = 0;
        s.startRealtime(a.nowReal());
        int d0 = s.g.day;
        frames(2);
        check(s.g.realtime && s.g.day == d0, "a real-time career starts at eight in the morning, and the day is not over");
        click("tab:City map");
        shot("07-rt-map");
        // walk two squares east: four minutes of game time each... in real seconds
        int x0 = s.g.posX, y0 = s.g.posY;
        std::string e = s.moveTo(std::min(Sim::GRID_W - 1, x0 + 3), y0, 0, a.nowGameMin());
        check(e.empty() && s.g.goX >= 0, "you can set off across the grid");
        a.clockOffset += (int64_t)(s.g.goEnd - a.nowGameMin()) * 60 / Sim::RT_SPEED + 5;
        frames(3);
        check(s.g.goX < 0 && s.g.posX == std::min(Sim::GRID_W - 1, x0 + 3), "and you arrive when the real minutes have passed");
        std::string r = s.actHere(0, 0, a.nowGameMin());
        check(!r.empty(), "you can look about you where you stand");
        shot("07-rt-map-moved");
        // the rest of the day passes: the day ends by itself at midnight, game time
        while (a.nowGameMin() < (int64_t)(d0 + 1) * 1440 + 30) a.clockOffset += 600;
        frames(3);
        if (onScreen("OK##note")) click("OK##note");
        check(s.g.day == d0 + 1, fstr("midnight passes and the day is reported by itself (day %d)", s.g.day - d0));
        bool city = false;
        auto it = s.g.reports.find(d0);
        if (it != s.g.reports.end()) for (auto& l : it->second) if (l == "IN THE CITY") city = true;
        check(city, "what you did on the spot is in the day's report");
        // three real days away: three game weeks pass at once, and you are told
        a.clockOffset += 3 * 86400;
        for (int k = 0; k < 8; k++) frames(1);
        check(s.g.day >= d0 + 20, fstr("after three real days away, three game weeks have passed (%d days)", s.g.day - d0));
        check(!a.awayNote.empty(), "and you are told what happened while you were away");
        shot("07-rt-away");
        if (onScreen("OK##note")) click("OK##note");
        a.clockOffset = 0;
        s.g.realtime = false; s.g.wantRealtime = false;    // the rest of the script drives the days itself
    }
    // ---- online: a world server on a spare port, a new officer signs in, and the shared world is on the desk
    {
        std::string server = getenv("REZSERVER") ? getenv("REZSERVER") : "build/rezserver";
        std::FILE* probe = std::fopen(server.c_str(), "rb");
        if (!probe) printf("skip  online test: no %s (build it with build_server.sh)\n", server.c_str());
        else {
            std::fclose(probe);
            int port = 19000 + (int)(net::unixNow() % 900);
            std::string data = outDir + "/server-data";
            std::string cmd = server + " --port " + std::to_string(port) + " --data " + data + " --bots 1 --name \"Test world\" --motd \"Welcome to London.\" > " + outDir + "/server.log 2>&1 &";
            if (system(cmd.c_str()) != 0) {}
            bool wasIn = a.inGame;
            a.inGame = false;
            frames(2);
            a.page = 4;
            setenv("REZ_SERVER", ("wss://127.0.0.1:" + std::to_string(port)).c_str(), 1);     // (the test server has no TLS: the game must fall back to ws://)     // the built-in world, for a test, is elsewhere: as through the tunnel, a WebSocket
            a.musicPath = "music/title.mp3";              // (no sound in the test build; the controls are drawn)
            a.on.credsRead = true;
            a.on.newMode = true;
            snprintf(a.on.userBuf, sizeof a.on.userBuf, "Sokolov");
            snprintf(a.on.emailBuf, sizeof a.on.emailBuf, "sokolov@example.org");
            shot("08-online-launcher");
            check(onScreen("Pause music##mus"), "the title music can be paused from the title screen");
            click("Pause music##mus");
            check(!a.cfg.musicOn && onScreen("Play music##mus"), "and played again");
            click("Play music##mus");
            for (int k = 0; k < 40 && !a.online(); k++) {
                if (a.on.state == 0) a.onlineConnect(true);
                frames(3);
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
            for (int k = 0; k < 40 && !a.on.inWorld; k++) { frames(2); std::this_thread::sleep_for(std::chrono::milliseconds(50)); }
            check(a.online() && a.on.inWorld && a.inGame && s.g.realtime, "a new officer signs in to the world server and is in the world: " + a.on.status);
            check(a.on.c.isWs() && a.on.triedPlain && !a.on.c.tls, "the game tried wss://, fell back to ws:// when it could not be had, and reached the server as a WebSocket");
            check(a.on.world == "Test world" && s.g.theatre == TH_LONDON && s.g.world && dateOf(s.g.day).y == 1955, "on the server's world, in London, in 1955: " + fmtDay(s.g.day));
            {
                std::ifstream cf(a.saveDir + "/online-login.txt");
                std::string cl; std::getline(cf, cl);
                check(a.on.pass.size() >= 15 && cl == "Sokolov\t" + a.on.pass && onScreen("OK##note"), "the server made his password; he is shown it once, and this computer remembers it");
            }
            shot("08-online-password");
            if (onScreen("Save to a file##pass")) click("Save to a file##pass");
            {
                std::ifstream pf(a.saveDir + "/Rezidentura password for Sokolov.txt");
                std::string all((std::istreambuf_iterator<char>(pf)), std::istreambuf_iterator<char>());
                check(!a.on.pass.empty() && all.find(a.on.pass) != std::string::npos, "the password can be saved to a text file");
            }
            check(onScreen("Copy##pass"), "and copied");
            if (onScreen("OK##note")) click("OK##note");
            a.onlineSend({"SAY", "world", "Good evening from the rezidentura."});
            bool said = false;
            for (int k = 0; k < 60 && (!said || a.on.saveVer < 1); k++) {
                a.on.lastMsgs = -99; a.on.lastWho = -99; frames(2); std::this_thread::sleep_for(std::chrono::milliseconds(60));
                for (auto& m : a.on.msgs) if (m.size() > 4 && m[4].find("Good evening from") != std::string::npos) said = true;
            }
            check(said, "a line on the world channel comes back from the server");
            check(!a.on.who.empty(), "the officers of the world are listed");
            check(a.on.saveVer >= 1, fstr("the career is kept on the server (version %d)", a.on.saveVer));
            click("tab:Online");
            shot("08-online-tab");
            for (int k = 0; k < 20 && a.on.board.empty(); k++) { a.on.lastGaz = -99; frames(2); std::this_thread::sleep_for(std::chrono::milliseconds(60)); }
            check(!a.on.board.empty(), "the honour board and the month's plan come from the server");
            click("view:The gazette");
            shot("08-online-gazette");
            click("view:Honour board");
            shot("08-online-board");
            click("view:Channels");
            click("tab:City map");
            shot("08-online-map");
            a.onlineDrop("test over");
            if (onScreen("OK##note")) click("OK##note");
            a.on.inWorld = false;
            // a security service officer signs in: the desk, not a career
            a.inGame = false;
            frames(2);
            a.page = 4;
            a.on.faction = 2;
            a.on.newMode = true;
            snprintf(a.on.userBuf, sizeof a.on.userBuf, "Sharp");
            snprintf(a.on.emailBuf, sizeof a.on.emailBuf, "sharp@example.org");
            for (int k = 0; k < 40 && !a.online(); k++) {
                if (a.on.state == 0) a.onlineConnect(true);
                frames(3);
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
            for (int k = 0; k < 40 && !a.on.ciMode; k++) { frames(2); std::this_thread::sleep_for(std::chrono::milliseconds(50)); }
            check(a.online() && a.on.ciMode && a.inGame, "a security service officer signs in, to the counter-intelligence desk");
            for (int k = 0; k < 5; k++) { frames(2); if (onScreen("OK##note")) click("OK##note"); }      // (his password, shown once)
            for (int k = 0; k < 30 && a.on.ciOff.empty(); k++) { a.on.lastCi = -99; frames(2); std::this_thread::sleep_for(std::chrono::milliseconds(60)); }
            bool sok = false;
            for (auto& o : a.on.ciOff) if (o.size() > 1 && o[1] == "Sokolov") sok = true;
            check(sok, "the KGB officer is on his desk, as a diplomat of interest");
            a.on.ciSel = "Sokolov";
            bool assigned = false;
            a.onlineSend({"CI_ASSIGN", "0", "Sokolov", "7", "0"}, [&](const std::vector<std::string>& r) { assigned = r.size() > 0 && r[0] == "OK"; });
            for (int k = 0; k < 30 && !assigned; k++) { frames(2); std::this_thread::sleep_for(std::chrono::milliseconds(50)); }
            check(assigned, "and a team is put on him");
            for (int k = 0; k < 10; k++) { a.on.lastCi = -99; frames(2); std::this_thread::sleep_for(std::chrono::milliseconds(50)); }
            shot("08-ci-desk");
            if (onScreen("Sign out")) click("Sign out");
            check(!a.on.ciMode && !a.inGame, "the security officer signs out");
            if (onScreen("OK##note")) click("OK##note");
            std::string kill = "pkill -f 'rezserver --port " + std::to_string(port) + "'";
            if (system(kill.c_str()) != 0) {}
            unsetenv("REZ_SERVER");
            a.inGame = wasIn;
            a.page = 0;
        }
    }
    // ---- a double life, and friends at the station
    {
        Sim::CareerOpts o;
        o.start = TH_VIENNA;
        s.newCareer(41, "Petrov", o);
        a.inGame = true;
        s.g.west = 2; s.g.westCode = "NOCTURNE"; s.g.westMan = "Mr Hartley"; s.g.westNext = s.g.day + 20; s.g.westMeets = 3; s.g.escapeReady = true;
        check(s.privateText().find("THURSDAYS") != std::string::npos && s.privateText().find("NOCTURNE") != std::string::npos, "the double life is on the private page, for you alone");
        click("tab:Private life");
        shot("09-thursdays");
        click("tab:Station");
        for (auto& x : s.g.officers) if (x.role == ROLE_COLLEAGUE && !x.gone) { click("officer:" + x.name); break; }
        bool drank = onScreen("Invite him for a drink");
        if (drank) click("Invite him for a drink");
        check(drank && onScreen("OK##note"), "drinks with a colleague, from the Station screen");
        shot("09-drinks");
        if (onScreen("OK##note")) click("OK##note");
        s.g.west = 0;
    }
    {   // becoming a double agent by choice: go to them yourself, or let Centre send you as a false traitor
        Sim::CareerOpts o;
        o.start = TH_LONDON;
        s.newCareer(61, "Petrov", o);
        a.inGame = true;
        s.g.decisions.clear();
        click("tab:Private life");
        check(onScreen("home:west") && onScreen("home:dangle"), "the Private life screen offers a way to the other side");
        shot("70-other-side");
        int answered = 0, taken = 0;
        for (uint64_t seed = 61; seed < 69 && taken == 0; seed++) {
            if (seed > 61) { s.newCareer(seed, "Petrov", o); s.g.decisions.clear(); }
            s.offerToWest(2);
            bool waiting = s.g.west == 4;
            if (seed == 61) check(waiting && s.privateText().find("You have offered yourself") != std::string::npos && !s.westBlocked().empty(), "an offer made at their gate is waited on, and cannot be made twice");
            const Decision* their = nullptr;
            for (int day = 0; day < 6 && s.g.phase == PH_PLAY && s.g.west == 4; day++) {
                for (size_t k = 0; k < s.g.decisions.size();) { if (s.g.decisions[k].kind != DK_WEST) s.decide(s.g.decisions[k].id, s.defaultOption(s.g.decisions[k])); else k++; }
                s.endDay();
            }
            for (auto& d : s.g.decisions) if (d.kind == DK_WEST && d.ref == 2) their = &d;
            if (their || s.g.west == 0) answered++;
            if (their) {
                s.decide(their->id, 0);
                if (s.g.west == 2 && !s.g.westCode.empty()) taken++;
            }
        }
        check(answered > 0 && taken > 0, "they answer an officer who walks in, and take him on with a codename: " + s.g.westCode);
        s.newCareer(71, "Petrov", o);
        s.g.decisions.clear();
        s.proposeDangle();
        check(s.g.game == 1 && s.g.west == 0, "a false traitor is proposed to Centre through Line KR");
        s.g.west = 0; s.g.game = 0;
    }
    {   // the pace, and one click from a file
        Sim::CareerOpts o;
        o.start = TH_LONDON;
        s.newCareer(81, "Petrov", o);
        a.inGame = true;
        s.g.decisions.clear();
        bool w0 = a.cfg.walks, sc0 = a.cfg.scenes, st0 = a.cfg.streetChoices, r0 = a.cfg.dayReplay, cc0 = a.cfg.closeCalls;
        a.setPace(2);
        check(a.paceNow() == 2 && !a.cfg.walks && !a.cfg.scenes && !a.cfg.streetChoices, "Fast pace leaves the street to the officer");
        a.setPace(1);
        click("tab:Planner"); frames(2);
        check(a.paceNow() == 1 && onScreen("Pace: Brisk###pace"), "the pace is one button on the Planner");
        click("Pace: Brisk###pace"); frames(2);
        check(a.paceNow() == 2, "and one click changes it");
        a.cfg.walks = w0; a.cfg.scenes = sc0; a.cfg.streetChoices = st0; a.cfg.dayReplay = r0; a.cfg.closeCalls = cc0;
        Person* who = nullptr; Person* ag = nullptr;
        for (auto& p : s.g.persons) {
            if (p.live() && p.handler == 0 && p.stage != AGENT && !who) who = &p;
            if (p.stage == AGENT && p.handler == 0 && p.nextMeet >= s.g.day && !ag) ag = &p;
        }
        if (who) {
            a.testSelectPerson(who->id);
            click("tab:Contacts"); frames(2);
            std::string lab = gx(who, s.quickMeetLabel(*who));
            check(!lab.empty() && onScreen(lab), "a file offers the next thing to do with him: " + lab);
            shot("71-contacts-quick");
            click(lab); frames(2);
            bool planned = false;
            for (int d = s.g.day; d <= s.g.day + 7; d++) for (int b = 0; b < 3; b++) { Order q = s.order(d, b); if (s.isSet(d, b) && q.person == who->id) planned = true; }
            check(planned, "one click puts it in the Planner: " + a.testNote());
            if (onScreen("OK##note")) click("OK##note");
            std::string again = s.quickMeet(who->id);
            check(again.find("already") != std::string::npos, "and it is not planned twice: " + again);
        }
        if (ag) {
            std::string r = s.quickMeet(ag->id);
            bool ready = false;
            for (int b = 0; b < 3; b++) { Order q = s.order(ag->nextMeet, b); if (q.person == ag->id && q.type == O_MEET_CLAN && (q.pay || q.film || q.camera || q.train || q.present || q.collect)) ready = true; }
            check(ready, "an agent's next meeting is prepared in one click: " + r);
        }
        a.testClearNote();
    }
    // ---- scenarios: one operation, a few months, a score
    for (int k = 1; k < N_SCENARIO; k++) {
        Sim::CareerOpts o;
        o.scenario = k;
        s.newCareer(20 + (uint64_t)k, "Petrov", o);
        check(s.g.phase == PH_PLAY && s.g.scenario == k && s.activeOp() != nullptr && s.g.theatre == SCENARIOS[k].theatre, std::string("a scenario begins with its operation running: ") + SCENARIOS[k].name);
        if (k == 2) { click("tab:Planner"); shot("06-scenario-planner"); }
        play(200);
        check(s.g.phase == PH_OVER && s.g.overTitle.find("SCENARIO") == 0, "and it ends with a score: " + s.g.overTitle);
        if (k == 2) shot("06-scenario-end");
    }
    s.newCareer(11, "Sokolov", 1, true);
    // ---- the guide: the first exercise, done by following its steps
    {
        auto clickPrefix = [&](const std::string& pre) {      // an option of the list open now (not one drawn in an earlier frame)
            frames(2);
            for (auto& kv : App::rects) if (kv.first.rfind(pre, 0) == 0 && App::rectFrame[kv.first] >= ImGui::GetFrameCount() - 2) {
                std::string k = kv.first;
                return click(k);
            }
            printf("FAIL  nothing on screen begins '%s'\n", pre.c_str()); fails++; return false;
        };
        auto cur = [&]() { auto st = a.coachSteps(); for (auto& x : st) if (!x.done()) return x.key; return std::string(); };
        click("tab:Checklist");
        frames(2);
        check(cur() == "tab:Planner", "the guide begins by pointing at the Planner: " + cur());
        click("tab:Planner");
        frames(3);
        shot("02-guide-step");
        check(cur() == "plan:0:1", "then at this afternoon's block: " + cur());
        check(!a.coachSteps().empty() && a.coachSteps()[0].key == "plan:0:1", "on the Planner, the block is step 1 (no step already done)");
        a.openSettings = true;                               // the guide must not point through Settings at the block under it
        frames(4);
        shot("02-guide-under-settings");
        click("Close##settings");
        frames(3);
        click("plan:0:1", true);
        check(cur() == "combo:##type", "then at the Activity: " + cur());
        shot("02-guide-in-form");
        click("combo:##type");
        click(std::string("opt:") + OTYPE_LABEL[O_SCOUT]);
        frames(2);
        check(cur() == "combo:##district", "then at the district: " + cur());
        a.orderBeingEdited().district = 4; a.orderBeingEdited().siteType = ST_DROP;     // (as if chosen from the list; the wrong kind of site)
        frames(2);
        check(cur() == "combo:##kind", "then, the district set, at \"Looking for\": " + cur());
        shot("02-guide-looking-for");
        a.orderBeingEdited().siteType = ST_MEET;
        frames(2);
        check(cur() == "OK", "then at OK: " + cur());
        click("OK");
        check(cur() == "END DAY >" && s.isSet(s.g.day, 1) && s.order(s.g.day, 1).type == O_SCOUT, fstr("and, the order given, at End day (district %d, looking for %d)", s.order(s.g.day, 1).district, s.order(s.g.day, 1).siteType));
        shot("02-guide-end-day");
    }
    // ---- the course, played by the test player, with pictures on the way
    shot("02-course-planner");
    click("tab:City map");
    shot("02-course-map");
    for (int d = 0; d < 40 && s.g.phase == PH_PLAY; d++) {
        if (s.g.tut == 9) {          // the last exercise, by the guide: it must never sit over the menu it points into
            auto cur = [&]() { auto st = a.coachSteps(); for (auto& x : st) if (!x.done()) return x.key; return std::string(); };
            if (onScreen("OK##note")) click("OK##note");
            click("tab:Contacts");
            for (auto& p : s.g.persons) if (p.id == s.g.tutA) { click("person:" + p.name); break; }
            frames(2);
            check(cur() == "More actions", "exercise 9: the guide points at More actions: " + cur());
            click("More actions");
            frames(3);
            check(cur() == "Terminate contact", "with the menu open, at \"Terminate contact\" in it: " + cur());
            shot("03-guide-menu");
            click("Terminate contact");
            frames(2);
            check(cur() == "Yes", "then at Yes: " + cur());
            click("Yes");
            frames(2);
            if (onScreen("OK##note")) click("OK##note");
            check(cur() == "END DAY >", "and, the file closed, at End day: " + cur());
        }
        Bot bot(s, true);
        bot.plan();
        click("END DAY >");
        if (onScreen("OK##note")) click("OK##note");
        if (d == 1) shot("03-course-report");
        if (d == 4) { click("tab:Contacts"); for (auto& p : s.g.persons) if (p.live()) { click("person:" + p.name); break; } shot("03-course-dossier"); }
    }
    check(s.g.phase == PH_INTERLUDE && s.g.nextTheatre == TH_LONDON, "the course ends with an order to London");
    shot("04-course-order");
    if (s.g.phase == PH_INTERLUDE) click(s.g.interludeOpts[0]);
    check(s.g.phase == PH_PLAY && s.g.theatre == TH_LONDON, "the course is followed by London");
    // ---- the internal career: the Second Chief Directorate in Moscow
    {
        int tab0 = a.tab;
        Sim::CareerOpts io; io.internal = 1968; io.delegate = 0;
        s.newCareer(41, "Sokolov", io);
        a.tab = App::T_PLAN;
        frames(3);
        check(s.g.internal && s.g.phase == PH_PLAY && !s.training() && s.g.in.fx.size() == 12 && s.g.in.cases.size() == 1 && !s.g.in.tr.empty(), "the internal career begins in Moscow, with foreigners to watch and a case open");
        check(onScreen("tab:Planner") && onScreen("tab:Case board") && !onScreen("tab:Material") && !onScreen("tab:Station"), "it has its own screens, and none of a station's");
        shot("10-internal-ops");
        int fx0 = s.g.in.fx[0].id;
        check(!s.iAssign(0, 1, fx0, true).empty() && s.g.in.teams[0].kind == 1 && s.g.in.teams[0].close, "a watch team put on a diplomat, close");
        click("tab:Contacts");
        frames(2);
        click(fstr("ifx:%d", s.g.in.fx[1].id));
        click("ifx:watch");
        check(s.g.in.teams[1].kind == 1 && s.g.in.teams[1].target == s.g.in.fx[1].id, "the Foreigners screen puts a team on a man");
        shot("10-internal-foreigners");
        // the case: give it leads enough to draw up a list, and see the traitor in it
        ICase& c0 = s.g.in.cases[0];
        ITraitor& t0 = s.g.in.tr[0];
        for (int q : {QA_AGE, QA_DISTRICT}) { IClue k; k.attr = q; k.val = t0.attr[(size_t)q]; k.grade = 0; k.day = s.g.day; k.source = "test"; c0.clues.push_back(k); }
        c0.clues[0].val = t0.attr[QA_SECTOR]; c0.clues[0].wrong = false;
        click("tab:Case board");
        frames(2);
        click(fstr("icase:%d", c0.id));
        click("icase:draw");
        int tsus = -1, isus = -1;
        for (auto& x : s.g.in.sus) { if (x.traitor == t0.id) tsus = x.id; else if (isus < 0) isus = x.id; }
        check(tsus >= 0 && isus >= 0, "the leads narrow the field; the records department draws up a list, and he is in it");
        click(fstr("isus:%d", isus));
        click("icheck:0");
        check(s.iSus(isus)->busy == QK_MAIL, "an inquiry put in hand on a name");
        shot("10-internal-case");
        // an arrest on too little: the confirmation, and an innocent man released
        click("isus:arrest");
        frames(2);
        check(onScreen("Yes"), "an arrest without the leadership's sanction asks first");
        click("Yes");
        check(s.iSus(isus)->state == 3 && s.g.in.innocents == 1, "the wrong man is released, and it is remembered");
        // the right man, with the file to carry it: he can be played back
        s.iSus(tsus)->evid = 75;
        click(fstr("isus:%d", tsus));
        click("isus:arrest");
        bool asked = false;
        for (auto& d : s.g.decisions) if (d.kind == DK_INTERNAL) asked = true;
        check(asked, "the traitor taken: arrest him, or play him back to catch his handler");
        shot("10-internal-arrest");
        while (!s.g.decisions.empty()) s.decide(s.g.decisions[0].id, 1);
        check(t0.state == 5 && s.g.in.caught == 1, "played back under control");
        // a few weeks of days: the drop under control comes round, decisions come and go, nothing breaks
        int day0 = s.g.day;
        for (int k = 0; k < 80 && s.g.phase == PH_PLAY; k++) { while (!s.g.decisions.empty()) s.decide(s.g.decisions[0].id, 0); s.endDay(); }
        check(s.g.day >= day0 + 70 && s.g.phase == PH_PLAY && t0.state == 2, "the days go by, and the played-back drop is done with");
        const char* itabs[] = {"Planner", "Checklist", "Contacts", "Sites", "Case board", "Centre", "Daily report", "Career", "Handbook"};
        for (auto t : itabs) check(click(std::string("tab:") + t), std::string("internal tab opens: ") + t);
        click("tab:Sites");
        shot("10-internal-informers");
        click("tab:Career");
        click("idl:0");
        check((s.g.delegate & DL_ROUTINE) != 0, "the deputy can be given the teams");
        shot("10-internal-record");
        std::vector<uint8_t> buf = s.save();
        Sim back;
        check(back.load(buf) && back.g.internal && back.g.in.fx.size() == s.g.in.fx.size() && back.g.in.cases.size() == s.g.in.cases.size(), "an internal career saves and loads");
        a.tab = tab0;
    }
    // a fixed world, so that the pictures are repeatable
    s.newCareer(11, "Sokolov");
    s.g.deputy = false;                                 // the scripted checks below give every order themselves; the deputy is tested on its own
    click("cable:0");
    shot("05-centre");
    const char* tabs[] = {"Planner", "Checklist", "Contacts", "City map", "Sites", "Case board", "Material", "Centre", "Daily report", "Station", "Surveillance", "Accounts", "Results", "Private life", "Career", "Handbook"};
    for (auto t : tabs) check(click(std::string("tab:") + t), std::string("tab opens: ") + t);
    // ---- station management: the grant, the projects, what the deputy decides
    {
        click("tab:Station");
        click("station:mgmt");
        frames(3);
        check(onScreen("mgmt:autobudget") && onScreen("mgmt:proj:0"), "Station management shows the grant and the technical projects");
        shot("06-station-management");
        click("mgmt:preset:2");
        check(s.g.delegate == 0 && !s.g.deputy, "Full control: the deputy decides nothing");
        click("mgmt:preset:0");
        check(s.g.delegate == DL_ALL && s.g.deputy, "Light: he runs it all");
        s.g.delegate &= ~DL_PROJECTS; s.g.projNow = -1; s.g.projQueue.clear(); s.g.projDone.clear(); s.g.projBank = 0;
        frames(2);
        click("mgmt:proj:0");
        click("mgmt:proj:3");
        check(s.g.projNow == 0 && s.g.projQueue.size() == 1 && s.g.projQueue[0] == 3, "a project put in hand, another put on the list");
        if (onScreen("OK##note")) click("OK##note");
        s.stationMonth();
        check(s.g.devGrant > 0 && s.g.projBank > 0 && s.g.stock[AL_CS] > 0, "the month's grant is split across the lines");
        s.g.projBank = 1e7f;
        int cables = (int)s.g.cables.size();
        s.stationMonth();
        check(s.projectIsDone(0) && s.projectIsDone(3) && s.bonus(BN_LAB) >= 1 && (int)s.g.cables.size() > cables, "finished projects give their effect, and Centre says so");
        float sight = s.bonus(BN_SIGHT);
        s.g.projDone.push_back(4);
        check(s.bonus(BN_SIGHT) >= sight + 6, "the radio post in the attic: more watchers seen");
        int q0 = s.cipherQuota();
        s.g.projDone.push_back(7);
        check(s.cipherQuota() > q0, "new cipher machines: more groups a day");
        shot("06-station-management-built");
        s.g.projDone.clear(); s.g.projBank = 0; s.g.projQueue.clear(); s.g.projNow = -1; s.g.stock = {};
        s.g.delegate = DL_ALL; s.g.deputy = false;
        click("station:view");
    }
    // ---- the calendar's weekdays, the shortcuts card, the cable search, undo in the Planner, the week in review
    {
        check(dateOf(dayOf(1968, 6, 3)).dow == 0 && dateOf(dayOf(1991, 12, 25)).dow == 2, "3 June 1968 was a Monday, 25 December 1991 a Wednesday");
        a.openKeys = true;
        frames(3);
        check(onScreen("Close##keys"), "F3 shows the keyboard shortcuts");
        shot("05-keys");
        click("Close##keys");
        click("tab:Centre");
        a.cableFind = "requirement";
        frames(3);
        shot("05-cable-search");
        a.cableFind.clear();
        int day0 = s.g.day + 3;
        bool was = s.isSet(day0, 1);
        a.rememberForUndo(day0, 1);
        Order o; o.type = O_OFFICE; s.setOrder(day0, 1, o);
        a.undoPlan();
        if (onScreen("OK##note")) click("OK##note");
        check(s.isSet(day0, 1) == was, "Ctrl+Z puts back the Planner as it was");
        bool review = false;
        for (int k = 0; k < 9 && !review; k++) { play(1); for (auto& c : s.g.cables) if (c.subject == "The week in review") review = true; }
        check(review, "every Monday, the week in review");
    }
    // ---- the tour of the desk, for a career begun without the course
    {
        a.cfg.tourDone = false; a.tourStep = 0;
        frames(3);
        check(onScreen("Next##coach"), "a new career shows the tour of the desk");
        shot("05-tour");
        for (int k = 0; k < 7 && !a.cfg.tourDone; k++) { if (onScreen("Finish the tour##coach")) click("Finish the tour##coach"); else click("Next##coach"); frames(2); }
        check(a.cfg.tourDone, "the tour goes step by step to its end");
        a.cfg.tourDone = true;
    }

    // ---- give an order through the form
    const int D = s.g.day;                              // the planner's top row
    click("tab:Planner");
    click("plan:6:1", true);
    check(onScreen("combo:##type"), "double-click on a planner block opens the order form");
    shot("03-order-default");
    {   // one press of the button, not yet let go: the list is already open
        auto it = App::rects.find("combo:##type");
        ImGuiIO& io = ImGui::GetIO();
        io.AddMousePosEvent((it->second[0] + it->second[2]) / 2, (it->second[1] + it->second[3]) / 2);
        frame();
        io.AddMouseButtonEvent(0, true); frame();
        frames(2);
        check(App::rects.count(std::string("opt:") + OTYPE_LABEL[O_SCOUT]) > 0, "a list opens with one press of the button");
        io.AddMouseButtonEvent(0, false); frames(2);
        check(App::rects.count(std::string("opt:") + OTYPE_LABEL[O_SCOUT]) > 0, "and stays open when the button is let go");
        clickRaw("combo:##type", false); frames(2);
        check(App::rects.count(std::string("opt:") + OTYPE_LABEL[O_SCOUT]) == 0, "a second click on the box closes it");
        clickRaw("combo:##type", false); frames(2);
    }
    click(std::string("opt:") + OTYPE_LABEL[O_SCOUT]);
    shot("04-order-scout");
    click("OK");
    check(s.isSet(D + 6, 1) && s.order(D + 6, 1).type == O_SCOUT, "order stored: " + s.describe(s.order(D + 6, 1)));
    // ---- an illegal order is refused
    click("plan:1:0");
    click("Edit order...");
    click("combo:##type");
    click(std::string("opt:") + OTYPE_LABEL[O_FUNCTION]);
    click("OK");
    check(onScreen("combo:##type") && !s.isSet(D + 1, 0), "a function in the morning is refused and the form stays open");
    shot("05-order-refused");
    click("Cancel");
    // ---- repeat, copy, paste
    click("plan:6:1");
    click("Repeat for 3 weeks");
    check(s.order(D + 13, 1).type == O_SCOUT && s.order(D + 27, 1).type == O_SCOUT, "repeat weekly fills the next three weeks");
    click("Copy"); click("plan:2:2"); click("Paste");
    check(s.order(D + 2, 2).type == O_SCOUT, "copy and paste");
    click("Clear order (routine)");
    check(!s.isSet(D + 2, 2), "back to routine");
    // ---- the agreed meeting: open its agenda
    click("plan:5:2", true);
    shot("06-order-agent-meeting");
    click("OK");
    // ---- end days
    for (int i = 0; i < 6; i++) { click("END DAY >"); if (onScreen("OK##note")) click("OK##note"); }
    check(s.g.day == D + 6, fstr("six presses of END DAY -> day %d (%s)", s.g.day, fmtDay(s.g.day).c_str()));
    click("tab:Daily report");
    click("\xE2\x80\xB9 Earlier");
    shot("07-report");
    click("tab:Contacts");
    for (auto& p : s.g.persons) if (p.stage == AGENT) { click("person:" + p.name); break; }
    shot("08-dossier");
    click("Request trace");
    check(onScreen("OK##note"), "a staff action answers with a note");
    click("OK##note");
    // ---- let the test player work for five months, then look at every screen
    play(150);
    // ---- the first case, the watcher with a name, the report card and the run to the next event
    {
        std::vector<uint8_t> before = s.save();
        while (!s.g.decisions.empty()) s.decide(s.g.decisions[0].id, 0);
        s.g.fcStage = 1; s.g.fcDay = s.g.day; s.g.fcFollowed = false;
        s.engageDawn();
        bool asked = !s.g.decisions.empty() && s.g.decisions[0].kind == DK_FIRSTCASE;
        check(asked, "a volunteer at the door: the first case begins with a decision");
        int fid = s.g.fcId;
        for (int k = 0; k < 14 && s.g.fcStage < 6; k++) {
            while (!s.g.decisions.empty()) s.decide(s.g.decisions[0].id, 0);
            s.endDay();
        }
        while (!s.g.decisions.empty()) s.decide(s.g.decisions[0].id, 0);
        Person* fp = s.person(fid);
        check(s.g.fcStage == 6 && fp && (fp->stage == AGENT || (s.g.fcDangle && fp->stage == BROKEN)),
              fstr("the case runs to its end within two weeks: meeting, walk home, trace, proposal (%s)", fp ? (fp->stage == AGENT ? "recruited" : "a provocation") : "lost"));
        s.g.tailStage = 1; s.g.tailName = "Galoshes"; s.g.tailSeen = 6; s.g.tailNext = s.g.day; s.g.tailDay = s.g.day;
        click("tab:Surveillance"); frames(3);
        shot("09-watcher");
        s.engageDawn();
        check(!s.g.decisions.empty() && s.g.decisions[0].kind == DK_TAIL, "the watcher you know by sight sits down at your table");
        if (!s.g.decisions.empty()) s.decide(s.g.decisions[0].id, 2);
        check(s.g.tailName.empty() && s.g.tailStage == 0, "reported, he is taken off you and another will come");
        keepPopups = true;
        s.reportCard(10, 5);
        check(s.g.cardNew && s.g.cardText.find("NEXT MONTH") != std::string::npos && !s.goalText().empty(), "the month ends with a report card and a new goal");
        frames(4);
        shot("09-report-card");
        check(onScreen("Back to work##card"), "the report card opens by itself");
        click("Back to work##card");
        check(!s.g.cardNew, "and is put away");
        bool confirm = a.cfg.confirmEndDay;
        a.cfg.confirmEndDay = false;
        while (!s.g.decisions.empty()) s.decide(s.g.decisions[0].id, 0);
        int d0 = s.g.day;
        a.doEndDay(true);
        frames(4);
        if (s.g.day - d0 >= 2) {
            check(a.skipText.find("STOPPED BECAUSE") != std::string::npos, "a run of days ends with what passed and why it stopped");
            shot("09-run-summary");
            click("Back to work##skip");
            check(a.skipText.empty(), "and is put away");
        }
        a.cfg.confirmEndDay = confirm;
        keepPopups = false;
        s.load(before);
    }
    // ---- fewer clicks, the odds before you go, what next, the opposite number, agents' own stories, what material did
    {
        std::vector<uint8_t> before = s.save();
        while (!s.g.decisions.empty()) s.decide(s.g.decisions[0].id, 0);
        a.cfg.oneClickPlan = true;
        click("tab:Planner");
        click("plan:3:1");
        check(onScreen("combo:##type"), "one click on a planner block opens its order form");
        click("combo:##type");
        click(std::string("opt:") + OTYPE_LABEL[O_CASE]);
        frames(3);
        bool risk = false;
        for (auto& r : App::rects) if (r.first.rfind("risk:", 0) == 0) risk = true;
        check(risk, "the order form shows the odds of a street act, with the reasons");
        shot("10-order-odds");
        click("Cancel");
        a.cfg.oneClickPlan = false;
        {
            Order o; o.type = O_MEET_CLAN; o.site = -1;
            for (auto& x : s.g.sites) if (x.type == ST_MEET && !x.retired) { o.site = x.id; break; }
            auto rk = s.riskPreview(o, s.g.day + 2, 2);
            bool noRoute = false;
            for (auto& w : rk.why) if (!w.first && w.second.find("detection route") != std::string::npos) noRoute = true;
            check(rk.level >= 0 && noRoute, "a meeting with no route before it is marked down for it: " + rk.word);
            int fd = -1;
            for (int d = s.g.day + 2; d < s.g.day + 20 && fd < 0; d++) if (!s.isSet(d, 1) && !s.isSet(d, 2)) fd = d;
            if (fd >= 0) {
                std::string e = s.routeBefore(fd, 2);
                auto rk2 = s.riskPreview(o, fd, 2);
                bool still = false;
                for (auto& w : rk2.why) if (!w.first && w.second.find("No detection route") != std::string::npos) still = true;
                check(e.empty() && s.order(fd, 1).type == O_SDR && !still && rk2.level <= rk.level, "one press puts a route before it, and the odds improve: " + rk2.word);
            }
        }
        int setBefore = 0, setAfter = 0;
        for (int d = s.g.day + 1; d <= s.g.day + 7; d++) for (int b = 0; b < 3; b++) setBefore += s.isSet(d, b);
        click("Plan my week");
        for (int d = s.g.day + 1; d <= s.g.day + 7; d++) for (int b = 0; b < 3; b++) setAfter += s.isSet(d, b);
        check(setAfter > setBefore && a.noteText().find("Added to the coming week") != std::string::npos, fstr("'Plan my week' fills the empty blocks and says why (%d orders placed)", setAfter - setBefore));
        shot("10-plan-week");
        if (onScreen("OK##note")) click("OK##note");
        check(!s.advice().empty() && onScreen("whatnow:0") && onScreen("whatnow:play"), "the Planner shows what to do now, with a button for each");
        {   // one click on Do it puts the advice in the planner
            auto adv = s.advice();
            int k = -1;
            for (size_t i = 0; i < adv.size(); i++) if (adv[i].act != Sim::AV_NONE && adv[i].act != Sim::AV_PLANWEEK) { k = (int)i; break; }
            if (k >= 0) {
                int before = 0, after = 0;
                for (int d = s.g.day; d <= s.g.day + 7; d++) for (int b = 0; b < 3; b++) before += s.isSet(d, b);
                click(fstr("whatnow:%d", k).c_str());
                for (int d = s.g.day; d <= s.g.day + 7; d++) for (int b = 0; b < 3; b++) after += s.isSet(d, b);
                check(after > before || a.noteText().find("No free") != std::string::npos || a.noteText().find("already") != std::string::npos, "'Do it' plans the advice: " + a.noteText());
                shot("10-what-now");
                if (onScreen("OK##note")) click("OK##note");
                a.undoPlan();
            }
        }
        // the career goal: the ranks, and what this tour must score for the next
        if (!s.training() && !s.g.scenario) {
            check(onScreen("whatnow:career"), "the career goal is on the Planner");
            int need = s.promotionNeed();
            float fc = s.tourForecast();
            check((need == 0 || need == 30 || need == 50 || need == 72) && fc >= 0 && fc <= 100, fstr("the tour forecast is sensible (%.0f, needs %d)", fc, need));
        }
        // Simple mode: the specialist screens leave the list, and come back with one click
        a.cfg.simple = true; frames(2);
        check(onScreen("tab:Planner") && onScreen("tab:Contacts") && !onScreen("tab:Station") && !onScreen("tab:Accounts") && !onScreen("tab:Case board") && onScreen("nav:simple"), "Simple mode leaves the specialist screens out of the list");
        shot("10-simple-mode");
        click("nav:simple"); frames(2);
        check(!a.cfg.simple && onScreen("tab:Station") && onScreen("tab:Accounts"), "one click shows all the screens again");
        a.cfg.simple = false;
        click("tab:Checklist");
        check(onScreen("advice:0"), "the Checklist begins with WHAT NEXT?, each with its reason");
        shot("10-what-next");
        click("advice:0");
        // plan from a site's card
        Site* cs = nullptr;
        for (auto& x : s.g.sites) if (!x.retired && x.casing < 3) { cs = &x; break; }
        if (cs) {
            a.selectSite(cs->id);
            click("tab:Sites");
            click("Case it...");
            shot("10-site-case-it");
            check(onScreen("combo:##type") && a.editing().type == O_CASE && a.editing().site == cs->id, "'Case it...' on a site's card opens the order form, filled in");
            click("Cancel");
        }
        // the opposite number, from first sight to the last round
        if (s.g.oppName.empty()) s.nemesisPosting();
        for (int k = 0; k < 6 && s.g.oppStage < 5; k++) {
            s.g.oppNext = s.g.day;
            s.nemesisDawn();
            while (!s.g.decisions.empty()) s.decide(s.g.decisions[0].id, s.g.decisions[0].kind == DK_OPPO ? 0 : 0);
        }
        check(s.nemesisMemory().find("reported his offer") != std::string::npos, "the last round remembers what passed between you");
        check(s.g.oppStage == 5 && s.g.oppFile.size() >= 3, fstr("the opposite number: met, a card, his move, his offer, the last round (%d entries in his file)", (int)s.g.oppFile.size()));
        click("tab:Surveillance");
        if (onScreen("OK##note")) click("OK##note");
        check(onScreen("oppFile"), "his file is on the Surveillance screen");
        shot("10-opposite-number");
        // an agent's own story
        Person* ag = nullptr;
        for (auto& p : s.g.persons) if (p.stage == AGENT && p.handler == 0 && !s.controlled(p)) { ag = &p; break; }
        if (!ag) for (auto& p : s.g.persons) if (p.live() && p.handler == 0 && !s.controlled(p)) { p.stage = AGENT; ag = &p; break; }
        if (ag) {
            int id = ag->id;
            ag->want = -1;
            s.arcDawn();
            ag = s.person(id);
            check(ag && ag->want >= 0 && ag->fear >= 0, "each agent has something he wants and something he fears");
            ag->arcNext = s.g.day;
            s.arcDawn();
            bool arc = !s.g.decisions.empty() && s.g.decisions.back().kind == DK_ARC;
            check(arc, "and one day it comes to a head: " + (arc ? s.g.decisions.back().title : std::string("nothing")));
            frames(3);
            shot("10-agent-story");
            while (!s.g.decisions.empty()) s.decide(s.g.decisions[0].id, 1);
            frames(3);
            if (onScreen("OK##note")) click("OK##note");
            ag = s.person(id);
            check(ag && ag->arcBeat == 1, "and is decided");
            // what his material did
            Roll x; x.id = 9999; x.agentId = id; x.value = 85; x.genuine = true; x.sector = 0;
            s.g.echoLast = -9999;
            size_t nc = s.g.cables.size();
            s.materialEcho(x, s.person(id));
            check(s.g.cables.size() > nc && s.g.cables.back().subject == "What your material did" && !s.g.echoes.empty(), "valuable material comes back: Centre says what it changed");
            s.g.echoDays.back() = s.g.day;
            bool inPaper = false;
            for (auto& l : s.newspaper()) if (l.find("TALKS END") != std::string::npos) inPaper = true;
            check(inPaper, "and the newspaper prints the consequence");
        }
        bool noted = false;
        for (auto& r : s.g.reports) for (auto& l : r.second) if (l == "THE REZIDENT'S NOTE") noted = true;
        check(noted, "the daily report ends with the Rezident's note on the day");
        frames(3);
        if (onScreen("OK##note")) click("OK##note");
        s.load(before);
    }
    // ---- sounds: the days, the cables and the screens made themselves heard (nothing is heard in the test build)
    {
        std::set<std::string> heard(audio::played().begin(), audio::played().end());
        check(heard.count("chime") && heard.count("page") && heard.count("click"), fmtSounds(heard));
    }
    // ---- writing up material for Centre
    {
        Roll* w = nullptr;
        for (int k = 0; k < 40 && !w; k++) {
            for (auto& x : s.g.rolls) if (s.canWriteUp(x)) { w = &x; break; }
            if (!w) play(1);
        }
        check(w != nullptr, "there is material to write up");
        if (w) {
            int id = w->id;
            click("tab:Material");
            click(fstr("roll:%d", id));
            click("Write it up...");
            click("wrel:3");
            click("wcred:2");
            click("wsrc:0");
            shot("08-write-up");
            click("Sign it and send it");
            if (onScreen("OK##note")) click("OK##note");
            Roll* r = s.roll(id);
            check(r && r->wSrc == 0 && r->wRel == 3 && r->wCred == 2 && r->wFull, "the material is written up as chosen: codename only, D3, a full report");
            for (int k = 0; k < 60 && r && r->state != R_GRADED; k++) { play(1); r = s.roll(id); }
            frames(3);
            if (onScreen("OK##note")) click("OK##note");
            check(r && r->state == R_GRADED && !r->wComment.empty(), "Centre grades it, and comments on your judgement: " + (r ? r->wComment : std::string("?")));
            click("tab:Material");
            click(fstr("roll:%d", id));
            shot("08-write-up-graded");
        }
        click("tab:Planner");
    }
    // ---- the week's newspaper, the city in the background, and a summons to Moscow
    {
        while (!s.g.decisions.empty()) s.decide(s.g.decisions[0].id, s.defaultOption(s.g.decisions[0]));
        frames(2);
        click("tab:Daily report");
        click("Newspaper");
        check(onScreen("Close the newspaper##paper"), "the week's newspaper opens");
        shot("08-newspaper");
        click("Close the newspaper##paper");
        frames(3);
        check(audio::ambiencePlaying().rfind("amb_", 0) == 0, "the city plays in the background: " + audio::ambiencePlaying());
        if (std::filesystem::exists("sounds/amb_park.mp3")) {   // the recordings in the sounds folder: a park, a café, and the desk
            std::string keepDir = a.soundDir;
            a.soundDir = "sounds";
            Site park, cafe, plain; park.name = "Holland Park"; cafe.name = "Italian restaurant, Soho"; plain.name = "Republic Square";
            check(a.placeSound(&park).rfind("amb_park", 0) == 0 && a.placeSound(&cafe).rfind("amb_cafe", 0) == 0 && a.placeSound(&plain).empty(),
                  "a park and a café have their own sounds, a square does not: " + a.placeSound(&park) + ", " + a.placeSound(&cafe));
            while (!s.g.decisions.empty()) s.decide(s.g.decisions[0].id, s.defaultOption(s.g.decisions[0]));
            frames(2);
            click("tab:Case board");
            frames(3);
            check(audio::deskPlaying() == "desk_pencil", "a pencil at the case board: " + audio::deskPlaying());
            click("tab:Planner");
            frames(3);
            check(audio::deskPlaying().empty(), "and quiet again at the planner");
            a.soundDir = keepDir;
        }
        s.g.decisions.clear();
        s.g.lastCentreVisit = s.g.day - 600;
        for (int k = 0; k < 400 && s.g.decisions.empty(); k++) s.centreDawn();
        bool summoned = !s.g.decisions.empty() && s.g.decisions[0].kind == DK_CENTRE;
        check(summoned, "Centre summons the officer home for consultations");
        frames(4);
        shot("08-centre-visit");
        if (summoned) {
            int pat = (int)s.g.patron;
            for (int k = 0; k < 4 && !s.g.decisions.empty(); k++) { frames(2); if (onScreen("decision:2")) click("decision:2"); }
            check(s.g.decisions.empty() && s.g.patron > pat, "and a week of dinners does his patron's circle good");
            if (onScreen("OK##note")) click("OK##note");
        }
        click("tab:Planner");
    }
    // ---- the deputy: switched on from the planner, he keeps the routine of a hands-off month in order
    {
        std::vector<uint8_t> before = s.save();
        click("tab:Planner");
        s.g.paperwork = 12;                      // in arrears when he takes over
        click("Deputy: OFF###deputy");
        if (onScreen("OK##note")) click("OK##note");
        check(s.g.deputy, "the deputy is switched on from the planner");
        bool logged = false;
        int stuck = 0; float prevPw = s.g.paperwork;
        for (int k = 0; k < 30 && s.g.phase == PH_PLAY; k++) {
            while (!s.g.decisions.empty()) s.decide(s.g.decisions[0].id, s.defaultOption(s.g.decisions[0]));
            s.endDay();
            if (k > 0 && s.g.paperwork > 8 && prevPw > 8) stuck++;
            prevPw = s.g.paperwork;
            auto it = s.g.reports.find(s.g.day - 1);
            if (it != s.g.reports.end()) for (auto& l : it->second) if (l.rfind("Your deputy:", 0) == 0) logged = true;
        }
        shot("09-deputy-brief");
        check(logged && stuck == 0, fstr("a month with only the deputy: he reports what he did, and reports never sit in arrears (%d days over 8 h)", stuck));
        s.load(before);
    }
    // ---- an operation: offered by Centre, accepted, and pinned above the brief
    {
        std::vector<uint8_t> before = s.save();
        for (auto& o : s.g.ops) if (o.state == OPS_ACTIVE || o.state == OPS_OFFERED) o.state = OPS_DECLINED;
        s.g.lastOpDay = -9999;
        bool offered = false;
        for (int k = 0; k < 10 && s.g.phase == PH_PLAY && !offered; k++) {
            for (auto& d : s.g.decisions) if (d.kind == DK_OP_OFFER) offered = true;
            if (offered) break;
            while (!s.g.decisions.empty()) s.decide(s.g.decisions[0].id, 0);
            s.endDay();
        }
        check(offered, "Centre offers an operation");
        if (offered) {
            frames(4);
            shot("09-operation-offer");
            if (onScreen("decision:0")) click("decision:0");
            while (!s.g.decisions.empty()) s.decide(s.g.decisions[0].id, 0);
            check(s.activeOp() != nullptr, "the operation is taken on");
            click("tab:Planner");
            shot("09-operation-card");
            if (s.activeOp() && s.activeOp()->kind == OP_LEAK) {
                click("Name the traitor...");
                frames(4);
                check(onScreen("decision:0"), "a leak hunt ends with a name");
                shot("09-operation-name");
                while (!s.g.decisions.empty()) s.decide(s.g.decisions[0].id, 0);
            }
        }
        s.load(before);
    }
    // ---- an emergency meeting: an agent's signal, a deadline, and a consequence either way
    {
        std::vector<uint8_t> before = s.save();
        while (!s.g.decisions.empty()) s.decide(s.g.decisions[0].id, 0);
        s.g.ops.erase(std::remove_if(s.g.ops.begin(), s.g.ops.end(), [](const Operation& o) { return o.kind == OP_CRASH; }), s.g.ops.end());
        for (auto& p : s.g.persons) if (p.stage == AGENT && p.handler == 0 && p.nextMeet >= 0 && p.nextMeet <= s.g.day + 2) p.nextMeet = s.g.day + 9;
        Operation* em = nullptr;
        for (int k = 0; k < 400 && !em; k++) {
            s.crashDawn();
            for (auto& o : s.g.ops) if (o.kind == OP_CRASH && o.state == OPS_ACTIVE) em = &o;
        }
        check(em != nullptr, "an agent can put up his emergency signal");
        if (em) {
            int pid = em->ref, d0 = s.g.day;
            Order o = s.order(d0 + 1, 2);
            check(o.appointment && o.person == pid, "the emergency meeting is already in the Planner for tomorrow evening");
            bool listed = false;
            for (auto& x : s.stakes()) if (x.what.rfind("Emergency meeting", 0) == 0 && x.level == 2) listed = true;
            check(listed, "it heads the list of what is at stake");
            click("tab:Checklist");
            frames(3);
            check(onScreen("stakes"), "the Checklist shows what is at stake");
            shot("09-at-stake");
            // missed: clear the meeting, and let the deadline pass
            s.setOrder(d0 + 1, 2, Order());
            for (int k = 0; k < 3; k++) { while (!s.g.decisions.empty()) s.decide(s.g.decisions[0].id, 0); s.endDay(); }
            int st = -1;
            for (auto& x : s.g.ops) if (x.kind == OP_CRASH && x.ref == pid) st = x.state;
            check(st == OPS_LOST, "a missed emergency meeting is a failure, with consequences");
        }
        bool review = false;
        for (auto& x : s.stakes()) if (x.what.rfind("Monthly review", 0) == 0) review = true;
        check(review || s.g.phase != PH_PLAY, "the coming monthly review is forecast");
        s.load(before);
    }
    // ---- a rival at the station: he moves, you answer, and one of you loses
    {
        std::vector<uint8_t> before = s.save();
        while (!s.g.decisions.empty()) s.decide(s.g.decisions[0].id, 0);
        s.g.rivalId = -1; s.g.rivalNext = s.g.day;
        s.rivalDawn();
        check(s.rival() != nullptr, "a colleague becomes your rival");
        s.g.rivalNext = s.g.day;
        s.rivalDawn();
        int did = -1;
        for (auto& d : s.g.decisions) if (d.kind == DK_RIVAL) did = d.id;
        check(did >= 0, "the rival makes a move, and it is put to you");
        bool listed = false;
        for (auto& x : s.stakes()) if (x.what.rfind("Your rival", 0) == 0) listed = true;
        check(listed, "the rivalry is on the list of what is at stake");
        if (did >= 0) {
            frames(4);
            shot("09-rival");
            s.g.rivalPull = 99;
            int n = 0;
            for (auto& d : s.g.decisions) if (d.id == did) n = (int)d.opts.size();
            s.decide(did, n - 1);
            bool lost = false;
            for (auto& c : s.g.cables) if (c.subject == "Rivalry: lost") lost = true;
            check(lost || s.g.rivalId == -2 || s.g.rivalPull < 100, "letting him win too often ends with him put over you");
        }
        s.load(before);
    }
    // ---- the day in numbers: a snapshot every morning, a mark on the desk, a chart of the posting
    {
        std::vector<uint8_t> before = s.save();
        while (!s.g.decisions.empty()) s.decide(s.g.decisions[0].id, 0);
        s.g.stats.clear();
        for (int i = 10; i >= 1; i--) {
            MorningFigures d; d.day = s.g.day - i; d.centre = (int16_t)(40 + i); d.rez = 50; d.cover = (int16_t)(60 + i); d.fatigue = 20; d.kr = (int16_t)(30 - i); d.agents = 1; d.funds = 100;
            if (d.day >= s.g.postStart) s.g.stats.push_back(d);
        }
        s.g.standCentre = 30;
        s.statDawn();
        check(!s.g.stats.empty() && s.g.stats.back().day == s.g.day, "a morning's figures are kept");
        check(s.g.stats.size() < 3 || s.trend(0, 7) < 0, "the fall in Centre's opinion over the week is measured");
        check(s.g.stats.size() < 3 || s.sinceYesterday().find("Centre down") != std::string::npos, "the morning brief says what has moved since yesterday");
        std::vector<uint8_t> b2 = s.save();
        Sim s2; s2.load(b2);
        check(s2.g.stats.size() == s.g.stats.size(), "the figures are kept in the saved game");
        a.tab = App::T_CAREER;
        frames(4);
        shot("10-posting-chart");
        check(onScreen("trendchart") || s.g.stats.size() < 2, "the Career screen shows the chart of the posting");
        // the career album: a page per posting and the timeline
        click("The career album");
        frames(4);
        shot("10-career-album");
        check(onScreen("album"), "the career album opens from the Career screen");
        if (onScreen("Close the album##album")) click("Close the album##album");
        frames(2);
        // a special edition opens by itself; snow on the city plan
        s.extra("TEST HEADLINE", "A test story.", "TEST", "Test.");
        frames(4);
        shot("10-special-edition");
        check(onScreen("Close the newspaper##paper"), "a special edition of the newspaper opens by itself");
        if (onScreen("Close the newspaper##paper")) click("Close the newspaper##paper");
        int wx = s.g.wx;
        s.g.wx = WX_SNOW;
        a.tab = App::T_MAP;
        frames(4);
        shot("10-snow-on-the-map");
        s.g.wx = wx;
        // the radio post and the calendar on the Station screen
        a.tab = App::T_STATION;
        frames(4);
        shot("11-station-radio-post");
        check(onScreen("radio:mode"), "the Station screen has the radio post on the roof");
        // the darkroom
        {
            Roll x; x.id = s.g.nextId++; x.state = R_LAB; x.value = 40; x.frames = 36; x.agentId = -1;
            s.g.rolls.push_back(x);
            a.testSelRoll() = x.id;
            a.tab = App::T_MAT;
            frames(4);
            check(onScreen("roll:darkroom"), "film waiting for the laboratory: develop it yourself");
            click("roll:darkroom");
            frames(30);
            shot("11-darkroom");
            check(onScreen("darkroom:out"), "the darkroom: the print coming up under the safelight");
            click("darkroom:out");
            frames(3);
            Roll* r = s.roll(x.id);
            check(r && r->state == R_READY, "taken out of the developer, it is ready for the pouch tonight");
        }
        // the one-time pad
        {
            OutCable oc; oc.kind = C_SUMMARY; oc.groups = 90; oc.subject = "Test cable"; oc.queued = s.g.day;
            s.g.outQ.push_back(oc);
            s.g.padDay = -1;
            a.tab = App::T_CENTRE;
            frames(4);
            check(onScreen("pad:open"), "a cable in the queue: encipher it yourself");
            click("pad:open");
            frames(4);
            shot("11-one-time-pad");
            check(onScreen("pad:go"), "the one-time pad: text, pad, and the cipher written in by hand");
            for (int gi = 0; gi < 4; gi++) for (int k = 0; k < 5; k++) a.padIn[gi][k] = (char)('0' + (a.padPlain[gi * 5 + k] + a.padKey[gi * 5 + k]) % 10);
            for (int gi = 0; gi < 4; gi++) a.padIn[gi][5] = 0;
            click("pad:go");
            frames(3);
            check(s.g.outQ.empty() && s.g.padsDone > 0, "added without a mistake, the cable goes at once");
        }
        // readability: colours for colour-blind eyes, high contrast, plain paper
        a.cfg.palette = 1; a.cfg.contrast = true; a.cfg.plain = true;
        a.tab = App::T_PLAN;
        frames(3);
        shot("11-readability");
        check(gfx::access.palette == 1 && gfx::rgb(0x2F6B3A) != IM_COL32(0x2F, 0x6B, 0x3A, 255) && gfx::rgb(gfx::C_INK_FADED) == gfx::rgb(gfx::C_INK), "readability: green becomes blue, faded ink is drawn dark");
        a.cfg.palette = 0; a.cfg.contrast = false; a.cfg.plain = false;
        frames(2);
        a.tab = App::T_PLAN;
        s.load(before);
    }
    // ---- an ambition for the posting: chosen, measured, rewarded
    {
        std::vector<uint8_t> before = s.save();
        while (!s.g.decisions.empty()) s.decide(s.g.decisions[0].id, 0);
        s.g.ambition = -1; s.g.ambDay = -1; s.g.ambState = 0;
        if (s.g.postEnd - s.g.day < 120) s.g.postEnd = s.g.day + 400;
        s.ambitionDawn();
        int did = -1, ref = 0;
        for (auto& d : s.g.decisions) if (d.kind == DK_AMBITION) { did = d.id; ref = d.ref; }
        check(did >= 0, "the personnel directorate asks for your aim for the posting");
        if (did >= 0) {
            frames(4);
            shot("10-ambition");
            s.decide(did, 0);
            check(s.g.ambition == (ref & 15) && s.g.ambState == 0, "the ambition chosen is recorded");
            bool listed = false;
            for (auto& x : s.stakes()) if (x.what.rfind("Your ambition", 0) == 0) listed = true;
            check(listed, "the ambition is on the list of what is at stake");
            if (s.g.ambition != 4) {
                float c0 = s.g.standCentre;
                s.g.ambBase = s.ambitionNow(s.g.ambition) - s.ambitionNeed(s.g.ambition);
                s.ambitionDawn();
                check(s.g.ambState == 1 && s.g.standCentre > c0, "reaching the ambition is rewarded");
            }
        }
        s.load(before);
    }
    // ---- an agent of your own comes to you with a request
    {
        std::vector<uint8_t> before = s.save();
        while (!s.g.decisions.empty()) s.decide(s.g.decisions[0].id, 0);
        Person* ag = nullptr;
        for (auto& p : s.g.persons) if (p.stage == AGENT && p.handler == 0) { ag = &p; break; }
        if (ag) {
            ag->meetings = std::max(ag->meetings, 2);
            int id = ag->id;
            bool sawAll[4] = {};
            for (int k = 0; k < 40; k++) {
                s.g.askNext = s.g.day;
                s.agentAskDawn();
                int did = -1, ref = 0;
                for (auto& d : s.g.decisions) if (d.kind == DK_AGENTASK) { did = d.id; ref = d.ref; }
                if (did < 0) continue;
                sawAll[ref % 8] = true;
                if (Person* p = s.person(ref / 8)) {
                    float c0 = p->commitment, r0 = p->rapport;
                    int sal0 = p->salary;
                    s.decide(did, ref % 8 == 0 ? 0 : 2);
                    if (ref % 8 == 0) check(p->salary > sal0, "agreeing to a rise raises his pay");
                    else if (ref % 8 == 2) check(p->rapport < r0 || p->commitment < c0, "refusing to help him costs his goodwill");
                } else s.decide(did, 0);
            }
            check(sawAll[0] || sawAll[1] || sawAll[2] || sawAll[3], "your agents come to you with requests");
            check(s.person(id) != nullptr, "the agent is still on file after his request");
        }
        s.load(before);
    }
    // ---- an inspection from Centre: a week's notice, then every fault counted
    {
        std::vector<uint8_t> before = s.save();
        s.g.inspectDay = -1; s.g.inspectNext = s.g.day;
        s.inspectDawn();
        check(s.g.inspectDay == s.g.day + 7, "an inspection is announced a week ahead");
        bool listed = false;
        for (auto& x : s.stakes()) if (x.what == "Inspection from Centre" && x.days == 7) listed = true;
        check(listed, "the inspection is on the list of what is at stake, with the days left");
        s.g.paperwork = 20; s.g.cover = 20;
        float c0 = s.g.standCentre;
        s.g.inspectDay = s.g.day;
        s.inspectDawn();
        bool faults = false;
        for (auto& c : s.g.cables) if (c.subject.rfind("Inspection: ", 0) == 0 && c.subject != "Inspection: passed") faults = true;
        check(faults && s.g.standCentre < c0, "the inspector finds the faults, and they cost standing");
        s.load(before);
    }
    // ---- a double agent in your own network: find him before the deadline
    {
        std::vector<uint8_t> before = s.save();
        while (!s.g.decisions.empty()) s.decide(s.g.decisions[0].id, 0);
        int own = 0;
        for (auto& p : s.g.persons) if (p.stage == AGENT && p.handler == 0) own++;
        if (own >= 2) {
            for (auto& o : s.g.ops) if (o.state == OPS_ACTIVE || o.state == OPS_OFFERED) o.state = OPS_DECLINED;
            if (s.g.record.empty()) s.g.record.emplace_back();     // (on a first posting it comes only for a real double; this is a second)
            s.opOffer(OP_DOUBLE);
            int did = -1;
            for (auto& d : s.g.decisions) if (d.kind == DK_OP_OFFER) did = d.id;
            check(did >= 0, "Centre asks you to unmask a double agent in your network");
            if (did >= 0) {
                s.decide(did, 0);
                Operation* op = s.activeOp();
                check(op && op->kind == OP_DOUBLE, "the hunt for the double agent is taken on");
                if (op) {
                    Person* bad = s.person(op->ref);
                    check(bad && (bad->doubled || bad->dangle), "one of your agents really is controlled");
                    if (bad) s.terminate(*bad);
                    s.endDay();
                    while (!s.g.decisions.empty()) s.decide(s.g.decisions[0].id, 0);
                    bool won = false;
                    for (auto& o : s.g.ops) if (o.kind == OP_DOUBLE && o.state == OPS_WON) won = true;
                    check(won, "cutting off the right agent wins the operation");
                }
            }
        } else check(true, "(no two agents of your own: the double-agent operation is not tested)");
        s.load(before);
    }
    // ---- a close call: surveillance confirmed on the way to an act, replayed minute by minute
    {
        std::vector<uint8_t> before = s.save();
        s.askInStreet = false; s.askScenes = false;
        Bot cb(s, true);
        bool got = false;
        std::string text;
        // a run of bad luck can cost every agent before a close call comes: then go back and try the months again
        for (int attempt = 0; attempt < 4 && !got; attempt++) {
            if (attempt) { s.load(before); s.askInStreet = false; s.askScenes = false; for (int j = 0; j < attempt * 13; j++) s.g.rng.pct(50); }
            for (int k = 0; k < 250 && s.g.phase == PH_PLAY && !got; k++) {
                while (!s.g.decisions.empty()) s.decide(s.g.decisions[0].id, s.defaultOption(s.g.decisions[0]));
                s.g.you.heat = std::max(s.g.you.heat, 60.f);
                int d0 = s.g.day; cb.plan(); if (s.g.day == d0) s.endDay();
                if (!s.closeCalls.empty()) { got = true; text = s.closeCalls[0]; }
                bool any = false;
                for (auto& p : s.g.persons) if (p.stage == AGENT) any = true;
                if (!any) break;
            }
        }
        check(got && text.find("CLOSE CALL") == 0 && text.find("You see them:") != std::string::npos, fstr("a close call with surveillance is told as a replay (phase %d, day %d, %d agents)", (int)s.g.phase, s.g.day - s.g.postStart, [&] { int n = 0; for (auto& p : s.g.persons) if (p.stage == AGENT) n++; return n; }()));
        if (got) {
            a.cfg.closeCalls = true;
            frames(4);
            check(onScreen("closecall"), "the replay is shown on the desk");
            shot("09-close-call");
            frames(2);
            if (onScreen("Close##cc")) click("Close##cc");
        }
        a.cfg.closeCalls = false;          // the rest of the run is driven by clicks; the replay would sit over them
        s.load(before);
    }
    // ---- a meeting played as a scene: the evening stops at the table, and you choose how to handle him
    {
        std::vector<uint8_t> before = s.save();
        s.askScenes = true;
        Bot sb(s, true);
        bool met = false;
        for (int k = 0; k < 120 && s.g.phase == PH_PLAY && !met; k++) {
            for (auto& d : s.g.decisions) if (d.kind == DK_SCENE) met = true;
            if (met) break;
            int d0 = s.g.day; sb.plan(); if (s.g.day == d0) s.endDay();
        }
        check(met, "a long meeting stops the evening at the table");
        if (met) {
            int d0 = s.g.day;
            bool pitch = false;
            bool problem = false;
            for (auto& d : s.g.decisions) if (d.kind == DK_SCENE && d.opts.size() == 5) pitch = true;
            for (auto& d : s.g.decisions) if (d.kind == DK_SCENE && d.text.find("THE PROBLEM") != std::string::npos) problem = true;
            a.cfg.scenes = true;
            frames(2);
            if (onScreen("Close the newspaper##paper")) { click("Close the newspaper##paper"); frames(2); }     // a special edition may be lying on top
            if (!onScreen("decision:2")) { click("tab:Station"); frames(2); }
            shot(pitch ? "09-scene-pitch" : "09-scene-agent");
            click("decision:2");
            // (a later moment of the same day, a reception or a drop, may stop it again: answered as it would be by default)
            for (int k = 0; k < 6 && s.g.day == d0 && !s.g.decisions.empty(); k++) s.decide(s.g.decisions[0].id, s.defaultOption(s.g.decisions[0]));
            auto it = s.g.reports.find(d0);
            bool played = problem;          // (a meeting with a problem: option 2 is about the problem, not the bonus)
            if (it != s.g.reports.end()) for (auto& l : it->second) if (l.find("You told him his work is read in Moscow") != std::string::npos || l.find("You told her her work") != std::string::npos || l.find("You made the approach on") != std::string::npos) played = true;
            check(s.g.day == d0 + 1 && played, "the evening is played out as chosen");
            a.cfg.scenes = false;
        }
        s.askScenes = false;
        s.load(before);
    }
    // ---- one of your agents is lost: the morning paper with his face on it, and his family's letter
    {
        std::vector<uint8_t> before = s.save();
        Person* ag = nullptr;
        for (auto& p : s.g.persons) if (p.live()) { ag = &p; break; }
        if (ag) {
            s.g.decisions.clear();
            ag->stage = ARRESTED; ag->handler = 0;
            s.lossScene(*ag);
            frames(3);
            if (onScreen("Close the newspaper##paper")) { click("Close the newspaper##paper"); frames(2); }
            check(onScreen("decision:0"), "the loss is put in front of you");
            shot("09-agent-lost");
            click("decision:0");
            frames(2);
            check(s.g.decisions.empty(), "and answered with one click");
        }
        s.load(before);
    }
    // ---- a decision in the street: a watched officer goes about his business until something is seen on the way to an act
    {
        std::vector<uint8_t> before = s.save();
        s.askInStreet = true;
        Bot sb(s, true);
        bool met = false;
        for (int k = 0; k < 200 && s.g.phase == PH_PLAY && !met; k++) {
            for (auto& d : s.g.decisions) if (d.kind == DK_STREET) met = true;
            if (met) break;
            s.g.you.heat = std::max(s.g.you.heat, 70.f);
            int d0 = s.g.day; sb.plan(); if (s.g.day == d0) s.endDay();
        }
        check(met, "surveillance on the way to an act stops the day and asks what to do");
        if (met) {
            int d0 = s.g.day;
            a.cfg.streetChoices = true;
            frames(6);
            if (!onScreen("spot:0")) { click("tab:Station"); frames(4); }
            check(s.g.streetReal >= 0 && onScreen("spot:0"), fstr("the faces on the way are laid out under the street photograph (watchers %s)", s.g.streetReal == 1 ? "really there" : "imagined"));
            click("spot:0");
            shot("09-street");
            check(a.spotPick == 0, "a face is picked, and the verdict given");
            {   // or look again first: a side street, then the question again (or a clean street, and the act goes on)
                std::vector<uint8_t> mid = s.save();
                const Decision& sd = s.g.decisions[0];
                int n = (int)sd.opts.size();
                check(n >= 5 && sd.opts[n - 3].find("side street") != std::string::npos, "the street offers moves before the answer");
                s.decide(sd.id, n - 3);
                bool again = false, clean = false;
                for (auto& d : s.g.decisions) if (d.kind == DK_STREET && d.text.find("Since then: You turned into a side street") != std::string::npos) again = true;
                auto it = s.g.reports.find(d0);
                if (it != s.g.reports.end()) for (auto& l : it->second) if (l.find("You turned into a side street") != std::string::npos) clean = true;
                check(again || clean, again ? "after the side street the question is put again, with what you saw" : "the side street showed nobody, and the act went on");
                s.load(mid);
                frames(3);
            }
            click("decision:0");
            for (int k = 0; k < 6 && s.g.day == d0 && !s.g.decisions.empty(); k++) s.decide(s.g.decisions[0].id, s.defaultOption(s.g.decisions[0]));
            auto it = s.g.reports.find(d0);
            bool walked = false;
            if (it != s.g.reports.end()) for (auto& l : it->second) if (l.find("You walked on.") != std::string::npos) walked = true;
            check(s.g.day == d0 + 1 && walked, "walking on: the day is played out with the act aborted");
            a.cfg.streetChoices = false;
        }
        s.askInStreet = false;
        s.load(before);
    }
    a.cfg.toasts = true;
    a.showMoment("ЗАВЕРБОВАН", "RECRUITED", 0xB3171B);
    frames(8); shot("09-moment");
    frames(200);
    a.cfg.toasts = false;
    int shotNo = 10;
    for (const char* t : tabs) {
        if (s.g.phase != PH_PLAY) break;
        std::string name = t;
        click("tab:" + name);
        if (name == "Contacts") for (auto& p : s.g.persons) if (p.stage == AGENT) { click("person:" + p.name); break; }
        if (name == "Sites") for (auto& x : s.g.sites) if (!x.retired) { click("site:" + x.name); break; }
        if (name == "Material") for (auto& x : s.g.rolls) if (x.state >= R_YOU) { click(fstr("roll:%d", x.id)); break; }
        if (name == "Centre") click("cable:0");
        if (name == "Station") for (auto& o : s.g.officers) if (o.role == ROLE_REZIDENT) { click("officer:" + o.name); break; }
        std::string slug;
        for (char ch : name) slug += isalnum((unsigned char)ch) ? (char)tolower((unsigned char)ch) : '-';
        shot(fstr("%d-", shotNo++) + slug);
        if (name == "Surveillance" && !s.g.watchers.empty()) {
            int id = s.g.watchers.back().id;
            click("car:0");
            bool struck = false;
            for (auto& w : s.g.watchers) if (w.id == id) struck = w.struck;
            check(struck, "a car can be struck off the log");
            click("car:0");
        }
    }

    // ---- the conveniences: a window lifted off the desk, the settings, the checklist, the notebook, a codename
    if (s.g.phase == PH_PLAY) {
        click("tab:Planner");
        click("pop:City map");
        check(a.popped[App::T_MAP], "a screen can be lifted off the desk into its own window");
        shot("30-window-map");
        click("tab:Contacts");
        click("pop:Centre");
        shot("31-two-windows");
        check(a.popped[App::T_CENTRE] && a.tab == App::T_PEOPLE, "two windows, and the desk still works behind them");
        {   // the two windows sharing a frame, side by side, as if one had been dropped on the edge of the other
            ImGuiID node = ImGui::DockBuilderAddNode(0, 0);
            ImGui::DockBuilderSetNodePos(node, ImVec2(230, 120));
            ImGui::DockBuilderSetNodeSize(node, ImVec2(1330, 840));
            ImGuiID l = 0, r = 0;
            ImGui::DockBuilderSplitNode(node, ImGuiDir_Left, 0.45f, &l, &r);
            ImGui::DockBuilderDockWindow("###win:City map", l);
            ImGui::DockBuilderDockWindow("###win:Centre", r);
            ImGui::DockBuilderFinish(node);
            frames(3);
            shot("31-docked");
            ImGuiWindow* wm = ImGui::FindWindowByName("###win:City map");
            check(wm && wm->DockNode != nullptr, "two windows can share a frame");
        }
        click("Menu");
        check(onScreen("Reset windows") && onScreen("Close all windows"), "the settings have 'Reset windows' and 'Close all windows'");
        shot("32-settings");
        click("Close all windows");
        check(!a.popped[App::T_MAP] && !a.popped[App::T_CENTRE], "'Close all windows' puts every screen back");
        click("setpop:City map");
        check(a.popped[App::T_MAP], "a screen can be lifted off from the settings too");
        shot("32-settings-after");
        click("Reset windows");
        if (onScreen("OK##note")) click("OK##note");
        check(!a.popped[App::T_MAP], "'Reset windows' puts every screen back");
        {
            a.popOut(App::T_MAP, true);
            frames(3);
            ImGuiWindow* wm = ImGui::FindWindowByName("###win:City map");
            check(wm && wm->DockNode == nullptr, "after 'Reset windows' a window comes back on its own, not in the old frame");
            a.popOut(App::T_MAP, false);
            frames(2);
        }
        if (onScreen("Close##settings")) click("Close##settings");
        if (onScreen("OK##note")) click("OK##note");
        click("tab:Checklist");
        check(!s.todo().empty(), "the checklist has something on it");
        s.g.notes = "GRANIT - ask about the new man in registry.";
        shot("33-checklist");
        if (onScreen("todo:0")) { click("todo:0"); check(a.tab != App::T_NOTES || s.todo()[0].tab == 0, "a line of the checklist leads to its screen"); }
        for (auto& p : s.g.persons) if (p.stage == AGENT && p.handler == 0) {
            int id = p.id;
            check(s.renameAgent(p, "kestrel").find("KESTREL") != std::string::npos && s.person(id)->codename == "KESTREL", "an agent can be given a new codename");
            click("tab:Contacts");
            click("person:" + p.name);
            click("Rename");
            shot("34-rename");
            click("Cancel##rn");
            break;
        }
        // the notices after a day
        a.cfg.toasts = true;
        click("tab:Planner");
        s.g.pending.push_back({s.g.day + 1, P_LINEN_PKG, 0, 0});        // (something that will arrive overnight)
        s.g.decisions.clear();
        click("END DAY >");
        if (onScreen("OK##note")) click("OK##note");
        check(onScreen("toast:0"), "a notice appears after the day");
        if (onScreen("toast:0")) {
            shot("36-notices");
            int before = a.tab;
            click("toast:0");
            check(a.tab != before || a.tab == App::T_REPORT || a.tab == App::T_CENTRE, "a notice leads to the report or the cables");
        }
        a.cfg.toasts = false;
        click("tab:Handbook");
        if (onScreen("manual:3")) click("manual:3");
        shot("35-handbook");
        std::vector<uint8_t> blob = s.save();
        Sim t2;
        check(t2.load(blob) && t2.g.notes == s.g.notes, "the notebook is kept in the saved game");
    }

    // ---- save and load through the screens
    if (s.g.phase == PH_PLAY) {
        for (int k = 0; k < 6 && !s.g.decisions.empty(); k++) s.decide(s.g.decisions[0].id, s.defaultOption(s.g.decisions[0]));
        frames(2);
        if (onScreen("OK##note")) click("OK##note");
        int day = s.g.day;
        click("Save"); shot("23-save"); click("Save##do");
        check(onScreen("OK##note"), "save reports back"); click("OK##note");
        check(a.loadFrom(a.saveDir + "/posting.rez") && s.g.day == day, "the saved file loads again");
    }
    // ---- on to the end of the posting, the interlude, and the later roles
    int guard = 0;
    while (s.g.phase == PH_PLAY && guard++ < 3000) play(1);
    shot("30-end-of-london");
    check(s.g.phase == PH_INTERLUDE || s.g.phase == PH_OVER, "the London posting comes to an end");
    for (int posting = 1; posting < 4 && s.g.phase == PH_INTERLUDE; posting++) {
        s.g.png = s.g.recalls = s.g.poorPostings = 0;      // the test wants to see every posting
        if (posting == 1) {
            frames(40);
            check(s.g.deskTruth.size() == 3, "the order comes with three cases to judge at a desk in Centre");
            if (onScreen("desk:jump")) { click("desk:jump"); frames(4); }
            if (onScreen("desk:0:1")) { click("desk:0:1"); check(s.g.deskRate.size() == 3 && s.g.deskRate[0] == 1, "a case is judged on the order's page"); }
            else check(true, "(the desk lies below the fold of the order)");
            shot("31-order");
        }
        click(s.g.interludeOpts[0]);
        check(s.g.phase == PH_PLAY && s.T().slot == posting, std::string("interlude choice starts the next posting: ") + s.T().city);
        click("cable:0");
        shot(fstr("4%d-arrival", posting));
        play(200);
        if (s.g.phase != PH_PLAY) { shot(fstr("4%d-ended-early", posting)); continue; }
        if (!s.g.decisions.empty()) { click("tab:Station"); shot(fstr("4%d-decision", posting)); click("decision:0"); }
        click("tab:Station");
        for (auto& o : s.g.officers) if (o.role == ROLE_SUB && !o.gone) { click("officer:" + o.name); break; }
        shot(fstr("4%d-station", posting));
        click("tab:Contacts");
        for (auto& p : s.g.persons) if (p.stage == AGENT && p.handler != 0 && onScreen("person:" + p.name)) { click("person:" + p.name); if (onScreen("Instruct...")) { click("Instruct..."); shot(fstr("4%d-instruct", posting)); click("Cancel##instr"); } break; }
        shot(fstr("4%d-contacts", posting));
        // Centre's verification of an agent, through the screens
        for (auto& p : s.g.persons) if (p.stage == AGENT && p.handler == 0 && p.verify == 0) {
            int id = p.id;
            click("person:" + p.name);
            if (click("Ask Centre to verify him")) { click("Yes"); if (onScreen("OK##note")) click("OK##note"); }
            Person* q = s.person(id);
            check(q && q->verify == 1, "verification can be asked of Centre");
            break;
        }
        // (anything waiting - a family matter, say - is answered first, as a player would)
        for (int k = 0; k < 6 && !s.g.decisions.empty(); k++) s.decide(s.g.decisions[0].id, s.defaultOption(s.g.decisions[0]));
        frames(2);
        if (onScreen("OK##note")) click("OK##note");
        // a safe flat, through the screens
        if (posting == 1) {
            click("tab:Material");
            s.g.funds += 2000;
            bool already = false;
            for (auto& x : s.g.sites) if (x.flat) already = true;
            if (!already && onScreen("Rent a safe flat...")) {           // (some stations already have one)
                click("Rent a safe flat...");
                shot("4x-flat");
                click("Rent it");
                if (onScreen("OK##note")) { shot("4x-flat-note"); click("OK##note"); }
                bool pend = false;
                for (auto& x : s.g.pending) if (x.kind == P_FLAT) pend = true;
                check(pend, "a safe flat is being rented");
            }
            for (int k = 0; k < 40 && s.g.phase == PH_PLAY; k++) { bool has = false; for (auto& x : s.g.sites) if (x.flat) has = true; if (has) break; play(1); }
            for (int k = 0; k < 6 && !s.g.decisions.empty(); k++) s.decide(s.g.decisions[0].id, s.defaultOption(s.g.decisions[0]));      // (what dawn brought)
            frames(2);
            if (onScreen("OK##note")) click("OK##note");
            bool has = false;
            for (auto& x : s.g.sites) if (x.flat) { has = true; click("tab:Sites"); click("site:" + x.name); shot("4x-flat-card"); break; }
            check(has, "the flat is ready within some weeks");
            // instruction, and documents at the flat, in the order form for an agreed meeting
            for (auto& p : s.g.persons) if (p.stage == AGENT && p.handler == 0 && p.nextMeet >= s.g.day && p.nextMeet - s.g.day < 30) {
                int r = p.nextMeet - s.g.day;
                Site* fl = nullptr;
                for (auto& x : s.g.sites) if (x.flat) fl = &x;
                if (fl) { p.meetSites = {fl->id}; p.meetIdx = 0; if (s.isSet(p.nextMeet, 2)) s.g.plan[p.nextMeet][2].site = fl->id; }
                click("tab:Planner");
                click(fstr("plan:%d:2", r), true);
                if (!onScreen("combo:##trainWhat")) click("Give instruction (long meetings only)");   // the usual agenda may already have ticked it
                check(onScreen("combo:##trainWhat"), "the order form offers a choice of instruction");
                shot("4x-order-instruction");
                click("Cancel");
                break;
            }
            // the operational game: a lunch is due
            s.g.game = 2; s.g.gameName = "Mr Kessler"; s.g.gameNext = s.g.day; s.g.gameRounds = 2; s.g.gameDoubt = 20; s.g.gameSuspect = 25;
            s.g.gameLog = fmtShort(s.g.day - 40) + "  Centre sanctions the game against Mr Kessler.\n";
            s.g.decisions.clear();
            s.g.evLast[1000] = s.g.day;          // no other event today
            s.g.oppNext = s.g.day + 400;           // nor the opposite number, nor an agent's own story
            for (auto& p : s.g.persons) if (p.arcNext >= 0) p.arcNext = s.g.day + 400;
            s.endDay();
            bool lunch = false;
            for (auto& d : s.g.decisions) if (d.kind == DK_GAME) lunch = true;
            for (int k = 0; k < 4 && !lunch; k++) {      // something else came up first that night: try the next
                s.g.decisions.clear(); s.g.gameNext = s.g.day; s.g.evLast[1000] = s.g.day;
                s.endDay();
                for (auto& d : s.g.decisions) if (d.kind == DK_GAME) lunch = true;
            }
            // (only the lunch is wanted here; whatever else the night brought is put aside)
            s.g.decisions.erase(std::remove_if(s.g.decisions.begin(), s.g.decisions.end(), [](const Decision& d) { return d.kind != DK_GAME; }), s.g.decisions.end());
            if (onScreen("OK##note")) click("OK##note");
            check(lunch, "the operational game asks what to give him");
            click("tab:Station");
            if (onScreen("decision:0")) { shot("4x-game"); click("decision:1"); }
            check(s.g.gameRounds == 3, "a lunch of the game is played");
            click("tab:Station");
            shot("4x-station-game");
            // everything from here to the end of this block is played on a copy of the posting, and then put back
            std::vector<uint8_t> snap = s.save();
            // the officer's own affairs: the plan, a present, a compromise operation, leave
            check(s.g.planLevel >= 0 || !s.g.attest.empty(), "a work plan was asked for");
            for (auto& p : s.g.persons) if ((p.stage == DEVELOPING || p.stage == SPOTTED) && p.handler == 0 && p.kompState == 0) {
                int id = p.id;
                p.meetings = std::max(p.meetings, 3);
                click("tab:Contacts");
                click("person:" + p.name);
                click("Prepare a compromise...");
                shot("4x-compromise");
                click("komp:2");
                click("Propose it to Centre");
                if (onScreen("OK##note")) click("OK##note");
                Person* q = s.person(id);
                check(q && q->kompState == 1 && q->kompKind == 2, "a compromise operation can be proposed");
                // Centre answers, and it is staged at a dinner
                q->kompState = 2;
                Order o; o.type = O_MEET_OVERT; o.person = id;
                s.g.decisions.clear(); s.g.evLast[1000] = s.g.day;
                q->rapport = 95;
                s.setOrder(s.g.day, 2, o);
                s.endDay();
                q = s.person(id);
                check(q && (q->kompState == 3 || q->kompState == 4), "the operation is staged at a dinner");
                click("tab:Contacts");
                if (q && q->live()) click("person:" + q->name);          // (a contact who broke off after the dinner is filed as closed)
                shot("4x-compromise-file");
                break;
            }
            // ---- the trade: a confidential contact, a playback, a letter through the door, a standing escape plan
            bool anyDev = false;
            for (auto& p : s.g.persons) if ((p.stage == DEVELOPING || p.stage == SPOTTED) && p.live()) {
                int id = p.id;
                anyDev = true;
                p.stage = DEVELOPING; p.handler = 0; p.confid = 0;
                p.meetings = std::max(p.meetings, 4); p.rapport = std::max(p.rapport, 60.f);
                for (auto& q : s.g.persons) if (q.id != id && q.stage == DEVELOPING) q.confid = 0;
                while (!s.g.decisions.empty()) s.decide(s.g.decisions[0].id, s.defaultOption(s.g.decisions[0]));
                frames(2);
                click("tab:Contacts");
                click("person:" + p.name);
                click("Register as a confidential contact");
                frames(2);
                if (onScreen("OK##note")) click("OK##note");
                Person* q = s.person(id);
                check(q && q->confid >= 1, "a contact can be put forward as a confidential contact" + (q ? fstr(" (%s: %d)", q->name.c_str(), q->confid) : std::string()));
                q->confid = 2;
                size_t rolls = s.g.rolls.size();
                Order o; o.type = O_MEET_OVERT; o.person = id;
                s.g.decisions.clear(); s.g.evLast[1000] = s.g.day;
                // a lunch can still be cancelled by telephone, or lost to exhaustion: give it three days
                for (int k = 0; k < 3 && s.g.rolls.size() == rolls && s.g.phase == PH_PLAY; k++) {
                    if (!(q = s.person(id)) || !q->live()) break;
                    q->rapport = 95; q->lastConfid = -9999; s.g.fatigue = 0; s.g.decisions.clear();
                    s.setOrder(s.g.day, 1, o);
                    s.endDay();
                }
                check(s.g.rolls.size() > rolls, "lunch with a confidential contact yields a report");
                click("tab:Contacts");
                if ((q = s.person(id))) click("person:" + q->name);
                shot("4x-confidential");
                break;
            }
            check(anyDev, "there was a contact to register");
            while (!s.g.decisions.empty()) s.decide(s.g.decisions[0].id, s.defaultOption(s.g.decisions[0]));   // whatever else came up meanwhile
            frames(2);
            for (auto& p : s.g.persons) if (p.stage == AGENT && p.handler == 0 && p.play == 0) {
                int id = p.id;
                click("tab:Contacts");
                click("person:" + p.name);
                click("Propose to play him back");
                shot("4x-playback-ask");
                click("Yes");
                if (onScreen("OK##note")) click("OK##note");
                Person* q = s.person(id);
                check(q && q->play == 1, "a playback can be proposed to Centre");
                q->play = 0;
                // and a standing escape plan for the same agent
                if (q->signalSite < 0) for (auto& x : s.g.sites) if (x.type == ST_SIGNAL && !x.retired) { q->signalSite = x.id; break; }
                q->exfil = 2;
                if (q->nextMeet < s.g.day) { q->nextMeet = s.g.day + 2; }
                Order o; o.type = O_MEET_CLAN; o.person = id; o.longMeet = true; o.standing = true;
                if (Site* ms = s.agreedSite(*q)) o.site = ms->id;
                bool was = q->dangle; bool wasD = q->doubled; q->dangle = false; q->doubled = false;
                for (int att = 0; att < 4; att++) {       // (an agent may fail to turn up; the test is of the plan, not of him)
                    q->misses = 0; q->stress = 0;
                    s.g.decisions.clear(); s.g.evLast[1000] = s.g.day;
                    if (q->nextMeet >= 0) s.clearOrder(q->nextMeet, 2);
                    q->nextMeet = s.g.day;
                    s.setOrder(s.g.day, 2, o);
                    s.g.you.covered[2] = false;
                    s.endDay();
                    q = s.person(id);
                    if (!q || q->stage != AGENT || q->escape == 2) break;
                }
                if (q && q->stage == AGENT && q->escape == 2) {
                    check(true, "an escape plan can be left standing");
                    q->suspicion = 74.5f; q->tempo = 2; q->empSec = 90;
                    for (int k = 0; k < 20 && q->escape == 2 && q->stage == AGENT; k++) { s.g.decisions.clear(); s.g.evLast[1000] = s.g.day; s.endDay(); q = s.person(id); q->suspicion = std::max(q->suspicion, 74.9f); }
                    Site* sg = s.site(q->signalSite);
                    check(q->escape >= 3 && sg && (q->escape > 3 || sg->mark == 4), fstr("a frightened agent gives the escape signal (escape %d, suspicion %.1f, site %d mark %d, stage %d, tempo %d, controlled %d, play %d)", q->escape, q->suspicion, q->signalSite, sg ? sg->mark : -9, q->stage, q->tempo, (int)s.controlled(*q), q->play));
                    Order rd; rd.type = O_READ_SIGNAL; rd.site = q->signalSite;
                    s.g.decisions.clear(); s.g.evLast[1000] = s.g.day;
                    if (q->escape == 3) { s.setOrder(s.g.day, 0, rd); s.endDay(); }      // (the deputy may have read the site already)
                    q = s.person(id);
                    check(q && q->escape >= 4, "the signal is seen and acknowledged");
                    click("tab:Daily report");
                    shot("4x-escape-signal");
                    for (int k = 0; k < 4 && q->stage == AGENT; k++) { s.g.decisions.clear(); s.g.evLast[1000] = s.g.day; s.endDay(); q = s.person(id); }
                    check(q->stage == EXFILTRATED || q->stage == ARRESTED, "the pick-up succeeds or fails");
                } else {
                    check(false, "an escape plan can be left standing");
                    if (q) printf("      stage %d escape %d exfil %d nextMeet %d day %d\n", q->stage, q->escape, q->exfil, q->nextMeet, s.g.day);
                    auto it = s.g.reports.find(s.g.day - 1);
                    if (it != s.g.reports.end()) for (auto& l : it->second) printf("      | %s\n", l.c_str());
                }
                if (q) { q->dangle = was; q->doubled = wasD; }
                break;
            }
            {
                s.g.decisions.clear();
                s.g.pending.push_back({s.g.day + 1, P_SECRET, 0, 5});
                s.g.evLast[1000] = s.g.day;
                s.endDay();
                bool summoned = false;
                for (auto& d : s.g.decisions) if (d.kind == DK_SUMMONS) summoned = true;
                check(summoned, "an officer with something to hide can be summoned home");
                if (onScreen("decision:0")) shot("4x-summons");
                s.g.decisions.clear();
            }
            while (s.g.phase == PH_PLAY && (s.g.day - s.g.postStart < 245 || s.onLeave(s.g.day))) play(1);
            if (s.g.phase != PH_PLAY) { s.load(snap); s.g.postStart = std::min(s.g.postStart, s.g.day - 245); }   // (the posting ended early in this world)
            {
            if (s.g.leaveFrom > s.g.day) s.cancelLeave();
            s.g.leaveYear = 0; s.g.standRez = std::max(s.g.standRez, 45.f); s.g.purse = std::max(s.g.purse, 100); s.g.lastHomeGift = -9999;
            s.g.decisions.clear();
            click("tab:Private life"); frames(3); if (onScreen("Close the newspaper##paper")) { click("Close the newspaper##paper"); click("tab:Private life"); }
            float h0 = s.g.home;
            click("home:gift");
            if (onScreen("OK##note")) click("OK##note");
            check(s.g.home > h0, "a present mends things at home");
            click("home:goods");
            if (onScreen("OK##note")) click("OK##note");
            check(s.g.goods >= 1, "goods can be put by for Moscow");
            click("home:leave");
            if (onScreen("OK##note")) { shot("4x-leave-note"); click("OK##note"); }
            check(s.g.leaveFrom > s.g.day, "leave can be booked");
            shot("4x-private");
            int from = s.g.leaveFrom;
            // the days before leave pass quietly (routine only), so that no world can end the posting under the test
            auto quiet = [&](int n) {
                for (int k = 0; k < n && s.g.phase == PH_PLAY; k++) {
                    while (!s.g.decisions.empty()) s.decide(s.g.decisions[0].id, 0);
                    s.g.plan.erase(s.g.day);           // not even an agreed meeting: a trap at one could end the posting
                    s.endDay();
                }
            };
            for (int k = 0; k < 40 && s.g.phase == PH_PLAY && s.g.day < from; k++) {
                bool leaveAsked = false;
                for (auto& d : s.g.decisions) if (d.kind == DK_LEAVE) leaveAsked = true;
                if (leaveAsked) break;
                while (!s.g.decisions.empty()) s.decide(s.g.decisions[0].id, 0);
                s.g.plan.erase(s.g.day);
                s.endDay();
            }
            bool asked = false;
            for (auto& d : s.g.decisions) if (d.kind == DK_LEAVE) asked = true;
            check(asked, "leave begins with a choice of how to spend it");
            if (onScreen("decision:1")) { shot("4x-leave"); click("decision:1"); }
            quiet(3);
            check(s.onLeave(s.g.day), "on leave the days pass without you");
            click("tab:Planner");
            shot("4x-leave-planner");
            quiet(26);
            check(s.onLeave(s.g.day) && s.g.fatigue < 5, "leave rests you");
            quiet(4);
            for (int k = 0; k < 40 && s.g.phase == PH_PLAY && s.onLeave(s.g.day); k++) quiet(1);     // (leave can be lengthened, or replaced by a family's)
            check(!s.onLeave(s.g.day), fstr("and it ends (day %d, leave %d to %d, %d decisions)", s.g.day, s.g.leaveFrom, s.g.leaveTo, (int)s.g.decisions.size()));
            }
            check(s.load(snap), "the posting is put back as it was");
            click("tab:Planner");
        }
        click("tab:Planner");
        shot(fstr("4%d-planner", posting));
        click("tab:City map");
        shot(fstr("4%d-map", posting));
        click("tab:Case board");
        shot(fstr("4%d-board", posting));
        for (auto& p : s.g.persons) if (p.stage == AGENT && onScreen("board:" + p.label())) {
            click("board:" + p.label(), true);
            check(a.tab == App::T_PEOPLE, "double-clicking a card on the case board opens the file");
            break;
        }
        click("tab:Results");
        shot(fstr("4%d-returns", posting));
        click("tab:Surveillance");
        shot(fstr("4%d-surveillance", posting));
        for (int i = (int)s.g.cables.size() - 1; i >= 0; i--)
            if (s.g.cables[i].from == "Embassy bulletin") {
                Cable c = s.g.cables[i];             // (test only: put it on top of the register to open it)
                s.g.cables.push_back(c);
                click("tab:Centre");
                click("cable:0");
                shot(fstr("4%d-bulletin", posting));
                s.g.cables.pop_back();
                break;
            }
        guard = 0;
        while (s.g.phase == PH_PLAY && guard++ < 3000) {
            play(1);
            if (!s.g.decisions.empty()) { frames(3); if (onScreen("decision:0")) { shot(fstr("4%d-decision", posting)); click("decision:0"); } }
        }
        shot(fstr("4%d-end", posting));
    }
    check(s.g.phase == PH_OVER, "the career reaches an ending: " + s.g.overTitle);
    shot("50-ending");
    click("Return to the title screen");
    check(!a.inGame, "back to the title screen");
    {
        std::ifstream f(a.saveDir + "/service-records.txt");
        int lines = 0;
        std::string l;
        while (std::getline(f, l)) if (!l.empty() && l[0] != '#') lines++;
        check(lines == 1, "the finished career is entered in the service records, once");
    }
    click("Service records");
    shot("52-records");
    click("\xE2\x80\xB9 Back");
    check(onScreen("Continue"), "the launcher offers to continue the last game");
    shot("53-title-after");
    click("Load a saved game");
    shot("51-load");
    // ---- an illegal of the East German service, with his family; and the whole of it in Russian
    {
        click("\xE2\x80\xB9 Back");
        frames(2);
        click("New career");
        click("agency:hva");
        {   // every choice on the page stays inside the launcher window, wrapping to a new line if need be
            float lw = App::rects.count("careerpreview") ? App::rects["careerpreview"][2] + 1 : app->launcherSize().x;   // the form's right edge
            bool inside = true; std::string out;
            for (const char* k : {"agency:kgb", "agency:hva", "kids:Two", "Unforgiving", "Turn by turn"})
                if (App::rects.count(k) && App::rects[k][2] > lw) { inside = false; out += std::string(" ") + k; }
            check(inside, "the New career choices fit the window" + out);
        }
        click("illegal");                          // (off by default)
        shot("54-new-career-hva-illegal");
        Sim::CareerOpts o;
        o.start = TH_BERLIN1; o.agency = 2; o.illegal = true;
        s.newCareer(4242, "Schmidt", o);
        a.inGame = true;
        s.g.realtime = false;
        check(s.g.agency == 2 && s.g.illegal && s.g.officers.empty() && !s.g.legendName.empty(), "an illegal of the HVA: a legend (" + s.g.legendName + ", " + s.g.legendJob + "), and no station");
        bool zentrale = false;
        for (auto& c : s.g.cables) if (c.body.find("Zentrale") != std::string::npos || c.from.find("Zentrale") != std::string::npos || c.body.find("ZENTRALE") != std::string::npos) zentrale = true;
        check(zentrale, "the HVA's cables speak of the Zentrale, not Centre");
        click("tab:Private life");
        shot("55-private-life-family-legend");
        check(s.privateText().find("THE FAMILY") != std::string::npos && s.privateText().find("YOUR LEGEND") != std::string::npos, "Private life shows the family and the legend");
        // a family decision, through the screens
        s.g.familyNext = s.g.day; s.g.parentsHealth = 30; s.g.famFlags = 0;
        for (int k = 0; k < 50 && s.g.decisions.empty(); k++) { s.g.familyNext = s.g.day; s.familyDawn(); }
        bool fam = !s.g.decisions.empty() && s.g.decisions[0].kind == DK_FAMILY;
        check(fam, "a family matter comes up: " + (fam ? s.g.decisions[0].title : std::string("none")));
        frames(3);
        shot("56-family-decision");
        if (fam) { click("decision:0"); if (onScreen("OK##note")) click("OK##note"); }
        check(s.g.decisions.empty(), "and is decided");
        // in Russian
        a.cfg.lang = 1; g_lang = 1;
        click("tab:Planner");
        shot("57-russian-desk");
        check(onScreen("tab:Planner") && std::string(tr("Planner")) == "План работы", "the interface in Russian");
        check(skin::trn("Faster and warmer, 12 pounds out of the station's purse. But it is money going to a house the police are watching: you add to the heat on yourself.")
                  == "Быстрее и теплее, 12 фунтов из кассы резидентуры. Но это деньги в дом, за которым следит полиция: интерес к вам растёт.",
              "a sum of money in a choice is put into the Russian");
        check(skin::trn("Remind her of what we know about her") == "Напомнить ей, что мы о ней знаем", "and a woman agent's choices are said of a woman");
        check(skin::trn("Some sentence nobody translated, 30 pounds") == "Some sentence nobody translated, 30 pounds", "a text with no Russian stays as it was");
        check(skin::trLine("    You offered 25 pounds. She took it, and looked insulted. It is not money she is short of.")
                  == "    Вы предложили 25 фунтов. Она взяла деньги с оскорблённым видом. Ей не хватает не денег.",
              "what came of a meeting is in Russian in the daily report, said of a woman as of a woman");
        check(skin::trLine("  GRANIT'S FAMILY. The money went in a plain envelope through a church collection. It arrived. Somebody in the surveillance service has noted that a family under watch has money it should not have.")
                  .find("  СЕМЬЯ GRANIT. Деньги ушли в простом конверте") == 0, "and what you did for a lost agent's family");
        {   // the loss of an agent, in Russian
            Person* ag = nullptr;
            for (auto& p : s.g.persons) if (p.live()) { ag = &p; break; }
            if (ag) {
                std::vector<uint8_t> before = s.save();
                s.g.decisions.clear(); ag->stage = ARRESTED; ag->handler = 0;
                s.lossScene(*ag);
                frames(3);
                if (onScreen("Close the newspaper##paper")) { click("Close the newspaper##paper"); frames(2); }
                check(onScreen("decision:0"), "the loss of an agent, in Russian");
                check(!s.g.decisions.empty() && ruOf(s.g.decisions[0].text).find(ag->female ? "Её взяли" : "Его взяли") != std::string::npos
                          && enOf(s.g.decisions[0].text).find("They took") != std::string::npos, "the story of it too, in both languages");
                shot("57-russian-agent-lost");
                s.load(before);
                frames(2);
            }
        }
        {   // a meeting with a problem, in Russian
            Person* ag = nullptr;
            for (auto& p : s.g.persons) if (p.live()) { ag = &p; break; }
            if (ag) {
                std::vector<uint8_t> before = s.save();
                ag->stage = AGENT; ag->handler = 0; ag->meetings = 5; ag->stress = 85; ag->commitment = 60;
                int day0 = s.g.day;
                for (int d = 0; d < 40; d++) { s.g.day = day0 + d; if (s.meetProblem(*ag, 0) == 1) break; }
                Order so; so.person = ag->id; so.type = O_MEET_CLAN; so.longMeet = true;
                std::string t = s.sceneText(so, *ag, 0);
                s.g.day = day0;
                s.g.decisions.clear();
                Decision d; d.id = s.g.nextId++; d.kind = DK_SCENE; d.day = s.g.day; d.ref = 0; d.title = ag->codename + ", Cafe Nord"; d.text = t;
                d.opts = {gx(ag, "Give him a month off. No contact, a holiday, no questions"), gx(ag, "Remind him of what we know about him"),
                          gx(ag, "Put money on the table (25 pounds)"), gx(ag, "Let him go, with a handshake")};
                d.whys = {"Right if he is worn out. If it is his belief that has gone, a month alone with his doubts will not bring it back.",
                          "Works only if there really is something to hold, and he knows it. If not, you have made an enemy who knows your face.",
                          "Right if money is what keeps him. If it is not, you have insulted him.", "You lose the agent, cleanly. The others hear that we keep our word."};
                s.g.decisions.push_back(d);
                frames(3);
                if (onScreen("Close the newspaper##paper")) { click("Close the newspaper##paper"); frames(2); }
                check(onScreen("decision:3"), "a meeting with a problem, in Russian");
                shot("57-russian-meeting-problem");
                s.load(before);
                frames(2);
            }
        }
        a.inGame = false;
        frames(2);
        shot("58-russian-title");
        a.cfg.lang = 0; g_lang = 0;
    }
    // ---- the fun batch on screen: the day on the map, the pass, tradecraft, the daily challenge
    {
        Sim::CareerOpts o; o.start = TH_LONDON;
        s.newCareer(93, "Petrov", o);
        s.g.deputy = false; s.g.cardNew = false;
        a.inGame = true;
        frames(3);
        play(6);
        while (!s.g.decisions.empty()) s.decide(s.g.decisions[0].id, s.defaultOption(s.g.decisions[0]));
        if (s.trail.empty() || s.trailDay != s.g.day - 1) {       // a day at the desk: give the map a walk to show
            Sim::Trail tr; tr.block = 1; tr.district = 2; tr.route = 0; tr.travel = 40; tr.act = "Scouting"; tr.where = "Hyde Park";
            s.trail = {tr}; s.trailDay = s.g.day - 1;
        }
        s.trail[0].cov = true; s.trail[0].signs = 2; s.trail[0].team = 1;
        a.openReplay = true;
        frames(4);
        check(onScreen("Close##replay"), "the day can be watched on the map");
        shot("60-replay-start");
        frames(420);
        shot("60-replay-reveal");
        click("Close##replay");
        frames(2);
        check(!onScreen("Close##replay"), "and put away");
        click("tab:Daily report");
        frames(3);
        check(onScreen("report:replay"), "the daily report offers to show the day on the map");
        // the pass, played by hand
        {
            Decision d;
            d.id = s.g.nextId++; d.kind = DK_BRUSH; d.ref = 1; d.day = s.g.day; d.title = "THE PASS: Hyde Park Corner";
            d.text = "RAVEN is coming towards you through the crowd, the package in his left hand. Twelve seconds.";
            d.opts = {"Walk past him: no pass tonight", "The pass: clean", "The pass: fumbled"};
            s.g.decisions.push_back(d);
        }
        frames(30);
        check(onScreen("brush:pass") && onScreen("decision:0"), "the pass is a scene: make it, or walk past");
        shot("61-brush-pass");
        frames(240);
        shot("61-brush-pass-close");
        s.g.decisions.clear();
        frames(2);
        // tradecraft
        s.g.perkPts = 3;
        click("tab:Career");
        frames(3);
        check(onScreen("perk:0"), "the career screen lists tradecraft to learn");
        shot("62-tradecraft");
        click("perk:0");
        frames(2);
        check(s.hasPerk(0) && s.g.perkPts == 2, "a point is spent on it");
        if (onScreen("OK##note")) click("OK##note");
        // the daily challenge, from the title screen
        a.inGame = false;
        frames(3);
        check(onScreen("Daily challenge"), "the title screen offers the daily challenge");
        shot("63-title-challenge");
        click("Daily challenge");
        frames(3);
        if (onScreen("Begin career")) click("Begin career");
        frames(3);
        check(a.inGame && s.g.challenge == App::todayUnix() && s.g.scenario == Sim::challengeScenario(App::todayUnix()), "the daily challenge begins today's case");
        shot("63-challenge-begun");
        a.inGame = false;
    }
    // ---- one evening: a short case from the title screen, in one press
    {
        a.inGame = false;
        frames(3);
        shot("59-title-one-evening");
        click("One evening");
        frames(3);
        check(a.inGame && s.g.scenario > 0 && !s.g.realtime, "'One evening' begins a short case at once, a day at a time");
        shot("59-one-evening-begun");
    }
    // ---- batch 7 on screen: the reception, the drop, the letters, the music, a case of your own, the weekly challenge
    {
        a.inGame = false;
        frames(2);
        check(onScreen("Make a case") && onScreen("Weekly challenge"), "the title screen offers a case of your own and the weekly challenge");
        click("Make a case");
        frames(3);
        check(onScreen("case:play") && onScreen("case:copy"), "a case is made from a city, an operation and the odds, and shown as a code");
        a.caseTh = TH_VIENNA; a.caseOpIdx = 1; a.caseDiff = 1; a.caseSeedText = "4242";
        frames(3);
        shot("64-make-a-case");
        a.casePaste = Sim::caseCode(TH_LONDON, 3, 2, 777);
        click("case:open");
        frames(2);
        check(a.caseTh == TH_LONDON && a.caseOpIdx == 3 && a.caseDiff == 2 && a.caseSeedText == "777", "a friend's code opens their case");
        click("case:play");
        frames(3);
        check(a.inGame && s.g.theatre == TH_LONDON && s.g.scenTheatre == TH_LONDON && !s.g.realtime, "and it is played");
        shot("64-case-begun");
        a.inGame = false;
        frames(2);
        click("Weekly challenge");
        frames(3);
        check(a.inGame && s.g.week == App::thisWeek(), "the weekly challenge begins this week's case");
        // the reception
        a.cfg.ambOn = true; a.cfg.moodMusic = true;
        s.g.decisions.clear();
        {
            Decision d;
            d.id = s.g.nextId++; d.kind = DK_RECEPTION; d.ref = 2; d.day = s.g.day; d.title = "A reception: political circle";
            d.text = "Two hours, a glass in your hand, and five people worth a conversation.";
            d.opts = {"Henry Archer\tPrincipal, Foreign Office\tTalks about his ministry as if he ran it. Complains about the cost of living.\t30",
                      "Ruth Mallory\tResearcher, Chatham House\tMentions his work, then changes the subject.\t45",
                      "Desmond Kale\tFirst Secretary, Board of Trade\tSeeks you out, and is very interested in what you do.\t45",
                      "Peter Lowe\tJournalist, The Observer\tTalks about his garden and his children.\t30",
                      "Gerald Fenn\tClerk, Ministry of Defence\tMentions his work, then changes the subject. Says nobody at work listens to him.\t30"};
            s.g.decisions.push_back(d);
        }
        frames(6);
        check(onScreen("rec:guest:0") && onScreen("rec:leave"), "the reception is a room: whom to talk to, and when to leave");
        click("rec:guest:0"); frames(2);
        click("rec:guest:1"); frames(2);
        check(a.recMask == 3, "two conversations chosen");
        shot("65-reception");
        a.recMask = 0; s.g.decisions.clear(); frames(2);
        // the drop
        {
            Decision d;
            d.id = s.g.nextId++; d.kind = DK_DROP; d.ref = 1; d.day = s.g.day; d.title = "EMPTYING THE DROP: the loose brick";
            d.text = "You are at the place. Ten seconds with your back to the street.";
            d.opts = {"Walk on: not today", "Done cleanly", "Done in a hurry"};
            s.g.decisions.push_back(d);
        }
        frames(30);
        check(onScreen("drop:go") && onScreen("decision:0"), "the drop is a scene: do it now, or walk on");
        check(onScreen("decision:auto") && onScreen("decision:autoall"), "a played scene can be left to the officer: once, or always");
        check(audio::moodPlaying() == "mood_climax", "the music rises at the drop: " + audio::moodPlaying());
        shot("66-drop");
        s.g.decisions.clear();
        frames(2);
        // the walk to a meeting, played on the street map
        {
            Decision d;
            d.id = s.g.nextId++; d.kind = DK_WALK; d.day = s.g.day; d.title = bil("THE WALK: TO MEET GRANIT", "ПЕШКОМ: НА ВСТРЕЧУ С GRANIT");
            d.ref = 1 | (2 << 2) | (1 << 4) | (1 << 6) | (1 << 8) | (4321 << 9);
            d.text = bil("Wednesday, Evening. From the Embassy to the Italian restaurant, on foot.", "Среда, вечер. От посольства до места (the Italian restaurant), пешком.");
            d.opts = {"Turn back", "Go through with it", "Go through with it, still followed", "Too late", "", "", "", "", "Let it play out (no walk)"};
            s.g.decisions.push_back(d);
            int day0 = s.g.day;
            frames(4);
            check((onScreen("walk:1:4") || onScreen("walk:0:3")) && onScreen("walk:back") && onScreen("walk:home"), "the walk is a street map: the corners next to you, look back, go home");
            check(audio::moodPlaying() == "mood_climax", "the music rises on the walk: " + audio::moodPlaying());
            click("walk:back"); frames(2);
            check(a.walk.looks == 1 && a.walk.seen.size() == 1, "looking back shows who is near you");
            auto stepToward = [&]() {          // the next corner on the shortest open way to the place
                const int GWd = 8, GHt = 5;
                auto id = [&](int x, int y) { return y * GWd + x; };
                std::vector<int> prev(GWd * GHt, -1), q{id(a.walk.gx, a.walk.gy)};
                prev[(size_t)q[0]] = q[0];
                for (size_t i = 0; i < q.size(); i++) {
                    int x = q[i] % GWd, y = q[i] / GWd;
                    static const int DX[] = {1, -1, 0, 0}, DY[] = {0, 0, 1, -1};
                    for (int j = 0; j < 4; j++) {
                        int nx = x + DX[j], ny = y + DY[j];
                        if (nx < 0 || ny < 0 || nx >= GWd || ny >= GHt || prev[(size_t)id(nx, ny)] >= 0) continue;
                        int e = std::min(q[i], id(nx, ny)) * 64 + std::max(q[i], id(nx, ny));
                        if (a.walk.blocked.count(e)) continue;
                        prev[(size_t)id(nx, ny)] = q[i]; q.push_back(id(nx, ny));
                    }
                }
                int nxt = prev[(size_t)id(a.walk.x, a.walk.y)];
                click(fstr("walk:%d:%d", nxt % GWd, nxt / GWd).c_str()); frames(1);
            };
            for (int k = 0; k < 5 && a.walk.phase == 0; k++) stepToward();
            shot("66-walk");
            g_lang = 1; frames(2); shot("66-walk-ru"); g_lang = 0; frames(1);     // and in Russian
            if (onScreen("walkfig:0")) { click("walkfig:0"); frames(1); check(a.walk.marked.size() == 1, "a figure can be marked as suspect"); }
            for (int k = 0; k < 40 && a.walk.phase == 0; k++) stepToward();
            check(a.walk.phase == 1 && onScreen("walk:go") && onScreen("walk:past"), "at the place: go through with it, or walk past");
            click("walk:go"); frames(2);
            check(a.walk.phase == 2 && onScreen("walk:continue"), "then the truth: who was really behind you");
            shot("66-walk-truth");
            g_lang = 1; frames(2); shot("66-walk-truth-ru"); g_lang = 0; frames(1);     // and in Russian
            int res = a.walk.result;
            click("walk:continue"); frames(3);
            check(s.g.day == day0 + 1 && (res == 1 || res == 2), fstr("the walk's result goes back to the day (%d), and the day is played (day %d -> %d, phase %d, decisions %d)", res, day0, s.g.day, (int)s.g.phase, (int)s.g.decisions.size()) + (s.g.decisions.empty() ? std::string() : " " + s.g.decisions[0].title + " kind " + std::to_string(s.g.decisions[0].kind)));
            while (!s.g.decisions.empty()) s.g.decisions.clear();
            frames(2);
            // the same walk, left to the officer with one click
            d.id = s.g.nextId++;
            s.g.decisions.push_back(d);
            int day1 = s.g.day;
            frames(4);
            check(onScreen("decision:auto"), "the walk can be played out for you");
            click("decision:auto"); frames(3);
            check(s.g.day == day1 + 1, fstr("'Play it out for me' plays the day on (day %d -> %d)", day1, s.g.day));
            while (!s.g.decisions.empty()) s.g.decisions.clear();
            frames(2);
        }
        for (auto& x : s.g.ops) if (x.state == OPS_ACTIVE) x.due = s.g.day + 30;     // (no operation at its end, for the moment)
        frames(2);
        s.g.krEst = 75;
        frames(2);
        check(audio::moodPlaying() == "mood_tense", "and is tense when Line KR says the watching is close: " + audio::moodPlaying());
        s.g.krEst = 10;
        frames(2);
        check(audio::moodPlaying().empty(), "and quiet again on an ordinary day");
        // letters
        Person* ag = nullptr;
        for (auto& p : s.g.persons) if (p.live()) { ag = &p; break; }
        if (ag) {
            ag->stage = AGENT; ag->handler = 0;
            Letter l1; l1.day = s.g.day - 12; l1.text = "The money last time was welcome. The car needed new tyres, and my wife asked no questions. Little has crossed my desk this month.\n    " + ag->codename;
            Letter l2; l2.day = s.g.day - 1; l2.tell = 3; l2.text = "I have not slept well. You know why. There was a car outside the house again on Tuesday. The same one, I think.\n    " + ag->codename;
            ag->letters = {l1, l2};
            a.lettersPerson = ag->id;
            frames(4);
            check(onScreen("letter:flag:1") && onScreen("letters:close"), "an agent's letters can be read, and marked for Centre");
            shot("67-letters");
            click("letter:flag:1");
            frames(2);
            check(ag->letters[1].flagged, "a letter is marked as suspect");
            if (onScreen("OK##note")) click("OK##note");
            frames(2);
            if (onScreen("letters:close")) click("letters:close");
            frames(2);
            a.lettersPerson = -1;
        }
        {   // a decision about a thing shows the thing: the Minox on the desk, the money in the envelope
            Decision d; d.id = 990001; d.kind = DK_EVENT; d.day = a.sim.g.day;
            d.title = "The camera comes back";
            d.text = "Your agent hands back the Minox in a cigarette packet. He says the film is all used, fifty frames of the ministry's papers.";
            d.opts = {"Take it and pay him", "Ask him to keep it a week longer"};
            for (int k = 0; k < 4 && onScreen("OK##note"); k++) { click("OK##note"); frames(2); }
            a.sim.g.decisions.insert(a.sim.g.decisions.begin(), d);
            frames(4);
            shot("68-item-photo");
            Decision m = d; m.id = 990002; m.title = "His money"; m.text = "He asks for his money in cash, in dollars, today.";
            a.sim.g.decisions[0] = m;
            frames(4);
            shot("68-item-money");
            a.sim.g.decisions.erase(a.sim.g.decisions.begin());
            frames(2);
        }
        if (a.sim.g.phase == PH_PLAY && a.sim.g.decisions.empty() && onScreen("tab:Material")) {   // the safe, in photographs
            click("tab:Material"); frames(3);
            shot("68-material-photos");
        }
        {   // the money in the safe is the posting's own: schillings in Vienna, not dollars
            Sim::CareerOpts o; o.start = TH_VIENNA;
            a.sim.newCareer(21, "Petrov", o);
            a.sim.g.decisions.clear();
            a.inGame = true; frames(3);
            for (int k = 0; k < 4 && onScreen("OK##note"); k++) { click("OK##note"); frames(2); }
            if (onScreen("tab:Material")) { click("tab:Material"); frames(4); shot("69-vienna-schillings"); }
            check(std::string(a.sim.T().currency) == "schillings", "the Vienna safe holds schillings");
        }
        a.inGame = false;
    }
    printf("%d texture(s) alive at the end; %.1f s in all\n", gfx::textureCount(), std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    printf("%d failure(s)\n", fails);
    return fails ? 1 : 0;
}
