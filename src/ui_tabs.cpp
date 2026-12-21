// ui_tabs.cpp - the desk: the twelve screens behind the folder tabs, and the documents and
// photographs they are made of. Everything is read from sim.g and the text builders in
// sim_text.cpp; the game is changed only through Sim's public functions.
#include "ui.h"
#include "imgui.h"
#include <filesystem>
#include <fstream>
#include "imgui_internal.h"
#include <cfloat>
#include <cmath>

using namespace gfx;
using skin::bi; using skin::tr; using skin::trn; using skin::trLine; using skin::g_lang;

// ============================================================================ small helpers
namespace {

uint32_t hsh(uint32_t a, uint32_t b) {
    uint32_t h = a * 2654435761u ^ (b + 0x9E3779B9u + (a << 6) + (a >> 2));
    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; h *= 3266489917u; h ^= h >> 16;
    return h;
}
float frac(uint32_t h) { return (float)(h & 0xFFFFFF) / 16777216.f; }

const ImGuiTableFlags TBL = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersOuter | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_BordersInnerH
                            | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingStretchProp;

void cell(const std::string& s) { ImGui::TableNextColumn(); ImGui::TextUnformatted(s.c_str()); }
void cellCol(const std::string& s, ImU32 c) {
    ImGui::TableNextColumn();
    ImGui::PushStyleColor(ImGuiCol_Text, c);
    ImGui::TextUnformatted(s.c_str());
    ImGui::PopStyleColor();
}
float lineH() { return ImGui::GetFrameHeightWithSpacing(); }
std::string upper(std::string s) {
    for (size_t i = 0; i < s.size(); i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == 0xC3 && i + 1 < s.size() && (unsigned char)s[i + 1] >= 0xA0 && (unsigned char)s[i + 1] <= 0xBE) { s[i + 1] = (char)((unsigned char)s[i + 1] - 0x20); i++; }  // ä ö ü é ...
        else if (c < 0x80) s[i] = (char)toupper(c);
    }
    return s;
}
bool has(const std::string& s, const char* w) { return s.find(w) != std::string::npos; }
const char* curSym(const char* cur) {
    std::string c = cur;
    return c == "pounds" ? "£" : c == "dollars" ? "$" : c == "marks" ? "DM" : c == "rupees" ? "Rs" : c == "roubles" ? "руб" : c == "lire" ? "L" : c == "francs" ? "F" : c == "markkaa" ? "mk" : "S";
}
/** A line typed all in capitals is a heading. */
bool heading(const std::string& l) {
    if (l.size() < 3 || l[0] == ' ') return false;
    int letters = 0;
    for (char c : l) { if (islower((unsigned char)c)) return false; if (isupper((unsigned char)c)) letters++; }
    return letters >= 3;
}

/** Buttons laid out left to right, wrapping onto a new line when the row is full. */
struct Flow {
    bool first = true;
    bool btn(const char* label) {
        float w = ImGui::CalcTextSize(label, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2;
        if (!first) {
            ImGui::SameLine();
            if (w > ImGui::GetContentRegionAvail().x) ImGui::NewLine();
        }
        first = false;
        return uiBtn(label);
    }
    void item(float w) {
        if (!first) {
            ImGui::SameLine();
            if (w > ImGui::GetContentRegionAvail().x) ImGui::NewLine();
        }
        first = false;
    }
};

/** Smooth noise, for streets that are not ruled with a ruler. */
float vnoise(float x, float y, uint32_t seed) {
    int xi = (int)std::floor(x), yi = (int)std::floor(y);
    float fx = x - xi, fy = y - yi;
    auto h = [&](int i, int j) { return frac(hsh(seed, (uint32_t)(i * 73856093) ^ (uint32_t)(j * 19349663))); };
    float sx = fx * fx * (3 - 2 * fx), sy = fy * fy * (3 - 2 * fy);
    float a = h(xi, yi) + (h(xi + 1, yi) - h(xi, yi)) * sx;
    float b = h(xi, yi + 1) + (h(xi + 1, yi + 1) - h(xi, yi + 1)) * sx;
    return a + (b - a) * sy;
}

/** A wobbly pencil ring. */
void pencilRing(ImDrawList* dl, ImVec2 c, float rx, float ry, ImU32 col, float th, uint32_t seed) {
    ImVec2 pts[40];
    for (int i = 0; i < 40; i++) {
        float a = i / 40.f * 6.6f + frac(seed) * 6.28f;         // a little more than a full turn: the pencil overshoots
        float k = 1 + (frac(hsh(seed, (uint32_t)i)) - 0.5f) * 0.10f;
        pts[i] = c + ImVec2(std::cos(a) * rx * k, std::sin(a) * ry * k);
    }
    dl->AddPolyline(pts, 40, col, 0, th);
}

/** A ruled or plain index card, drawn in the parent window behind a child. */
void lined(ImDrawList* dl, ImVec2 a, ImVec2 b, float S, float first) {
    for (float y = a.y + first; y < b.y - 6 * S; y += 18 * S) dl->AddLine(ImVec2(a.x + 4 * S, y), ImVec2(b.x - 4 * S, y), rgb(0x7A9CC6, 0.30f), 1);
    dl->AddLine(ImVec2(a.x + 4 * S, a.y + first - 18 * S + 2 * S), ImVec2(b.x - 4 * S, a.y + first - 18 * S + 2 * S), rgb(C_PENCIL_RED, 0.45f), 1);
}

}  // namespace

// ============================================================================ documents
bool App::docPanel(const char* id, ImVec2 size, unsigned colour, float pad, const char* title, const char* hint, ImGuiWindowFlags flags) {
    ImVec2 avail = ImGui::GetContentRegionAvail();
    if (size.x <= 0) size.x = std::max(20.f, avail.x + size.x);
    if (size.y <= 0) size.y = std::max(20.f, avail.y + size.y);
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    skin::frame(dl, p, p + size, S);
    float top = title ? skin::titleBar(dl, p, size.x, S, title, hint) + 1 : std::floor(6 * S);
    float in = std::floor(6 * S);
    ImVec2 ca = p + ImVec2(in, top), cb = p + size - ImVec2(in, in);
    bool paper = isPaper(colour);
    int n = 0;
    if (paper) {
        // a document: a sheet of paper laid in the frame, with ink colours
        ca = ca + ImVec2(4 * S, 4 * S);
        cb = cb - ImVec2(4 * S, 4 * S);
        sheet(dl, ca, cb, rgb(colour), S, true);
        ImGui::PushStyleColor(ImGuiCol_Text, rgb4(C_INK)); n++;
        ImGui::PushStyleColor(ImGuiCol_TextDisabled, rgb4(C_INK_FADED)); n++;
        ImGui::PushStyleColor(ImGuiCol_FrameBg, rgb4(0xFBF8EF, 0.9f)); n++;
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, rgb4(0xFFFDF6)); n++;
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive, rgb4(0xF1E9D4)); n++;
        ImGui::PushStyleColor(ImGuiCol_Border, rgb4(0x8E8062, 0.55f)); n++;
        ImGui::PushStyleColor(ImGuiCol_CheckMark, rgb4(C_RED)); n++;
        ImGui::PushStyleColor(ImGuiCol_Header, rgb4(0xE9D9A6, 0.9f)); n++;
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, rgb4(0xEADFBF, 0.7f)); n++;
        ImGui::PushStyleColor(ImGuiCol_HeaderActive, rgb4(0xE3CF92)); n++;
        ImGui::PushStyleColor(ImGuiCol_Separator, rgb4(0x8E8062, 0.45f)); n++;
        ImGui::PushStyleColor(ImGuiCol_TableBorderLight, rgb4(0x8E8062, 0.22f)); n++;
        ImGui::PushStyleColor(ImGuiCol_TableBorderStrong, rgb4(0x8E8062, 0.55f)); n++;
        ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, rgb4(0x8E8062, 0.45f)); n++;
        ImGui::PushStyleColor(ImGuiCol_Button, rgb4(0xEFE5CB)); n++;
        ImGui::PushStyleColor(ImGuiCol_TextSelectedBg, rgb4(C_HIGHLIGHT, 0.6f)); n++;
    }
    pushInk(!paper);
    docStack.push_back({p, size, n});
    ImGui::SetCursorScreenPos(ca);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(pad * S, pad * S));
    bool r = ImGui::BeginChild(id, cb - ca, ImGuiChildFlags_AlwaysUseWindowPadding, flags | ImGuiWindowFlags_NoBackground);
    ImGui::PopStyleVar();
    return r;
}
void App::docEnd() {
    ImGui::EndChild();
    if (docStack.empty()) return;
    DocFrame f = docStack.back();
    docStack.pop_back();
    popInk();
    ImGui::PopStyleColor(f.colours);
    // the layout continues from the frame, not from the child inside it
    ImGui::SetCursorScreenPos(f.a);
    ImGui::Dummy(f.size);
}
void App::docTitle(const char* /*ru*/, const char* title, const char* hint) {
    float y0 = ImGui::GetCursorPosY();
    ImGui::PushFont(F.uiTitle);
    ImGui::TextColored(darkInk() ? rgb4(skin::K_BRASS_HI) : rgb4(0x2A2018), "%s", title);
    ImGui::PopFont();
    if (hint && *hint) {
        ImGui::SameLine(0, 12 * S);
        ImGui::SetCursorPosY(std::floor(y0 + F.uiTitle->Ascent - F.uiSmall->Ascent + 0.5f));
        ImGui::PushFont(F.uiSmall);
        ImGui::TextColored(rgb4(C_INK_FADED), "%s", hint);
        ImGui::PopFont();
    }
    ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY(), y0 + F.uiTitle->FontSize + ImGui::GetStyle().ItemSpacing.y));
    ImVec2 a = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    ImGui::GetWindowDrawList()->AddLine(a + ImVec2(0, 1 * S), a + ImVec2(w, 1 * S), rgb(C_INK, 0.28f), 1.0f * S);
    ImGui::Dummy(ImVec2(w, 6 * S));
}

// ============================================================================ photographs
int App::era() const {
    int y = dateOf(sim.g.postStart).y;
    return y < 1971 ? art::ERA_60S : y < 1981 ? art::ERA_70S : art::ERA_80S;
}
ImTextureID App::facePhoto(const Person& p) {
    art::Face f;
    f.seed = hsh((uint32_t)sim.g.seed, (uint32_t)p.id);
    f.female = p.female; f.age = p.age; f.era = era();
    if (sim.g.theatre == TH_DELHI) {                       // Indian names: a darker print; Western diplomats keep the default
        std::string last = p.name.substr(p.name.rfind(' ') + 1);
        for (auto n : sim.T().last) if (last == n) f.skin = 0.55f;
    }
    return tex(fstr("pf:%llu:%d", (unsigned long long)sim.g.seed, p.id), [f] { return art::portrait(f, 240, 320); });
}
// ---- real photographs: photos/<city>/<kind>-<anything>.jpg, where kind is street, park, cafe or block
namespace {
const char* const PHOTO_CITY[N_THEATRE] = {"moscow", "london", "vienna", "delhi", "washington", "berlin", "bonn", "berlin", "helsinki", "rome", "paris"};
std::vector<uint8_t> readAll(const std::string& path) {
    std::ifstream f(std::filesystem::u8path(path), std::ios::binary);
    if (!f) return {};
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
}  // namespace

/** A street of the posting's city: the pixel-art streets need to know which city it is. */
static Img streetOf(int theatre, uint32_t seed, int scene, int era) {
    art::city = theatre;
    return art::street(seed, scene, era, 352, 264);
}
void App::setPictures(int v) {
    art::style = v ? art::STYLE_PHOTO : art::STYLE_PIXEL;
    for (const char* k : {"pf:", "pc:", "po:", "pm:", "ps:", "pk:", "alf:", "alb:", "spot:", "obj:"}) forgetTextures(k);
}
ImTextureID App::realPhoto(const std::string& key, uint32_t seed, int theatre, int scene, int era) {
    if (art::style == art::STYLE_PIXEL) return (ImTextureID)0;        // pixel art draws every city itself
    static std::map<std::string, std::vector<std::string>> lists;        // "<city>/<kind>" -> files
    static std::string scannedFor;
    if (scannedFor != photoDir) {
        scannedFor = photoDir;
        lists.clear();
        std::error_code ec;
        for (auto& city : std::filesystem::directory_iterator(std::filesystem::u8path(photoDir), ec)) {
            if (!city.is_directory(ec)) continue;
            std::string cn = city.path().filename().u8string();
            std::vector<std::string> names;
            for (auto& f : std::filesystem::directory_iterator(city.path(), ec)) {
                std::string fn = f.path().filename().u8string(), ext = f.path().extension().u8string();
                for (auto& c : ext) c = (char)tolower((unsigned char)c);
                if (ext == ".jpg" || ext == ".jpeg") names.push_back(fn);
            }
            std::sort(names.begin(), names.end());                         // the same world gets the same pictures everywhere
            for (auto& fn : names) {
                std::string full = photoDir + "/" + cn + "/" + fn;
                std::string kind = fn.substr(0, fn.find('-'));
                lists[cn + "/" + kind].push_back(full);
                lists[cn + "/*"].push_back(full);
            }
        }
    }
    if (theatre < 0 || theatre >= N_THEATRE) return (ImTextureID)0;
    static const char* const PREF[8][3] = {
        {"cafe", "park", "street"}, {"park", "street", nullptr}, {"street", "park", nullptr}, {"street", nullptr, nullptr},
        {"street", nullptr, nullptr}, {"street", nullptr, nullptr}, {"street", nullptr, nullptr}, {"block", "street", nullptr}};
    std::string city = PHOTO_CITY[theatre];
    const std::vector<std::string>* pool = nullptr;
    if (scene >= 0 && scene < 8)
        for (auto k : PREF[scene]) {
            if (!k) break;
            auto it = lists.find(city + "/" + k);
            if (it != lists.end() && !it->second.empty()) { pool = &it->second; break; }
        }
    if (!pool) { auto it = lists.find(city + "/*"); if (it != lists.end() && !it->second.empty()) pool = &it->second; }
    if (!pool) return (ImTextureID)0;
    std::string path = (*pool)[seed % pool->size()];
    return tex(key, [path, seed, era] {
        Img im = art::fromPhoto(readAll(path), seed, era, 352, 264);
        return im.w ? im : streetOf(-1, seed, art::SC_CANDID, era);
    });
}
// ---- photographs of things: photos/objects/<item>-<anything>.jpg
namespace {
struct ItemWord { const char* item; const char* const* words; };
const char* const W_CAMERA[] = {"minox", "camera", nullptr};
const char* const W_FILM[] = {"film", "cassette", "negatives", nullptr};
const char* const W_DOLLARS[] = {"dollar", nullptr};
const char* const W_ROUBLES[] = {"rouble", "ruble", nullptr};
const char* const W_POUNDS[] = {"pound note", " pounds", "sterling", nullptr};
const char* const W_SCHILLINGS[] = {"schilling", nullptr};
const char* const W_DMARKS[] = {"deutschmark", "deutsche mark", " marks", "d-mark", nullptr};
const char* const W_MARKKAA[] = {"markkaa", "markka", nullptr};
const char* const W_LIRE[] = {" lire", " lira", nullptr};
const char* const W_FRANCS[] = {"franc", nullptr};
const char* const W_RUPEES[] = {"rupee", nullptr};
const char* const W_MONEY[] = {"money", "cash", "banknote", "payment", "paid him", "pay him", "pay her", "his pay", "envelope of", nullptr};
const char* const W_RADIO[] = {"radio set", "transmitter", "shortwave", "short-wave", "numbers station", nullptr};
const char* const W_PAD[] = {"one-time pad", "cipher pad", "code pad", nullptr};
const char* const W_CONTAINER[] = {"dead drop", "the drop", "container", "hollow", "loose brick", "concealment", nullptr};
const char* const W_PASSPORT[] = {"passport", nullptr};
const char* const W_ENVELOPE[] = {"envelope", "letter", nullptr};
const char* const W_BRIEFCASE[] = {"briefcase", nullptr};
const char* const W_DOCS[] = {"documents", "papers", "secret file", "copies", "photocop", nullptr};
// first match wins: the more particular things before the general ones
const ItemWord ITEM_WORDS[] = {{"camera", W_CAMERA}, {"film", W_FILM}, {"dollars", W_DOLLARS}, {"roubles", W_ROUBLES}, {"markkaa", W_MARKKAA}, {"pounds", W_POUNDS},
                               {"schillings", W_SCHILLINGS}, {"marks", W_DMARKS}, {"lire", W_LIRE}, {"francs", W_FRANCS}, {"rupees", W_RUPEES}, {"pad", W_PAD}, {"radio", W_RADIO},
                               {"container", W_CONTAINER}, {"passport", W_PASSPORT}, {"money", W_MONEY}, {"briefcase", W_BRIEFCASE},
                               {"documents", W_DOCS}, {"envelope", W_ENVELOPE}};
}  // namespace
ImTextureID App::itemPhoto(const std::string& text, uint32_t seed) {
    if (art::style == art::STYLE_PIXEL) return (ImTextureID)0;
    static std::map<std::string, std::vector<std::string>> lists;      // item -> files
    static std::string scannedFor;
    if (scannedFor != photoDir) {
        scannedFor = photoDir;
        lists.clear();
        std::error_code ec;
        std::vector<std::string> names;
        for (auto& f : std::filesystem::directory_iterator(std::filesystem::u8path(photoDir + "/objects"), ec)) {
            std::string fn = f.path().filename().u8string(), ext = f.path().extension().u8string();
            for (auto& c : ext) c = (char)tolower((unsigned char)c);
            if (ext == ".jpg" || ext == ".jpeg") names.push_back(fn);
        }
        std::sort(names.begin(), names.end());
        for (auto& fn : names) lists[fn.substr(0, fn.find('-'))].push_back(photoDir + "/objects/" + fn);
    }
    std::string low = text;
    for (auto& c : low) c = (char)tolower((unsigned char)c);
    const std::vector<std::string>* pool = nullptr;
    for (auto& iw : ITEM_WORDS) {                                         // the first thing named that there is a photograph of
        bool named = false;
        for (const char* const* w = iw.words; *w && !named; w++) named = low.find(*w) != std::string::npos;
        if (!named) continue;
        std::string item = iw.item;
        if (item == "money") item = sim.T().currency;      // the money of the country you are in, never another's
        auto it = lists.find(item);
        if (it != lists.end() && !it->second.empty()) { pool = &it->second; break; }
    }
    if (!pool) return (ImTextureID)0;
    std::string path = (*pool)[seed % pool->size()];
    return tex("obj:" + path, [path, seed] { return art::fromObject(readAll(path), seed, 420, 294); });
}
ImTextureID App::candidPhoto(const Person& p) {
    uint32_t s = hsh((uint32_t)sim.g.seed, (uint32_t)p.id + 7777);
    int e = era();
    std::string key = fstr("pc:%llu:%d", (unsigned long long)sim.g.seed, p.id);
    if (ImTextureID t = realPhoto(key, s, sim.g.theatre, art::SC_CANDID, e)) return t;
    int th = sim.g.theatre;
    return tex(key, [s, e, th] { return streetOf(th, s, art::SC_CANDID, e); });
}
ImTextureID App::officerPhoto(const Officer& o) {
    art::Face f;
    f.seed = hsh((uint32_t)sim.g.seed, (uint32_t)o.id + 100000);
    f.age = 30 + o.rank * 6 + (int)(hsh(f.seed, 3) % 6); f.uniform = true; f.era = era();
    return tex(fstr("po:%llu:%d", (unsigned long long)sim.g.seed, o.id), [f] { return art::portrait(f, 240, 320); });
}
ImTextureID App::myPhoto() {
    art::Face f;
    f.seed = hsh((uint32_t)sim.g.seed, 424242);
    f.age = 29 + std::max(0, dateOf(sim.g.postStart).y - 1968); f.uniform = true; f.era = era();
    return tex(fstr("pm:%llu:%d:%d", (unsigned long long)sim.g.seed, sim.g.rank, f.era), [f] { return art::portrait(f, 240, 320); });
}
ImTextureID App::sitePhoto(const Site& s) {
    static const int SCENE[N_SITETYPE] = {art::SC_MEET, art::SC_DROP, art::SC_SIGNAL, art::SC_ROUTE};
    uint32_t seed = hsh((uint32_t)sim.g.seed, (uint32_t)s.id + 50000);
    int sc = s.flat ? art::SC_FLAT : SCENE[s.type], e = era();
    std::string key = fstr("ps:%llu:%d", (unsigned long long)sim.g.seed, s.id);
    if (ImTextureID t = realPhoto(key, seed, sim.g.theatre, sc, e)) return t;
    int th = sim.g.theatre;
    return tex(key, [seed, sc, e, th] { return streetOf(th, seed, sc, e); });
}
ImTextureID App::scenePhoto(int key, int scene) {
    uint32_t seed = hsh((uint32_t)sim.g.seed, (uint32_t)key * 31 + (uint32_t)scene);
    int e = era();
    std::string k = fstr("pk:%llu:%d:%d", (unsigned long long)sim.g.seed, key, scene);
    if (ImTextureID t = realPhoto(k, seed, sim.g.theatre, scene, e)) return t;
    int th = sim.g.theatre;
    return tex(k, [seed, scene, e, th] { return streetOf(th, seed, scene, e); });
}

// ============================================================================ DAY PLANNER
void App::instructorCard(float width) {
    GameState& g = sim.g;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 fa = ImGui::GetCursorScreenPos();
    ImVec2 fb = fa + ImVec2(width, ImGui::GetContentRegionAvail().y);
    // the card, pinned inside a frame of its own
    skin::frame(dl, fa, fb, S);
    float bh = skin::titleBar(dl, fa, width, S, "Field exercise", "the instructor's card");
    ImVec2 a = fa + ImVec2(10 * S, bh + 10 * S), b = fb - ImVec2(10 * S, 10 * S);
    width = b.x - a.x;
    sheet(dl, a, b, rgb(0xF8F4E4), S, true);
    lined(dl, a, b, S, 70 * S);
    pushpin(dl, ImVec2(a.x + width / 2, a.y + 10 * S), S, rgb(C_RED));
    dl->AddText(F.stamp, F.stamp->FontSize, a + ImVec2(16 * S, 18 * S), rgb(C_INK), "ВЫСШАЯ ШКОЛА КГБ: ПРАКТИЧЕСКИЕ ЗАНЯТИЯ");
    dl->AddText(F.tiny, F.tiny->FontSize, a + ImVec2(16 * S, 18 * S + F.stamp->FontSize), rgb(C_INK_FADED), "The instructor's card: today's field exercise");
    ImGui::SetCursorScreenPos(a + ImVec2(0, 56 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18 * S, 8 * S));
    ImGui::BeginChild("card", ImVec2(width, b.y - a.y - 56 * S), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoBackground);
    ImGui::PopStyleVar();
    {   // the card: the exercise, its goal in large type, what to do, a button that does it, and the rest folded away
        std::string t = g.tutText.empty() ? std::string("The course is over.") : g.tutText;
        std::string head, goal, todo, more;
        size_t p1 = t.find("\n\n");
        head = t.substr(0, p1);
        std::string rest = p1 == std::string::npos ? "" : t.substr(p1 + 2);
        size_t pd = rest.find("\n\nDO THIS\n"), pm = rest.find("\n\nTELL ME MORE\n");
        goal = rest.substr(0, pd);
        if (pd != std::string::npos) todo = rest.substr(pd + 10, pm == std::string::npos ? std::string::npos : pm - pd - 10);
        if (pm != std::string::npos) more = rest.substr(pm + 15);
        float w = ImGui::GetContentRegionAvail().x;
        ImGui::PushFont(F.uiCaps);
        ImGui::TextColored(rgb4(C_PENCIL_BLUE), "%s", head.c_str());
        ImGui::PopFont();
        ImGui::Dummy(ImVec2(1, 4 * S));
        ImGui::PushFont(F.uiTitle ? F.uiTitle : F.uiBold);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w);
        ImGui::TextColored(rgb4(C_INK), "%s", goal.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopFont();
        if (!todo.empty()) {
            ImGui::Dummy(ImVec2(1, 8 * S));
            ImGui::PushFont(F.uiCaps);
            ImGui::TextColored(rgb4(C_RED), "%s", tr("DO THIS"));
            ImGui::PopFont();
            ImGui::PushFont(F.ui);
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w);
            std::string line;
            for (size_t k = 0, e; k < todo.size(); k = e + 1) {
                e = todo.find('\n', k); if (e == std::string::npos) e = todo.size();
                line = todo.substr(k, e - k);
                size_t f = line.find_first_not_of(' ');
                ImGui::TextColored(rgb4(C_INK), "%s", f == std::string::npos ? "" : line.substr(f).c_str());
            }
            ImGui::PopTextWrapPos();
            ImGui::PopFont();
            ImGui::Dummy(ImVec2(1, 6 * S));
            if (sim.training() && g.tut != 9 && uiPrimary("Fill in today's orders for me", ImVec2(std::min(w, 280 * S), 0))) { std::string r = sim.tutorialAutoPlan(); if (!r.empty()) note = r; autosave(); }
            uiRec("course:autoplan");
            if (ImGui::IsItemHovered() && cfg.tooltips) ImGui::SetTooltip("%s", "Puts today's orders in the Planner exactly as the card says. You still press End day.");
        }
        if (!more.empty()) {
            ImGui::Dummy(ImVec2(1, 6 * S));
            ImGui::PushFont(F.uiBold);
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(rgb(C_PENCIL_BLUE)));
            bool open = ImGui::TreeNodeEx(tr(std::string("Tell me more (why it matters)##card")).c_str(), ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanTextWidth);
            ImGui::PopStyleColor();
            ImGui::PopFont();
            if (open) {
                ImGui::PushFont(F.ui);
                ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w);
                ImGui::TextColored(rgb4(C_INK_FADED), "%s", more.c_str());
                ImGui::PopTextWrapPos();
                ImGui::PopFont();
            }
        }
    }
    if (!g.tutLog.empty()) {
        ImGui::Dummy(ImVec2(1, 8 * S));
        ImGui::PushFont(F.hand);
        ImGui::TextColored(rgb4(C_PENCIL_BLUE), "Marks so far:");
        for (auto& l : g.tutLog) ImGui::TextColored(rgb4(C_PENCIL_BLUE), "%s", l.c_str());
        ImGui::PopFont();
    }
    ImGui::EndChild();
}

void App::tabPlanner() {
    GameState& g = sim.g;
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float leftW = std::floor(avail.x * 0.63f);
    if (docPanel("planDoc", ImVec2(leftW, avail.y), C_LEDGER, 12, "Day planner", cfg.oneClickPlan ? "Click a block to give an order" : "Double-click a block to give an order")) {
        float buttons = lineH() * 2 + 6 * S;
        ImGui::PushFont(F.ui);
        if (ImGui::BeginTable("plan", 5, TBL, ImVec2(0, ImGui::GetContentRegionAvail().y - buttons))) {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn("Date", ImGuiTableColumnFlags_WidthFixed, 132 * S);
            ImGui::TableSetupColumn("Morning", 0, 3);
            ImGui::TableSetupColumn("Afternoon", 0, 3);
            ImGui::TableSetupColumn("Evening", 0, 3);
            ImGui::TableSetupColumn("Diary", 0, 2.3f);
            uiHeaders();
            for (int r = 0; r < 35; r++) {
                int day = g.day + r;
                if (day > g.postEnd) break;
                ImGui::TableNextRow();
                if (r == 0) ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, rgb(C_HIGHLIGHT, 0.22f));
                Date d = dateOf(day);
                bool hol = !sim.holiday(day).empty();
                if (hol || day <= g.busyUntil || day <= g.standDownUntil || sim.onLeave(day)) ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, hol ? rgb(0xB01E1E, 0.08f) : rgb(C_VIOLET, 0.08f));
                cellCol(fmtDay(day), d.dow == 6 || hol ? rgb(0xB01E1E) : d.dow == 5 ? rgb(C_INK_FADED) : rgb(C_INK));
                for (int b = 0; b < 3; b++) {
                    ImGui::TableNextColumn();
                    Order o = sim.order(day, b);
                    bool set = sim.isSet(day, b);
                    // what kind of work it is shows in the ink: street work in red pencil, detection routes in blue
                    bool street = Sim::isOp(o.type) || o.type == O_READ_SIGNAL || o.type == O_PLACE_SIGNAL;
                    bool hot = o.type == O_MEET_CLAN || o.type == O_LOAD_DROP || o.type == O_UNLOAD_DROP || o.type == O_LINE_N;
                    bool bare = set && hot && !o.cs && (b == 0 || sim.order(day, b - 1).type != O_SDR);
                    ImU32 ink = o.appointment ? rgb(C_RED) : !set ? rgb(C_INK_FADED, 0.75f) : street ? rgb(C_PENCIL_RED) : o.type == O_SDR ? rgb(C_PENCIL_BLUE) : rgb(C_INK);
                    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(ink));
                    std::string label = std::string(bare ? "! " : "") + sim.describe(o) + fstr("##p%d_%d", r, b);
                    if (uiSelectable(label.c_str(), selRow == r && selCol == b + 1, ImGuiSelectableFlags_AllowDoubleClick)) {
                        selRow = r; selCol = b + 1;
                        if (cfg.oneClickPlan || ImGui::IsMouseDoubleClicked(0)) beginEdit(day, b);
                    }
                    Sim::Risk rk = street && set && !sim.training() ? sim.riskPreview(o, day, b) : Sim::Risk();
                    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal) && cfg.tooltips && set) {
                        std::string tip = sim.describe(o) + "\n\n" + ORDER_HINT[o.type];
                        if (rk.level >= 0) { tip += "\n\nRisk on the way: " + rk.word; for (auto& w : rk.why) if (!w.first) tip += "\n  - " + w.second; }
                        if (bare) tip += "\n\n! No detection route in the block before: only the short check en route will show whether you are followed.";
                        if (o.cs) tip += "\n\nA countersurveillance team covers this act.";
                        ImGui::BeginTooltip();
                        ImGui::PushTextWrapPos(420 * S);
                        ImGui::TextUnformatted(tip.c_str());
                        ImGui::PopTextWrapPos();
                        ImGui::EndTooltip();
                    }
                    uiRec(fstr("plan:%d:%d", r, b));
                    if (rk.level >= 1) {         // the odds, as a dot at the end of the block
                        static const unsigned LC[] = {0x3C7A3C, 0xB08A1E, 0xC0502A, 0xB01E1E};
                        ImVec2 mx = ImGui::GetItemRectMax(), mn = ImGui::GetItemRectMin();
                        ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(mx.x - 7 * S, (mn.y + mx.y) / 2), 3.5f * S, rgb(LC[std::min(3, rk.level)]));
                    }
                    ImGui::PopStyleColor();
                }
                cellCol(sim.diary(day), rgb(C_INK_FADED));
            }
            ImGui::EndTable();
        }
        ImGui::PopFont();
        int day = g.day + selRow, b = selCol - 1;
        Flow fl;
        if (fl.btn("Edit order...")) beginEdit(day, b);
        if (fl.btn("Clear order (routine)")) {
            if (sim.isSet(day, b) && sim.order(day, b).appointment) note = "This is an agreed meeting. The agent will be there whether you are or not. If you must miss it, leave it and accept the consequences, or abort on the day.";
            else { rememberForUndo(day, b); sim.clearOrder(day, b); }
        }
        if (fl.btn("Copy")) {
            Order o = sim.order(day, b);
            if (o.appointment) note = "An agreed meeting cannot be copied: its date and place belong to the agent's communications plan.";
            else { copied = o; hasClip = true; }
        }
        if (fl.btn("Paste")) {
            if (!hasClip) note = "Copy an order first.";
            else { std::string e = place(copied, day, b); if (!e.empty()) note = e; }
        }
        if (!sim.training() && fl.btn("Plan my week")) {
            for (int d = g.day + 1; d <= g.day + 7; d++) for (int k = 0; k < 3; k++) rememberForUndo(d, k);
            note = sim.fillWeek();
        }
        if (ImGui::IsItemHovered() && cfg.tooltips && !sim.training())
            ImGui::SetTooltip("%s", "Fills the blocks of the next seven days that are left to routine with a sound week:\na detection route before every act, paperwork when reports are owed, scouting for the sites you lack,\na site to case, and two functions to meet new people. It never touches an order you gave.");
        if (fl.btn("Repeat for 3 weeks")) {
            Order o = sim.order(day, b);
            if (o.appointment) note = "An agreed meeting repeats by itself, under the agent's communications plan.";
            else {
                std::string skipped;
                for (int k = 1; k <= 3; k++) { std::string e = place(o, day + 7 * k, b); if (!e.empty()) skipped += fmtDay(day + 7 * k) + ": " + e + "\n"; }
                if (!skipped.empty()) note = "Not placed:\n" + skipped;
            }
        }
        if (!sim.training() && fl.btn("Book a countersurveillance team")) note = sim.requestCS(day);
        if (!sim.training()) {
            static const char* const PACE[4] = {"Pace: your own###pace", "Pace: Story###pace", "Pace: Brisk###pace", "Pace: Fast###pace"};
            int pn = paceNow();
            if (fl.btn(PACE[pn + 1])) setPace(pn < 0 ? 1 : (pn + 1) % 3);
            if (ImGui::IsItemHovered() && cfg.tooltips)
                ImGui::SetTooltip("%s", "How much of the street you play by hand (click to change):\nStory: you walk to every meeting, play the scenes, decide in the street, see each day on the map.\n"
                                        "Brisk: the scenes and the street decisions, without the walks and the daily map.\nFast: your officer plays all of it; you plan and decide.");
            if (fl.btn(g.deputy ? "Deputy: ON###deputy" : "Deputy: OFF###deputy")) {
                g.deputy = !g.deputy;
                if (g.deputy) { g.deputyDay = -1; sim.deputyPlan(); note = sim.deputyLog.empty() ? "Your deputy will put the routine in order each morning." : sim.deputyLog; }
            }
            if (ImGui::IsItemHovered() && cfg.tooltips)
                ImGui::SetTooltip("%s", "Your deputy puts the routine in order each morning, in blocks you have left to routine:\nstores on order, the agenda of agreed meetings, a detection route before every act,\nreports written up, rest when you are tired, signal sites read. He never changes an order you gave.\nWhat he did is in the morning brief and the daily report.");
        }
        std::string selTxt = "  " + fmtDay(day) + ", " + BLOCK_LABEL[std::max(0, b)];
        ImGui::SameLine();
        if (ImGui::CalcTextSize(selTxt.c_str()).x > ImGui::GetContentRegionAvail().x) ImGui::NewLine();
        ImGui::TextDisabled("%s", selTxt.c_str());
    }
    docEnd();
    ImGui::SameLine(0, 16 * S);
    ImGui::BeginGroup();
    float rw = ImGui::GetContentRegionAvail().x;
    if (sim.training()) instructorCard(rw);
    else {
        float opH = 0;
        if (Operation* op = sim.activeOp()) {     // the operation under way: a folder pinned above the brief
            auto st = sim.opStages(*op);
            opH = std::floor((112 + 25 * st.size() + (op->kind == OP_LEAK ? 40 : 0)) * S);
            std::string hint = fstr("%d days left", std::max(0, op->due - g.day));
            if (docPanel("opCard", ImVec2(rw, opH), C_MANILA, 14, ("Operation " + op->name).c_str(), hint.c_str(), ImGuiWindowFlags_NoScrollbar)) {
                ImDrawList* odl = ImGui::GetWindowDrawList();
                ImGui::PushFont(F.uiBold);
                ImGui::PushTextWrapPos(0);
                ImGui::TextUnformatted(op->title.c_str());
                ImGui::PopTextWrapPos();
                ImGui::PopFont();
                ImGui::Dummy(ImVec2(1, 2 * S));
                bool next = true;
                for (auto& s2 : st) {
                    ImVec2 q = ImGui::GetCursorScreenPos();
                    odl->AddRect(q + ImVec2(2 * S, 4 * S), q + ImVec2(14 * S, 16 * S), rgb(C_INK), 0, 0, 1.4f * S);
                    if (s2.second) {         // a tick in red pencil
                        odl->AddLine(q + ImVec2(3 * S, 9 * S), q + ImVec2(7 * S, 14 * S), rgb(C_PENCIL_RED), 2.2f * S);
                        odl->AddLine(q + ImVec2(7 * S, 14 * S), q + ImVec2(16 * S, 1 * S), rgb(C_PENCIL_RED), 2.2f * S);
                    }
                    ImU32 col = s2.second ? rgb(C_INK_FADED) : next ? rgb(C_RED) : rgb(C_INK);
                    odl->AddText(F.ui, F.ui->FontSize, q + ImVec2(22 * S, 1 * S), col, s2.first.c_str());
                    if (!s2.second) next = false;
                    ImGui::Dummy(ImVec2(1, 22 * S));
                }
                if (op->kind == OP_LEAK && op->stage < 9) {
                    if (uiBtn("Name the traitor...")) { std::string r = sim.nameTraitor(); if (!r.empty()) note = r; }
                }
                stamp(odl, ImGui::GetWindowPos() + ImVec2(ImGui::GetWindowWidth() - 70 * S, 52 * S), "СЕКРЕТНО", rgb(C_RED, 0.55f), 8, F.stamp, 15 * S, 1);
                if (ImGui::IsWindowHovered() && cfg.tooltips) ImGui::SetTooltip("%s", (op->brief + "\n\n" + op->stakes).c_str());
            }
            docEnd();
            opH += 10 * S;
        }
        if (!g.internal) {                 // what now: the few things worth doing, each one click away, and a way on to the next moment
            static const int TO_TAB[] = {T_PLAN, T_PEOPLE, T_SITES, T_MAT, T_CENTRE, T_STATION, T_ACC, T_HOME};
            auto adv = sim.advice();
            float rowH = std::floor(F.uiBold->FontSize + F.uiSmall->FontSize + 14 * S);
            bool goal = g.goalKind >= 0 && !g.scenario;
            float goalH = goal ? std::floor(F.uiBold->FontSize + 22 * S) : 0;
            bool career = !g.scenario && !sim.training() && !g.internal;
            float carH = career ? std::floor(F.uiSmall->FontSize * 2 + 16 * S) : 0;
            float wh = std::floor(66 * S + goalH + carH + rowH * adv.size() + ImGui::GetFrameHeight() + 12 * S);
            if (docPanel("whatNow", ImVec2(rw, wh), C_MANILA, 14, "What now?", "one click does it", ImGuiWindowFlags_NoScrollbar)) {
                float iw = ImGui::GetContentRegionAvail().x, bw = 104 * S;
                if (goal) {            // this month's goal from Centre, where it cannot be missed: how far, and how long left
                    int now = sim.goalNow();
                    bool met = g.goalKind == 3 ? now <= g.goalN : g.goalKind == 4 ? now == 0 : now >= g.goalN;
                    int left = 0;
                    for (int d = g.day + 1; dateOf(d).d != 1 && left < 40; d++) left++;
                    float f = g.goalKind >= 3 ? (met ? 1.f : 0.3f) : std::min(1.f, g.goalN > 0 ? (float)now / g.goalN : 1.f);
                    ImVec2 q = ImGui::GetCursorScreenPos();
                    ImDrawList* gdl = ImGui::GetWindowDrawList();
                    std::string head = bi("THIS MONTH: ", "В ЭТОМ МЕСЯЦЕ: ") + sim.goalText();
                    std::string tail = met ? std::string(bi("DONE", "ВЫПОЛНЕНО")) : g.goalKind < 3 ? fstr(bi("%d of %d, %d days left", "%d из %d, осталось дней: %d"), now, g.goalN, left) : fstr(bi("%d days left", "осталось дней: %d"), left);
                    ImVec2 ts = F.uiSmall->CalcTextSizeA(F.uiSmall->FontSize, FLT_MAX, 0, tail.c_str());
                    std::string h2 = head;
                    while (h2.size() > 8 && F.uiBold->CalcTextSizeA(F.uiBold->FontSize, FLT_MAX, 0, h2.c_str()).x > iw - ts.x - 16 * S) { h2.resize(h2.size() - 4); h2 += "..."; }
                    gdl->AddText(F.uiBold, F.uiBold->FontSize, q, rgb(C_RED), h2.c_str());
                    gdl->AddText(F.uiSmall, F.uiSmall->FontSize, q + ImVec2(iw - ts.x, 2 * S), rgb(met ? 0x2F6B3A : left <= 5 ? C_RED : C_INK_FADED), tail.c_str());
                    float by = q.y + F.uiBold->FontSize + 6 * S;
                    gdl->AddRectFilled(ImVec2(q.x, by), ImVec2(q.x + iw, by + 6 * S), rgb(0xB8A47A), 3 * S);
                    gdl->AddRectFilled(ImVec2(q.x, by), ImVec2(q.x + iw * f, by + 6 * S), rgb(met ? 0x2F6B3A : C_RED), 3 * S);
                    ImGui::Dummy(ImVec2(iw, goalH));
                    if (ImGui::IsItemHovered() && cfg.tooltips) ImGui::SetTooltip("%s", "Centre's goal for this month. Your monthly report card is graded against it.");
                    uiRec("whatnow:goal");
                }
                if (career) {          // the career: five ranks, where you stand, and what this tour must score for the next
                    ImVec2 q = ImGui::GetCursorScreenPos();
                    ImDrawList* cdl = ImGui::GetWindowDrawList();
                    float step = (iw - 8 * S) / 4.f, cy = q.y + 5 * S;
                    cdl->AddLine(ImVec2(q.x + 4 * S, cy), ImVec2(q.x + 4 * S + step * g.rank, cy), rgb(C_RED), 2.5f * S);
                    cdl->AddLine(ImVec2(q.x + 4 * S + step * g.rank, cy), ImVec2(q.x + iw - 4 * S, cy), rgb(0xB8A47A), 1.5f * S);
                    for (int k = 0; k < 5; k++) {
                        ImVec2 c(q.x + 4 * S + step * k, cy);
                        if (k <= g.rank) cdl->AddCircleFilled(c, (k == g.rank ? 5.f : 3.5f) * S, rgb(C_RED), 16);
                        else cdl->AddCircle(c, 3.5f * S, rgb(C_INK_FADED), 16, 1.2f * S);
                    }
                    int need = sim.promotionNeed(), fc = (int)std::lround(sim.tourForecast());
                    std::string line = std::string(bi("CAREER: ", "КАРЬЕРА: ")) + tr(RANK[g.rank]);
                    if (g.rank >= 4) line += bi(". The top of the service.", ". Вершина службы.");
                    else if (need) line += fstr(bi(". Next, %s: this tour must score %d. On course for %d.", ". Дальше: %s, нужно %d баллов за командировку. Сейчас: %d."), tr(RANK[g.rank + 1]), need, fc);
                    else line += fstr(bi(". No promotion on this posting; it is judged for the next. On course for %d.", ". В этой командировке повышения нет. Сейчас: %d."), fc);
                    ImU32 lc = need && fc >= need ? rgb(0x2F6B3A) : rgb(C_INK);
                    ImGui::SetCursorScreenPos(q + ImVec2(0, 12 * S));
                    ImGui::PushStyleColor(ImGuiCol_Text, lc);
                    ImGui::PushFont(F.uiSmall);
                    ImGui::PushTextWrapPos(q.x + iw);
                    ImGui::TextUnformatted(line.c_str());
                    ImGui::PopTextWrapPos();
                    ImGui::PopFont();
                    ImGui::PopStyleColor();
                    ImGui::SetCursorScreenPos(q);
                    ImGui::Dummy(ImVec2(iw, carH));
                    if (ImGui::IsItemHovered() && cfg.tooltips)
                        ImGui::SetTooltip("%s", tr("The goal of a career: Major-General. Each tour is marked out of 100 when it ends: product, Centre's requirements met, agents recruited and kept, operations won, less agents lost. "
                                                   "30 or more can bring a rank, 50 or more a faster one, and a Rezident who scores 72 or more on the last posting is made a general. Expulsion and recall cost a great deal."));
                    uiRec("whatnow:career");
                }
                for (size_t i = 0; i < adv.size(); i++) {
                    const auto& a = adv[i];
                    ImGui::PushID((int)i + 7000);
                    ImVec2 p0 = ImGui::GetCursorScreenPos();
                    ImDrawList* wdl = ImGui::GetWindowDrawList();
                    float tw = iw - bw - 12 * S;
                    std::string t1 = a.text, t2 = a.why;
                    // one line each: long ones are cut, and the whole is in the tooltip
                    auto fit = [&](ImFont* f, std::string& t) {
                        auto w = [&](const std::string& x) { return f->CalcTextSizeA(f->FontSize, FLT_MAX, 0, x.c_str()).x; };
                        if (w(t) <= tw) return;
                        while (t.size() > 3 && (w(t + "...") > tw || (t.back() & 0xC0) == 0x80)) t.pop_back();
                        if (!t.empty() && (unsigned char)t.back() >= 0xC0) t.pop_back();
                        t += "...";
                    };
                    fit(F.uiBold, t1); fit(F.uiSmall, t2);
                    wdl->AddText(F.uiBold, F.uiBold->FontSize, p0, rgb(C_INK), t1.c_str());
                    wdl->AddText(F.uiSmall, F.uiSmall->FontSize, p0 + ImVec2(0, F.uiBold->FontSize + 2 * S), rgb(C_INK_FADED), t2.c_str());
                    ImGui::SetCursorScreenPos(p0);
                    uiInvisibleButton("##wn", ImVec2(tw, rowH - 6 * S));
                    if (ImGui::IsItemHovered() && cfg.tooltips) ImGui::SetTooltip("%s\n\n%s", a.text.c_str(), a.why.c_str());
                    ImGui::SetCursorScreenPos(p0 + ImVec2(iw - bw, 2 * S));
                    bool act = a.act != Sim::AV_NONE;
                    if (act ? uiPrimary("Do it", ImVec2(bw, 0)) : uiBtn("Show me", ImVec2(bw, 0))) {
                        if (act) { for (int d = g.day; d <= g.day + 7; d++) for (int k = 0; k < 3; k++) rememberForUndo(d, k); note = sim.doAdvice(a); }
                        else wantTab = TO_TAB[std::max(0, std::min(7, a.tab))];
                    }
                    uiRec(fstr("whatnow:%d", (int)i));
                    if (ImGui::IsItemHovered() && cfg.tooltips) ImGui::SetTooltip("%s", act ? "Puts it in the Planner for you. Undo with Ctrl+Z." : "Opens the screen where it is done.");
                    ImGui::SetCursorScreenPos(p0 + ImVec2(0, rowH));
                    ImGui::PopID();
                }
                if (uiPrimary(g.realtime ? "Run on to the next moment  >>" : "Play to the next moment  >>", ImVec2(-1, 0))) doEndDay(true);
                uiRec("whatnow:play");
                if (ImGui::IsItemHovered() && cfg.tooltips) ImGui::SetTooltip("%s", "Plays day after day until something happens that needs you: a meeting, a cable, a decision.");
            }
            docEnd();
            opH += wh + 10 * S;
        }
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 p = ImGui::GetCursorScreenPos();
        if (docPanel("brief", ImVec2(rw, avail.y - opH), C_TELETYPE, 16, "Morning brief", nullptr)) {
            uiTyped(g.brief, rgb(C_INK), F.body, [](const std::string& l, ImU32& c, ImFont*& f) {
                if (heading(l) || has(l, "ZENIT") || has(l, "LINE KR") || l.rfind("TODAY", 0) == 0) f = F.bold;
                if (has(l, "HEAVY") || has(l, "priority target") || has(l, "arrears") || has(l, "over-tired") || has(l, "stand him down")) c = rgb(C_RED);
            }, (uint32_t)g.day);
        }
        docEnd();
        stamp(dl, p + ImVec2(rw - 100 * S, 84 * S), "ЗЕНИТ", rgb(C_VIOLET, 0.7f), 7, F.stamp, 20 * S, 0, "INTERCEPT");
    }
    ImGui::EndGroup();
}

// ============================================================================ CONTACTS & AGENTS
void App::dossierView(const Person& p) {
    GameState& g = sim.g;
    ImDrawList* pdl = ImGui::GetWindowDrawList();
    ImVec2 avail = ImGui::GetContentRegionAvail();
    ImVec2 a = ImGui::GetCursorScreenPos(), b = a + avail;
    // the folder, with its tab
    std::string tabText = p.codename.empty() ? fstr("ДЕЛО № %d", 4000 + p.id) : "«" + ru(p.codename) + "»";
    float tw = F.stamp->CalcTextSizeA(F.stamp->FontSize, FLT_MAX, 0, tabText.c_str()).x + 30 * S;
    pdl->AddRectFilled(a + ImVec2(26 * S, 2 * S), a + ImVec2(26 * S + tw, 26 * S), rgb(C_MANILA_DK), 6 * S, ImDrawFlags_RoundCornersTop);
    pdl->AddText(F.stamp, F.stamp->FontSize, a + ImVec2(41 * S, 4 * S), rgb(C_INK), tabText.c_str());
    sheet(pdl, a + ImVec2(0, 24 * S), b, rgb(C_MANILA_DK), S, true);
    ImGui::SetCursorScreenPos(a + ImVec2(12 * S, 34 * S));
    if (docBegin("dossier", ImVec2(avail.x - 22 * S, avail.y - 42 * S), C_PAPER, 18)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 o = ImGui::GetCursorScreenPos();
        float w = ImGui::GetContentRegionAvail().x;
        ImU32 ink = rgb(C_INK), faded = rgb(C_INK_FADED);
        float hs = 14 * S;
        hammerSickle(dl, o + ImVec2(15 * S, 15 * S), 30 * S, rgb(C_INK, 0.85f));
        dl->AddText(F.stamp, hs, o + ImVec2(36 * S, 0), ink, "КОМИТЕТ ГОСУДАРСТВЕННОЙ БЕЗОПАСНОСТИ СССР");
        dl->AddText(F.stamp, hs, o + ImVec2(36 * S, hs + 1 * S), ink, "ПЕРВОЕ ГЛАВНОЕ УПРАВЛЕНИЕ");
        auto right = [&](const char* t, float y, ImU32 c) {
            float tx = F.stamp->CalcTextSizeA(hs, FLT_MAX, 0, t).x;
            dl->AddText(F.stamp, hs, ImVec2(o.x + w - tx, y), c, t);
        };
        right("СОВЕРШЕННО СЕКРЕТНО", o.y, rgb(C_RED));
        right("Экз. единственный", o.y + hs + 1 * S, faded);
        bool agentFile = !p.codename.empty();
        const char* kind = agentFile ? "ЛИЧНОЕ ДЕЛО АГЕНТА" : p.live() ? "ДЕЛО ОПЕРАТИВНОЙ РАЗРАБОТКИ" : "ДЕЛО ОПЕРАТИВНОЙ РАЗРАБОТКИ (ЗАКРЫТО)";
        std::string big = agentFile ? "«" + ru(p.codename) + "»" : fstr("№ %d", 4000 + p.id);
        float ky = o.y + 2 * hs + 12 * S;
        float kx = F.stamp->CalcTextSizeA(F.stamp->FontSize, FLT_MAX, 0, kind).x;
        dl->AddText(F.stamp, F.stamp->FontSize, ImVec2(o.x + (w - kx) / 2, ky), ink, kind);
        float bx = F.stampBig->CalcTextSizeA(F.stampBig->FontSize, FLT_MAX, 0, big.c_str()).x;
        dl->AddText(F.stampBig, F.stampBig->FontSize, ImVec2(o.x + (w - bx) / 2, ky + F.stamp->FontSize), ink, big.c_str());
        float y = ky + F.stamp->FontSize + F.stampBig->FontSize + 14 * S;
        // the photograph
        bool face = agentFile || p.stage == ARRESTED || p.meetings >= 3;
        ImVec2 ps = face ? ImVec2(120 * S, 160 * S) : ImVec2(168 * S, 126 * S);
        ImVec2 pp(o.x + 10 * S, y + 22 * S);
        photo(dl, face ? facePhoto(p) : candidPhoto(p), pp, ps, face ? -2.f : 1.5f, S, true);
        if (!face) pencil(dl, pp + ImVec2(4 * S, ps.y + 12 * S), "снимок наружки, " + fmtShort(std::max(p.firstDay, g.postStart)), rgb(C_PENCIL_BLUE, 0.85f), -1.5f, F.hand, 15 * S);
        // the particulars
        float fx = o.x + ps.x + 44 * S, fy = y + 2 * S, lw = 140 * S, rowH = 29 * S;
        Date today = dateOf(g.day);
        struct Field { const char* ruL; const char* en; std::string v; };
        std::vector<Field> fields = {
            {"ФАМИЛИЯ, ИМЯ", "Name", p.name},
            {"ДАТА РОЖДЕНИЯ", "Born", [&] { Date bd = dateOf(sim.birthday(p, sim.birthYear(p) + 40)); int age = today.y - sim.birthYear(p) - (today.m * 40 + today.d < bd.m * 40 + bd.d ? 1 : 0);
                                             return fstr("%d %s %d  (age %d)", bd.d, MON[bd.m], sim.birthYear(p), age); }()},
            {"ДОЛЖНОСТЬ", "Post", p.job},
            {"МЕСТО РАБОТЫ", "Employer", p.employer},
            {"ЛИНИЯ", "Line", SECTOR_LABEL[p.sector]},
            {"ПРОЖИВАЕТ", "Lives", sim.T().district[p.district]},
            {"ПСЕВДОНИМ", "Codename", agentFile ? p.codename + "  (" + ru(p.codename) + ")" : std::string("-")},
            {"НА СВЯЗИ У", "Run by", sim.handlerName(p)}};
        dl->PushClipRect(ImVec2(fx, fy - 4 * S), ImVec2(o.x + w, fy + rowH * fields.size() + 4 * S), true);
        for (auto& f : fields) {
            float line = std::floor(fy + rowH - 3 * S);                                  // the ruled line the entry is typed on
            dl->AddText(F.stamp, 14 * S, ImVec2(fx, line - 14 * S - F.tiny->FontSize), faded, f.ruL);
            dl->AddText(F.tiny, F.tiny->FontSize, ImVec2(fx, line - F.tiny->FontSize - 1 * S), faded, f.en);
            typeLine(dl, F.body, F.body->FontSize, ImVec2(fx + lw, line - F.body->Ascent - 3 * S), ink, f.v.c_str(), f.v.c_str() + f.v.size(), hsh((uint32_t)p.id, (uint32_t)fy));
            for (float x = fx + lw; x < o.x + w; x += 4 * S) dl->AddLine(ImVec2(x, line), ImVec2(x + 1.5f * S, line), rgb(C_INK, 0.35f), 1);
            fy += rowH;
        }
        dl->PopClipRect();
        // stamps and pencil
        int n = 0;
        auto st = [&](const char* t, const char* sub, unsigned col) {
            // the first two either side of the heading, any more in the margin under the photograph
            ImVec2 at = n == 0 ? ImVec2(o.x + w - 120 * S, ky + 34 * S) : n == 1 ? ImVec2(o.x + 120 * S, ky + 40 * S) : ImVec2(o.x + w - 140 * S - (n - 2) * 40 * S, y + 236 * S + (n - 2) * 50 * S);
            stamp(dl, at, t, rgb(col, 0.78f), n % 2 ? 6.f : -8.f, F.stamp, 24 * S, n % 2 ? 0 : 1, sub);
            n++;
        };
        if (p.stage == AGENT) st("ЗАВЕРБОВАН", "RECRUITED", C_RED);
        if (p.stage == ARRESTED) st("АРЕСТОВАН", "ARRESTED", C_RED);
        if (p.stage == TERMINATED || p.stage == BROKEN) st("СВЯЗЬ ПРЕКРАЩЕНА", p.stage == BROKEN ? "CONTACT LOST" : "TERMINATED", C_INK);
        if (p.stage == EXFILTRATED) st("ВЫВЕДЕН", "EXFILTRATED", C_VIOLET);
        if (p.walkIn) st("ИНИЦИАТИВНИК", "WALK-IN", C_VIOLET);
        if (p.service != SVC_NONE) st("СОТРУДНИК СПЕЦСЛУЖБЫ", "OFFICER OF A FOREIGN SERVICE", C_VIOLET);
        if (p.kompState == 3) st("КОМПРОМАТ", "MATERIAL HELD", C_RED);
        if (p.play == 2) st("ОПЕРАТИВНАЯ ИГРА", "PLAYED BACK", C_RED);
        if (p.confid == 2 && p.stage != AGENT) st("ДОВЕРИТЕЛЬНАЯ СВЯЗЬ", "CONFIDENTIAL CONTACT", C_VIOLET);
        if (p.verify == 3) st(p.verifyResult == "CONSISTENT" ? "ПРОВЕРЕН" : "ДЕЗИНФОРМАЦИЯ", p.verifyResult == "CONSISTENT" ? "VERIFIED" : p.verifyResult == "INVENTED" ? "INVENTED MATERIAL" : "FALSE ANSWERS",
                             p.verifyResult == "CONSISTENT" ? C_VIOLET : C_RED);
        if (p.traceBad || p.ciBy >= 0) {
            st("ВНИМАНИЕ", p.traceBad ? "ADVERSE TRACE" : "NAMED BY A SOURCE", C_RED);
            pencil(dl, ImVec2(o.x + w - 170 * S, y + 4 * S), "проверить!", rgb(C_PENCIL_RED), -5, F.handBig);
        }
        float headH = std::max(ps.y + 50 * S, rowH * fields.size() + 16 * S) + (y - o.y);
        ImGui::Dummy(ImVec2(w, headH));
        ImVec2 r0 = ImGui::GetCursorScreenPos();
        dl->AddLine(r0, r0 + ImVec2(w, 0), rgb(C_INK, 0.5f), 1);
        ImGui::Dummy(ImVec2(w, 6 * S));
        uiTyped(sim.dossier(p, false), rgb(C_INK), F.body, [](const std::string& l, ImU32& c, ImFont*& f) {
            if (heading(l)) f = F.bold;
            if (has(l, "ADVERSE") || has(l, "NOTE:") || has(l, "SILENT") || has(l, "CANNOT") || has(l, "NO CAMERA") || has(l, "PASSPORT") || has(l, "Failed meetings")
                || has(l, "FALSE") || has(l, "INVENTED")) c = rgb(C_RED);
        }, (uint32_t)p.id);
    }
    docEnd();
}

void App::tabContacts() {
    GameState& g = sim.g;
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float leftW = std::floor(avail.x * 0.50f);
    Person* sel = sim.person(selPerson);
    if (docPanel("perDoc", ImVec2(leftW, avail.y), C_CARD, 12, "Contacts and agents", nullptr)) {
        float controls = lineH() * (sel ? 4.3f : 1.3f) + 8 * S;
        uiText("##filter", filter, ImVec2(std::min(360 * S, ImGui::GetContentRegionAvail().x), 0), false, "find: a name, a codename, an employer...");
        std::string want;
        for (char ch : filter) want += (char)tolower((unsigned char)ch);
        auto matches = [&](const Person& q) {
            if (want.empty()) return true;
            std::string hay = q.name + " " + q.codename + " " + q.job + " " + q.employer + " " + SECTOR_SHORT[q.sector] + " " + STAGE_LABEL[q.stage];
            for (auto& ch : hay) ch = (char)tolower((unsigned char)ch);
            return hay.find(want) != std::string::npos;
        };
        ImGui::PushFont(F.ui);
        if (ImGui::BeginTable("per", 6, TBL, ImVec2(0, ImGui::GetContentRegionAvail().y - controls))) {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn("Name / codename", 0, 3.0f);
            ImGui::TableSetupColumn("Status", 0, 1.4f);
            ImGui::TableSetupColumn("Line", 0, 1.1f);
            ImGui::TableSetupColumn("Relations", 0, 1.3f);
            ImGui::TableSetupColumn("Run by", 0, 1.7f);
            ImGui::TableSetupColumn("Next meeting", 0, 1.4f);
            uiHeaders();
            for (int pass = 0; pass < 3; pass++)
                for (auto& p : g.persons) {
                    int k = p.stage == AGENT ? 0 : (p.live() ? 1 : 2);
                    if (k != pass || (k == 2 && !showClosed) || !matches(p)) continue;
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::PushID(p.id);
                    {   // a small photograph: the file's own, once you have met him; the watchers' snapshot before that
                        float th = ImGui::GetTextLineHeight() * 1.5f;
                        bool face = p.stage == AGENT || p.stage == ARRESTED || p.meetings >= 3;
                        ImGui::Image(face ? facePhoto(p) : candidPhoto(p), ImVec2(face ? th * 0.75f : th * 1.33f, th));
                        ImGui::SameLine(0, 6 * S);
                    }
                    ImGui::PushStyleColor(ImGuiCol_Text, k == 2 ? rgb4(C_INK_FADED) : (k == 0 ? rgb4(C_RED) : rgb4(C_INK)));
                    if (uiSelectable(p.full().c_str(), selPerson == p.id, ImGuiSelectableFlags_SpanAllColumns, ImVec2(0, ImGui::GetTextLineHeight() * 1.5f))) selPerson = p.id;
                    ImGui::PopStyleColor();
                    uiRec("person:" + p.name);
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s, %s\n\n%s", p.job.c_str(), p.employer.c_str(), tr("Right-click for what can be done with him at once."));
                    if (ImGui::BeginPopupContextItem("##rowacts")) {      // the usual things, straight from the card index
                        selPerson = p.id;
                        int pid = p.id;
                        std::string q = sim.quickMeetLabel(p);
                        if (!q.empty() && uiSelectable(gx(&p, q).c_str(), false, 0, ImVec2(260 * S, 0))) {
                            for (int d = g.day; d <= g.day + 7; d++) for (int k = 0; k < 3; k++) rememberForUndo(d, k);
                            note = sim.quickMeet(pid);
                        }
                        uiRec("rowact:meet");
                        if (p.stage == AGENT && p.live() && uiSelectable(p.handler ? "Instruct..." : "Radio instruction...", false, 0, ImVec2(260 * S, 0))) {
                            instrPerson = pid; instrTempo = -1; instrReq = -2; instrCallout = false; openInstr = true;
                        }
                        if (p.live() && p.stage != AGENT && p.sanction == 0 && uiSelectable("Propose recruitment (sanction)", false, 0, ImVec2(260 * S, 0))) note = sim.requestSanction(p);
                        if (p.live() && uiSelectable("Request trace", false, 0, ImVec2(260 * S, 0))) note = sim.requestTrace(p);
                        if (uiSelectable(p.note.empty() ? "Add a note" : "Edit note", false, 0, ImVec2(260 * S, 0))) notePerson = pid;
                        ImGui::EndPopup();
                    }
                    ImGui::PopID();
                    cell(STAGE_LABEL[p.stage]);
                    cell(SECTOR_SHORT[p.sector]);
                    cell(p.live() ? word(p.rapport, W_RAPPORT, 5) : std::string("-"));
                    cell(sim.handlerName(p));
                    cell(p.stage == AGENT && p.nextMeet >= 0 ? fmtShort(p.nextMeet) : std::string(""));
                }
            ImGui::EndTable();
        }
        ImGui::PopFont();
        if (sel) {
            // what can be done with this file: the usual things as buttons, the rest under "More actions"
            struct Act { std::string label; bool main; std::function<void()> go; };
            std::vector<Act> acts;
            int id = sel->id;
            {   // the next thing to do with him, in one click: it goes straight into the Planner
                std::string q = sim.quickMeetLabel(*sel);
                if (!q.empty()) acts.push_back({gx(sel, q), true, [this, id] { for (int d = sim.g.day; d <= sim.g.day + 7; d++) for (int k = 0; k < 3; k++) rememberForUndo(d, k); note = sim.quickMeet(id); }});
            }
            if (sel->stage == AGENT) acts.push_back({sel->handler ? "Instruct..." : "Radio instruction...", true, [this, id] { instrPerson = id; instrTempo = -1; instrReq = -2; instrCallout = false; openInstr = true; }});
            if (sel->live()) {
                acts.push_back({"Request trace", sel->stage != AGENT, [this, id] { if (Person* q = sim.person(id)) note = sim.requestTrace(*q); }});
                if (sel->stage != AGENT) acts.push_back({"Propose recruitment (sanction)", true, [this, id] { if (Person* q = sim.person(id)) note = sim.requestSanction(*q); }});
                acts.push_back({sel->note.empty() ? "Add a note" : "Edit note", true, [this, id] { notePerson = id; }});
                if (sel->stage == AGENT) acts.push_back({"Rename", false, [this, id] { if (Person* q = sim.person(id)) { renamePerson = id; renameBuf = q->codename; } }});
                if (!sim.training() && sel->stage == DEVELOPING && sel->handler == 0 && sel->confid != 2)
                    acts.push_back({"Register as a confidential contact", false, [this, id] { if (Person* q = sim.person(id)) note = sim.registerContact(*q); }});
                if (!sim.training() && (sel->stage == DEVELOPING || sel->stage == SPOTTED) && sel->handler == 0 && sel->kompState != 3)
                    acts.push_back({"Prepare a compromise...", false, [this, id] {
                        Person* q = sim.person(id);
                        if (!q) return;
                        if (q->kompState == 1 || q->kompState == 2) note = sim.prepareCompromise(*q, q->kompKind);
                        else { kompPerson = id; kompKind = 0; openKomp = true; }
                    }});
            }
            if (!sel->letters.empty()) {
                int unflagged = 0;
                for (auto& L : sel->letters) if (!L.flagged) unflagged++;
                acts.push_back({fstr("Letters (%d)", (int)sel->letters.size()), unflagged > 0 && sel->letters.back().day >= g.day - 3, [this, id] { lettersPerson = id; }});
            }
            if (sel->stage == AGENT && !sim.training()) {
                if (sel->handler == 0 && !g.illegal)
                    acts.push_back({"Small advertisement...", false, [this, id] {
                        Person* q = sim.person(id);
                        if (!q) return;
                        std::string why = sim.adBlocked(*q);
                        if (!why.empty()) { note = why; return; }
                        confirmText = gx(q, "Call " + q->label() + " to his meeting site with an advertisement in the personal column?\n\n"
                                            "He looks at the column every morning. If he sees the wording you agreed, he is at the site three evenings later. It costs little and needs no radio. "
                                            "The column is also read by the other side, and the more often you use it this posting, the likelier they notice.");
                        confirmAction = [this, id]() { if (Person* r = sim.person(id)) note = sim.placeAd(*r); };
                    }});
                if (sel->verify == 0 || sel->verify == 3)
                    acts.push_back({"Ask Centre to verify him", false, [this, id] {
                        Person* q = sim.person(id);
                        if (!q) return;
                        confirmText = gx(q, "Ask Centre to verify " + q->label() + "?\n\nCentre will send control questions (things it already knows the answers to) and check his next two deliveries against them. "
                                            "It finds most fabricators and most men who are working for the other side. It is also wrong about one honest agent in fifteen.");
                        confirmAction = [this, id]() { if (Person* r = sim.person(id)) note = sim.requestVerify(*r); };
                    }});
                if (sel->handler == 0 && sel->play != 2)
                    acts.push_back({"Propose to play him back", false, [this, id] {
                        Person* q = sim.person(id);
                        if (!q) return;
                        if (q->play == 1) { note = sim.proposePlayback(*q); return; }
                        confirmText = gx(q, "Propose to Centre that " + q->label() + " is the adversary's, and should be played back?\n\n"
                                            "You go on meeting him. Nothing he brings is credited; at each meeting you hand him chicken feed prepared by Centre (true, and worthless) and task him as if you believed in him. "
                                            "While it lasts they think they can read your diary, and what they brief him to ask tells you what they know. They can end it when they like, and how they like.\n\n"
                                            "If he is honest after all, you will be throwing away an agent without knowing it.");
                        confirmAction = [this, id]() { if (Person* r = sim.person(id)) note = sim.proposePlayback(*r); };
                    }});
                acts.push_back({sel->exfil == 2 ? "Travel documents..." : "Request exfiltration", sel->exfil == 2, [this, id] {
                    Person* q = sim.person(id);
                    if (!q) return;
                    if (q->exfil != 0) { note = sim.requestExfil(*q); return; }
                    confirmText = gx(q, "Ask Centre to bring " + q->label() + " out of the country for good?\n\nIf Centre agrees, a passport in another name and a route arrive in one to two weeks; "
                                        "you hand them over at a meeting and he leaves the same night. His production ends with it. Centre will weigh what he has been worth.");
                    confirmAction = [this, id]() { if (Person* r = sim.person(id)) note = sim.requestExfil(*r); };
                }});
            }
            if (sel->live())
                acts.push_back({"Terminate contact", false, [this, id] {
                    Person* q = sim.person(id);
                    if (!q) return;
                    confirmText = "Terminate all contact with " + q->full() + "? The file is closed for good.";
                    confirmAction = [this, id]() { if (Person* r = sim.person(id)) note = sim.terminate(*r); };
                }});
            Flow fl;
            std::function<void()> run;
            bool more = false;
            for (auto& a : acts) { if (a.main) { if (fl.btn(a.label.c_str())) run = a.go; } else more = true; }
            if (more) {
                if (fl.btn("More actions \xE2\x96\xBE")) ImGui::OpenPopup("##moreacts");
                uiRec("More actions");
                if (ImGui::BeginPopup("##moreacts")) {
                    for (auto& a : acts) if (!a.main) {
                        if (a.label == "Terminate contact") ImGui::Separator();
                        if (uiSelectable(a.label.c_str(), false, 0, ImVec2(300 * S, 0))) run = a.go;
                        uiRec(a.label);
                    }
                    ImGui::EndPopup();
                }
            }
            if (run) run();
            std::vector<Opt> hs = {{"you personally", 0}};
            for (auto& o : g.officers) if (o.role == ROLE_SUB && !o.gone) hs.push_back({o.title(), o.id});
            if (hs.size() > 1 && sel->live()) {
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted("Case officer:");
                ImGui::SameLine();
                int h = sel->handler;
                if (uiCombo("##handler", h, hs, 230 * S)) note = sim.setHandler(*sel, h);
                if (sel->handler != 0 && sel->stage != AGENT) { ImGui::SameLine(); uiCheck("authorise the approach once sanctioned", &sel->pitchAuth); }
            }
        }
        uiCheck("Show closed files", &showClosed);
    }
    docEnd();
    ImGui::SameLine(0, 16 * S);
    ImGui::BeginGroup();
    if (sel) dossierView(*sel);
    else {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 a = ImGui::GetCursorScreenPos(), b = a + ImGui::GetContentRegionAvail();
        sheet(dl, a + ImVec2(0, 24 * S), b, rgb(C_MANILA_DK), S, true);
        dl->AddRectFilled(a + ImVec2(26 * S, 2 * S), a + ImVec2(200 * S, 26 * S), rgb(C_MANILA_DK), 6 * S, ImDrawFlags_RoundCornersTop);
        stamp(dl, (a + b) * 0.5f, "СОВЕРШЕННО СЕКРЕТНО", rgb(C_RED, 0.7f), -6, F.stampBig, 34 * S, 1, "Select a file from the card index");
        ImGui::Dummy(b - a);
    }
    ImGui::EndGroup();
}

// ============================================================================ THE MAP
void App::drawMap(ImVec2 a, ImVec2 b) {
    GameState& g = sim.g;
    const Theatre& t = sim.T();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float W = b.x - a.x, H = b.y - a.y;
    auto P = [&](float x, float y) { return ImVec2(a.x + x * W, a.y + y * H); };
    uint32_t seed = 977u + (uint32_t)g.theatre * 1013u;
    auto warp = [&](float u, float v) {
        float du = (vnoise(u * 3.1f, v * 3.1f, seed) - 0.5f) * 0.06f + (vnoise(u * 9.f, v * 9.f, seed + 5) - 0.5f) * 0.012f;
        float dv = (vnoise(u * 3.1f + 17, v * 3.1f, seed + 1) - 0.5f) * 0.06f + (vnoise(u * 9.f, v * 9.f + 3, seed + 6) - 0.5f) * 0.012f;
        return P(u + du, v + dv);
    };
    sheet(dl, a, b, rgb(C_MAP), S, true);
    dl->PushClipRect(a + ImVec2(2, 2), b - ImVec2(2, 2), true);
    // the centre of the city: where the districts crowd together
    ImVec2 cen(0, 0);
    for (int i = 0; i < 8; i++) cen = cen + ImVec2(t.at[i].x, t.at[i].y);
    cen = cen * (1.f / 8);
    // built-up area
    for (int k = 6; k >= 1; k--) dl->AddCircleFilled(P(cen.x, cen.y), W * 0.08f * k, rgb(0xCDBF9E, 0.07f), 64);
    // our side of a frontier
    if (!t.wall.empty()) {
        std::vector<ImVec2> poly;
        for (auto& p : t.wall) poly.push_back(P(p.x, p.y));
        poly.push_back(P(1.02f, 1.02f));
        poly.push_back(P(1.02f, -0.02f));
        std::reverse(poly.begin(), poly.end());
        dl->AddConcavePolyFilled(poly.data(), (int)poly.size(), g.wallDown ? rgb(0xB89A6A, 0.10f) : rgb(0xB0563C, 0.13f));
    }
    // the street grid
    const int NX = 34, NY = 24;
    ImU32 street = rgb(0x8C7E62, 0.55f);
    for (int i = 0; i <= NX; i++)
        for (int j = 0; j < NY; j++) {
            if (frac(hsh(seed + 11, (uint32_t)(i * 97 + j))) < 0.17f) continue;
            float u = (float)i / NX, v0 = (float)j / NY, v1 = (float)(j + 1) / NY;
            ImVec2 p3[3] = {warp(u, v0), warp(u, (v0 + v1) / 2), warp(u, v1)};
            dl->AddPolyline(p3, 3, street, 0, 1.0f * S);
        }
    for (int j = 0; j <= NY; j++)
        for (int i = 0; i < NX; i++) {
            if (frac(hsh(seed + 12, (uint32_t)(j * 97 + i))) < 0.17f) continue;
            float v = (float)j / NY, u0 = (float)i / NX, u1 = (float)(i + 1) / NX;
            ImVec2 p3[3] = {warp(u0, v), warp((u0 + u1) / 2, v), warp(u1, v)};
            dl->AddPolyline(p3, 3, street, 0, 1.0f * S);
        }
    // main roads: radials from the centre and a ring
    auto road = [&](const std::vector<ImVec2>& pts) {
        dl->AddPolyline(pts.data(), (int)pts.size(), rgb(0x6E6048, 0.85f), 0, 5.0f * S);
        dl->AddPolyline(pts.data(), (int)pts.size(), rgb(0xF2E3AE), 0, 3.0f * S);
    };
    for (int k = 0; k < 7; k++) {
        float ang = k * 6.2831853f / 7 + frac(hsh(seed, 400)) * 1.5f;
        std::vector<ImVec2> pts;
        for (int s = 0; s <= 16; s++) {
            float r = s / 16.f * 0.75f;
            pts.push_back(warp(cen.x + std::cos(ang + std::sin(r * 4 + k) * 0.08f) * r, cen.y + std::sin(ang + std::sin(r * 4 + k) * 0.08f) * r * 1.1f));
        }
        road(pts);
    }
    {
        std::vector<ImVec2> pts;
        for (int s = 0; s <= 64; s++) {
            float ang = s / 64.f * 6.2831853f;
            pts.push_back(warp(cen.x + std::cos(ang) * 0.30f, cen.y + std::sin(ang) * 0.27f));
        }
        road(pts);
    }
    // parks
    for (int i = 0; i < 8; i++) {
        uint32_t h = hsh(seed + 21, (uint32_t)i);
        float ang = frac(h) * 6.28f, rr = 0.05f + frac(h >> 3) * 0.03f;
        ImVec2 c = P(t.at[i].x + std::cos(ang) * rr, t.at[i].y + std::sin(ang) * rr);
        float R = W * (0.022f + frac(h >> 7) * 0.02f);
        ImVec2 pts[18];
        for (int k = 0; k < 18; k++) {
            float an = k / 18.f * 6.2831853f;
            float kk = 0.75f + frac(hsh(h, (uint32_t)k)) * 0.4f;
            pts[k] = c + ImVec2(std::cos(an) * R * kk, std::sin(an) * R * kk * 0.8f);
        }
        dl->AddConvexPolyFilled(pts, 18, rgb(0xB4C49A));
        dl->AddPolyline(pts, 18, rgb(0x7E9468), ImDrawFlags_Closed, 1);
        for (int k = 0; k < 9; k++) {
            uint32_t q = hsh(h, 100 + (uint32_t)k);
            ImVec2 tp = c + ImVec2((frac(q) - 0.5f) * R * 1.1f, (frac(q >> 9) - 0.5f) * R * 0.9f);
            dl->AddCircleFilled(tp, 2.2f * S, rgb(0x6F8A58, 0.8f));
        }
    }
    // the river
    if (!t.river.empty()) {
        std::vector<ImVec2> pts;
        for (size_t i = 0; i + 1 < t.river.size(); i++)
            for (int s = 0; s < 6; s++) {
                float k = s / 6.f;
                float x = t.river[i].x + (t.river[i + 1].x - t.river[i].x) * k, y = t.river[i].y + (t.river[i + 1].y - t.river[i].y) * k;
                pts.push_back(P(x + (vnoise(x * 6, y * 6, seed + 9) - 0.5f) * 0.012f, y + (vnoise(x * 6 + 3, y * 6, seed + 9) - 0.5f) * 0.012f));
            }
        pts.push_back(P(t.river.back().x, t.river.back().y));
        dl->AddPolyline(pts.data(), (int)pts.size(), rgb(0x5E7A8C), 0, 15 * S);
        dl->AddPolyline(pts.data(), (int)pts.size(), rgb(0xA9C1CF), 0, 12 * S);
        dl->AddPolyline(pts.data(), (int)pts.size(), rgb(0xBFD2DC), 0, 4 * S);
    }
    // the frontier
    if (!t.wall.empty()) {
        std::vector<ImVec2> pts;
        for (auto& p : t.wall) pts.push_back(P(p.x, p.y));
        if (!g.wallDown) {
            dl->AddPolyline(pts.data(), (int)pts.size(), rgb(0x3A3634), 0, 4 * S);
            for (size_t i = 0; i + 1 < pts.size(); i++) {
                ImVec2 d = pts[i + 1] - pts[i];
                float l = std::sqrt(d.x * d.x + d.y * d.y);
                ImVec2 u = d * (1 / l), n(u.y, -u.x);                      // ticks on the western side
                for (float s = 4 * S; s < l; s += 9 * S) dl->AddLine(pts[i] + u * s, pts[i] + u * s + n * (6 * S), rgb(0x3A3634), 1.5f * S);
            }
        } else
            for (size_t i = 0; i + 1 < pts.size(); i++) {
                ImVec2 d = pts[i + 1] - pts[i];
                float l = std::sqrt(d.x * d.x + d.y * d.y);
                for (float s = 0; s < l; s += 12 * S) dl->AddLine(pts[i] + d * (s / l), pts[i] + d * (std::min(l, s + 6 * S) / l), rgb(0x3A3634, 0.6f), 2 * S);
            }
        ImVec2 lp = (pts[0] + pts[1]) * 0.5f + ImVec2(12 * S, 0);
        const char* wl = g.wallDown ? "граница открыта / frontier open" : "ГОСГРАНИЦА / SECTOR BOUNDARY";
        ImVec2 ws = F.tiny->CalcTextSizeA(F.tiny->FontSize, FLT_MAX, 0, wl);
        dl->AddRectFilled(lp - ImVec2(2 * S, 1 * S), lp + ws + ImVec2(2 * S, 1 * S), rgb(C_MAP, 0.85f));
        dl->AddText(F.tiny, F.tiny->FontSize, lp, rgb(0x3A3634), wl);
    }
    // the grid of squares, lettered round the edge
    static const char* COLS[] = {"А", "Б", "В", "Г", "Д", "Е", "Ж", "З"};
    for (int i = 1; i < 8; i++) dl->AddLine(P(i / 8.f, 0), P(i / 8.f, 1), rgb(0x5E7A8C, 0.18f), 1);
    for (int j = 1; j < 6; j++) dl->AddLine(P(0, j / 6.f), P(1, j / 6.f), rgb(0x5E7A8C, 0.18f), 1);
    for (int i = 0; i < 8; i++) dl->AddText(F.tiny, F.tiny->FontSize, P((i + 0.5f) / 8, 0) + ImVec2(-4 * S, 3 * S), rgb(0x5E7A8C), COLS[i]);
    for (int j = 0; j < 6; j++) dl->AddText(F.tiny, F.tiny->FontSize, P(0, (j + 0.5f) / 6) + ImVec2(4 * S, -6 * S), rgb(0x5E7A8C), fstr("%d", j + 1).c_str());
    // Zenit: districts named in this morning's intercept, ringed in red pencil
    auto z = g.zenit.find(g.day);
    for (int i = 0; i < 8; i++) {
        if (z == g.zenit.end() || z->second.find(t.district[i]) == std::string::npos) continue;
        pencilRing(dl, P(t.at[i].x, t.at[i].y), W * 0.075f, H * 0.065f, rgb(C_PENCIL_RED, 0.75f), 2.2f * S, hsh(seed, (uint32_t)(i + g.day)));
        pencil(dl, P(t.at[i].x, t.at[i].y) + ImVec2(W * 0.05f, -H * 0.075f), "Z!", rgb(C_PENCIL_RED, 0.85f), 8);
    }
    // district names
    int home = 0;
    for (int i = 0; i < 8; i++) if (t.dist[i] == 0) { home = i; break; }
    for (int i = 0; i < 8; i++) {
        std::string n = upper(t.district[i]);
        float fs = F.stamp->FontSize * 0.85f;
        ImVec2 ts = F.stamp->CalcTextSizeA(fs, FLT_MAX, 0, n.c_str());
        ImVec2 c = P(t.at[i].x, t.at[i].y) - ImVec2(ts.x / 2, ts.y / 2 + 16 * S);
        ImU32 col = selDistrict == i ? rgb(C_RED) : rgb(0x4A4236, 0.85f);
        for (int dx = -1; dx <= 1; dx++)
            for (int dy = -1; dy <= 1; dy++) dl->AddText(F.stamp, fs, c + ImVec2((float)dx, (float)dy), rgb(C_MAP, 0.8f), n.c_str());
        dl->AddText(F.stamp, fs, c, col, n.c_str());
        if (sim.eastSide(i)) dl->AddText(F.tiny, F.tiny->FontSize, c + ImVec2(0, ts.y), rgb(0x8A3A2A, 0.8f), "наша сторона");
    }
    // the Embassy
    ImVec2 emb = P(t.at[home].x, t.at[home].y) + ImVec2(0, 6 * S);
    star(dl, emb, 11 * S, rgb(C_RED), 0, rgb(0x5A0E0E), 1.2f * S);
    const char* embName = sim.training() ? "ШКОЛА" : t.friends ? "ПРЕДСТАВИТЕЛЬСТВО" : "ПОСОЛЬСТВО";
    dl->AddText(F.tiny, F.tiny->FontSize, emb + ImVec2(13 * S, -4 * S), rgb(C_RED), embName);
    // sites
    auto sitePos = [&](const Site& s) { Pt q = sim.sitePt(s); return P(q.x, q.y); };
    for (auto& s : g.sites) {
        if (s.retired) continue;
        ImVec2 c = sitePos(s);
        bool sel = s.id == selSite;
        float r = (sel ? 7.5f : 5.5f) * S;
        switch (s.type) {
            case ST_MEET:
                if (s.flat) {          // a safe flat: a little house
                    ImVec2 h[5] = {c + ImVec2(-r, r), c + ImVec2(r, r), c + ImVec2(r, -r * 0.2f), c + ImVec2(0, -r * 1.25f), c + ImVec2(-r, -r * 0.2f)};
                    ImVec2 sh[5];
                    for (int k = 0; k < 5; k++) sh[k] = h[k] + ImVec2(1, 2);
                    dl->AddConvexPolyFilled(sh, 5, rgb(0, 0.3f));
                    dl->AddConvexPolyFilled(h, 5, rgb(0x7A2E14));
                    dl->AddRectFilled(c + ImVec2(-r * 0.25f, r * 0.15f), c + ImVec2(r * 0.25f, r), rgb(0xFFFFFF, 0.9f));
                    break;
                }
                dl->AddCircleFilled(c + ImVec2(1, 2), r, rgb(0, 0.3f));
                dl->AddCircleFilled(c, r, rgb(0xB3261E));
                dl->AddCircleFilled(c, r * 0.4f, rgb(0xFFFFFF, 0.9f));
                break;
            case ST_DROP:
                dl->AddRectFilled(c - ImVec2(r, r) + ImVec2(1, 2), c + ImVec2(r, r) + ImVec2(1, 2), rgb(0, 0.3f));
                dl->AddRectFilled(c - ImVec2(r, r), c + ImVec2(r, r), rgb(0x2D4C8A));
                dl->AddLine(c - ImVec2(r * 0.6f, 0), c + ImVec2(r * 0.6f, 0), rgb(0xFFFFFF, 0.9f), 1.5f * S);
                break;
            case ST_SIGNAL:
                dl->AddTriangleFilled(c + ImVec2(0, -r * 1.2f), c + ImVec2(r * 1.1f, r * 0.8f), c + ImVec2(-r * 1.1f, r * 0.8f), rgb(0x2F6B3A));
                break;
            default: {
                ImVec2 pts[7];
                uint32_t h = hsh(seed + 41, (uint32_t)s.id);
                for (int k = 0; k < 7; k++) {
                    float an = k / 7.f * 6.2831853f;
                    float rr = W * (0.022f + frac(hsh(h, (uint32_t)k)) * 0.018f);
                    pts[k] = c + ImVec2(std::cos(an) * rr, std::sin(an) * rr * 0.85f);
                }
                for (int k = 0; k < 7; k++) {
                    ImVec2 p0 = pts[k], p1 = pts[(k + 1) % 7], d = p1 - p0;
                    float l = std::sqrt(d.x * d.x + d.y * d.y);
                    for (float s2 = 0; s2 < l; s2 += 7 * S) dl->AddLine(p0 + d * (s2 / l), p0 + d * (std::min(l, s2 + 3.5f * S) / l), rgb(C_VIOLET, sel ? 1.f : 0.65f), (sel ? 2.4f : 1.6f) * S);
                }
                dl->AddCircleFilled(c, 3 * S, rgb(C_VIOLET));
            }
        }
        if (sel) pencilRing(dl, c, 14 * S, 13 * S, rgb(C_PENCIL_BLUE), 2 * S, (uint32_t)s.id);
    }
    // today's plan, pencilled in (not in the replay of a day gone)
    for (int bl = 0; bl < 3 && !mapReplay; bl++) {
        Order o = sim.order(g.day, bl);
        Site* s = sim.site(o.site);
        ImVec2 to;
        if (o.type == O_SDR && sim.site(o.route)) to = sitePos(*sim.site(o.route));
        else if (s && Sim::isOp(o.type)) to = sitePos(*s);
        else if (o.type == O_SCOUT) to = P(t.at[o.district].x, t.at[o.district].y);
        else continue;
        ImVec2 from = emb, mid = (from + to) * 0.5f + ImVec2((to.y - from.y) * 0.15f, (from.x - to.x) * 0.15f);
        // the pencil line: solid for the car, dash-and-dot for a taxi, dashed on foot
        const int N = 40;
        ImVec2 prev = from;
        for (int k = 1; k <= N; k++) {
            float u = k / (float)N;
            ImVec2 q = from * ((1 - u) * (1 - u)) + mid * (2 * u * (1 - u)) + to * (u * u);
            bool draw = o.travel == 1 || (o.travel == 2 ? (k % 4 != 0) : (k % 2 == 0));
            if (draw) dl->AddLine(prev, q, rgb(C_PENCIL_BLUE, 0.85f), (o.travel == 1 ? 2.4f : 1.8f) * S);
            prev = q;
        }
        ImVec2 lab = (from + mid * 2 + to) * 0.25f;
        dl->AddCircleFilled(lab, 9 * S, rgb(C_MAP));
        dl->AddCircle(lab, 9 * S, rgb(C_PENCIL_BLUE), 0, 1.5f * S);
        std::string n = fstr("%d", bl + 1);
        ImVec2 ts = F.hand->CalcTextSizeA(F.hand->FontSize * 0.8f, FLT_MAX, 0, n.c_str());
        dl->AddText(F.hand, F.hand->FontSize * 0.8f, lab - ts * 0.5f, rgb(C_PENCIL_BLUE), n.c_str());
    }
    // ---- real time: the grid, where you are, and where you are going
    ImVec2 mouse = ImGui::GetIO().MousePos;
    int hx = -1, hy = -1;
    if (g.realtime && !mapReplay) {
        int64_t nm = nowGameMin();
        float cw = W / Sim::GRID_W, ch = H / Sim::GRID_H;
        for (int i = 1; i < Sim::GRID_W; i++) dl->AddLine(P((float)i / Sim::GRID_W, 0), P((float)i / Sim::GRID_W, 1), rgb(C_INK, 0.14f), 1);
        for (int j = 1; j < Sim::GRID_H; j++) dl->AddLine(P(0, (float)j / Sim::GRID_H), P(1, (float)j / Sim::GRID_H), rgb(C_INK, 0.14f), 1);
        if (mouse.x >= a.x && mouse.x < b.x && mouse.y >= a.y && mouse.y < b.y && ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)) {
            hx = std::max(0, std::min(Sim::GRID_W - 1, (int)((mouse.x - a.x) / cw)));
            hy = std::max(0, std::min(Sim::GRID_H - 1, (int)((mouse.y - a.y) / ch)));
            ImVec2 c0(a.x + hx * cw, a.y + hy * ch);
            dl->AddRect(c0, c0 + ImVec2(cw, ch), rgb(C_PENCIL_BLUE, 0.8f), 0, 0, 1.5f * S);
        }
        if (selCellX >= 0) {
            ImVec2 c0(a.x + selCellX * cw, a.y + selCellY * ch);
            dl->AddRectFilled(c0, c0 + ImVec2(cw, ch), rgb(C_PENCIL_BLUE, 0.15f));
            dl->AddRect(c0, c0 + ImVec2(cw, ch), rgb(C_PENCIL_BLUE), 0, 0, 2 * S);
        }
        Pt me = sim.positionAt(nm);
        ImVec2 mp = P(me.x, me.y);
        if (g.goX >= 0) {                     // the journey, in pencil, with the time of arrival
            ImVec2 to = P((g.goX + 0.5f) / Sim::GRID_W, (g.goY + 0.5f) / Sim::GRID_H);
            ImVec2 d = to - mp;
            float l = std::sqrt(d.x * d.x + d.y * d.y);
            for (float s2 = 0; s2 < l; s2 += 8 * S) dl->AddLine(mp + d * (s2 / l), mp + d * (std::min(l, s2 + 4 * S) / l), rgb(C_PENCIL_RED), 2 * S);
            int arr = (int)(g.goEnd % 1440);
            pencil(dl, to + ImVec2(8 * S, -18 * S), fstr("%02d:%02d", arr / 60, arr % 60), rgb(C_PENCIL_RED), -4, F.hand);
        }
        // the other players of a shared world: your own side always; anybody else only on your square or the next one
        if (online()) {
            for (auto& p : on.who) {
                if (p.size() < 13 || p[0] == on.user || atoi(p[5].c_str()) != g.theatre) continue;
                int px = atoi(p[7].c_str()), py = atoi(p[8].c_str());
                if (px < 0 || py < 0) continue;
                int fac = atoi(p[1].c_str());
                bool friendSide = fac == on.faction, near = std::abs(px - g.posX) <= 1 && std::abs(py - g.posY) <= 1, colleague = !on.corp.empty() && p[3] == on.corp;
                if (!friendSide && !near && !colleague) continue;
                ImVec2 op = P((px + 0.5f) / Sim::GRID_W, (py + 0.5f) / Sim::GRID_H) + ImVec2(5 * S, 5 * S);
                ImU32 col = fac == 0 ? rgb(0x8C1E1E) : fac == 1 ? rgb(0x2F6B3A) : fac == 2 ? rgb(0x2D4C8A) : rgb(0x6B4A8C);
                bool live = p[4] == "1";
                dl->AddCircleFilled(op + ImVec2(1, 1.5f), 6 * S, rgb(0, 0.3f));
                dl->AddCircleFilled(op, 6 * S, live ? col : rgb(0x9A8F7A));
                dl->AddCircle(op, 6 * S, rgb(0xF4EEDA), 0, 1.5f * S);
                std::string label = friendSide || colleague ? p[0] : std::string("?");
                dl->AddText(F.uiSmall, F.uiSmall->FontSize, op + ImVec2(8 * S, -7 * S), live ? col : rgb(0x7A705E), label.c_str());
            }
        }
        // you: a red disc with a white edge, pulsing gently while you move
        float pulse = g.goX >= 0 ? 1.f + 0.15f * std::sin((float)ImGui::GetTime() * 5) : 1.f;
        dl->AddCircleFilled(mp + ImVec2(1, 2), 8 * S * pulse, rgb(0, 0.35f));
        dl->AddCircleFilled(mp, 8 * S * pulse, rgb(0xB3171B));
        dl->AddCircle(mp, 8 * S * pulse, rgb(0xFFFFFF), 0, 2 * S);
        dl->AddText(F.uiBold, F.uiBold->FontSize * 0.85f, mp + ImVec2(11 * S, -8 * S), rgb(0x5A0E0E), "you");
    }
    // cartouche, north arrow, the restriction stamp
    ImVec2 ca = P(0, 1) + ImVec2(14 * S, -96 * S), cb = ca + ImVec2(250 * S, 82 * S);
    dl->AddRectFilled(ca, cb, rgb(0xF4EEDA));
    dl->AddRect(ca, cb, rgb(C_INK), 0, 0, 1.5f * S);
    dl->AddRect(ca + ImVec2(3 * S, 3 * S), cb - ImVec2(3 * S, 3 * S), rgb(C_INK), 0, 0, 0.8f);
    dl->AddText(F.stampBig, F.stampBig->FontSize * 0.75f, ca + ImVec2(12 * S, 6 * S), rgb(C_INK), t.cityRu);
    dl->AddText(F.tiny, F.tiny->FontSize, ca + ImVec2(12 * S, 6 * S + F.stampBig->FontSize * 0.78f), rgb(C_INK_FADED), (std::string("СХЕМА ГОРОДА: plan of ") + t.city).c_str());
    float sy = cb.y - 16 * S;
    for (int k = 0; k < 5; k++) {
        ImVec2 s0 = ImVec2(ca.x + 12 * S + k * 30 * S, sy);
        if (k % 2 == 0) dl->AddRectFilled(s0, s0 + ImVec2(30 * S, 5 * S), rgb(C_INK));
        dl->AddRect(s0, s0 + ImVec2(30 * S, 5 * S), rgb(C_INK));
    }
    dl->AddText(F.tiny, F.tiny->FontSize * 0.9f, ImVec2(ca.x + 170 * S, sy - 5 * S), rgb(C_INK), "1 : 25 000");
    ImVec2 na = P(1, 0) + ImVec2(-34 * S, 58 * S);
    dl->AddTriangleFilled(na + ImVec2(0, -18 * S), na + ImVec2(7 * S, 10 * S), na + ImVec2(0, 4 * S), rgb(C_INK));
    dl->AddTriangle(na + ImVec2(0, -18 * S), na + ImVec2(-7 * S, 10 * S), na + ImVec2(0, 4 * S), rgb(C_INK), 1);
    dl->AddText(F.stamp, F.stamp->FontSize * 0.8f, na + ImVec2(-5 * S, -36 * S), rgb(C_INK), "С");
    stamp(dl, P(0, 0) + ImVec2(150 * S, 34 * S), "ДЛЯ СЛУЖЕБНОГО ПОЛЬЗОВАНИЯ", rgb(C_RED, 0.75f), -4, F.stamp, 18 * S, 0);
    // the weather over the plan: snow lying and falling, rain (the monsoon in Delhi), fog
    if (!sim.training() && !cfg.plain) {
        float tm = (float)ImGui::GetTime();
        int mon = dateOf(g.day).m;
        bool monsoon = g.theatre == TH_DELHI && mon >= 6 && mon <= 9;
        uint32_t h = 2166136261u;
        auto rnd01 = [&h]() { h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15; return (h & 0xFFFF) / 65535.f; };
        if (g.wx == WX_SNOW || (g.temp <= -2 && mon != 0 && (mon <= 3 || mon == 12))) {
            dl->AddRectFilled(a, b, IM_COL32(170, 190, 215, g.wx == WX_SNOW ? 70 : 45));          // the cold light of snow
            for (int i = 0; i < 900; i++) {                                                         // snow lying in drifts
                float u = rnd01(), v = rnd01();
                dl->AddCircleFilled(P(u, v), (2.5f + rnd01() * 5.f) * S, IM_COL32(255, 255, 255, 85));
            }
        }
        if (g.wx == WX_SNOW)
            for (int i = 0; i < 260; i++) {
                float u = rnd01(), sp = 0.03f + rnd01() * 0.04f, ph = rnd01();
                float v = std::fmod(ph + tm * sp, 1.f);
                float x = u + std::sin(tm * 0.8f + i) * 0.006f;
                float r = (1.6f + rnd01() * 2.2f) * S;
                dl->AddCircleFilled(P(x, v), r + 1.f * S, IM_COL32(120, 135, 155, 90));     // a grey edge, so a flake shows on white paper
                dl->AddCircleFilled(P(x, v), r, IM_COL32(255, 255, 255, 240));
            }
        if (g.wx == WX_RAIN || monsoon) {
            bool heavy = monsoon;
            if (heavy) dl->AddRectFilled(a, b, IM_COL32(60, 90, 110, 34));
            int n = heavy ? 260 : 120;
            for (int i = 0; i < n; i++) {
                float u = rnd01(), sp = 0.35f + rnd01() * 0.3f, ph = rnd01();
                float v = std::fmod(ph + tm * sp, 1.1f) - 0.05f;
                ImVec2 p0 = P(u, v), p1 = p0 + ImVec2(-4 * S, (heavy ? 18 : 12) * S);
                dl->AddLine(p0, p1, IM_COL32(70, 90, 120, heavy ? 120 : 85), 1.f * S);
            }
            if (heavy) dl->AddText(F.uiBold, F.uiBold->FontSize, ImVec2(a.x + 16 * S, b.y - 30 * S), IM_COL32(40, 60, 80, 220), "MONSOON: the streets flood by afternoon");
        }
        if (g.wx == WX_FOG)
            for (int k = 0; k < 5; k++) {
                float y0 = std::fmod(k * 0.23f + tm * 0.004f, 1.f);
                dl->AddRectFilledMultiColor(P(0, y0), P(1, std::min(1.f, y0 + 0.25f)), IM_COL32(235, 235, 230, 0), IM_COL32(235, 235, 230, 0), IM_COL32(235, 235, 230, 90), IM_COL32(235, 235, 230, 90));
            }
    }
    dl->PopClipRect();
    if (mapReplay) return;
    // clicking: the nearest site, else the nearest district
    ImGui::SetCursorScreenPos(a);
    uiInvisibleButton("map", b - a);
    uiRec("map");
    if (ImGui::IsItemHovered()) {
        ImVec2 m = ImGui::GetIO().MousePos;
        const Site* best = nullptr;
        float bd = 12 * S * 12 * S;
        for (auto& s : g.sites) {
            if (s.retired) continue;
            ImVec2 d = sitePos(s) - m;
            float dd = d.x * d.x + d.y * d.y;
            if (dd < bd) { bd = dd; best = &s; }
        }
        int bestD = -1;
        float dd2 = W * 0.09f * W * 0.09f;
        for (int i = 0; i < 8; i++) {
            ImVec2 d = P(t.at[i].x, t.at[i].y) - m;
            float dd = d.x * d.x + d.y * d.y;
            if (dd < dd2) { dd2 = dd; bestD = i; }
        }
        std::string travel;
        if (g.realtime && hx >= 0) {
            int fx = g.goX >= 0 ? g.goX : g.posX, fy = g.goX >= 0 ? g.goY : g.posY;
            static const char* const HOW[] = {"On foot", "Embassy car", "Taxi"};
            int mins = sim.travelMinutes(fx, fy, hx, hy, mapMode);
            travel = fstr("\n\n%s: %d min game time (%d min %02d s real)\nDouble-click to go there; click to choose it.", HOW[mapMode], mins, mins * 60 / sim.rtSpeed() / 60, mins * 60 / sim.rtSpeed() % 60)
                     + std::string("\nDistrict: ") + t.district[sim.cellDistrict(hx, hy)];
        }
        if (best) ImGui::SetTooltip("%s\n%s%s", best->flat ? "Safe flat" : SITETYPE_LABEL[best->type], best->name.c_str(), travel.c_str());
        else if (bestD >= 0) ImGui::SetTooltip("%s%s", t.district[bestD], travel.c_str());
        else if (!travel.empty()) ImGui::SetTooltip("%s", travel.substr(2).c_str());
        if (g.realtime && hx >= 0 && ImGui::IsItemClicked()) { selCellX = hx; selCellY = hy; }
        if (g.realtime && hx >= 0 && ImGui::IsMouseDoubleClicked(0)) { std::string e = sim.moveTo(hx, hy, mapMode, nowGameMin()); if (!e.empty()) note = e; }
        if (ImGui::IsItemClicked()) {
            if (best) { selSite = best->id; selDistrict = best->district; }
            else if (bestD >= 0) { selDistrict = bestD; selSite = -1; }
            else { selDistrict = -1; selSite = -1; }
        }
    }
}

void App::tabMap() {
    GameState& g = sim.g;
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float mapW = std::floor(std::min(avail.x * 0.70f, avail.y * 1.45f));
    ImVec2 a = ImGui::GetCursorScreenPos();
    {   // the plan, laid in a frame of its own
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 fb = a + ImVec2(mapW, avail.y);
        skin::frame(dl, a, fb, S);
        std::string hint = std::string(sim.T().city) + ": for official use only";
        float bh = skin::titleBar(dl, a, mapW, S, "City plan", hint.c_str());
        drawMap(a + ImVec2(10 * S, bh + 8 * S), fb - ImVec2(10 * S, 10 * S));
    }
    ImGui::SetCursorScreenPos(a + ImVec2(mapW + 16 * S, 0));
    if (docPanel("mapNotes", ImVec2(avail.x - mapW - 16 * S, avail.y), C_CARD, 14, g.realtime ? "Where you are" : "About the map", nullptr)) {
        if (g.realtime) whereYouAre();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        // legend
        ImVec2 p = ImGui::GetCursorScreenPos();
        float lh = 22 * S;
        const char* L[] = {"meeting site", "safe flat", "dead drop", "signal site", "detection route", "the Embassy", "your plan for today", "named by Zenit this morning"};
        for (int i = 0; i < 8; i++) {
            ImVec2 c = p + ImVec2(10 * S, i * lh + 10 * S);
            int k = i == 0 ? 0 : i == 1 ? -1 : i - 1;
            if (k < 0) {
                float r = 5.5f * S;
                ImVec2 h[5] = {c + ImVec2(-r, r), c + ImVec2(r, r), c + ImVec2(r, -r * 0.2f), c + ImVec2(0, -r * 1.25f), c + ImVec2(-r, -r * 0.2f)};
                dl->AddConvexPolyFilled(h, 5, rgb(0x7A2E14));
                dl->AddRectFilled(c + ImVec2(-r * 0.25f, r * 0.15f), c + ImVec2(r * 0.25f, r), rgb(0xFFFFFF, 0.9f));
            }
            switch (k) {
                case -1: break;
                case 0: dl->AddCircleFilled(c, 5.5f * S, rgb(0xB3261E)); dl->AddCircleFilled(c, 2.2f * S, rgb(0xFFFFFF)); break;
                case 1: dl->AddRectFilled(c - ImVec2(5 * S, 5 * S), c + ImVec2(5 * S, 5 * S), rgb(0x2D4C8A)); break;
                case 2: dl->AddTriangleFilled(c + ImVec2(0, -6 * S), c + ImVec2(6 * S, 4 * S), c + ImVec2(-6 * S, 4 * S), rgb(0x2F6B3A)); break;
                case 3: dl->AddCircle(c, 6 * S, rgb(C_VIOLET), 12, 1.6f * S); break;
                case 4: star(dl, c, 7 * S, rgb(C_RED)); break;
                case 5: dl->AddLine(c - ImVec2(8 * S, 0), c + ImVec2(8 * S, 0), rgb(C_PENCIL_BLUE), 2 * S); break;
                default: pencilRing(dl, c, 8 * S, 6 * S, rgb(C_PENCIL_RED), 1.6f * S, 3); break;
            }
            dl->AddText(F.small, F.small->FontSize, c + ImVec2(18 * S, -F.small->FontSize / 2), rgb(C_INK), L[i]);
        }
        ImGui::Dummy(ImVec2(10, 8 * lh + 10 * S));
        ImVec2 r0 = ImGui::GetCursorScreenPos();
        dl->AddLine(r0, r0 + ImVec2(ImGui::GetContentRegionAvail().x, 0), rgb(C_RULE), 1);
        ImGui::Dummy(ImVec2(10, 6 * S));
        Site* s = sim.site(selSite);
        if (s) {
            sitePlanButtons(*s);
            float pw = std::min(ImGui::GetContentRegionAvail().x - 20 * S, 300 * S);
            ImVec2 pp = ImGui::GetCursorScreenPos() + ImVec2(8 * S, 18 * S);
            photo(dl, sitePhoto(*s), pp, ImVec2(pw, pw * 0.75f), 1.2f, S, true);
            ImGui::Dummy(ImVec2(pw, pw * 0.75f + 34 * S));
            uiTyped(sim.siteReport(*s), rgb(C_INK), F.small, [](const std::string& l, ImU32& c, ImFont*&) { if (has(l, "OVER-USED") || has(l, "danger")) c = rgb(C_RED); }, (uint32_t)s->id);
        } else if (selDistrict >= 0) {
            uiTyped(sim.districtText(selDistrict), rgb(C_INK), F.small, [](const std::string& l, ImU32&, ImFont*& f) { if (heading(l)) f = F.bold; }, 4);
            ImGui::Spacing();
            ImGui::PushFont(F.ui);
            for (auto& x : g.sites) {
                if (x.retired || x.district != selDistrict) continue;
                ImGui::PushID(x.id);
                if (uiSelectable((std::string(x.flat ? "Safe flat" : SITETYPE_LABEL[x.type]) + ": " + x.name).c_str(), false)) selSite = x.id;
                ImGui::PopID();
            }
            ImGui::PopFont();
        } else
            uiTyped("Click a district for what you know of it, or a mark for the site.\n\n"
                    "The plan is drawn from memory and from the Embassy's own street plans: the places of your sites are where you know them to be. "
                    "New sites are found with the order 'Scout district'.", rgb(C_INK_FADED), F.small, nullptr, 5);
    }
    docEnd();
}

// ============================================================================ SITES & ROUTES
void App::tabSites() {
    GameState& g = sim.g;
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float leftW = std::floor(avail.x * 0.62f);
    if (docPanel("sitesDoc", ImVec2(leftW, avail.y), C_CARD, 12, "Sites and routes", nullptr)) {
        ImGui::PushFont(F.ui);
        if (ImGui::BeginTable("sites", 8, TBL, ImVec2(0, ImGui::GetContentRegionAvail().y - lineH() * 2.3f))) {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn("Site", 0, 5);
            ImGui::TableSetupColumn("Type", 0, 1.5f);
            ImGui::TableSetupColumn("District", 0, 1.5f);
            ImGui::TableSetupColumn("Cover", 0, 1.1f);
            ImGui::TableSetupColumn("View / quality", 0, 1.3f);
            ImGui::TableSetupColumn("Cased", 0, 0.7f);
            ImGui::TableSetupColumn("Uses", 0, 0.6f);
            ImGui::TableSetupColumn("Last used", 0, 1.1f);
            uiHeaders({"", "Meeting site, dead drop, signal site, detection route or safe flat.", "",
                       "Natural cover: how ordinary it looks for you to be there.\nHigh = you, and anything hidden there, attract little notice.\nLow = a package left there is more likely to be found.",
                       "View: how well you can see people arriving or waiting, so you spot surveillance before you act.\nFor a route: how well it shows up anyone following you.",
                       "How many times you have examined it (0 to 3). Estimates are rough after one visit, close after three.",
                       "How many times it has been used. Heavy use creates a pattern the other side can notice.", ""});
            for (int type = 0; type < N_SITETYPE; type++)
                for (auto& s : g.sites) {
                    if (s.type != type || (s.retired && !showRetired)) continue;
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::PushID(s.id);
                    ImGui::PushStyleColor(ImGuiCol_Text, s.retired ? rgb4(C_INK_FADED) : (s.exposure > 55 ? rgb4(C_RED) : rgb4(C_INK)));
                    if (uiSelectable(s.name.c_str(), selSite == s.id, ImGuiSelectableFlags_SpanAllColumns)) selSite = s.id;
                    ImGui::PopStyleColor();
                    uiRec("site:" + s.name);
                    ImGui::PopID();
                    cell(s.flat ? "Safe flat" : SITETYPE_LABEL[s.type]);
                    cell(sim.T().district[s.district]);
                    cell(s.type == ST_ROUTE ? std::string("-") : word(s.estCover, W_LEVEL, 5));
                    cell(word(s.estSight, W_LEVEL, 5));
                    cell(fstr("%d/3", s.casing));
                    cell(fstr("%d", s.uses));
                    cell(s.lastUsed < 0 ? std::string("-") : fmtShort(s.lastUsed));
                }
            ImGui::EndTable();
        }
        ImGui::PopFont();
        if (uiBtn("Strike site off the list")) {
            Site* s = sim.site(selSite);
            if (!s) note = "Select a site first.";
            else {
                std::string used;
                for (auto& q : g.persons)
                    if (q.stage == AGENT && (std::find(q.meetSites.begin(), q.meetSites.end(), s->id) != q.meetSites.end() || q.dropSite == s->id || q.signalSite == s->id))
                        used = gx(&q, q.label() + " still has this site in his communications plan. Brief him on a new plan first.");
                if (!used.empty()) note = used;
                else {
                    int id = s->id;
                    confirmText = "Strike off " + s->name + "? It will not be offered again.";
                    confirmAction = [this, id]() { if (Site* x = sim.site(id)) sim.retireSite(*x); };
                }
            }
        }
        ImGui::SameLine();
        uiCheck("Show struck-off sites", &showRetired);
        ImGui::SameLine();
        ImGui::TextDisabled("  New sites are found with 'Scout district'.");
    }
    docEnd();
    ImGui::SameLine(0, 16 * S);
    if (docPanel("siteCard", ImVec2(0, avail.y), C_PAPER, 16, "Site card")) {
        Site* s = sim.site(selSite);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        if (!s) {
            docTitle("КАРТОЧКА МЕСТА", "Site card");
            uiTyped("Select a site in the register.\n\nEach site has a card: what your casing found, how often it has been used, and who besides you knows it.\n\n"
                    "The Map shows where they all are.", rgb(C_INK_FADED), F.small, nullptr, 9);
        } else {
            static const char* RU_T[] = {"МЕСТО ВСТРЕЧ", "ТАЙНИК", "МЕСТО СИГНАЛА", "ПРОВЕРОЧНЫЙ МАРШРУТ"};
            if (s->flat) docTitle("КОНСПИРАТИВНАЯ КВАРТИРА", "Safe flat");
            else docTitle(RU_T[s->type], SITETYPE_LABEL[s->type]);
            sitePlanButtons(*s);
            float pw = std::min(ImGui::GetContentRegionAvail().x - 30 * S, 380 * S);
            ImVec2 pp = ImGui::GetCursorScreenPos() + ImVec2(10 * S, 22 * S);
            photo(dl, sitePhoto(*s), pp, ImVec2(pw, pw * 0.75f), -1.2f, S, true);
            pencil(dl, pp + ImVec2(pw * 0.55f, pw * 0.75f + 12 * S), fmtShort(std::max(g.postStart, s->lastUsed)), rgb(C_PENCIL_BLUE, 0.8f), -3, F.hand, 15 * S);
            if (s->exposure > 55) stamp(dl, pp + ImVec2(pw * 0.75f, 20 * S), "ИСПОЛЬЗОВАН", rgb(C_RED, 0.8f), 9, F.stamp, 20 * S, 1, "OVER-USED");
            ImGui::Dummy(ImVec2(pw, pw * 0.75f + 44 * S));
            uiTyped(sim.siteReport(*s), rgb(C_INK), F.small, [](const std::string& l, ImU32& c, ImFont*&) { if (has(l, "OVER-USED") || has(l, "DANGER")) c = rgb(C_RED); }, (uint32_t)s->id);
        }
    }
    docEnd();
}

// ============================================================================ MATERIAL & STORES
/** The safe, with what is in it. */
static void drawSafe(ImDrawList* dl, ImVec2 a, ImVec2 b, float S, const GameState& g, const Theatre& t, int passports) {
    // the box
    dl->AddRectFilled(a + ImVec2(4 * S, 6 * S), b + ImVec2(6 * S, 8 * S), rgb(0, 0.35f), 6 * S);
    dl->AddRectFilled(a, b, rgb(0x3E4743), 6 * S);
    dl->AddRectFilled(a + ImVec2(12 * S, 12 * S), b - ImVec2(12 * S, 12 * S), rgb(0x262C29));
    dl->AddRectFilledMultiColor(a + ImVec2(12 * S, 12 * S), ImVec2(b.x - 12 * S, a.y + 40 * S), rgb(0, 0.35f), rgb(0, 0.35f), rgb(0, 0), rgb(0, 0));
    dl->AddRect(a, b, rgb(0x5C6862), 6 * S, 0, 2 * S);
    for (int i = 0; i < 4; i++) dl->AddCircleFilled(ImVec2(a.x + 6 * S, a.y + (30 + i * ((b.y - a.y - 60 * S) / 3 / S)) * S), 2.5f * S, rgb(0x8A948E));
    float mid = (a.y + b.y) / 2;
    dl->AddRectFilled(ImVec2(a.x + 12 * S, mid - 2 * S), ImVec2(b.x - 12 * S, mid + 4 * S), rgb(0x56605B));
    auto label = [&](ImVec2 p, const std::string& s) { dl->AddText(F.tiny, F.tiny->FontSize, p, rgb(0xE6E0D0, 0.85f), s.c_str()); };
    // top shelf: money, film, cameras
    float x = a.x + 30 * S, y = mid - 30 * S;
    int bundles = std::min(4, std::max(g.funds > 0 ? 1 : 0, g.funds / std::max(1, (int)std::lround(60 * t.price))));
    for (int i = 0; i < bundles; i++) cash(dl, ImVec2(x + 30 * S, y - i * 7 * S), 50 * S, curSym(t.currency));
    label(ImVec2(x, mid - 16 * S), fstr("%d %s", g.funds, t.currency));
    x += 100 * S;
    int films = std::min(g.film, 10);
    for (int i = 0; i < films; i++) filmCassette(dl, ImVec2(x + 16 * S + (i % 5) * 34 * S, y - 16 * S + (i / 5) * 20 * S), 22 * S, false);
    label(ImVec2(x, mid - 16 * S), fstr("film: %d", g.film));
    x += 190 * S;
    for (int i = 0; i < std::min(g.cameras, 3); i++) minox(dl, ImVec2(x + 26 * S, y - 16 * S + i * 13 * S), 32 * S);
    label(ImVec2(x, mid - 16 * S), fstr("Minox: %d", g.cameras));
    // bottom shelf: pads, containers, devices, a package, passports
    x = a.x + 30 * S; y = b.y - 40 * S;
    for (int i = 0; i < std::min(g.pads, 6); i++) padBook(dl, ImVec2(x + 18 * S + i * 5 * S, y - i * 3 * S), 40 * S);
    label(ImVec2(x, b.y - 28 * S), fstr("pads: %d", g.pads));
    x += 90 * S;
    for (int i = 0; i < std::min(g.containers, 6); i++) bolt(dl, ImVec2(x + 10 * S + i * 16 * S, y - 12 * S), 30 * S);
    label(ImVec2(x, b.y - 28 * S), fstr("containers: %d", g.containers));
    x += 120 * S;
    for (int i = 0; i < std::min(g.bugs, 3); i++) bug(dl, ImVec2(x + 16 * S + i * 30 * S, y - 6 * S), 36 * S);
    if (g.bugs > 0) label(ImVec2(x, b.y - 28 * S), fstr("devices: %d", g.bugs));
    x += 100 * S;
    if (g.lineNPkgs > 0) { parcel(dl, ImVec2(x + 22 * S, y - 8 * S), 40 * S); label(ImVec2(x, b.y - 28 * S), "Line N"); x += 70 * S; }
    for (int i = 0; i < passports && x < b.x - 40 * S; i++) {
        ImVec2 pa(x + i * 8 * S, y - 26 * S), pb = pa + ImVec2(24 * S, 34 * S);
        dl->AddRectFilled(pa, pb, rgb(0x1E3A5F), 2 * S);
        dl->AddRect(pa, pb, rgb(0xC9A227, 0.8f), 2 * S);
        dl->AddCircle(pa + ImVec2(12 * S, 14 * S), 6 * S, rgb(0xC9A227, 0.8f));
    }
    if (passports > 0) label(ImVec2(x, b.y - 28 * S), "passport");
}

void App::tabMaterial() {
    GameState& g = sim.g;
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float leftW = std::floor(avail.x * 0.50f);
    if (docPanel("matDoc", ImVec2(leftW, avail.y), C_CARD, 12, "Material received", nullptr)) {
        Roll* x = sim.roll(selRoll);
        float below = lineH() * 1.3f + (x ? 96 * S : 0);
        ImGui::PushFont(F.ui);
        if (ImGui::BeginTable("rolls", 7, TBL, ImVec2(0, ImGui::GetContentRegionAvail().y - below))) {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn("No.", 0, 0.6f);
            ImGui::TableSetupColumn("Source", 0, 1.3f);
            ImGui::TableSetupColumn("Kind", 0, 1.0f);
            ImGui::TableSetupColumn("Shot", 0, 1.1f);
            ImGui::TableSetupColumn("Where it is", 0, 2.6f);
            ImGui::TableSetupColumn("Since", 0, 1.1f);
            ImGui::TableSetupColumn("Centre's grade", 0, 2.6f);
            uiHeaders();
            for (int i = (int)g.rolls.size() - 1; i >= 0; i--) {
                Roll& r = g.rolls[i];
                if (r.state == R_AGENT || r.state == R_DROP) continue;          // you do not know what he is holding
                Person* p = sim.person(r.agentId);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::PushID(r.id);
                if (uiSelectable(fstr("%d", r.id).c_str(), selRoll == r.id, ImGuiSelectableFlags_SpanAllColumns)) selRoll = r.id;
                uiRec(fstr("roll:%d", r.id));
                ImGui::PopID();
                cell(p ? p->label() : std::string("?"));
                ImGui::TableNextColumn();
                ImVec2 ip = ImGui::GetCursorScreenPos() + ImVec2(9 * S, ImGui::GetTextLineHeight() / 2);
                ImDrawList* dl = ImGui::GetWindowDrawList();
                if (r.tech) tapeReel(dl, ip, 15 * S); else if (r.oral) typedSheet(dl, ip, 15 * S); else filmCassette(dl, ip, 13 * S, true);
                ImGui::Dummy(ImVec2(20 * S, ImGui::GetTextLineHeight()));
                ImGui::SameLine();
                ImGui::TextUnformatted(r.tech ? "tape" : r.oral ? "oral" : "film");
                cell(fmtShort(r.shotDay));
                cellCol(std::string(RSTATE[r.state]) + (r.cabled && r.state == R_READY ? " (summary queued)" : ""), r.state == R_LOST ? rgb(C_RED) : rgb(C_INK));
                cell(fmtShort(r.stateDay));
                cell(r.grade);
            }
            ImGui::EndTable();
        }
        ImGui::PopFont();
        if (x) {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            ImVec2 p = ImGui::GetCursorScreenPos() + ImVec2(0, 6 * S);
            float w = ImGui::GetContentRegionAvail().x;
            // the item itself, with a luggage label tied to it
            ImVec2 c = p + ImVec2(50 * S, 40 * S);
            pushInk(false);                                     // a paper label, on the dark register
            if (x->tech) tapeReel(dl, c, 64 * S); else if (x->oral) typedSheet(dl, c, 72 * S); else filmCassette(dl, c, 60 * S, true);
            ImVec2 ta = p + ImVec2(110 * S, 8 * S), tb = ImVec2(p.x + w - 4 * S, p.y + 82 * S);
            dl->AddLine(c + ImVec2(20 * S, -10 * S), ta + ImVec2(0, 14 * S), rgb(0xA08A60), 1.2f);
            sheet(dl, ta, tb, rgb(0xEADBB4), S, true);
            dl->AddCircle(ta + ImVec2(10 * S, 14 * S), 4 * S, rgb(0x8A7146), 0, 1.5f);
            Person* src = sim.person(x->agentId);
            std::string l1 = fstr("No. %d: ", x->id) + (src ? src->label() : std::string("?")) + ": " + fmtShort(x->shotDay);
            std::string l2 = x->state == R_GRADED ? "Graded: " + x->grade : std::string(RSTATE[x->state]);
            typeLine(dl, F.bold, F.bold->FontSize, ta + ImVec2(22 * S, 10 * S), rgb(C_INK), l1.c_str(), l1.c_str() + l1.size(), 3);
            dl->PushClipRect(ta, tb, true);
            typeLine(dl, F.small, F.small->FontSize, ta + ImVec2(22 * S, 34 * S), x->state == R_LOST ? rgb(C_RED) : rgb(C_INK), l2.c_str(), l2.c_str() + l2.size(), 4);
            dl->PopClipRect();
            popInk();
            ImGui::Dummy(ImVec2(w, 92 * S));
        }
        if (x && sim.canWriteUp(*x)) {
            if (uiPrimary("Write it up...")) { wRoll = x->id; wSrc = 1; wRel = 5; wCred = 5; wLead = x->sector; wFull = true; openWrite = true; }
            ImGui::SameLine();
        }
        if (uiBtn("Cable a summary of the selected item to Centre")) note = x ? sim.cableSummary(*x) : std::string("Select an item of material first.");
        if (x && sim.canDarkroom(*x)) {
            ImGui::SameLine();
            if (uiBtn("Develop it yourself...")) { darkRoll = x->id; openDark = true; }
            uiRec("roll:darkroom");
            if (ImGui::IsItemHovered() && cfg.tooltips) ImGui::SetTooltip("In the station's darkroom tonight, instead of waiting for the technical officer. Take the print out at the right moment: a good hand sharpens the material, a bad one fogs it.");
        }
        if (x && x->wSrc >= 0 && !x->wComment.empty()) { ImGui::PushTextWrapPos(0); ImGui::TextColored(rgb4(C_INK_FADED), "Centre on your report: %s", x->wComment.c_str()); ImGui::PopTextWrapPos(); }
        else if (x && x->wSrc >= 0) ImGui::TextColored(rgb4(C_INK_FADED), "%s", ("Written up: source " + std::string(Sim::REL_LABEL[x->wRel]) + ", information " + Sim::CRED_LABEL[x->wCred] + ".").c_str());
    }
    docEnd();
    ImGui::SameLine(0, 16 * S);
    ImGui::BeginGroup();
    float rw = ImGui::GetContentRegionAvail().x;
    ImVec2 sa = ImGui::GetCursorScreenPos();
    int passports = 0;
    for (auto& p : g.persons) if (p.exfil == 2) passports++;
    float safeH = 262 * S;
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        skin::frame(dl, sa, sa + ImVec2(rw, safeH), S);
        float bh = skin::titleBar(dl, sa, rw, S, "Safe No. 3", "what is in it tonight");
        ImVec2 ia = sa + ImVec2(14 * S, bh + 12 * S), ib = sa + ImVec2(rw - 16 * S, safeH - 16 * S);
        // in period-photograph style the safe's contents are photographs of the real things, each with its count
        struct Item { const char* word; std::string label; int n; };
        std::vector<Item> items;
        if (art::style == art::STYLE_PHOTO) {
            const Theatre& t = sim.T();
            items = {{"money", fstr("%d %s", g.funds, t.currency), g.funds}, {"film", fstr("film: %d", g.film), g.film}, {"minox", fstr("Minox: %d", g.cameras), g.cameras},
                     {"one-time pad", fstr("pads: %d", g.pads), g.pads}, {"container", fstr("containers: %d", g.containers), g.containers}};
            if (passports > 0) items.push_back({"passport", fstr("passports: %d", passports), passports});
            for (auto it = items.begin(); it != items.end();) it = itemPhoto(it->word, 1) ? it + 1 : items.erase(it);
        }
        if (items.size() >= 3) {
            dl->AddRectFilled(ia, ib, rgb(0x262C29), 6 * S);
            dl->AddRect(ia, ib, rgb(0x5C6862), 6 * S, 0, 2 * S);
            float n = (float)items.size(), gap = 10 * S, pw = std::min(150 * S, ((ib.x - ia.x) - gap * (n + 1)) / n), ph = pw * 0.72f;
            float y = ia.y + ((ib.y - ia.y) - ph - F.small->FontSize - 8 * S) / 2;
            for (size_t i = 0; i < items.size(); i++) {
                ImVec2 pp(ia.x + gap + i * (pw + gap), y);
                ImTextureID tex = itemPhoto(items[i].word, (uint32_t)(g.seed + i));
                photo(dl, tex, pp, ImVec2(pw, ph), (i % 2 ? 1.5f : -1.5f), S, true);
                if (items[i].n <= 0) dl->AddRectFilled(pp, pp + ImVec2(pw, ph), rgb(0x262C29, 0.6f));     // none in the safe: the print is greyed
                dl->AddText(F.small, F.small->FontSize, ImVec2(pp.x, pp.y + ph + 6 * S), rgb(0xE6E0D0, items[i].n > 0 ? 0.9f : 0.45f), items[i].label.c_str());
            }
        } else drawSafe(dl, ia, ib, S, g, sim.T(), passports);
    }
    ImGui::Dummy(ImVec2(rw, safeH + 12 * S));
    float reqH = lineH() * 3.2f;
    if (docPanel("stores", ImVec2(rw, ImGui::GetContentRegionAvail().y - reqH), C_TELETYPE, 14, "Your safe and the stores")) {
        uiTyped(sim.storesText(), rgb(C_INK), F.small, [](const std::string& l, ImU32& c, ImFont*& f) {
            if (heading(l) && l.find("....") == std::string::npos) f = F.bold;
            if (has(l, "NONE") || has(l, "in arrears") || has(l, "SEALED")) c = rgb(C_RED);
        }, 17);
    }
    docEnd();
    ImGui::Dummy(ImVec2(1, 4 * S));
    Flow fl;
    if (fl.btn("Requisition film (5)")) note = sim.requestFilm();
    if (fl.btn("Requisition camera")) note = sim.requestCamera();
    if (fl.btn("Order containers (3)")) note = sim.requestContainers();
    if (fl.btn("Draw one-time pads")) note = sim.requestPads();
    if (!sim.training()) {
        if (fl.btn("Ask Centre for supplementary funds")) note = sim.requestFunds();
        if (fl.btn("Order a listening device")) note = sim.requestBug();
        if (fl.btn("Rent a safe flat...")) { flatDistrict = -1; openFlat = true; }
        if (fl.btn("Pass off the newspapers as a source...")) {
            confirmText = "Write up three days of newspapers as the considered view of one of your contacts, and send it?\n\nIt counts towards the plan like any other report, and half the station does it. "
                          "Centre subscribes to the same newspapers: the more often you do it, the likelier somebody there notices, and then it is on your file and in your attestation.";
            confirmAction = [this]() { note = sim.padReport(); };
        }
    }
    ImGui::EndGroup();
}

// ============================================================================ CENTRE
static std::string fromRu(const std::string& from) {
    static const std::pair<const char*, const char*> M[] = {
        {"Centre", "ЦЕНТР"}, {"Rezident", "РЕЗИДЕНТ"}, {"Line KR", "ЛИНИЯ «КР»"}, {"Instructor", "РУКОВОДИТЕЛЬ ЗАНЯТИЙ"}, {"Technical officer", "ОПЕРАТИВНО-ТЕХНИЧЕСКАЯ ГРУППА"},
        {"Cipher clerk", "ШИФРОВАЛЬНАЯ ГРУППА"}, {"Directorate K", "УПРАВЛЕНИЕ «К»"}, {"Embassy bulletin", "БЮЛЛЕТЕНЬ ПОСОЛЬСТВА"}, {"Duty officer", "ДЕЖУРНЫЙ"},
        {"Rezidentura duty officer", "ДЕЖУРНЫЙ РЕЗИДЕНТУРЫ"}, {"Head of the Representation", "РУКОВОДИТЕЛЬ ПРЕДСТАВИТЕЛЬСТВА"},
        {"Support officer", "ГРУППА ОБЕСПЕЧЕНИЯ"}, {"Ambassador's office", "КАНЦЕЛЯРИЯ ПОСЛА"}, {"Head of the Fourth Department", "НАЧАЛЬНИК 4-ГО ОТДЕЛА"}};
    for (auto& m : M) if (from == m.first) return m.second;
    return "РЕЗИДЕНТУРА";
}

void App::cableView(const Cable& c, int index) {
    GameState& g = sim.g;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 o = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    ImU32 ink = rgb(C_INK), faded = rgb(C_INK_FADED);
    float hs = 14 * S;
    bool councilOfMinisters = c.day < dayOf(1978, 7, 5);
    hammerSickle(dl, o + ImVec2(15 * S, 15 * S), 30 * S, rgb(C_INK, 0.85f));
    dl->AddText(F.stamp, hs, o + ImVec2(36 * S, 0), ink, "КОМИТЕТ ГОСУДАРСТВЕННОЙ БЕЗОПАСНОСТИ");
    dl->AddText(F.stamp, hs, o + ImVec2(36 * S, hs + 1 * S), ink, councilOfMinisters ? "ПРИ СОВЕТЕ МИНИСТРОВ СССР" : "СССР");
    const char* sec = "СОВ. СЕКРЕТНО";
    float sx = F.stamp->CalcTextSizeA(hs * 1.1f, FLT_MAX, 0, sec).x;
    dl->AddText(F.stamp, hs * 1.1f, ImVec2(o.x + w - sx, o.y), rgb(C_RED), sec);
    dl->AddText(F.stamp, hs, ImVec2(o.x + w - sx, o.y + hs + 2 * S), faded, "Экз. № 1");
    std::string head = fstr("ВХОДЯЩАЯ ШИФРТЕЛЕГРАММА № %d", 1000 + index * 7 + (int)(g.seed % 7));
    float y = o.y + 2 * hs + 14 * S;
    float tx = F.stamp->CalcTextSizeA(F.stamp->FontSize * 1.2f, FLT_MAX, 0, head.c_str()).x;
    dl->AddText(F.stamp, F.stamp->FontSize * 1.2f, ImVec2(o.x + (w - tx) / 2, y), ink, head.c_str());
    y += F.stamp->FontSize * 1.2f + 10 * S;
    Date d = dateOf(c.day);
    struct Row { const char* ruL; const char* en; std::string v; };
    Row rows[] = {{"ОТКУДА", "From", fromRu(c.from) + "  (" + c.from + ")"},
                  {"КОМУ", "To", ru(g.officer)},
                  {"ДАТА", "Date", fstr("%02d.%02d.%02d  ", d.d, d.m, d.y % 100) + fmtDay(c.day)},
                  {"ТЕМА", "Subject", c.subject}};
    float lw = 96 * S, rowH = 29 * S;
    dl->PushClipRect(ImVec2(o.x, y), ImVec2(o.x + w - 120 * S, y + 4 * rowH + 4 * S), true);
    for (auto& r : rows) {
        float line = std::floor(y + rowH - 3 * S);
        dl->AddText(F.stamp, 14 * S, ImVec2(o.x, line - 14 * S - F.tiny->FontSize), faded, r.ruL);
        dl->AddText(F.tiny, F.tiny->FontSize, ImVec2(o.x, line - F.tiny->FontSize - 1 * S), faded, r.en);
        typeLine(dl, F.bold, F.bold->FontSize, ImVec2(o.x + lw, line - F.bold->Ascent - 3 * S), ink, r.v.c_str(), r.v.c_str() + r.v.size(), (uint32_t)index * 13 + (uint32_t)y);
        for (float x = o.x + lw; x < o.x + w - 120 * S; x += 4 * S) dl->AddLine(ImVec2(x, line), ImVec2(x + 1.5f * S, line), rgb(C_INK, 0.3f), 1);
        y += rowH;
    }
    dl->PopClipRect();
    // the registration stamp of the station, in violet, and the reader's initials
    stamp(dl, ImVec2(o.x + w - 62 * S, y - 50 * S), fstr("Вх. № %d", 200 + index), rgb(C_VIOLET, 0.75f), -4, F.stamp, 21 * S, 0, fstr("%02d.%02d.%d", d.d, d.m, d.y));
    if (c.read) pencil(dl, ImVec2(o.x + w - 110 * S, y - 16 * S), "озн. " + ru(g.officer).substr(0, 2) + ".", rgb(C_PENCIL_BLUE, 0.85f), -6, F.hand, 17 * S);
    ImGui::Dummy(ImVec2(w, y - o.y + 6 * S));
    ImVec2 r0 = ImGui::GetCursorScreenPos();
    dl->AddLine(r0, r0 + ImVec2(w, 0), rgb(C_INK, 0.5f), 1);
    ImGui::Dummy(ImVec2(w, 6 * S));
    // a walk-in's letter, pinned to the cable
    if (c.subject == "A volunteer") {
        std::string who = c.body;
        size_t p0 = who.find("name as "), p1 = who.find(", and offers");
        who = p0 != std::string::npos && p1 != std::string::npos && p1 > p0 ? who.substr(p0 + 8, p1 - p0 - 8) : std::string("a man who did not give his name");
        std::string name = who.substr(0, who.find(','));
        std::string text = "Sirs,\n\nI am " + who + ".\nI have papers your government will want, and more where they come from.\n"
                           "I want to be paid for them, in cash. I will not come to your building again. Tell me where and when.\n\n- " + name;
        float lwid = std::min(w - 40 * S, 520 * S);
        ImVec2 la = ImGui::GetCursorScreenPos() + ImVec2(20 * S, 10 * S);
        int vs = dl->VtxBuffer.Size;
        float lhh = F.hand->FontSize * 1.15f;
        // wrap it by hand
        std::vector<std::string> lines;
        size_t s = 0;
        while (s <= text.size()) {
            size_t nl = text.find('\n', s);
            if (nl == std::string::npos) nl = text.size();
            const char* b = text.c_str() + s;
            const char* e = text.c_str() + nl;
            if (b == e) lines.push_back("");
            while (b < e) {
                const char* cut = F.hand->CalcWordWrapPositionA(1.0f, b, e, lwid - 40 * S);
                if (cut <= b) cut = b + 1;
                lines.push_back(std::string(b, cut));
                b = cut;
                while (b < e && *b == ' ') b++;
            }
            if (nl >= text.size()) break;
            s = nl + 1;
        }
        float lhgt = lines.size() * lhh + 40 * S;
        ImVec2 lb = la + ImVec2(lwid, lhgt);
        sheet(dl, la, lb, rgb(0xF7F6F0), S, true);
        for (float ly = la.y + 26 * S + lhh; ly < lb.y - 8 * S; ly += lhh) dl->AddLine(ImVec2(la.x + 6 * S, ly), ImVec2(lb.x - 6 * S, ly), rgb(0x7A9CC6, 0.35f), 1);
        float ly = la.y + 24 * S;
        for (auto& l : lines) { dl->AddText(F.hand, F.hand->FontSize, ImVec2(la.x + 20 * S, ly), rgb(0x1E2A55), l.c_str()); ly += lhh; }
        rotateSince(dl, vs, (la + lb) * 0.5f, -1.2f);
        paperclip(dl, la + ImVec2(lwid * 0.8f, -12 * S), S, 3);
        ImGui::Dummy(ImVec2(w, lhgt + 28 * S));
    }
    // a press cutting about an arrest
    if (c.subject.rfind("Arrest of", 0) == 0) {
        std::string who = c.body;
        size_t p0 = who.find("report that "), p1 = who.find(" has been arrested");
        who = p0 != std::string::npos && p1 != std::string::npos && p1 > p0 ? who.substr(p0 + 12, p1 - p0 - 12) : std::string("");
        float cw = std::min(w - 40 * S, 460 * S), chh = 250 * S;
        ImVec2 ca = ImGui::GetCursorScreenPos() + ImVec2(30 * S, 10 * S), cb = ca + ImVec2(cw, chh);
        int vs = dl->VtxBuffer.Size;
        sheet(dl, ca, cb, rgb(0xE9E3D2), S, true);
        float yy = ca.y + 10 * S;
        dl->AddText(F.tiny, F.tiny->FontSize, ImVec2(ca.x + 12 * S, yy), rgb(0x333333), (fmtDay(c.day) + ": page 1").c_str());
        yy += 16 * S;
        std::string h1 = "SPY CHARGE";
        dl->AddText(F.serif, F.serif->FontSize * 1.3f, ImVec2(ca.x + 12 * S, yy), rgb(0x161616), h1.c_str());
        yy += F.serif->FontSize * 1.35f;
        std::string h2 = upper(who.substr(0, who.find(',')));
        dl->AddText(F.serif, F.serif->FontSize * 0.75f, ImVec2(ca.x + 12 * S, yy), rgb(0x161616), (h2.empty() ? std::string("A CIVIL SERVANT") : h2).c_str());
        yy += F.serif->FontSize * 0.9f;
        ImVec2 pa(ca.x + 12 * S, yy + 4 * S), ps(140 * S, 105 * S);
        ImTextureID ph = scenePhoto(index, art::SC_ARREST);
        if (ph) dl->AddImage(ph, pa, pa + ps); else dl->AddRectFilled(pa, pa + ps, rgb(0x777777));
        // columns of small type, as grey lines
        for (int col = 0; col < 2; col++)
            for (float ly = (col == 0 ? pa.y + ps.y + 8 * S : yy + 6 * S); ly < cb.y - 10 * S; ly += 6 * S) {
                float x0 = col == 0 ? ca.x + 12 * S : pa.x + ps.x + 12 * S, x1 = col == 0 ? pa.x + ps.x : cb.x - 12 * S;
                float cut = frac(hsh((uint32_t)index, (uint32_t)(ly * 3 + col))) < 0.15f ? (x1 - x0) * 0.6f : 0;
                dl->AddLine(ImVec2(x0, ly), ImVec2(x1 - cut, ly), rgb(0x444444, 0.55f), 2.2f * S);
            }
        rotateSince(dl, vs, (ca + cb) * 0.5f, 2.0f);
        pencil(dl, cb + ImVec2(-150 * S, 6 * S), "вырезка из газеты", rgb(C_PENCIL_BLUE, 0.8f), -2, F.hand, 16 * S);
        ImGui::Dummy(ImVec2(w, chh + 40 * S));
    }
    // the news, as the bulletin's cutting from the local press
    if (c.from == "Embassy bulletin") {
        float cw = std::min(w - 40 * S, 520 * S);
        ImVec2 ca = ImGui::GetCursorScreenPos() + ImVec2(24 * S, 10 * S);
        std::vector<std::string> head;
        {   // the headline, wrapped in the serif face
            std::string hl = upper(c.subject);
            const char* b = hl.c_str(); const char* e = b + hl.size();
            while (b < e) { const char* cut = F.serif->CalcWordWrapPositionA(1.0f, b, e, cw - 28 * S); if (cut <= b) cut = b + 1; head.push_back(std::string(b, cut)); b = cut; while (b < e && *b == ' ') b++; }
        }
        float chh = 60 * S + head.size() * F.serif->FontSize * 1.1f + 100 * S;
        ImVec2 cb = ca + ImVec2(cw, chh);
        int vs = dl->VtxBuffer.Size;
        sheet(dl, ca, cb, rgb(0xE9E3D2), S, true);
        float yy = ca.y + 10 * S;
        dl->AddText(F.tiny, F.tiny->FontSize, ImVec2(ca.x + 14 * S, yy), rgb(0x333333), (std::string(sim.T().city) + ": " + fmtDay(c.day)).c_str());
        yy += 18 * S;
        dl->AddLine(ImVec2(ca.x + 14 * S, yy), ImVec2(cb.x - 14 * S, yy), rgb(0x222222), 1.5f);
        yy += 6 * S;
        for (auto& l : head) { dl->AddText(F.serif, F.serif->FontSize, ImVec2(ca.x + 14 * S, yy), rgb(0x161616), l.c_str()); yy += F.serif->FontSize * 1.1f; }
        yy += 8 * S;
        ImVec2 pa(ca.x + 14 * S, yy), ps(120 * S, 86 * S);
        ImTextureID ph = scenePhoto(index + 5000, art::SC_CANDID);
        if (ph) dl->AddImage(ph, pa, pa + ps); else dl->AddRectFilled(pa, pa + ps, rgb(0x777777));
        for (float ly = yy + 2 * S; ly < cb.y - 10 * S; ly += 6 * S) {
            float x1 = cb.x - 14 * S - (frac(hsh((uint32_t)index, (uint32_t)ly)) < 0.15f ? 80 * S : 0);
            dl->AddLine(ImVec2(pa.x + ps.x + 12 * S, ly), ImVec2(x1, ly), rgb(0x444444, 0.5f), 2.2f * S);
        }
        rotateSince(dl, vs, (ca + cb) * 0.5f, -1.5f);
        pencil(dl, ImVec2(cb.x - 160 * S, cb.y + 2 * S), "из местной печати", rgb(C_PENCIL_BLUE, 0.8f), -2, F.hand, 18 * S);
        ImGui::Dummy(ImVec2(w, chh + 34 * S));
    }
    uiTyped(c.body, rgb(C_INK), F.body, [](const std::string& l, ImU32& col, ImFont*& f) {
        if (heading(l)) f = F.bold;
        if (has(l, "NOT ") || has(l, "REFUSED") || has(l, "ADVERSE") || has(l, "FLASH")) col = rgb(C_RED);
    }, (uint32_t)index * 97 + 1);
}

void App::tabCentre() {
    GameState& g = sim.g;
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float leftW = std::floor(avail.x * 0.42f);
    ImGui::BeginGroup();
    // requirements
    float regH = std::floor(avail.y * 0.46f);
    if (docPanel("reqDoc", ImVec2(leftW, regH), C_CARD, 12, "Centre's requirements", nullptr)) {
        ImGui::PushFont(F.ui);
        if (ImGui::BeginTable("reqs", 5, TBL, ImVec2(0, ImGui::GetContentRegionAvail().y))) {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn("No.", 0, 0.5f);
            ImGui::TableSetupColumn("Line", 0, 1.1f);
            ImGui::TableSetupColumn("Requirement", 0, 4.4f);
            ImGui::TableSetupColumn("Due", 0, 1.1f);
            ImGui::TableSetupColumn("State", 0, 1.3f);
            uiHeaders();
            for (int pass = 0; pass < 2; pass++)
                for (int i = (int)g.reqs.size() - 1; i >= 0; i--) {
                    Requirement& q = g.reqs[i];
                    if ((q.closed ? 1 : 0) != pass) continue;
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::PushID(q.id);
                    ImGui::PushStyleColor(ImGuiCol_Text, q.closed ? rgb4(C_INK_FADED) : rgb4(C_INK));
                    if (uiSelectable(fstr("%d", q.id).c_str(), selReq == q.id, ImGuiSelectableFlags_SpanAllColumns)) selReq = q.id;
                    ImGui::PopID();
                    cell(q.kind == RK_ACTIVE ? "Service A" : q.kind == RK_LINEN ? "Line N" : SECTOR_SHORT[q.sector]);
                    cell(q.title);
                    cell(q.due < 0 ? std::string("standing") : fmtShort(q.due));
                    cell(q.closed ? (q.failed ? "LAPSED" : (q.kind == RK_LINEN ? "carried out" : "satisfied"))
                                  : q.kind == RK_ACTIVE ? fstr("%d of %d placed", (int)q.progress, (int)q.need) : q.kind == RK_LINEN ? std::string("to do")
                                                        : fstr("%d%%", (int)std::min(99.f, q.progress * 100 / q.need)));
                    ImGui::PopStyleColor();
                }
            ImGui::EndTable();
        }
        ImGui::PopFont();
    }
    docEnd();
    ImGui::Dummy(ImVec2(1, 8 * S));
    if (docPanel("reqText", ImVec2(leftW, 0), C_PAPER, 16, "Requirement")) {
        Requirement* q = sim.req(selReq);
        if (q) {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            ImVec2 p = ImGui::GetCursorScreenPos();
            docTitle(fstr("ЗАДАНИЕ № %d", q->id).c_str(), q->kind == RK_ACTIVE ? "Service A (active measures)" : q->kind == RK_LINEN ? "Line N (illegals support)" : SECTOR_LABEL[q->sector]);
            uiTyped(q->title + "\n\n" + q->text + "\n\n" + (q->due >= 0 ? "Required by " + fmtDay(q->due) + "." : std::string("Standing requirement.")), rgb(C_INK), F.body,
                    [](const std::string& l, ImU32&, ImFont*& f) { (void)l; (void)f; }, (uint32_t)q->id);
            if (q->closed) stamp(dl, p + ImVec2(ImGui::GetContentRegionAvail().x - 90 * S, 60 * S), q->failed ? "НЕ ВЫПОЛНЕНО" : "ВЫПОЛНЕНО", rgb(q->failed ? C_RED : C_VIOLET, 0.8f), -8, F.stamp, 24 * S, 1, q->failed ? "LAPSED" : "DONE");
        } else
            uiTyped("Select a requirement to read it.\n\nCollection requirements are met by graded material from agents in that line who are tasked against them. "
                    "Service A requirements are met by placing material through people with influence. Line N tasks are carried out by you in person.",
                    rgb(C_INK_FADED), F.small, nullptr, 2);
    }
    docEnd();
    ImGui::EndGroup();
    ImGui::SameLine(0, 16 * S);
    ImGui::BeginGroup();
    float rw = ImGui::GetContentRegionAvail().x;
    float cabH = std::floor(avail.y * 0.34f);
    if (docPanel("cabDoc", ImVec2(rw, cabH), C_CARD, 12, "Cables", nullptr)) {
        uiText("##cabfind", cableFind, ImVec2(std::min(360 * S, ImGui::GetContentRegionAvail().x), 0), false, "search the cables: a name, a codename, a word...");
        uiRec("cable:find");
        std::string want;
        for (char ch : cableFind) want += (char)tolower((unsigned char)ch);
        auto hit = [&](const Cable& c) {
            if (want.empty()) return true;
            std::string hay = c.from + " " + c.subject + " " + c.body;
            for (auto& ch : hay) ch = (char)tolower((unsigned char)ch);
            return hay.find(want) != std::string::npos;
        };
        ImGui::PushFont(F.ui);
        if (ImGui::BeginTable("cables", 3, TBL, ImVec2(0, ImGui::GetContentRegionAvail().y - lineH() * 1.15f))) {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn("Date", 0, 1.2f);
            ImGui::TableSetupColumn("From", 0, 1.6f);
            ImGui::TableSetupColumn("Subject", 0, 5);
            uiHeaders();
            std::vector<int> rows;
            for (int i = (int)g.cables.size() - 1; i >= 0; i--) if ((showRoutine || !want.empty() || !g.cables[i].routine() || i == selCable) && hit(g.cables[i])) rows.push_back(i);
            ImGuiListClipper cl;
            cl.Begin((int)rows.size());
            while (cl.Step())
                for (int r = cl.DisplayStart; r < cl.DisplayEnd; r++) {
                    int i = rows[(size_t)r];
                    Cable& c = g.cables[i];
                    bool fresh = !c.read && !c.routine();
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::PushID(i);
                    ImGui::PushStyleColor(ImGuiCol_Text, fresh ? rgb4(C_INK) : c.routine() ? rgb4(0x7A7266) : rgb4(C_INK_FADED));
                    ImGui::PushFont(fresh ? F.uiBold : F.ui);
                    ImVec2 rp = ImGui::GetCursorScreenPos();
                    if (uiSelectable(("     " + fmtShort(c.day)).c_str(), selCable == i, ImGuiSelectableFlags_SpanAllColumns)) { selCable = i; c.read = true; }
                    if (fresh) ImGui::GetWindowDrawList()->AddCircleFilled(rp + ImVec2(6 * S, ImGui::GetTextLineHeight() / 2), 3.5f * S, rgb(0xB3241B));
                    if (r == 0) uiRec("cable:0");
                    ImGui::PopID();
                    cell(c.from);
                    cell(c.routine() ? c.subject + "   (routine)" : c.subject);
                    ImGui::PopFont();
                    ImGui::PopStyleColor();
                }
            ImGui::EndTable();
        }
        ImGui::PopFont();
        if (!want.empty()) { int n = 0; for (auto& c : g.cables) if (hit(c)) n++; ImGui::TextDisabled("%s", fstr("%d cable(s) match", n).c_str()); ImGui::SameLine(0, 16 * S); }
        if (uiBtn("Mark all as read")) for (auto& c : g.cables) c.read = true;
        ImGui::SameLine(0, 16 * S);
        uiCheck("Show routine traffic", &showRoutine);
        if (g.illegal && g.numCode >= 0) {
            ImGui::SameLine(0, 16 * S);
            if (uiPrimary("Last night's broadcast...")) { openNums = true; numIn[0] = 0; }
            uiRec("nums:open");
            if (ImGui::IsItemHovered() && cfg.tooltips) ImGui::SetTooltip("Centre's numbers station read out a group for you. Take it off with tonight's pad sheet and do what the codebook says, by %s.", fmtDay(g.numDay).c_str());
        }
        if (sim.canPad()) {
            ImGui::SameLine(0, 16 * S);
            if (uiBtn("Encipher a cable yourself...")) openPad = true;
            uiRec("pad:open");
            if (ImGui::IsItemHovered() && cfg.tooltips) ImGui::SetTooltip("Sit with the one-time pad and encipher the first cable in the queue yourself. It goes today, outside the station's allotment of groups, if you make no mistakes.");
        }
        if (ImGui::IsItemHovered() && cfg.tooltips) ImGui::SetTooltip("Grades of material, stores issued and the car log are filed without being marked as new.");
    }
    docEnd();
    ImGui::Dummy(ImVec2(1, 8 * S));
    if (docPanel("cable", ImVec2(rw, 0), C_TELETYPE, 18, "Cable")) {
        if (selCable >= 0 && selCable < (int)g.cables.size()) cableView(g.cables[selCable], selCable);
        else uiTyped("Select a cable in the register to read it. Unread cables are in heavier type, with a red dot.", rgb(C_INK_FADED), F.small, nullptr, 1);
    }
    docEnd();
    ImGui::EndGroup();
}

// ============================================================================ OPERATIONS REPORT
/** "MORNING: Cover duties" -> label "MORNING", rest "Cover duties"; only an upper-case label of a few words counts. */
static bool reportLabel(const std::string& l, std::string& label, std::string& rest) {
    size_t c = l.find(": ");
    if (c == std::string::npos || c < 3 || c > 28 || l[0] == ' ') return false;
    int letters = 0;
    for (size_t i = 0; i < c; i++) {
        char ch = l[i];
        if (islower((unsigned char)ch)) return false;
        if (isupper((unsigned char)ch)) letters++;
        else if (ch != ' ' && ch != '-' && ch != '\'') return false;
    }
    if (letters < 3) return false;
    label = l.substr(0, c); rest = l.substr(c + 2);
    return true;
}

/** The day's report as a readable page: the parts of the day as rows, details beneath each with a coloured mark where
 *  surveillance was or was not seen, other notices as short labelled paragraphs, and the instructor's debrief in a box of
 *  its own (the scale explanation folded away once you have seen it). */
void App::reportView(const std::vector<std::string>& lines, int day) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float full = ImGui::GetContentRegionAvail().x;
    float wrapW = std::min(full, 820 * S);
    float x0 = ImGui::GetCursorPosX();
    float labelW = 128 * S;
    const ImU32 ink = rgb(C_INK), faded = rgb(C_INK_FADED), blue = rgb(0x26407A);
    auto wrapped = [&](ImFont* f, ImU32 col, const std::string& t, float indent) {
        ImGui::PushFont(f);
        ImGui::SetCursorPosX(x0 + indent);
        ImGui::PushTextWrapPos(x0 + wrapW);
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(col));
        ImGui::TextWrapped("%s", t.c_str());
        ImGui::PopStyleColor();
        ImGui::PopTextWrapPos();
        ImGui::PopFont();
    };
    auto mark = [&](const std::string& t) -> ImU32 {         // 0: none
        std::string u = t;
        for (auto& ch : u) ch = (char)tolower((unsigned char)ch);
        if (has(t, "***") || has(u, "possible surveillance") || has(u, "surveillance seen") || (has(u, "surveillance detected") && !has(u, "no surveillance detected"))
            || has(u, "were followed") || has(u, "arrested") || has(u, "compromised")) return rgb(C_RED);
        if (has(u, "no surveillance") || has(u, "clean")) return rgb(0x3E7A3A);
        return 0;
    };
    // the instructor's section starts at its heading and runs to the end
    size_t instr = lines.size();
    for (size_t i = 0; i < lines.size(); i++) if (lines[i].rfind("THE INSTRUCTOR", 0) == 0) { instr = i; break; }
    bool firstBlock = true, afterBlocks = false;
    for (size_t i = 0; i < instr; i++) {
        const std::string& l = lines[i];
        if (l.empty()) { ImGui::Dummy(ImVec2(1, 6 * S)); continue; }
        size_t ind = l.find_first_not_of(' ');
        std::string t = ind == std::string::npos ? "" : l.substr(ind);
        std::string label, rest;
        if (i == 0 && (l.rfind("OPERATIONS REPORT", 0) == 0 || l.rfind("DAY REPORT", 0) == 0)) {
            size_t c = l.find(": ");
            ImGui::PushFont(F.uiCaps);
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(faded), "%s", l.substr(0, c).c_str());
            ImGui::PopFont();
            ImGui::PushFont(F.uiTitle);
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ink), "%s", c == std::string::npos ? "" : l.substr(c + 2).c_str());
            ImGui::PopFont();
            ImGui::Dummy(ImVec2(1, 4 * S));
            continue;
        }
        if (ind > 0) {                                       // a detail of the act above
            float indent = labelW + (ind > 2 ? 14 * S : 0);
            ImU32 m = mark(t);
            ImVec2 p = ImGui::GetCursorScreenPos();
            if (m) dl->AddCircleFilled(ImVec2(p.x + indent - 9 * S, p.y + F.ui->FontSize * 0.55f), 3.5f * S, m);
            wrapped(F.ui, m == rgb(C_RED) ? m : ink, t, indent);
            ImGui::Dummy(ImVec2(1, 2 * S));
            continue;
        }
        if (reportLabel(l, label, rest)) {
            bool block = label == "MORNING" || label == "AFTERNOON" || label == "EVENING" || label == "NIGHT" || label == "LUNCH";
            if (block) {
                ImVec2 p = ImGui::GetCursorScreenPos();
                if (!firstBlock) dl->AddLine(ImVec2(p.x, p.y + 2 * S), ImVec2(p.x + wrapW, p.y + 2 * S), rgb(C_RULE, 0.45f), 1);
                firstBlock = false;
                ImGui::Dummy(ImVec2(1, 8 * S));
            }
            if (!block && !firstBlock && !afterBlocks) {      // the day's acts are over: a rule before the other notices
                afterBlocks = true;
                ImVec2 p = ImGui::GetCursorScreenPos();
                dl->AddLine(ImVec2(p.x, p.y + 2 * S), ImVec2(p.x + wrapW, p.y + 2 * S), rgb(C_RULE, 0.45f), 1);
                ImGui::Dummy(ImVec2(1, 8 * S));
            }
            float y = ImGui::GetCursorPosY();
            ImGui::SetCursorPosX(x0);
            std::string nice = label;
            for (size_t k = 1; k < nice.size(); k++) if (nice[k - 1] != ' ') nice[k] = (char)tolower((unsigned char)nice[k]);
            ImGui::PushFont(F.uiMed ? F.uiMed : F.ui);
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(has(l, "***") ? rgb(C_RED) : faded), "%s", nice.c_str());
            ImGui::PopFont();
            ImGui::SetCursorPosY(y);
            wrapped(block ? F.uiBold : F.ui, has(l, "***") ? rgb(C_RED) : ink, rest, labelW);
            ImGui::Dummy(ImVec2(1, 3 * S));
            continue;
        }
        if (heading(t)) {                                     // a section heading of its own
            ImGui::Dummy(ImVec2(1, 6 * S));
            ImGui::PushFont(F.uiCaps);
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(faded), "%s", t.c_str());
            ImGui::PopFont();
            continue;
        }
        if (!firstBlock && !afterBlocks) {
            afterBlocks = true;
            ImVec2 p = ImGui::GetCursorScreenPos();
            dl->AddLine(ImVec2(p.x, p.y + 2 * S), ImVec2(p.x + wrapW, p.y + 2 * S), rgb(C_RULE, 0.45f), 1);
            ImGui::Dummy(ImVec2(1, 8 * S));
        }
        ImU32 m = mark(t);
        wrapped(F.ui, m == rgb(C_RED) ? m : ink, t, 0);
        ImGui::Dummy(ImVec2(1, 3 * S));
    }
    if (instr >= lines.size()) return;
    // the instructor's debrief, in a tinted box
    ImGui::Dummy(ImVec2(1, 14 * S));
    dl->ChannelsSplit(2);
    dl->ChannelsSetCurrent(1);
    ImVec2 box0 = ImGui::GetCursorScreenPos();
    float pad = 14 * S;
    ImGui::Dummy(ImVec2(1, pad * 0.7f));
    std::string title = lines[instr].substr(std::min(lines[instr].size(), lines[instr].find(':') == std::string::npos ? lines[instr].size() : lines[instr].find(':') + 1));
    size_t tb = title.find_first_not_of(' ');
    title = tb == std::string::npos ? "" : title.substr(tb);
    {
        std::string tl = title;                               // "FINDING A PLACE  (to be done again)" -> "Finding a place (to be done again)"
        bool start = true;
        size_t paren = tl.find('(');
        for (size_t k = 0; k < tl.size() && k < paren; k++) {
            char& ch = tl[k];
            if (isalpha((unsigned char)ch)) { ch = start ? ch : (char)tolower((unsigned char)ch); start = false; }
        }
        while (tl.find("  ") != std::string::npos) tl.replace(tl.find("  "), 2, " ");
        ImGui::SetCursorPosX(x0 + pad);
        ImGui::PushFont(F.uiCaps);
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(rgb(C_PENCIL_BLUE)), "INSTRUCTOR'S DEBRIEF");
        ImGui::PopFont();
        // the verdict first, large: passed, or not yet
        bool again = has(tl, "again") || has(tl, "not yet");
        bool passed = has(tl, "passed");
        std::string name = tl.substr(0, std::min(tl.size(), tl.find('(')));
        while (!name.empty() && name.back() == ' ') name.pop_back();
        if (again || passed) tl = (again ? bi("NOT YET: ", "НЕ ЗАЧТЕНО: ") : bi("PASSED: ", "ЗАЧТЕНО: ")) + name + (again ? bi("  (try again tomorrow)", "  (повторить завтра)") : "");
        float keep = x0;
        x0 += pad; wrapW -= 2 * pad;
        wrapped(F.uiTitle ? F.uiTitle : F.uiBold, again ? rgb(C_RED) : passed ? rgb(0x2F6B3A) : blue, tl, 0);
        x0 = keep; wrapW += 2 * pad;
    }
    ImGui::Dummy(ImVec2(1, 4 * S));
    // "HOW TO READ THIS" and what follows it: open the first time it appears, folded away after that
    size_t how = lines.size();
    bool more = false;                                    // "TELL ME MORE": folded away until asked for
    for (size_t i = instr + 1; i < lines.size(); i++) if (lines[i] == "HOW TO READ THIS" || lines[i] == "TELL ME MORE") { how = i; more = lines[i] == "TELL ME MORE"; break; }
    float keepX = x0;
    x0 += pad; wrapW -= 2 * pad;
    for (size_t i = instr + 1; i < how; i++) {
        const std::string& l = lines[i];
        if (l.empty()) { ImGui::Dummy(ImVec2(1, 5 * S)); continue; }
        size_t ind = l.find_first_not_of(' ');
        std::string t = l.substr(ind);
        std::string label, rest;
        if (reportLabel(t, label, rest)) {
            ImGui::PushFont(F.uiCaps); ImGui::SetCursorPosX(x0);
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(blue), "%s", label.c_str()); ImGui::PopFont();
            wrapped(F.ui, ink, rest, 0);
        } else if (heading(t)) {
            ImGui::PushFont(F.uiCaps); ImGui::SetCursorPosX(x0);
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(blue), "%s", t.c_str()); ImGui::PopFont();
        } else wrapped(F.ui, ink, (ind > 0 ? "\xE2\x80\xA2  " : "") + t, ind > 0 ? 10 * S : 0);
        ImGui::Dummy(ImVec2(1, 3 * S));
    }
    if (how < lines.size()) {
        bool seenBefore = false;
        for (auto& r : sim.g.reports) {
            if (r.first >= day) break;
            for (auto& l : r.second) if (l == "HOW TO READ THIS") { seenBefore = true; break; }
            if (seenBefore) break;
        }
        ImGui::Dummy(ImVec2(1, 4 * S));
        ImGui::SetCursorPosX(x0);
        ImGui::PushFont(F.uiBold);
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(rgb(C_PENCIL_BLUE)));
        ImGui::SetNextItemOpen(!seenBefore && !more, ImGuiCond_Once);
        bool open = ImGui::TreeNodeEx(tr(fstr(more ? "Tell me more##how%d" : "How to read these words##how%d", day)).c_str(), ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanTextWidth);
        uiRec("report:how");
        ImGui::PopStyleColor();
        ImGui::PopFont();
        if (open)
            for (size_t i = how + 1; i < lines.size(); i++) {
                const std::string& l = lines[i];
                if (l.empty()) { ImGui::Dummy(ImVec2(1, 4 * S)); continue; }
                size_t ind = l.find_first_not_of(' ');
                std::string t = l.substr(ind);
                size_t c = t.find(": ");
                if (c != std::string::npos && c < 30) {           // "Natural cover: how ordinary..." -> the term in bold
                    float y = ImGui::GetCursorPosY();
                    ImGui::SetCursorPosX(x0 + 10 * S);
                    ImGui::PushFont(F.uiBold);
                    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ink), "%s", t.substr(0, c).c_str());
                    float lw = ImGui::GetItemRectSize().x;
                    ImGui::PopFont();
                    ImGui::SetCursorPosY(y);
                    wrapped(F.ui, ink, t.substr(c + 2), 10 * S + std::max(lw + 8 * S, 120 * S));
                } else wrapped(F.ui, faded, t, 10 * S);
                ImGui::Dummy(ImVec2(1, 2 * S));
            }
    }
    x0 = keepX; wrapW += 2 * pad;
    ImGui::Dummy(ImVec2(1, pad * 0.7f));
    ImVec2 box1 = ImVec2(box0.x + wrapW, ImGui::GetCursorScreenPos().y);
    dl->ChannelsSetCurrent(0);
    dl->AddRectFilled(box0, box1, rgb(0xDCE4F0, 0.55f), 4 * S);
    dl->AddRectFilled(box0, ImVec2(box0.x + 4 * S, box1.y), rgb(C_PENCIL_BLUE, 0.8f), 0);
    dl->ChannelsMerge();
}

void App::tabReport() {
    GameState& g = sim.g;
    if (reportDay < 0 || !g.reports.count(reportDay)) reportDay = g.reports.empty() ? -1 : g.reports.rbegin()->first;
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float w = std::min(avail.x, 1100 * S);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (avail.x - w) / 2);
    ImGui::BeginGroup();
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    std::string text;
    auto it = g.reports.find(reportDay);
    bool watched = false;
    if (it != g.reports.end())
        for (auto& l : it->second) {
            text += l + "\n";
            if (has(l, "POSSIBLE surveillance") || has(l, "SURVEILLANCE")) watched = true;
        }
    std::string hint = reportDay < 0 ? std::string("No reports yet: plan your day and press End day") : "for " + fmtDay(reportDay);
    if (docPanel("report", ImVec2(w, 0), C_PAPER, 22, "Daily report", hint.c_str())) {
        float tw = ImGui::GetContentRegionAvail().x - (watched ? 250 * S : 0);
        if (watched) {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            ImVec2 pp = ImGui::GetCursorScreenPos() + ImVec2(tw + 30 * S, 16 * S);
            photo(dl, scenePhoto(reportDay, art::SC_WATCHERS), pp, ImVec2(200 * S, 150 * S), 3.5f, S, true);
            pencil(dl, pp + ImVec2(40 * S, 166 * S), "они?", rgb(C_PENCIL_RED, 0.85f), -4, F.handBig);
        }
        ImGui::BeginChild("rtext", ImVec2(tw, 0), ImGuiChildFlags_AutoResizeY, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar);
        std::vector<std::string> lines;                     // an entry can hold several lines
        if (it != g.reports.end())
            for (auto& e : it->second) {
                size_t a = 0;
                while (true) { size_t b = e.find('\n', a); lines.push_back(trLine(e.substr(a, b == std::string::npos ? std::string::npos : b - a))); if (b == std::string::npos) break; a = b + 1; }
            }
        reportView(lines, reportDay);
        ImGui::EndChild();
    }
    docEnd();
    // earlier and later reports: two small buttons at the right end of the title bar
    {
        ImVec2 keep = ImGui::GetCursorScreenPos();
        float bw = 96 * S, bh = 24 * S;
        ImGui::SetCursorScreenPos(ImVec2(p0.x + w - 3 * bw - 12 * S - 14 * S, p0.y + std::floor((skin::titleBarH(S) - bh) / 2) + 1));
        bool canReplay = replayReady() && reportDay == sim.g.day - 1;
        if (canReplay) {
            ImGui::SetCursorScreenPos(ImVec2(p0.x + w - 3 * bw - 12 * S - 14 * S - 196 * S, p0.y + std::floor((skin::titleBarH(S) - bh) / 2) + 1));
            if (uiPrimary("Watch the day on the map##replay", ImVec2(190 * S, bh))) openReplay = true;
            uiRec("report:replay");
            if (ImGui::IsItemHovered() && cfg.tooltips) ImGui::SetTooltip("Your trips into the city today, played on the map, and then the truth: where their team really was.");
            ImGui::SameLine(0, 6 * S);
        }
        if (uiBtn("Newspaper", ImVec2(bw, bh))) { openPaper = true; sfx("page"); }
        ImGui::SameLine(0, 6 * S);
        if (uiBtn("\xE2\x80\xB9 Earlier", ImVec2(bw, bh))) { auto i2 = g.reports.find(reportDay); if (i2 != g.reports.end() && i2 != g.reports.begin()) reportDay = std::prev(i2)->first; }
        ImGui::SameLine(0, 6 * S);
        if (uiBtn("Later \xE2\x80\xBA", ImVec2(bw, bh))) { auto i2 = g.reports.find(reportDay); if (i2 != g.reports.end() && std::next(i2) != g.reports.end()) reportDay = std::next(i2)->first; }
        ImGui::SetCursorScreenPos(keep);
    }
    ImGui::EndGroup();
}

// ============================================================================ STATION
void App::officerView(const Officer& o) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    ImVec2 ps(105 * S, 140 * S);
    photo(dl, officerPhoto(o), p + ImVec2(w - ps.x - 10 * S, 18 * S), ps, 2.f, S, true);
    if (o.gone) stamp(dl, p + ImVec2(w - ps.x / 2 - 10 * S, 18 * S + ps.y / 2), "ВЫБЫЛ", rgb(C_RED, 0.8f), -12, F.stampBig, 30 * S, 1, "NO LONGER AT THE STATION");
    ImGui::BeginChild("otext", ImVec2(w - ps.x - 30 * S, 0), ImGuiChildFlags_AutoResizeY, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar);
    uiTyped(sim.officerFile(o), rgb(C_INK), F.small, [](const std::string& l, ImU32& c, ImFont*& f) {
        if (heading(l)) f = F.bold;
        if (has(l, "NO LONGER")) c = rgb(C_RED);
    }, (uint32_t)o.id);
    ImGui::EndChild();
    ImGui::Dummy(ImVec2(w, std::max(0.f, p.y + ps.y + 40 * S - ImGui::GetCursorScreenPos().y)));
}

void App::tabStation() {
    GameState& g = sim.g;
    if (sim.stationLayer()) {
        // two pages: the station as it is, and its management
        if (stationView == 0 ? uiPrimary("The station##sv0") : uiBtn("The station##sv0")) stationView = 0;
        uiRec("station:view");
        ImGui::SameLine();
        if (stationView == 1 ? uiPrimary("Station management##sv1") : uiBtn("Station management##sv1")) stationView = 1;
        uiRec("station:mgmt");
        ImGui::SameLine(0, 14 * S);
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%s", (stationView == 1 ? std::string("the development grant, technical projects, what your deputy decides") : depthName(g.delegate)).c_str());
        ImGui::Dummy(ImVec2(1, 2 * S));
        if (stationView == 1) { stationMgmt(); return; }
    }
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float leftW = std::floor(avail.x * 0.40f);
    if (docPanel("myFile", ImVec2(leftW, avail.y), C_PAPER, 18, "Your file")) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 p = ImGui::GetCursorScreenPos();
        float w = ImGui::GetContentRegionAvail().x;
        photo(dl, myPhoto(), p + ImVec2(w - 118 * S, 6 * S), ImVec2(105 * S, 140 * S), -2.f, S, true);
        ImGui::BeginChild("myText", ImVec2(w - 130 * S, 190 * S), 0, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar);
        std::string st = sim.stationText();
        size_t cut = st.find("\n\n");
        uiTyped(st.substr(0, cut), rgb(C_INK), F.small, [](const std::string& l, ImU32&, ImFont*& f) { if (heading(l)) f = F.bold; }, 77);
        ImGui::EndChild();
        uiTyped(cut == std::string::npos ? std::string("") : st.substr(cut + 2), rgb(C_INK), F.small, [](const std::string& l, ImU32&, ImFont*& f) { if (heading(l)) f = F.bold; }, 78);
    }
    docEnd();
    ImGui::SameLine(0, 16 * S);
    ImGui::BeginGroup();
    float rw = ImGui::GetContentRegionAvail().x;
    float tabH = std::floor(avail.y * 0.36f);
    if (docPanel("officers", ImVec2(rw, tabH), C_CARD, 12, "Officers of the station", nullptr)) {
        ImGui::PushFont(F.ui);
        if (ImGui::BeginTable("officersT", 4, TBL, ImVec2(0, ImGui::GetContentRegionAvail().y))) {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn("Officer", 0, 2.2f);
            ImGui::TableSetupColumn("Post", 0, 2.4f);
            ImGui::TableSetupColumn("Assignment", 0, 3.2f);
            ImGui::TableSetupColumn("Cases", 0, 0.7f);
            uiHeaders();
            static const char* OROLE[] = {"Rezident", "Security (Line KR)", "Technical officer", "Case officer, another line", "Case officer, UNDER YOU"};
            static const char* OROLE_T[] = {"Instructor", "Security", "Technical officer", "Fellow trainee", "Fellow trainee"};
            for (int pass = 0; pass < 2; pass++)
                for (auto& o : g.officers) {
                    if ((o.role == ROLE_SUB ? 0 : 1) != pass) continue;
                    int n = 0;
                    for (auto& p : g.persons) if (p.live() && p.handler == o.id) n++;
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::PushID(o.id);
                    ImGui::PushStyleColor(ImGuiCol_Text, o.gone ? rgb4(C_INK_FADED) : rgb4(C_INK));
                    if (uiSelectable(o.title().c_str(), selOfficer == o.id, ImGuiSelectableFlags_SpanAllColumns)) selOfficer = o.id;
                    uiRec("officer:" + o.name);
                    ImGui::PopID();
                    cell(sim.training() ? OROLE_T[o.role] : OROLE[o.role]);
                    cell(o.gone ? "no longer at the station" : o.role == ROLE_SUB ? std::string(ASSIGN_LABEL[o.assign]) + (o.assign == AS_SPOT ? std::string(", ") + SECTOR_SHORT[o.sector] : std::string("")) : std::string("-"));
                    cell(o.role == ROLE_SUB ? fstr("%d", n) : std::string(""));
                    ImGui::PopStyleColor();
                }
            ImGui::EndTable();
        }
        ImGui::PopFont();
    }
    docEnd();
    ImGui::Dummy(ImVec2(1, 8 * S));
    Officer* o = sim.officer(selOfficer);
    if (docPanel("ofile", ImVec2(rw, 0), C_PAPER, 16, "Officer's file")) {
        bool controls = false;
        if (o && !o->gone && o->role == ROLE_SUB) {
            std::vector<Opt> as, sc, pol;
            for (int i = 0; i < 4; i++) as.push_back({ASSIGN_LABEL[i], i});
            for (int i = 0; i < N_SECTOR; i++) sc.push_back({SECTOR_LABEL[i], i});
            for (int i = 0; i < 3; i++) pol.push_back({POLICY[i], i});
            ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Assignment"); ImGui::SameLine(120 * S);
            uiCombo("##assign", o->assign, as, 330 * S);
            if (o->assign == AS_SPOT) { ImGui::SameLine(); uiCombo("##osector", o->sector, sc, 250 * S); }
            ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("His orders"); ImGui::SameLine(120 * S);
            uiCombo("##opolicy", o->policy, pol, 330 * S);
            controls = true;
        }
        if (o && !o->gone && !sim.training()) {
            if (controls) ImGui::SameLine();
            if (uiBtn("Invite him for a drink")) note = sim.drinksWith(*o);
            if (ImGui::IsItemHovered() && cfg.tooltips) ImGui::SetTooltip("An evening with a colleague, once a week at most. Friends vouch for you when Directorate K asks about you, and tell you what is being said.");
            controls = true;
        }
        if (o && !o->gone && o->role != ROLE_REZIDENT && o->role != ROLE_KR && !sim.training()) {
            ImGui::SameLine();
            if (uiBtn("Report him to Directorate K")) {
                int id = o->id;
                confirmText = "Report your suspicions of " + o->title() + " to Directorate K, over the head of the station?\n\nIf you are right, a traitor is removed. If you are wrong, you have accused a comrade and everybody will know it.";
                confirmAction = [this, id]() { if (Officer* x = sim.officer(id)) note = sim.denounce(*x); };
            }
            controls = true;
        }
        if (controls) {
            ImVec2 r0 = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddLine(r0 + ImVec2(0, 3 * S), r0 + ImVec2(ImGui::GetContentRegionAvail().x, 3 * S), rgb(C_RULE), 1);
            ImGui::Dummy(ImVec2(1, 8 * S));
        }
        if (o && !sim.training() && !g.illegal) {      // the radio post and the next date stay in sight, in one line, while a file is open
            ImGui::PushFont(F.ui);
            std::vector<Opt> rm;
            for (int i = 0; i < 3; i++) rm.push_back({skin::tr(RADIO_MODE_LABEL[i]), i});
            int mode = g.radioMode;
            ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(skin::tr("Radio post")); ImGui::SameLine(110 * S);
            if (uiCombo("##radio1", mode, rm, 260 * S)) note = sim.setRadioMode(mode);
            uiRec("radio:mode");
            auto hol = sim.holidaysAhead(75);
            ImGui::SameLine(0, 14 * S);
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(rgb4(C_INK_FADED), "%s", !sim.radioWorking() ? ("stood down until " + fmtShort(g.radioOff)).c_str()
                                                       : hol.empty() ? "no dates in the next ten weeks" : ("next: " + fmtShort(hol[0].first) + "  " + hol[0].second).c_str());
            ImGui::PopFont();
            ImVec2 r1 = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddLine(r1 + ImVec2(0, 3 * S), r1 + ImVec2(ImGui::GetContentRegionAvail().x, 3 * S), rgb(C_RULE), 1);
            ImGui::Dummy(ImVec2(1, 8 * S));
        }
        if (!o) {
            if (!sim.training() && !g.illegal) {
                // ---- the radio post on the roof, and the Embassy calendar
                ImGui::PushFont(F.uiBold); ImGui::TextUnformatted(skin::tr("THE RADIO POST ON THE ROOF")); ImGui::PopFont();
                ImGui::PushFont(F.ui);
                std::vector<Opt> rm;
                for (int i = 0; i < 3; i++) rm.push_back({skin::tr(RADIO_MODE_LABEL[i]), i});
                int mode = g.radioMode;
                ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(skin::tr("Listening to")); ImGui::SameLine(110 * S);
                if (uiCombo("##radio", mode, rm, std::min(300 * S, ImGui::GetContentRegionAvail().x))) note = sim.setRadioMode(mode);
                uiRec("radio:mode");
                ImGui::PushStyleColor(ImGuiCol_Text, rgb4(C_INK_FADED));
                ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x);
                ImGui::TextUnformatted(!sim.radioWorking() ? ("Stood down until " + fmtShort(g.radioOff) + ".").c_str()
                                       : g.radioMode == 0 ? "The morning summary (ZENIT) names the districts where the watchers' teams are working."
                                       : g.radioMode == 1 ? "A thinner morning summary; now and then something for Centre from the police and army nets."
                                                          : "No morning summary of the watchers. Telex traffic goes to Centre, which values it; the aerials are more likely to be noticed.");
                for (size_t i = g.radioLog.size() > 4 ? g.radioLog.size() - 4 : 0; i < g.radioLog.size(); i++) ImGui::TextUnformatted(g.radioLog[i].c_str());
                ImGui::PopTextWrapPos();
                ImGui::PopStyleColor();
                ImGui::Dummy(ImVec2(1, 6 * S));
                ImGui::PushFont(F.uiBold); ImGui::TextUnformatted(skin::tr("THE EMBASSY CALENDAR")); ImGui::PopFont();
                auto hol = sim.holidaysAhead(75);
                if (hol.empty()) ImGui::TextUnformatted("Nothing in the next ten weeks.");
                for (auto& h : hol) ImGui::TextUnformatted((pad(fmtShort(h.first), 12) + h.second).c_str());
                ImGui::PopFont();
                ImGui::Dummy(ImVec2(1, 10 * S));
            }
        }
        if (o) officerView(*o);
        else uiTyped("Select an officer.\n\nOfficers under you work on their own judgement within the assignment you give them: an officer on Spotting brings in contacts and develops them; "
                     "an officer Handling meets the agents and contacts you have given him (Contacts, 'Case officer'); an officer on Support forms your countersurveillance team.\n\n"
                     "Every officer who watches your back sees where you go and whom you meet. Each file shows what its officer knows of your work.",
                     rgb(C_INK_FADED), F.small, nullptr, 6);
    }
    docEnd();
    ImGui::EndGroup();
}

// ============================================================================ SURVEILLANCE LOG
void App::tabSurveillance() {
    GameState& g = sim.g;
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float leftW = std::floor(avail.x * 0.62f);
    float carsH = std::floor(avail.y * 0.42f);
    ImGui::BeginGroup();
    if (docPanel("survDoc", ImVec2(leftW, avail.y - carsH - 10 * S), C_LEDGER, 12, "Surveillance checks", "Every approach: what you checked, and what you saw")) {
        ImGui::PushFont(F.ui);
        if (ImGui::BeginTable("surv", 8, TBL, ImVec2(0, ImGui::GetContentRegionAvail().y))) {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn("Date", 0, 1.1f);
            ImGui::TableSetupColumn("Time", 0, 1);
            ImGui::TableSetupColumn("District", 0, 1.3f);
            ImGui::TableSetupColumn("Act", 0, 2.4f);
            ImGui::TableSetupColumn("Check made", 0, 2.8f);
            ImGui::TableSetupColumn("Seen", 0, 1.1f);
            ImGui::TableSetupColumn("Outcome", 0, 1.1f);
            ImGui::TableSetupColumn("Zenit that morning", 0, 3.0f);
            uiHeaders();
            ImGuiListClipper cl;
            cl.Begin((int)g.sdrLog.size());
            while (cl.Step())
                for (int r = cl.DisplayStart; r < cl.DisplayEnd; r++) {
                    SdrLog& l = g.sdrLog[g.sdrLog.size() - 1 - r];
                    auto z = g.zenit.find(l.day);
                    ImGui::TableNextRow();
                    cell(fmtShort(l.day)); cell(BLOCK_LABEL[l.block]); cell(sim.T().district[l.district]); cell(l.act); cell(l.route);
                    cellCol(l.signs == 0 ? "nothing" : l.signs == 1 ? "POSSIBLE" : "CONFIRMED", l.signs ? rgb(C_RED) : rgb(C_INK));
                    cellCol(l.abort ? "ABORTED" : "went ahead", l.abort ? rgb(C_RED) : rgb(C_INK));
                    cell(z == g.zenit.end() ? std::string("") : z->second);
                }
            ImGui::EndTable();
        }
        ImGui::PopFont();
    }
    docEnd();
    ImGui::Dummy(ImVec2(1, 10 * S - ImGui::GetStyle().ItemSpacing.y));
    vehicleCards(leftW, carsH);
    ImGui::EndGroup();
    ImGui::SameLine(0, 16 * S);
    float rw = ImGui::GetContentRegionAvail().x;
    if (docPanel("survText", ImVec2(rw, avail.y), C_PAPER, 16, "The watchers", nullptr)) {
        {   // your own pattern over the last ninety days, as the log shows it - and as their analysts may be seeing it
            Sim::Pattern pt = sim.myPattern(90);
            ImDrawList* dl = ImGui::GetWindowDrawList();
            ImVec2 o = ImGui::GetCursorScreenPos();
            dl->AddText(F.bold, F.bold->FontSize, o, rgb(C_INK), "YOUR OWN PATTERN: LAST 90 DAYS");
            std::string pw = "Operational acts: " + std::to_string(pt.n) + ".  Predictability: " + sim.patternWord(pt) + ".";
            bool bad = pt.n >= 3 && sim.patternWord(pt).find("varied") == std::string::npos;
            dl->AddText(F.small, F.small->FontSize, o + ImVec2(0, F.bold->FontSize + 4 * S), rgb(bad ? C_RED : C_INK_FADED), pw.c_str());
            float gy = o.y + F.bold->FontSize + F.small->FontSize + 14 * S, cw = std::min(34 * S, (ImGui::GetContentRegionAvail().x - 90 * S) / 7), ch = 18 * S;
            int mx = 1;
            for (auto& row : pt.grid) for (int v : row) mx = std::max(mx, v);
            for (int d = 0; d < 7; d++) {
                const char* dn = DOW[d];
                dl->AddText(F.small, F.small->FontSize, ImVec2(o.x + 84 * S + d * cw + 4 * S, gy), rgb(C_INK_FADED), dn);
                for (int b = 0; b < 3; b++) {
                    ImVec2 a(o.x + 84 * S + d * cw, gy + F.small->FontSize + 4 * S + b * ch), z = a + ImVec2(cw - 3 * S, ch - 3 * S);
                    int v = pt.grid[d][b];
                    dl->AddRectFilled(a, z, v ? rgb(C_PENCIL_RED, 0.18f + 0.72f * v / mx) : rgb(C_RULE, 0.15f));
                    if (v) { std::string n = std::to_string(v); dl->AddText(F.small, F.small->FontSize, a + ImVec2(4 * S, 1 * S), rgb(v * 2 > mx ? 0xFFFFFFu : (unsigned)C_INK), n.c_str()); }
                }
            }
            for (int b = 0; b < 3; b++) dl->AddText(F.small, F.small->FontSize, ImVec2(o.x, gy + F.small->FontSize + 4 * S + b * ch + 1 * S), rgb(C_INK_FADED), BLOCK_LABEL[b]);
            float ty = gy + F.small->FontSize + 8 * S + 3 * ch;
            if (pt.topDist >= 0) {
                std::string dd = "Most used district: " + std::string(sim.T().district[pt.topDist]) + fstr(" (%d of %d)", pt.topDistN, pt.n);
                dl->AddText(F.small, F.small->FontSize, ImVec2(o.x, ty), rgb(C_INK_FADED), dd.c_str());
            }
            ImGui::Dummy(ImVec2(10, ty - o.y + F.small->FontSize + 10 * S));
            if (ImGui::IsItemHovered() && cfg.tooltips) ImGui::SetTooltip("Every operational act of yours over the last ninety days, by weekday and time of day.\nThe other side's analysts build the same table from what their teams see. A dark square is where they will be waiting.");
        }
        if (!g.tailName.empty()) {     // the face you have come to know
            ImGui::PushFont(F.bold);
            ImGui::TextColored(rgb4(C_INK), "THE ONE YOU CALL %s", [&] { std::string u = g.tailName; for (auto& c : u) c = (char)toupper((unsigned char)c); return u; }().c_str());
            ImGui::PopFont();
            ImGui::PushFont(F.small);
            ImGui::PushTextWrapPos(0);
            std::string t = fstr("Seen on the teams behind you %d time%s this posting", g.tailSeen, g.tailSeen == 1 ? "" : "s") + (g.tailDay >= 0 ? ", last on " + fmtShort(g.tailDay) + "." : std::string("."))
                            + (g.tailStage == 2 ? " You have met him face to face." : " He knows your habits better each time: the teams he is on are harder to see.");
            ImGui::TextColored(rgb4(g.tailSeen >= 5 ? C_RED : C_INK_FADED), "%s", t.c_str());
            ImGui::PopTextWrapPos();
            ImGui::PopFont();
            ImGui::Dummy(ImVec2(1, 6 * S));
        }
        if (g.oppStage > 0 && !g.oppName.empty()) {     // the opposite number, who follows your career
            ImGui::PushFont(F.bold);
            std::string u = "YOUR OPPOSITE NUMBER: " + g.oppName;
            for (auto& c : u) c = (char)toupper((unsigned char)c);
            ImGui::TextColored(rgb4(C_INK), "%s", u.c_str());
            ImGui::PopFont();
            uiRec("oppFile");
            ImGui::PushFont(F.small);
            ImGui::PushTextWrapPos(0);
            ImGui::TextColored(rgb4(C_INK_FADED), "%s", (std::string(1, (char)toupper(g.oppLook[0])) + g.oppLook.substr(1) + ". "
                + (g.oppStage >= 5 ? "The last round has been played." : g.oppScore > 0 ? fstr("You are ahead of him (%+d).", g.oppScore) : g.oppScore < 0 ? fstr("He is ahead of you (%+d).", g.oppScore) : std::string("Even, so far."))).c_str());
            for (auto& l : g.oppFile) { ImGui::Bullet(); ImGui::TextUnformatted(l.c_str()); }
            ImGui::PopTextWrapPos();
            ImGui::PopFont();
            ImGui::Dummy(ImVec2(1, 6 * S));
        }
        int key = 0;
        for (int i = (int)g.sdrLog.size() - 1; i >= 0; i--) if (g.sdrLog[i].signs > 0) { key = g.sdrLog[i].day; break; }
        float pw = std::min(ImGui::GetContentRegionAvail().x - 70 * S, 250 * S);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 pp = ImGui::GetCursorScreenPos() + ImVec2(10 * S, 20 * S);
        photo(dl, scenePhoto(key + 1, art::SC_WATCHERS), pp, ImVec2(pw, pw * 0.75f), -1.8f, S, true);
        pencil(dl, pp + ImVec2(pw + 14 * S, pw * 0.3f), key > 0 ? fmtShort(key) : std::string("?"), rgb(C_PENCIL_RED, 0.85f), -6, F.hand);
        ImGui::Dummy(ImVec2(pw, pw * 0.75f + 40 * S));
        uiTyped(sim.survSummary(), rgb(C_INK), F.small, [](const std::string& l, ImU32& c, ImFont*& f) {
            if (heading(l) && !has(l, "  ")) f = F.bold;
            if (has(l, "priority target") || has(l, "stand down")) c = rgb(C_RED);
        }, 31);
    }
    docEnd();
}

// ============================================================================ THE WATCHERS' CARS
static unsigned carColour(const std::string& c) {
    return c == "grey" ? 0x8A8D90 : c == "dark blue" ? 0x2C3E66 : c == "beige" ? 0xD2C29A : c == "dark green" ? 0x2F5135 : c == "black" ? 0x262626
         : c == "white" ? 0xECEBE4 : c == "maroon" ? 0x6B1E24 : c == "light blue" ? 0x8DB4D2 : 0x6A4A32;
}

void App::vehicleCards(float w, float height) {
    GameState& g = sim.g;
    if (!docPanel("cars", ImVec2(w, height), C_MANILA, 12, "The watchers' cars", "A car you know by its plate is a team you spot at once")) { docEnd(); return; }
    if (g.watchers.empty()) {
        uiTyped("Nothing logged yet. Each time you see surveillance (or think you do) the car goes into this file. Some will be theirs, some will be a dentist's. "
                "Line KR checks one entry a month. A car whose plate you know is recognised at once; the watchers change their plates every few months.",
                rgb(C_INK_FADED), F.small, nullptr, 3);
        docEnd();
        return;
    }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float cw = 214 * S, ch = 150 * S, gap = 12 * S;
    int perRow = std::max(1, (int)((ImGui::GetContentRegionAvail().x + gap) / (cw + gap)));
    int shown = 0;
    // newest first; struck-off entries last
    std::vector<const Watcher*> list;
    for (int pass = 0; pass < 2; pass++)
        for (int i = (int)g.watchers.size() - 1; i >= 0; i--) if (g.watchers[i].struck == (pass == 1)) list.push_back(&g.watchers[i]);
    for (const Watcher* wp : list) {
        const Watcher& v = *wp;
        if (shown % perRow) ImGui::SameLine(0, gap);
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::PushID(v.id);
        ImGui::BeginGroup();
        sheet(dl, p, p + ImVec2(cw, ch), rgb(v.struck ? 0xE9E3D2 : 0xF8F4E4), S, true);
        for (float ly = p.y + 64 * S; ly < p.y + ch - 26 * S; ly += 16 * S) dl->AddLine(ImVec2(p.x + 4 * S, ly), ImVec2(p.x + cw - 4 * S, ly), rgb(0x7A9CC6, 0.25f), 1);
        carSketch(dl, p + ImVec2(cw * 0.36f, 30 * S), cw * 0.56f, rgb(carColour(v.colour), v.struck ? 0.35f : 0.9f), era(), (uint32_t)v.id);
        // the number plate, in the local style
        int th = g.theatre;
        bool dark = th == TH_LONDON || th == TH_MOSCOW || th == TH_DELHI || th == TH_VIENNA || th == TH_HELSINKI || th == TH_ROME;
        ImVec2 pa = p + ImVec2(cw * 0.66f, 14 * S);
        ImVec2 ts = F.bold->CalcTextSizeA(F.small->FontSize, FLT_MAX, 0, v.plate.c_str());
        ImVec2 pb = pa + ImVec2(ts.x + 10 * S, ts.y + 4 * S);
        if (pb.x > p.x + cw - 6 * S) { pa.x -= pb.x - (p.x + cw - 6 * S); pb.x = p.x + cw - 6 * S; }
        dl->AddRectFilled(pa, pb, rgb(dark ? 0x1C1C1C : (th == TH_WASHINGTON ? 0xF4F1E6 : 0xF7F7F2)), 2 * S);
        dl->AddRect(pa, pb, rgb(0x1C1C1C), 2 * S, 0, 1.2f);
        dl->AddText(F.bold, F.small->FontSize, pa + ImVec2(5 * S, 2 * S), dark ? rgb(0xE8E8E0) : (th == TH_WASHINGTON ? rgb(0x1E3A6E) : rgb(0x111111)), v.plate.c_str());
        float y = p.y + 66 * S;
        std::string l1 = v.colour + " " + v.make;
        std::string l2 = fstr("seen %d time%s; last ", v.seen, v.seen == 1 ? "" : "s") + fmtShort(v.lastDay);
        std::string l3;
        for (int d : v.districts) l3 += (l3.empty() ? "" : ", ") + std::string(sim.T().district[d]);
        dl->PushClipRect(p, p + ImVec2(cw - 4 * S, ch), true);
        ImU32 ink = rgb(C_INK, v.struck ? 0.45f : 1);
        typeLine(dl, F.small, F.small->FontSize, ImVec2(p.x + 10 * S, y - 2 * S), ink, l1.c_str(), l1.c_str() + l1.size(), (uint32_t)v.id);
        typeLine(dl, F.tiny, F.tiny->FontSize, ImVec2(p.x + 10 * S, y + 16 * S), ink, l2.c_str(), l2.c_str() + l2.size(), (uint32_t)v.id + 1);
        typeLine(dl, F.tiny, F.tiny->FontSize, ImVec2(p.x + 10 * S, y + 32 * S), ink, l3.c_str(), l3.c_str() + l3.size(), (uint32_t)v.id + 2);
        dl->PopClipRect();
        ImVec2 sp = p + ImVec2(cw - 56 * S, ch - 22 * S);
        if (v.kr == 1) stamp(dl, sp, "ИХ", rgb(C_RED, 0.8f), -8, F.stamp, 17 * S, 1, "KR: THEIRS");
        else if (v.kr == 2) stamp(dl, sp, "ЧАСТНАЯ", rgb(C_VIOLET, 0.8f), 6, F.stamp, 15 * S, 0, "KR: PRIVATE");
        else if (v.kr == 3) stamp(dl, sp, "СНЯТА", rgb(C_INK, 0.7f), -5, F.stamp, 15 * S, 0, "KR: OUT OF USE");
        if (v.struck) {
            dl->AddLine(p + ImVec2(12 * S, 10 * S), p + ImVec2(cw - 12 * S, ch - 30 * S), rgb(C_PENCIL_RED, 0.6f), 2 * S);
            dl->AddLine(p + ImVec2(cw - 12 * S, 10 * S), p + ImVec2(12 * S, ch - 30 * S), rgb(C_PENCIL_RED, 0.6f), 2 * S);
        }
        ImGui::SetCursorScreenPos(p + ImVec2(8 * S, ch - 26 * S));
        ImGui::PushFont(F.uiSmall);
        if (uiSmallButton(v.struck ? "Restore" : "Strike off")) sim.strikeWatcher(v.id, !v.struck);
        uiRec(fstr("car:%d", shown));
        ImGui::PopFont();
        ImGui::SetCursorScreenPos(p);
        ImGui::Dummy(ImVec2(cw, ch));
        ImGui::EndGroup();
        ImGui::PopID();
        shown++;
    }
    docEnd();
}

// ============================================================================ RETURNS
namespace {
/** One chart on graph paper. xs: month index -> x; the caller draws the series. */
struct Chart {
    ImVec2 a, b;           // the plotting area
    int n;                 // months
    float lo, hi;
    float X(int i) const { return n <= 1 ? a.x : a.x + (b.x - a.x) * i / (float)(n - 1); }
    float Y(float v) const { return b.y - (b.y - a.y) * clampf((v - lo) / (hi - lo), 0, 1); }
};
void graphPaper(ImDrawList* dl, ImVec2 a, ImVec2 b, float S) {
    dl->AddRectFilled(a, b, rgb(0xF4EFDF));
    float step = 5 * S;
    int k = 0;
    for (float x = a.x; x <= b.x; x += step, k++) dl->AddLine(ImVec2(x, a.y), ImVec2(x, b.y), rgb(0xD9845B, k % 5 ? 0.12f : 0.30f), 1);
    k = 0;
    for (float y = a.y; y <= b.y; y += step, k++) dl->AddLine(ImVec2(a.x, y), ImVec2(b.x, y), rgb(0xD9845B, k % 5 ? 0.12f : 0.30f), 1);
    dl->AddRect(a, b, rgb(0xB0603C, 0.6f));
}
}  // namespace

void App::tabReturns() {
    GameState& g = sim.g;
    ImVec2 avail = ImGui::GetContentRegionAvail();
    if (!docPanel("returns", ImVec2(avail.x, avail.y), C_PAPER, 18, "Results", "Monthly figures for the whole career: hover over a chart to read a month", ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) { docEnd(); return; }
    const auto& M = g.months;
    if (M.size() < 2) {
        uiTyped("The first returns are made at the end of your first month at a station. From then on every month is entered here: the material Centre graded, "
                "the people you found, the agents on your books, your standing with your chief and with Centre, and what Line KR thinks the other side thinks of you.",
                rgb(C_INK_FADED), F.body, nullptr, 2);
        docEnd();
        return;
    }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 o = ImGui::GetCursorScreenPos();
    ImVec2 area = ImGui::GetContentRegionAvail();
    int n = (int)M.size();
    float gapX = 26 * S, gapY = 30 * S;
    float cw = (area.x - gapX) / 2, chh = (area.y - gapY - 8 * S) / 2;
    float mouseX = ImGui::GetIO().MousePos.x;
    int hover = -1;
    struct Panel { const char* ru; const char* en; };
    Panel P[4] = {{"Material", "graded (bars) and its worth (line)"}, {"Standing", "with your chief (ink) and with Centre (red)"},
                  {"Agents", "on your books (line), and new contacts (bars)"}, {"The watchers", "Line KR's view of their interest in you"}};
    float maxRolls = 1, maxValue = 1, maxAgents = 1, maxSpot = 1;
    for (auto& m : M) { maxRolls = std::max(maxRolls, (float)m.rolls); maxValue = std::max(maxValue, m.value); maxAgents = std::max(maxAgents, (float)m.agents); maxSpot = std::max(maxSpot, (float)m.spotted); }
    for (int k = 0; k < 4; k++) {
        ImVec2 pa = o + ImVec2((k % 2) * (cw + gapX), (k / 2) * (chh + gapY));
        ImVec2 pb = pa + ImVec2(cw, chh);
        dl->AddText(F.uiBold, F.uiBold->FontSize, pa, rgb(C_INK), P[k].ru);
        float tw = F.uiBold->CalcTextSizeA(F.uiBold->FontSize, FLT_MAX, 0, P[k].ru).x;
        dl->AddText(F.uiSmall, F.uiSmall->FontSize, ImVec2(pa.x + tw + 8 * S, pa.y + F.uiBold->Ascent - F.uiSmall->Ascent), rgb(0x6A6256), P[k].en);
        ImVec2 ga = pa + ImVec2(44 * S, F.stamp->FontSize + 6 * S), gb = pb - ImVec2(6 * S, 22 * S);
        graphPaper(dl, ga, gb, S);
        float bw = std::min(24 * S, std::max(1.5f, (gb.x - ga.x - 12 * S) / n * 0.7f));
        float inset = std::max(6 * S, bw / 2 + 3 * S);
        Chart c{ga + ImVec2(inset, 8 * S), gb - ImVec2(inset, 4 * S), n, 0, 1};
        // the postings, as bands with the city's name
        int start = 0;
        for (int i = 1; i <= n; i++) {
            if (i < n && M[i].theatre == M[start].theatre) continue;
            float x0 = c.X(start), x1 = c.X(i - 1);
            if (start > 0) for (float y = ga.y; y < gb.y; y += 6 * S) dl->AddLine(ImVec2(x0 - 1, y), ImVec2(x0 - 1, y + 3 * S), rgb(C_INK, 0.45f), 1);
            const char* city = THEATRES[M[start].theatre].city;
            if (x1 - x0 > 50 * S) dl->AddText(F.uiSmall, F.uiSmall->FontSize, ImVec2(x0 + 4 * S, gb.y + 3 * S), rgb(C_INK_FADED), city);
            start = i;
        }
        auto polyline = [&](const std::vector<ImVec2>& pts, ImU32 col, float th) { if (pts.size() > 1) dl->AddPolyline(pts.data(), (int)pts.size(), col, 0, th); };
        // a scale in round numbers: sets c.hi to a whole number of steps and labels them
        auto axis = [&](float maxV) {
            static const float STEPS[] = {1, 2, 5, 10, 20, 50, 100, 200, 500, 1000, 2000, 5000};
            float step = STEPS[0];
            for (float s2 : STEPS) { step = s2; if (maxV / s2 <= 5) break; }
            c.hi = std::max(step, std::ceil(maxV / step) * step);
            for (float v = 0; v <= c.hi + 0.01f; v += step) {
                std::string s = fstr("%.0f", v);
                float sw = F.tiny->CalcTextSizeA(F.tiny->FontSize, FLT_MAX, 0, s.c_str()).x;
                dl->AddText(F.tiny, F.tiny->FontSize, ImVec2(ga.x - sw - 4 * S, c.Y(v) - F.tiny->FontSize / 2), rgb(C_INK_FADED), s.c_str());
            }
        };
        if (k == 0) {
            axis(maxRolls);
            for (int i = 0; i < n; i++) if (M[i].rolls) dl->AddRectFilled(ImVec2(c.X(i) - bw / 2, c.Y((float)M[i].rolls)), ImVec2(c.X(i) + bw / 2, c.b.y), rgb(0x6F7C8C, 0.55f));
            std::vector<ImVec2> pts;
            for (int i = 0; i < n; i++) pts.push_back(ImVec2(c.X(i), c.b.y - (c.b.y - c.a.y) * clampf(M[i].value / (maxValue * 1.15f), 0, 1)));
            polyline(pts, rgb(C_RED, 0.9f), 1.8f * S);
        } else if (k == 1) {
            c.hi = 100;
            static const char* const BAND[] = {"poor", "fair", "good", "v.good", "excel."};
            for (int t = 0; t < 5; t++) dl->AddText(F.tiny, F.tiny->FontSize, ImVec2(ga.x - 42 * S, c.Y(t * 20 + 10.f) - F.tiny->FontSize / 2), rgb(C_INK_FADED), BAND[t]);
            std::vector<ImVec2> a1, a2;
            for (int i = 0; i < n; i++) { a1.push_back(ImVec2(c.X(i), c.Y(M[i].rez))); a2.push_back(ImVec2(c.X(i), c.Y(M[i].centre))); }
            polyline(a1, rgb(C_INK, 0.85f), 1.8f * S);
            polyline(a2, rgb(C_RED, 0.9f), 1.8f * S);
        } else if (k == 2) {
            axis(std::max(maxAgents, maxSpot));
            for (int i = 0; i < n; i++) if (M[i].spotted) dl->AddRectFilled(ImVec2(c.X(i) - bw / 2, c.Y((float)M[i].spotted)), ImVec2(c.X(i) + bw / 2, c.b.y), rgb(0x8C9A6E, 0.55f));
            std::vector<ImVec2> pts;
            for (int i = 0; i < n; i++) {
                if (i > 0) pts.push_back(ImVec2(c.X(i), c.Y((float)M[i - 1].agents)));
                pts.push_back(ImVec2(c.X(i), c.Y((float)M[i].agents)));
            }
            polyline(pts, rgb(C_INK, 0.9f), 1.8f * S);
        } else {
            c.lo = -0.5f; c.hi = 3.5f;
            static const char* const KR[] = {"not seen", "periodic", "regular", "priority"};
            for (int t = 0; t < 4; t++) dl->AddText(F.tiny, F.tiny->FontSize, ImVec2(ga.x - 44 * S, c.Y((float)t) - F.tiny->FontSize / 2), rgb(C_INK_FADED), KR[t]);
            std::vector<ImVec2> pts;
            int last = -1;
            for (int i = 0; i < n; i++) {
                if (M[i].kr < 0 || (i > 0 && M[i].theatre != M[i - 1].theatre)) { polyline(pts, rgb(C_PENCIL_BLUE, 0.9f), 2 * S); pts.clear(); last = -1; if (M[i].kr < 0) continue; }
                int band = M[i].kr < 22 ? 0 : M[i].kr < 45 ? 1 : M[i].kr < 68 ? 2 : 3;
                if (last >= 0) pts.push_back(ImVec2(c.X(i), c.Y((float)last)));
                pts.push_back(ImVec2(c.X(i), c.Y((float)band)));
                last = band;
            }
            polyline(pts, rgb(C_PENCIL_BLUE, 0.9f), 2 * S);
        }
        if (mouseX >= c.a.x - bw && mouseX <= c.b.x + bw && ImGui::IsMouseHoveringRect(ga, gb)) {
            hover = (int)std::lround((mouseX - c.a.x) / std::max(1.f, c.b.x - c.a.x) * (n - 1));
            hover = std::max(0, std::min(n - 1, hover));
            dl->AddLine(ImVec2(c.X(hover), ga.y), ImVec2(c.X(hover), gb.y), rgb(C_INK, 0.5f), 1);
        }
    }
    ImGui::Dummy(area);
    if (hover >= 0) {
        const MonthRec& m = M[hover];
        Date d = dateOf(m.day);
        static const char* const KR[] = {"not noticed", "periodic coverage", "regular coverage", "priority target"};
        ImGui::SetTooltip("%s %d: %s\nMaterial graded: %d (worth %.0f)\nMeetings: %d   aborted acts: %d\nNew contacts: %d   agents on the books: %d\nStanding: chief %s, Centre %s\nLine KR: %s\nCash at the month's end: %d %s",
                          MONTH[d.m], d.y, THEATRES[m.theatre].city, m.rolls, m.value, m.meetings, m.aborts, m.spotted, m.agents, word(m.rez, W_STAND, 5).c_str(),
                          word(m.centre, W_STAND, 5).c_str(), m.kr < 0 ? "no assessment" : KR[m.kr < 22 ? 0 : m.kr < 45 ? 1 : m.kr < 68 ? 2 : 3], m.funds, THEATRES[m.theatre].currency);
    }
    docEnd();
}

// ============================================================================ ACCOUNTS
// ============================================================================ private life
void App::tabPrivate() {
    GameState& g = sim.g;
    const Theatre& t = sim.T();
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float leftW = std::floor(avail.x * 0.54f);
    if (docPanel("privDoc", ImVec2(leftW, avail.y), C_PAPER, 18, "Private life", "None of this is in any report")) {
        uiTyped(sim.privateText(), rgb(C_INK), F.body, [](const std::string& l, ImU32& c, ImFont*& f) {
            if (heading(l)) f = F.bold;
            if (has(l, "very bad") || has(l, "strained") || has(l, "Not taken") || has(l, "NOT FULFILLED") || has(l, "hostile")) c = rgb(C_RED);
        }, 77);
    }
    docEnd();
    ImGui::SameLine(0, 16 * S);
    if (docPanel("privAct", ImVec2(ImGui::GetContentRegionAvail().x, avail.y), C_CARD, 18, "What can be done", nullptr)) {
        if (sim.training()) { ImGui::TextUnformatted("Nothing, on the course."); docEnd(); return; }
        float W = ImGui::GetContentRegionAvail().x;
        auto head = [&](const char* s) { ImGui::Dummy(ImVec2(1, 6 * S)); ImGui::PushFont(F.uiBold); ImGui::TextUnformatted(s); ImGui::PopFont(); };
        auto hint = [&](const std::string& s) { ImGui::PushFont(F.ui); ImGui::PushStyleColor(ImGuiCol_Text, rgb4(C_INK_FADED)); ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + W - 8 * S); ImGui::TextUnformatted(s.c_str()); ImGui::PopTextWrapPos(); ImGui::PopStyleColor(); ImGui::PopFont(); };
        // ---- home
        head("AT HOME");
        if (g.wifeHere) {
            if (uiBtn(fstr("Something for the family  (%d %s)##gift", sim.P(15), t.currency).c_str())) note = sim.buyHomeGift();
            uiRec("home:gift");
            hint("Evenings and weekends at home mend things slowly; evenings out, weekends worked and escort duty wear them down. Money helps for a while.");
            std::vector<Opt> ss;
            ss.push_back({"nowhere in particular", -1});
            for (auto& s : g.sites) if (!s.retired && s.type == ST_SIGNAL && !sim.eastSide(s.district)) ss.push_back({clip(s.name, 52), s.id});
            wifeSite = g.wifeSignal;
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("Her shopping takes her past");
            if (uiCombo("##wifesig", wifeSite, ss, W - 8 * S)) { std::string r = sim.setWifeSignal(wifeSite); if (wifeSite >= 0 || g.wifeSignal != wifeSite) note = r; }
            hint("Each weekday she reads the signal site for you, which saves you the walk. It costs her something, and if they follow you they follow her.");
        } else hint("Your wife and children are in Moscow.");
        // ---- health
        head("HEALTH");
        if (uiBtn("See the Embassy doctor##doctor")) note = sim.seeDoctor();
        uiRec("home:doctor");
        hint("Late nights, receptions and drinks with colleagues all cost something. Rest days, leave, and fewer receptions put it back. An officer who is ill is tired whatever he does.");
        // ---- leave
        head("LEAVE");
        if (sim.onLeave(g.day)) hint("You are on leave. Use 'Skip ahead' to pass the days.");
        else if (g.leaveFrom > g.day) {
            if (uiBtn("Cancel the leave")) note = sim.cancelLeave();
        } else {
            std::vector<Opt> ws;
            for (int w : {2, 3, 4, 6, 8, 12, 16, 20}) ws.push_back({fstr("from %s (in %d weeks)", fmtDay(g.day + w * 7).c_str(), w), w});
            uiCombo("##leavew", leaveWeeks, ws, W * 0.62f);
            ImGui::SameLine();
            if (uiBtn("Apply for leave")) note = sim.bookLeave(g.day + leaveWeeks * 7);
            uiRec("home:leave");
            hint("Thirty days in the Union, once a year after the first eight months. Nothing you ordered for those days is done; agreed meetings move to your return; nobody empties your drops. "
                 "You come back rested, with things mended at home, and you may call on people at Centre.");
        }
        // ---- money
        head("YOUR OWN MONEY");
        {
            Flow fl;
            if (fl.btn(fstr("Buy something for Moscow  (%d %s)##goods", sim.P(40), t.currency).c_str())) note = sim.buyGoods();
            uiRec("home:goods");
            if (fl.btn(fstr("%s  (%d %s)##chief", t.role < 3 ? "A present for the Rezident" : "A parcel for the head of department", sim.P(30), t.currency).c_str())) note = sim.giftChief();
            for (int k = 0; k < 3; k++)
                if (!(g.assets & (1 << k)) && fl.btn(fstr("%s  (%d %s)##asset%d", ASSET_LABEL[k], sim.P(ASSET_COST[k]), t.currency, k).c_str())) note = sim.buyAsset(k);
        }
        hint("Things bought here are worth three times as much in Moscow: as presents to the people who decide your next posting, or in a commission shop. Both happen on leave.");
        std::vector<Opt> sk = {{"nothing: every agent gets what he signs for", 0}, {"a tenth of what you hand them", 1}, {"a fifth", 2}, {"three tenths", 3}};
        skimSel = g.skim;
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Keep back from the agents' money");
        if (uiCombo("##skim", skimSel, sk, W - 8 * S)) {
            if (skimSel > g.skim) {
                int v = skimSel;
                confirmText = "Keep back part of what your agents are paid?\n\nThe agent signs for the whole sum, so the books balance. He knows, of course, and it does not make him love you; an agent who is really theirs tells them; "
                              "an auditor who compares receipts with what agents say may find it; and an agent handed to another officer may tell him. A small sum is a reprimand. A large one is the end of a career, unless somebody at Centre speaks for you.";
                confirmAction = [this, v]() { note = sim.setSkim(v); };
            } else note = sim.setSkim(skimSel);
        }
        // ---- the other side: a double agent, for them or for us
        if (!g.internal && t.slot >= 0) {
            head("THE OTHER SIDE");
            std::string no = sim.westBlocked();
            if (!no.empty()) hint(no + (g.west == 1 || g.west == 2 || g.west == 4 ? "  (Thursdays, on the left.)" : ""));
            else {
                hint("Become a double agent. Work for them in secret, from inside, until they bring you out, or the mole hunt finds you. "
                     "Or let Centre send you to them as a false traitor, and learn what they know of us.");
                static const char* const HOW[] = {"An unsigned letter to their station##west0", "A word with their man at a reception##west1", "Walk into their Embassy##west2"};
                static const char* const WHY[] = {
                    "Slow (one to three weeks) and the safest; they may well take it for a provocation and never answer.",
                    "About a week. They usually answer. A colleague may notice you talking to him.",
                    "They answer tomorrow, and almost always yes. Our own people photograph everyone who goes in at that gate."};
                Flow fl;
                for (int k = 0; k < 3; k++)
                    if (fl.btn(HOW[k])) {
                        confirmText = std::string("Offer yourself to ") + t.adversary + "?\n\n" + WHY[k] + "\n\nThis is treason. If they accept, you will meet them in secret, give them what you choose, "
                                      "and ask them for an escape plan. Directorate K will start to hunt for the leak; friends at the station slow it down. It ends with your escape, or with a summons home.";
                        confirmAction = [this, k]() { note = sim.offerToWest(k); };
                    }
                uiRec("home:west");
                if (uiBtn("Propose to Line KR: offer yourself to them on Centre's orders##dangle")) {
                    confirmText = "Propose an operational game in which you pose as a traitor?\n\nIf Centre sanctions it, you will be put in their way, and lunch with their man on Thursdays. "
                                  "You give him Centre's prepared material and try to learn what they know about us. They will test you hard; Centre will wonder whose side you are on if it takes too long.";
                    confirmAction = [this]() { note = sim.proposeDangle(); };
                }
                uiRec("home:dangle");
            }
        }
    }
    docEnd();
}

void App::tabAccounts() {
    GameState& g = sim.g;
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float leftW = std::floor(avail.x * 0.56f);
    if (docPanel("accDoc", ImVec2(leftW, avail.y), C_LEDGER, 12, "Cash book", "Operational funds")) {
        ImGui::PushFont(F.ui);
        if (ImGui::BeginTable("acc", 5, TBL, ImVec2(0, ImGui::GetContentRegionAvail().y))) {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn("Date", 0, 1.2f);
            ImGui::TableSetupColumn("Entry", 0, 6);
            ImGui::TableSetupColumn("Out", 0, 0.9f);
            ImGui::TableSetupColumn("In", 0, 0.9f);
            ImGui::TableSetupColumn("Balance", 0, 1);
            uiHeaders();
            ImGuiListClipper cl;
            cl.Begin((int)g.ledger.size());
            while (cl.Step())
                for (int r = cl.DisplayStart; r < cl.DisplayEnd; r++) {
                    Ledger& l = g.ledger[g.ledger.size() - 1 - r];
                    ImGui::TableNextRow();
                    cell(fmtShort(l.day)); cell(l.what);
                    cellCol(l.amt < 0 ? fstr("%d", -l.amt) : std::string(""), rgb(C_RED));
                    cell(l.amt > 0 ? fstr("%d", l.amt) : std::string(""));
                    cellCol(fstr("%d", l.bal), l.bal < 0 ? rgb(C_RED) : rgb(C_INK));
                }
            ImGui::EndTable();
        }
        ImGui::PopFont();
    }
    docEnd();
    ImGui::SameLine(0, 16 * S);
    ImVec2 p = ImGui::GetCursorScreenPos();
    float rw = ImGui::GetContentRegionAvail().x;
    if (docPanel("accText", ImVec2(rw, avail.y), C_PAPER, 16, "Account", nullptr)) {
        uiTyped(sim.accSummary(), rgb(C_INK), F.small, [](const std::string& l, ImU32&, ImFont*& f) { if (heading(l)) f = F.bold; }, 41);
    }
    docEnd();
    const Theatre& t = sim.T();
    cash(ImGui::GetWindowDrawList(), p + ImVec2(rw - 70 * S, 70 * S), 70 * S, curSym(t.currency));
}

// ============================================================================ CAREER, MANUAL
/** A decoration's ribbon, in its colours (near enough), for the ribbon bar. */
static void ribbon(ImDrawList* dl, ImVec2 a, ImVec2 b, const std::string& aw) {
    struct R { const char* key; unsigned base; unsigned stripe; int stripes; };
    static const R RS[] = {
        {"Red Banner", 0xB81D23, 0xF2F2F2, 2}, {"Red Star", 0x7A1418, 0x9A9A9A, 1}, {"Impeccable", 0x2D4F8E, 0xC9B458, 2},
        {"Military Merit", 0x8C8C8C, 0xD8B23A, 2}, {"Distinction", 0x2F6B3A, 0xE0D7B8, 1}, {"Badge of Honour", 0xD88AA0, 0xF2F2F2, 2},
        {"Honoured", 0x26417A, 0xB81D23, 1}, {"commendation", 0x6E4B2A, 0xC9B458, 1}, {"Commended", 0x6E4B2A, 0xC9B458, 1},
        {"People and Fatherland", 0x1A1A1A, 0xD8B23A, 2}, {"Patriotic", 0xB81D23, 0xD8B23A, 2}, {"National People's Army", 0x6B6B3A, 0xD8B23A, 1}};
    R r{"", 0x7A5A2A, 0xC9B458, 1};
    for (auto& x : RS) if (aw.find(x.key) != std::string::npos) { r = x; break; }
    dl->AddRectFilled(a, b, rgb(r.base));
    float w = b.x - a.x;
    for (int k = 0; k < r.stripes; k++) {
        float cx = r.stripes == 1 ? a.x + w / 2 : a.x + w * (k == 0 ? 0.3f : 0.7f);
        dl->AddRectFilled(ImVec2(cx - w * 0.05f, a.y), ImVec2(cx + w * 0.05f, b.y), rgb(r.stripe));
    }
    dl->AddRect(a, b, rgb(0, 0.5f), 0, 0, 1);
}

void App::tabCareer() {
    GameState& g = sim.g;
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float sideW = 250 * S;
    float chartH = std::min(250 * S, avail.y * 0.38f);
    bool chart = g.phase == PH_PLAY && !sim.training() && g.stats.size() >= 2;
    if (chart) {
        ImGui::BeginGroup();
        if (docPanel("trend", ImVec2(avail.x - sideW - 16 * S, chartH), C_PAPER, 16, "This posting in numbers", nullptr)) {
            ImDrawList* cl = ImGui::GetWindowDrawList();
            ImVec2 c0 = ImGui::GetCursorScreenPos(), csz = ImGui::GetContentRegionAvail();
            float legendH = F.tiny->FontSize + 8 * S;
            ImVec2 pa = c0 + ImVec2(30 * S, 4 * S), pb = c0 + csz - ImVec2(8 * S, legendH + 16 * S);
            std::vector<const MorningFigures*> pts;
            for (auto& x : g.stats) if (x.day >= g.postStart) pts.push_back(&x);
            int d0 = g.postStart, d1 = std::max(g.day, d0 + 30);
            if (g.postEnd > d0 && g.postEnd - d1 < 120) d1 = std::max(d1, g.postEnd);
            auto X = [&](int d) { return pa.x + (pb.x - pa.x) * (float)(d - d0) / (float)std::max(1, d1 - d0); };
            auto Y = [&](float v) { return pb.y - (pb.y - pa.y) * clampf(v, 0, 100) / 100.f; };
            for (int v = 0; v <= 100; v += 25) {
                cl->AddLine(ImVec2(pa.x, Y((float)v)), ImVec2(pb.x, Y((float)v)), rgb(C_INK, v == 0 ? 0.5f : 0.12f), 1);
                std::string lb = std::to_string(v);
                cl->AddText(F.tiny, F.tiny->FontSize, ImVec2(c0.x, Y((float)v) - F.tiny->FontSize * 0.5f), rgb(C_INK, 0.55f), lb.c_str());
            }
            // month ticks along the bottom
            for (int d = d0; d <= d1; d++) {
                Date dt = dateOf(d);
                if (dt.d != 1) continue;
                cl->AddLine(ImVec2(X(d), pb.y), ImVec2(X(d), pb.y + 4 * S), rgb(C_INK, 0.5f), 1);
                if (dt.m == 1 || d - d0 < 32 || (d1 - d0) < 400) {
                    std::string ml = (dt.m == 1 ? std::to_string(dt.y) : std::string(MONTH[dt.m]).substr(0, 3));
                    cl->AddText(F.tiny, F.tiny->FontSize, ImVec2(X(d) + 2 * S, pb.y + 3 * S), rgb(C_INK, 0.55f), ml.c_str());
                }
            }
            struct Ln { const char* name; unsigned col; int what; };
            static const Ln LNS[] = {{"Centre", 0x9A2A1E, 0}, {"Your chief", 0x2B4A7A, 1}, {"Cover", 0x3E7A3A, 2}, {"Surveillance (Line KR)", 0x8A5418, 4}};
            float lx = pa.x;
            for (auto& ln : LNS) {
                if (ln.what == 1 && g.illegal) continue;
                std::vector<ImVec2> line;
                for (auto* x : pts) {
                    int v = ln.what == 0 ? x->centre : ln.what == 1 ? x->rez : ln.what == 2 ? x->cover : x->kr;
                    if (v < 0) continue;
                    line.push_back(ImVec2(X(x->day), Y((float)v)));
                }
                if (line.size() >= 2) cl->AddPolyline(line.data(), (int)line.size(), rgb(ln.col), 0, (ln.what == 4 ? 1.4f : 2.f) * S);
                float ly = pb.y + legendH + 4 * S;
                cl->AddLine(ImVec2(lx, ly + F.tiny->FontSize * 0.5f), ImVec2(lx + 16 * S, ly + F.tiny->FontSize * 0.5f), rgb(ln.col), 3 * S);
                cl->AddText(F.tiny, F.tiny->FontSize, ImVec2(lx + 20 * S, ly), rgb(C_INK), ln.name);
                lx += 30 * S + F.tiny->CalcTextSizeA(F.tiny->FontSize, FLT_MAX, 0, ln.name).x;
            }
            // today, and what the pointer is over
            cl->AddLine(ImVec2(X(g.day), pa.y), ImVec2(X(g.day), pb.y), rgb(C_INK, 0.35f), 1);
            uiInvisibleButton("trendchart", csz);
            uiRec("trendchart");
            if (ImGui::IsItemHovered() && !pts.empty()) {
                float mx = ImGui::GetIO().MousePos.x;
                const MorningFigures* best = pts.front();
                for (auto* x : pts) if (std::fabs(X(x->day) - mx) < std::fabs(X(best->day) - mx)) best = x;
                cl->AddLine(ImVec2(X(best->day), pa.y), ImVec2(X(best->day), pb.y), rgb(C_RED, 0.6f), 1);
                std::string tip = fmtDay(best->day) + fstr("\nCentre: %d    Your chief: %d    Cover: %d", best->centre, best->rez, best->cover)
                                  + (best->kr >= 0 ? fstr("\nSurveillance (Line KR's estimate): %d", best->kr) : std::string("\nSurveillance: not yet assessed"))
                                  + fstr("\nAgents of your own: %d    Funds: %d", best->agents, best->funds);
                ImGui::SetTooltip("%s", tip.c_str());
            }
        }
        docEnd();
        ImGui::Dummy(ImVec2(1, 6 * S));
    }
    if (!chart) ImGui::BeginGroup();
    float perkH = sim.training() || g.internal ? 0.f : std::min(330 * S, avail.y * 0.42f);
    if (docPanel("career", ImVec2(avail.x - sideW - 16 * S, (chart ? avail.y - chartH - 10 * S : avail.y) - (perkH > 0 ? perkH + 10 * S : 0)), C_PAPER_OLD, 22, "Service record", nullptr)) {
        uiTyped(sim.careerText(), rgb(C_INK), F.small, [](const std::string& l, ImU32& c, ImFont*& f) {
            if (heading(l)) f = F.bold;
            if (has(l, "PERSONA NON GRATA") || has(l, "RECALLED") || has(l, "YOU ARE HERE")) c = rgb(C_RED);
        }, 51);
    }
    docEnd();
    if (perkH > 0) {
        ImGui::Dummy(ImVec2(1, 4 * S));
        ImGui::PushID("perks");
        ImGui::BeginChild("perkwrap", ImVec2(avail.x - sideW - 16 * S, perkH), 0, ImGuiWindowFlags_NoBackground);
        perkPanel(perkH);
        ImGui::EndChild();
        ImGui::PopID();
    }
    ImGui::EndGroup();
    ImGui::SameLine(0, 16 * S);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    // a velvet board with the decorations, in a frame
    ImVec2 a = p, b = p + ImVec2(sideW, avail.y);
    skin::frame(dl, a, b, S);
    float bh = skin::titleBar(dl, a, sideW, S, "Decorations", nullptr);
    ImVec2 va = a + ImVec2(8 * S, bh + 6 * S), vb = b - ImVec2(8 * S, 58 * S);
    dl->AddRectFilledMultiColor(va, vb, rgb(0x55161A), rgb(0x55161A), rgb(0x2C0B0D), rgb(0x2C0B0D));
    dl->AddRect(va + ImVec2(6 * S, 6 * S), vb - ImVec2(6 * S, 6 * S), rgb(C_GOLD, 0.35f), 0, 0, 1);
    dl->AddRect(va, vb, rgb(0, 0.5f), 0, 0, 2 * S);
    float oy = va.y - a.y - 4 * S;                          // everything on the board sits below the bar
    hammerSickle(dl, ImVec2(a.x + sideW / 2, a.y + oy + 40 * S), 52 * S, rgb(C_GOLD));
    photo(dl, myPhoto(), a + ImVec2(sideW / 2 - 55 * S, oy + 78 * S), ImVec2(110 * S, 146 * S), 0, S, false);
    std::string nm = ru(g.officer);
    float nw = F.stamp->CalcTextSizeA(F.stamp->FontSize, FLT_MAX, 0, nm.c_str()).x;
    dl->AddText(F.stamp, F.stamp->FontSize, ImVec2(a.x + (sideW - nw) / 2, a.y + oy + 234 * S), rgb(C_GOLD), nm.c_str());
    float rx = F.tiny->CalcTextSizeA(F.tiny->FontSize, FLT_MAX, 0, RANK[g.rank]).x;
    dl->AddText(F.tiny, F.tiny->FontSize, ImVec2(a.x + (sideW - rx) / 2, a.y + oy + 234 * S + F.stamp->FontSize), rgb(0xF0E2C0), RANK[g.rank]);
    ImGui::SetCursorScreenPos(ImVec2(a.x + 12 * S, b.y - 46 * S));
    if (uiBtn("Export as a text file", ImVec2(sideW - 24 * S, 0))) {
        std::string nm2;
        for (char ch : g.officer) if (isalnum((unsigned char)ch)) nm2 += ch;
        std::string path = saveDir + "/Personal file of " + nm2 + ".txt";
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::u8path(saveDir), ec);
        std::ofstream f(std::filesystem::u8path(path), std::ios::binary);
        if (f) { std::string t = sim.personalFile(); f.write(t.data(), (std::streamsize)t.size()); }
        note = f ? "Your personal file, as it stands today, is written to:\n" + path : std::string("The file could not be written.");
        if (f && openFile) { f.close(); openFile(path); }
    }
    if (ImGui::IsItemHovered() && cfg.tooltips) ImGui::SetTooltip("Writes the service record, attestations, private life and notebook to a text file\nin the saved-games folder: to keep, or to show somebody.");
    ImGui::SetCursorScreenPos(ImVec2(a.x + 12 * S, b.y - 80 * S));
    if (uiBtn("The career album", ImVec2(sideW - 24 * S, 0))) openAlbum = true;
    if (ImGui::IsItemHovered() && cfg.tooltips) ImGui::SetTooltip("A page for each posting (the city, your agents' faces, the decorations)\nand the timeline of the whole career, to save or print.");
    float y = a.y + oy + 288 * S;
    if (g.awards.empty()) {
        const char* t = "no decorations yet";
        float tw = F.small->CalcTextSizeA(F.small->FontSize, FLT_MAX, 0, t).x;
        dl->AddText(F.small, F.small->FontSize, ImVec2(a.x + (sideW - tw) / 2, y + 20 * S), rgb(0xF0E2C0, 0.6f), t);
    }
    if (g.awards.size() > 3) {
        // more than the board holds as medals: the ribbon bar, worn on the tunic, five to a row; the latest three written out below
        float rw = 34 * S, rh = 12 * S, gap = 3 * S;
        int perRow = 5, n = (int)g.awards.size();
        float rowW = perRow * rw + (perRow - 1) * gap;
        for (int i = 0; i < n; i++) {
            int row = i / perRow, col = i % perRow, inRow = std::min(perRow, n - row * perRow);
            float x0 = a.x + (sideW - (inRow * rw + (inRow - 1) * gap)) / 2 + col * (rw + gap);
            ImVec2 r0(x0, y + row * (rh + gap)), r1 = r0 + ImVec2(rw, rh);
            ribbon(dl, r0, r1, g.awards[(size_t)i]);
            if (ImGui::IsMouseHoveringRect(r0, r1)) ImGui::SetTooltip("%s", g.awards[(size_t)i].c_str());
        }
        (void)rowW;
        y += ((n + perRow - 1) / perRow) * (rh + gap) + 10 * S;
        ImGui::SetCursorScreenPos(ImVec2(a.x + 14 * S, y));
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + sideW - 28 * S);
        ImGui::PushFont(F.uiSmall);
        for (size_t i = g.awards.size() >= 3 ? g.awards.size() - 3 : 0; i < g.awards.size() && ImGui::GetCursorScreenPos().y < vb.y - 30 * S; i++)
            ImGui::TextColored(rgb4(0xF0E2C0), "%s", g.awards[i].c_str());
        ImGui::PopFont();
        ImGui::PopTextWrapPos();
        y = vb.y;                                            // (the medals below are not drawn)
    }
    for (size_t i = 0; i < g.awards.size() && y < vb.y - 90 * S; i++) {
        const std::string& aw = g.awards[i];
        medal(dl, ImVec2(a.x + 50 * S, y + 50 * S), 56 * S, has(aw, "Banner"));
        ImGui::SetCursorScreenPos(ImVec2(a.x + 92 * S, y + 22 * S));
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + sideW - 104 * S);
        ImGui::PushFont(F.uiSmall);
        ImGui::TextColored(rgb4(0xF0E2C0), "%s", aw.c_str());
        ImGui::PopFont();
        ImGui::PopTextWrapPos();
        y += 104 * S;
    }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(sideW, avail.y));
}


// ============================================================================ CASE BOARD
/**
 * A cork board on the wall of your office: the officers of the station on the left, your agents and
 * the people you are developing in the middle, the sites on the right - and string between them for
 * everything your own files say one knows of the other. Nothing hidden is used: a red string is only
 * drawn where the file records that an officer knows of a man or a place.
 */
void App::tabBoard() {
    GameState& g = sim.g;
    struct Card { int kind, id; ImVec2 c; float w, h; std::string name, sub; ImU32 flag; std::string flagTxt, more; };
    struct Link { int a, b, kind; };      // kind 0: knows of (red string), 1: his communications plan (black thread), 2: runs him (heavy)
    enum { K_OFF, K_AGENT, K_CONTACT, K_SITE };
    std::vector<Card> cards;
    std::vector<Link> links;
    std::map<long long, int> at;
    auto key = [](int kind, int id) { return (long long)kind * 1000000 + id; };
    auto inPlan = [](const Person& p, int sid) { return p.dropSite == sid || p.signalSite == sid || std::find(p.meetSites.begin(), p.meetSites.end(), sid) != p.meetSites.end(); };

    // ---- who goes on the board
    static const char* const OROLE[] = {"Rezident", "Security (Line KR)", "Technical officer", "Colleague", "Your officer"};
    for (auto& o : g.officers) {
        if (o.gone) continue;
        int n = 0;
        for (auto& p : g.persons) if (p.live() && (p.handler == o.id || std::find(p.witting.begin(), p.witting.end(), o.id) != p.witting.end())) n++;
        Card c{K_OFF, o.id, {}, 0, 0, o.title(), n ? fstr("knows %d of yours", n) : std::string("knows none of yours"), 0, "", OROLE[std::max(0, std::min(4, o.role))]};
        if (n >= 3) { c.flag = rgb(0xD08A2A); c.flagTxt = "knows a great deal"; }
        for (auto& f : o.file) if (has(f, "stake-out was waiting")) { c.flag = rgb(0xC0392B); c.flagTxt = "a marked card was answered"; }
        cards.push_back(c);
    }
    for (int pass = 0; pass < 2; pass++)
        for (auto& p : g.persons) {
            if (!p.live() || (pass == 0) != (p.stage == AGENT)) continue;
            Card c{pass == 0 ? K_AGENT : K_CONTACT, p.id, {}, 0, 0, p.label(), "", 0, "", p.label() == p.name ? std::string("") : p.name};
            c.sub = pass == 0 ? (p.handler ? "run by " + sim.handlerName(p) : std::string("run by you")) + std::string(": ") + SECTOR_SHORT[p.sector]
                              : std::string(STAGE_LABEL[p.stage]) + ": " + word(p.rapport, W_RAPPORT, 5);
            int queried = 0;
            for (auto& x : g.rolls) if (x.agentId == p.id && has(x.grade, "queried")) queried++;
            bool seen = false;
            for (auto& f : p.file) if (has(f, "SURVEILLANCE OBSERVED") || has(f, "KNOWN TO THE ADVERSARY") || has(f, "observed by the adversary")) seen = true;
            Site* sg = sim.site(p.signalSite);
            if (sg && sg->markSeen == 2) { c.flag = rgb(0xC0392B); c.flagTxt = "DANGER signal seen"; }
            else if (p.verify == 3 && p.verifyResult != "CONSISTENT") { c.flag = rgb(0xC0392B); c.flagTxt = "failed verification"; }
            else if (seen) { c.flag = rgb(0xC0392B); c.flagTxt = "seen with you by the other side"; }
            else if (queried) { c.flag = rgb(0xD08A2A); c.flagTxt = fstr("%d item%s queried by Centre", queried, queried == 1 ? "" : "s"); }
            else if (p.traceBad) { c.flag = rgb(0xD08A2A); c.flagTxt = "adverse trace"; }
            cards.push_back(c);
        }
    for (auto& s : g.sites) {
        if (s.retired) continue;
        bool used = !s.witting.empty();
        for (auto& p : g.persons) if (p.live() && p.stage == AGENT && inPlan(p, s.id)) used = true;
        if (!used) continue;
        Card c{K_SITE, s.id, {}, 0, 0, sim.shortSite(&s), std::string(s.flat ? "Safe flat" : SITETYPE_LABEL[s.type]) + fstr(": used %d", s.uses), 0, "", s.name};
        if (s.exposure > 55) { c.flag = rgb(0xD08A2A); c.flagTxt = "over-used"; }
        cards.push_back(c);
    }
    for (size_t i = 0; i < cards.size(); i++) at[key(cards[i].kind, cards[i].id)] = (int)i;

    // ---- the string
    for (auto& p : g.persons) {
        if (!p.live()) continue;
        auto pi = at.find(key(p.stage == AGENT ? K_AGENT : K_CONTACT, p.id));
        if (pi == at.end()) continue;
        for (int oid : p.witting) { auto oi = at.find(key(K_OFF, oid)); if (oi != at.end() && oid != p.handler) links.push_back({oi->second, pi->second, 0}); }
        if (p.handler) { auto oi = at.find(key(K_OFF, p.handler)); if (oi != at.end()) links.push_back({oi->second, pi->second, 2}); }
        if (p.stage == AGENT)
            for (auto& s : g.sites) if (!s.retired && inPlan(p, s.id)) { auto si = at.find(key(K_SITE, s.id)); if (si != at.end()) links.push_back({pi->second, si->second, 1}); }
    }
    for (auto& s : g.sites) {
        auto si = at.find(key(K_SITE, s.id));
        if (si == at.end()) continue;
        for (int oid : s.witting) { auto oi = at.find(key(K_OFF, oid)); if (oi != at.end()) links.push_back({oi->second, si->second, 0}); }
    }

    // ---- the frame and the cork
    ImVec2 avail = ImGui::GetContentRegionAvail();
    ImVec2 a = ImGui::GetCursorScreenPos(), fb = a + avail;
    ImDrawList* fdl = ImGui::GetWindowDrawList();
    skin::frame(fdl, a, fb, S);
    float bh = skin::titleBar(fdl, a, avail.x, S, "Case board", "Who knows whom, as your own files have it. Hover a card to follow its strings; double-click to open the file.");
    ImGui::SetCursorScreenPos(a + ImVec2(8 * S, bh + 6 * S));
    ImVec2 area = fb - ImVec2(8 * S, 8 * S) - ImGui::GetCursorScreenPos();
    ImGui::BeginChild("##board", area, 0, ImGuiWindowFlags_NoBackground);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 o0 = ImGui::GetCursorScreenPos();
    float W = ImGui::GetContentRegionAvail().x;

    // columns: officers | agents | contacts | sites
    const float colX[4] = {0.02f, 0.27f, 0.52f, 0.77f}, colW = 0.21f;
    const char* const HEAD[4] = {"THE STATION", "AGENTS", "IN DEVELOPMENT", "PLACES"};
    float cw = 74 * S, chh = cw * 4 / 3, labelH = 38 * S, gapY = 14 * S, top = 34 * S;
    float bottom = top;
    for (int k = 0; k < 4; k++) {
        float x0 = o0.x + W * colX[k], x1 = x0 + W * colW;
        int perRow = std::max(1, (int)((x1 - x0) / (cw + 22 * S)));
        float cellW = (x1 - x0) / perRow;
        int n = 0;
        for (auto& c : cards) {
            if (c.kind != k) continue;
            float w = k == K_SITE ? cw * 1.15f : cw, h = k == K_SITE ? w * 0.75f : chh;
            int row = n / perRow, col = n % perRow;
            float rowH = chh + labelH + gapY;
            c.w = w; c.h = h;
            c.c = ImVec2(x0 + cellW * (col + 0.5f) + ((row + col) % 2 ? 4 * S : -4 * S), o0.y + top + row * rowH + h / 2);
            bottom = std::max(bottom, c.c.y + h / 2 + labelH + gapY);
            n++;
        }
    }
    float H = std::max(area.y - 4 * S, bottom + 70 * S);
    ImVec2 o1 = o0 + ImVec2(W, H);
    // cork: a warm brown with darker and lighter specks, the same every frame
    dl->AddRectFilledMultiColor(o0, o1, rgb(0x9A7148), rgb(0x8F663E), rgb(0x84603A), rgb(0x936B43));
    tile(dl, tex("tx:grain", [] { return art::paperGrain(256, 5); }), o0, o1, 200 * S, IM_COL32(60, 35, 15, 110));
    for (int i = 0, nSpeck = std::min(450, (int)(W * H / (1600 * S * S))); i < nSpeck; i++) {   // few: one draw list holds 65536 vertices
        uint32_t h1 = hsh(77, (uint32_t)i), h2 = hsh(h1, 3);
        ImVec2 p(o0.x + (h1 % 10000) / 10000.f * W, o0.y + (h2 % 10000) / 10000.f * H);
        dl->AddCircleFilled(p, (0.6f + (h1 >> 20) % 3 * 0.5f) * S, (h2 >> 9) & 1 ? IM_COL32(60, 38, 18, 90) : IM_COL32(196, 160, 112, 70), 4);
    }
    for (int k = 0; k < 4; k++) {
        float x0 = o0.x + W * colX[k];
        ImVec2 la(x0 + 4 * S, o0.y + 6 * S);
        sheet(dl, la, la + ImVec2(W * colW - 8 * S, 22 * S), rgb(C_CARD), S, true);
        skin::tracked(dl, F.uiCaps, F.uiCaps->FontSize, la + ImVec2(8 * S, 11 * S - F.uiCaps->FontSize / 2), rgb(C_INK), HEAD[k], 1.2f * S);
    }

    // ---- which card is under the pointer
    ImVec2 m = ImGui::GetMousePos();
    int hot = -1;
    bool inside = ImGui::IsWindowHovered();
    for (size_t i = 0; i < cards.size() && inside; i++) {
        const Card& c = cards[i];
        if (m.x >= c.c.x - c.w / 2 && m.x <= c.c.x + c.w / 2 && m.y >= c.c.y - c.h / 2 && m.y <= c.c.y + c.h / 2 + labelH) hot = (int)i;
    }
    if (hot >= 0) boardFocus = (int)key(cards[hot].kind, cards[hot].id);
    std::set<int> lit;
    if (hot >= 0) { lit.insert(hot); for (auto& l : links) if (l.a == hot || l.b == hot) { lit.insert(l.a); lit.insert(l.b); } }

    // ---- string first, so the cards lie on top of it
    auto pinAt = [&](const Card& c) { return ImVec2(c.c.x, c.c.y - c.h / 2 + 3 * S); };
    for (int pass = 0; pass < 2; pass++)
        for (auto& l : links) {
            bool on = hot >= 0 && (l.a == hot || l.b == hot);
            if ((pass == 1) != on) continue;
            ImVec2 p0 = pinAt(cards[l.a]), p1 = pinAt(cards[l.b]);
            float sag = std::min(60 * S, std::fabs(p1.x - p0.x) * 0.12f + 12 * S);
            ImVec2 mid((p0.x + p1.x) / 2, std::max(p0.y, p1.y) + sag);
            float alpha = hot < 0 ? 0.85f : on ? 1.f : 0.18f;
            ImU32 col = l.kind == 1 ? rgb(0x1E1A16, alpha) : rgb(l.kind == 2 ? 0xA01812 : 0xC8281C, alpha);
            float th = (l.kind == 2 ? 2.6f : l.kind == 1 ? 1.3f : 1.7f) * S * (on ? 1.25f : 1.f);
            dl->AddBezierQuadratic(p0 + ImVec2(1.5f * S, 2 * S), mid + ImVec2(1.5f * S, 3 * S), p1 + ImVec2(1.5f * S, 2 * S), rgb(0, alpha * 0.25f), th, 12);
            dl->AddBezierQuadratic(p0, mid, p1, col, th, 14);
        }

    // ---- the cards
    for (size_t i = 0; i < cards.size(); i++) {
        Card& c = cards[i];
        bool dim = hot >= 0 && !lit.count((int)i);
        float deg = ((int)(hsh((uint32_t)c.id, (uint32_t)c.kind) % 7) - 3) * 0.9f;
        ImVec2 tl = c.c - ImVec2(c.w / 2, c.h / 2);
        ImTextureID t = c.kind == K_OFF ? officerPhoto(*sim.officer(c.id)) : c.kind == K_SITE ? sitePhoto(*sim.site(c.id)) : facePhoto(*sim.person(c.id));
        photo(dl, t, tl, ImVec2(c.w, c.h), deg, S, false);
        // a slip of paper under the photograph with the name in pencil
        ImVec2 la(c.c.x - c.w * 0.62f, c.c.y + c.h / 2 + 4 * S), lb(c.c.x + c.w * 0.62f, la.y + labelH - 6 * S);
        sheet(dl, la, lb, rgb(c.kind == K_AGENT ? 0xF3E9C8u : (unsigned)C_CARD), S, true);
        std::string nm = clip(c.name, 20);
        ImFont* nf = c.kind == K_AGENT ? F.uiBold : F.uiSmall;
        float fs = nf->FontSize * 0.95f;
        ImVec2 ts = nf->CalcTextSizeA(fs, FLT_MAX, 0, nm.c_str());
        dl->AddText(nf, fs, ImVec2(c.c.x - ts.x / 2, la.y + 2 * S), rgb(c.kind == K_AGENT ? C_RED : C_INK), nm.c_str());
        // the second line, as large as the slip allows (a long one is shortened rather than shrunk to nothing)
        std::string sub = c.sub;
        float ss = F.uiSmall->FontSize * 0.82f, room = lb.x - la.x - 6 * S;
        while (sub.size() > 8 && F.uiSmall->CalcTextSizeA(ss, FLT_MAX, 0, sub.c_str()).x > room) sub = clip(sub, ulen(sub) - 2);
        ImVec2 ts2 = F.uiSmall->CalcTextSizeA(ss, FLT_MAX, 0, sub.c_str());
        dl->AddText(F.uiSmall, ss, ImVec2(c.c.x - ts2.x / 2, la.y + fs + 3 * S), rgb(C_INK_FADED), sub.c_str());
        if (c.flag) {                     // a coloured flag pinned to the corner: something on the file wants looking at
            ImVec2 f0 = tl + ImVec2(c.w - 6 * S, -2 * S);
            dl->AddTriangleFilled(f0, f0 + ImVec2(16 * S, 6 * S), f0 + ImVec2(0, 12 * S), c.flag);
            dl->AddLine(f0, f0 + ImVec2(0, 18 * S), rgb(0x2A2018), 1.2f * S);
        }
        ImU32 head = c.kind == K_AGENT ? rgb(0xC0392B) : c.kind == K_OFF ? rgb(0x2D4C8A) : c.kind == K_SITE ? rgb(0x2F6B3A) : rgb(0xD8B23C);
        pushpin(dl, pinAt(c), S, head);
        if (dim) dl->AddRectFilled(tl - ImVec2(6 * S, 8 * S), lb + ImVec2(2 * S, 2 * S), IM_COL32(70, 48, 26, 140));
        // an invisible button over the card, for the tests and for double-clicking into the file
        ImGui::SetCursorScreenPos(ImVec2(c.c.x - c.w / 2, tl.y));
        ImGui::PushID((int)key(c.kind, c.id));
        uiInvisibleButton("card", ImVec2(c.w, c.h + labelH));
        ImGui::PopID();
        uiRec(std::string("board:") + c.name);
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) {
            if (c.kind == K_OFF) { selOfficer = c.id; wantTab = T_STATION; }
            else if (c.kind == K_SITE) { selSite = c.id; wantTab = T_SITES; }
            else { selPerson = c.id; wantTab = T_PEOPLE; }
        }
        if (ImGui::IsItemHovered() && cfg.tooltips) {
            int nl = 0;
            for (auto& l : links) if (l.a == (int)i || l.b == (int)i) nl++;
            std::string tip = c.name + (c.more.empty() ? "" : ", " + c.more) + "\n" + c.sub + (c.flagTxt.empty() ? "" : "\n\n! " + c.flagTxt) + fstr("\n\n%d string%s on the board.", nl, nl == 1 ? "" : "s");
            ImGui::SetTooltip("%s", tip.c_str());
        }
    }
    if (cards.empty()) pencil(dl, o0 + ImVec2(40 * S, 80 * S), "Nothing pinned up yet.", rgb(0xF2E6C8), -2, F.handBig);

    // ---- the key, pinned at the bottom
    {
        ImVec2 ka(o0.x + 12 * S, o0.y + H - 58 * S), kb = ka + ImVec2(560 * S, 48 * S);
        sheet(dl, ka, kb, rgb(C_CARD), S, true);
        pushpin(dl, ka + ImVec2(10 * S, 8 * S), S, rgb(0x777777));
        const struct { ImU32 c; float th; const char* t; } K[] = {{rgb(0xC8281C), 1.7f, "knows of it, by your files"}, {rgb(0xA01812), 2.6f, "runs him"}, {rgb(0x1E1A16), 1.3f, "in his communications plan"}};
        for (int i = 0; i < 3; i++) {
            ImVec2 p = ka + ImVec2(18 * S + i * 180 * S, 16 * S);
            dl->AddLine(p, p + ImVec2(28 * S, 0), K[i].c, K[i].th * S);
            dl->AddText(F.uiSmall, F.uiSmall->FontSize, p + ImVec2(34 * S, -F.uiSmall->FontSize / 2), rgb(C_INK), K[i].t);
        }
        ImVec2 p = ka + ImVec2(18 * S, 33 * S);
        dl->AddTriangleFilled(p - ImVec2(0, 5 * S), p + ImVec2(10 * S, 0), p + ImVec2(0, 5 * S), rgb(0xD08A2A));
        dl->AddText(F.uiSmall, F.uiSmall->FontSize, p + ImVec2(16 * S, -F.uiSmall->FontSize / 2), rgb(C_INK),
                    "a flag: something on the file wants looking at (hover for what). An officer with string to everything is worth a marked card.");
    }
    ImGui::SetCursorScreenPos(o0);
    ImGui::Dummy(ImVec2(W, H));
    ImGui::EndChild();
}

// ============================================================================ the career album
/** A page for each posting (the city, the faces of the agents you left there, the decorations of those years), and the timeline of the career. */
void App::albumPopup() {
    if (openAlbum && inGame) ImGui::OpenPopup("The career album");
    openAlbum = false;
    ImVec2 centre = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(centre, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(std::min(1120 * S, ImGui::GetMainViewport()->WorkSize.x - 40 * S), std::min(760 * S, ImGui::GetMainViewport()->WorkSize.y - 40 * S)), ImGuiCond_Appearing);
    if (!uiModal("The career album", nullptr, 0, "The career album")) return;
    if (!inGame) { ImGui::CloseCurrentPopup(); uiEndModal(); return; }
    GameState& g = sim.g;
    struct Page { int theatre, from, to; std::string verdict, award; bool now; };
    std::vector<Page> pages;
    for (auto& r : g.record) if (!THEATRES[r.theatre].training) pages.push_back({r.theatre, r.startDay, r.endDay, r.verdict, r.award, false});
    if (g.phase == PH_PLAY && !sim.training()) pages.push_back({g.theatre, g.postStart, g.day, "serving", "", true});
    float h = ImGui::GetContentRegionAvail().y - 44 * S;
    float leftW = std::floor(ImGui::GetContentRegionAvail().x * 0.60f);
    ImGui::BeginChild("##albumPages", ImVec2(leftW, h));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (pages.empty()) { ImGui::TextWrapped("Nothing here yet: the album begins with your first posting."); }
    for (size_t pi = 0; pi < pages.size(); pi++) {
        const Page& pg = pages[pi];
        const Theatre& t = THEATRES[pg.theatre];
        ImVec2 a = ImGui::GetCursorScreenPos();
        float W = ImGui::GetContentRegionAvail().x - 6 * S, H = 236 * S;
        ImVec2 b = a + ImVec2(W, H);
        sheet(dl, a, b, rgb(0x2B2420), S, false);                       // the black page of an album
        int y0 = dateOf(pg.from).y, y1 = dateOf(pg.to).y;
        int era = y0 < 1971 ? art::ERA_60S : y0 < 1981 ? art::ERA_70S : art::ERA_80S;
        // the city: one picture, a little crooked, held by photo corners
        uint32_t seed = hsh((uint32_t)g.seed, (uint32_t)pg.theatre * 31u + 9u);
        std::string ck = fstr("alb:%llu:%d", (unsigned long long)g.seed, pg.theatre);
        ImTextureID city = realPhoto(ck, seed, pg.theatre, art::SC_CANDID, era);
        int th = pg.theatre;
        if (!city) city = tex(ck, [seed, era, th] { return streetOf(th, seed, art::SC_CANDID, era); });
        ImVec2 pp = a + ImVec2(16 * S, 18 * S), ps(200 * S, 150 * S);
        photo(dl, city, pp, ps, pi % 2 ? 1.8f : -1.6f, S, true);
        std::string cap = std::string(t.city) + fstr(", %d", y0) + (y1 != y0 ? fstr("-%d", y1) : std::string());
        dl->AddText(F.bold, F.bold->FontSize, pp + ImVec2(0, ps.y + 14 * S), rgb(0xF0E2C0), cap.c_str());
        dl->AddText(F.small, F.small->FontSize, pp + ImVec2(0, ps.y + 16 * S + F.bold->FontSize), rgb(0xF0E2C0, 0.7f),
                    (std::string(t.cover) + (pg.verdict.empty() ? "" : ": " + pg.verdict)).c_str());
        // the agents left there: their faces in a row, with their codenames
        float fx = pp.x + ps.x + 30 * S, fy = a.y + 18 * S;
        int n = 0;
        auto face = [&](const std::string& nm, const std::string& code, bool female, int age, const char* tag) {
            if (n >= 6) return;
            art::Face f;
            f.seed = hsh((uint32_t)g.seed, (uint32_t)std::hash<std::string>()(nm));
            f.female = female; f.age = age; f.era = era;
            if (pg.theatre == TH_DELHI) f.skin = 0.55f;
            ImTextureID tx = tex(fstr("alf:%llu:%u", (unsigned long long)g.seed, f.seed), [f] { return art::portrait(f, 120, 160); });
            ImVec2 q = ImVec2(fx + (n % 3) * 92 * S, fy + (n / 3) * 108 * S);
            photo(dl, tx, q, ImVec2(66 * S, 88 * S), (n % 2 ? 1.f : -1.f) * 1.5f, S, true);
            std::string lab = code.empty() ? nm : code;
            dl->AddText(F.tiny, F.tiny->FontSize, q + ImVec2(0, 90 * S), rgb(0xF0E2C0), lab.c_str());
            if (tag) dl->AddText(F.tiny, F.tiny->FontSize, q + ImVec2(0, 90 * S + F.tiny->FontSize), rgb(C_RED, 0.9f), tag);
            n++;
        };
        if (pg.now) {
            for (auto& p : g.persons) if (p.stage == AGENT) face(p.name, p.codename, p.female, p.age, nullptr);
        } else {
            static const char* const FATE[] = {nullptr, "arrested", "went over", "asked for you", "retired"};
            for (auto& al : g.alumni)
                if (al.theatre == pg.theatre && al.left >= pg.from && al.left <= pg.to + 2)
                    face(al.name, al.codename, al.female, 40, FATE[std::max(0, std::min(4, al.fate))]);
        }
        if (n == 0) dl->AddText(F.small, F.small->FontSize, ImVec2(fx, fy + 30 * S), rgb(0xF0E2C0, 0.55f), "No agents of yours were left here.");
        // the decorations of those years
        float rx = fx, ry = b.y - 30 * S;
        int k = 0;
        for (auto& aw : g.awards) {
            int yr = atoi(aw.c_str());
            if (yr < y0 || yr > y1) continue;
            ImVec2 r0(rx + k * 44 * S, ry), r1 = r0 + ImVec2(38 * S, 14 * S);
            ribbon(dl, r0, r1, aw);
            if (ImGui::IsMouseHoveringRect(r0, r1)) ImGui::SetTooltip("%s", aw.c_str());
            if (++k >= 10) break;
        }
        if (!pg.award.empty() && k == 0) dl->AddText(F.tiny, F.tiny->FontSize, ImVec2(rx, ry), rgb(C_GOLD), pg.award.c_str());
        ImGui::Dummy(ImVec2(W, H + 12 * S));
    }
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("##albumTimeline", ImVec2(0, h), true);
    ImGui::PushFont(F.body);
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted(sim.careerTimeline().c_str());
    ImGui::PopTextWrapPos();
    ImGui::PopFont();
    ImGui::EndChild();
    if (uiBtn("Save the timeline to print##album", ImVec2(220 * S, 0))) {
        std::string nm2;
        for (char ch : g.officer) if (isalnum((unsigned char)ch)) nm2 += ch;
        std::string path = saveDir + "/Career of " + nm2 + ".txt";
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::u8path(saveDir), ec);
        std::ofstream f(std::filesystem::u8path(path), std::ios::binary);
        if (f) { std::string t = sim.careerTimeline(); f.write(t.data(), (std::streamsize)t.size()); }
        note = f ? "The timeline of your career is written to:\n" + path : std::string("The file could not be written.");
        if (f && openFile) { f.close(); openFile(path); }
    }
    ImGui::SameLine();
    if (uiBtn("Close the album##album", ImVec2(130 * S, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) ImGui::CloseCurrentPopup();
    uiRec("album");
    uiEndModal();
}

// ============================================================================ the darkroom
/** Under the safelight: the print comes up in the developer. Take it out when the text is black and before the paper greys. */
void App::darkroomPopup() {
    if (openDark && inGame) {
        ImGui::OpenPopup("The darkroom");
        darkT0 = ImGui::GetTime();
        uint32_t h = hsh((uint32_t)sim.g.seed, (uint32_t)(darkRoll * 977 + sim.g.day));
        darkSecs = 4.5f + (h % 1000) / 1000.f * 3.5f;            // the developer's temperature: quicker some nights than others
    }
    openDark = false;
    ImVec2 centre = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(centre, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(560 * S, 520 * S), ImGuiCond_Appearing);
    if (!uiModal("The darkroom", nullptr, 0, "The darkroom")) return;
    Roll* x = sim.roll(darkRoll);
    if (!inGame || !x || !sim.canDarkroom(*x)) { ImGui::CloseCurrentPopup(); uiEndModal(); return; }
    float p = (float)((ImGui::GetTime() - darkT0) / darkSecs);   // 1.0: the moment
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 a = ImGui::GetCursorScreenPos();
    float W = ImGui::GetContentRegionAvail().x;
    ImVec2 ta = a, tb = a + ImVec2(W, 360 * S);
    dl->AddRectFilled(ta, tb, IM_COL32(58, 8, 6, 255), 6 * S);                     // the tray, under the safelight
    dl->AddRectFilled(ta + ImVec2(14 * S, 14 * S), tb - ImVec2(14 * S, 14 * S), IM_COL32(90, 20, 14, 255), 4 * S);
    ImVec2 pa = ta + ImVec2(70 * S, 34 * S), pb = tb - ImVec2(70 * S, 34 * S);
    float fog = std::max(0.f, std::min(1.f, (p - 1.08f) * 1.6f));               // past the moment the whole sheet greys
    int paper = (int)(235 - fog * 150);
    dl->AddRectFilled(pa, pb, IM_COL32(paper, (int)(paper * 0.82f), (int)(paper * 0.78f), 255));
    float ink = std::max(0.f, std::min(1.f, p * p));
    uint32_t hs = (uint32_t)x->id * 2654435761u;
    float y = pa.y + 22 * S;
    for (int line = 0; y < pb.y - 22 * S; line++, y += 13 * S) {               // the document, coming up out of nothing
        float len = 0.55f + ((hs >> (line % 16)) & 7) / 20.f;
        if (line == 0) len = 0.4f;
        int c = (int)(paper - ink * (paper - 25));
        dl->AddRectFilled(ImVec2(pa.x + 20 * S, y), ImVec2(pa.x + 20 * S + (pb.x - pa.x - 40 * S) * len, y + (line == 0 ? 7 : 5) * S), IM_COL32(c, (int)(c * 0.85f), (int)(c * 0.8f), 255));
    }
    if (ink > 0.5f) stamp(dl, ImVec2(pb.x - 70 * S, pa.y + 30 * S), "SECRET", IM_COL32(60, 20, 20, (int)(ink * 140)), -6, F.stamp, 14 * S, 0);
    ImGui::Dummy(ImVec2(W, 368 * S));
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + W);
    ImGui::TextUnformatted("Watch the print in the developer. Take it out when the text is black, before the paper itself begins to grey. The developer's warmth changes from night to night: trust your eyes, not the clock.");
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(1, 6 * S));
    if (uiPrimary("Into the stop bath##darkout")) {
        int score = (int)std::lround(100 - std::fabs(p - 1.f) * 170);
        note = sim.darkroom(*x, std::max(0, std::min(100, score)));
        sfx("page");
        ImGui::CloseCurrentPopup();
    }
    uiRec("darkroom:out");
    ImGui::SameLine();
    if (uiBtn("Leave it to the technical officer##darkno")) ImGui::CloseCurrentPopup();
    uiEndModal();
}

// ============================================================================ the one-time pad
/** Plain text in groups, the pad's groups below it, and the cipher written in by hand: each figure added without carrying. */
void App::padPopup() {
    if (openPad && inGame) {
        ImGui::OpenPopup("The one-time pad");
        uint32_t h = hsh((uint32_t)sim.g.seed, (uint32_t)sim.g.day * 131u + (uint32_t)sim.g.outQ.size());
        for (int i = 0; i < 20; i++) { h = h * 1664525u + 1013904223u; padPlain[i] = (int)((h >> 16) % 10); h = h * 1664525u + 1013904223u; padKey[i] = (int)((h >> 16) % 10); }
        for (auto& b : padIn) b[0] = 0;
    }
    openPad = false;
    ImVec2 centre = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(centre, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(600 * S, 430 * S), ImGuiCond_Appearing);
    if (!uiModal("The one-time pad", nullptr, 0, "The one-time pad")) return;
    if (!inGame || (sim.g.outQ.empty() && !sim.training())) { ImGui::CloseCurrentPopup(); uiEndModal(); return; }
    float W = ImGui::GetContentRegionAvail().x;
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + W);
    ImGui::TextUnformatted(((sim.g.outQ.empty() ? std::string("An exercise cable from the instructor's folder. ") : "The first cable in the queue: \"" + sim.g.outQ.front().subject + fstr("\", %d groups. ", sim.g.outQ.front().groups))
                            + "These are its first four groups. Add the pad's figures to the text's, one figure at a time, without carrying: 7 and 5 make 2, 9 and 9 make 8.").c_str());
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(1, 8 * S));
    float col = 120 * S;
    auto row = [&](const char* label, const int* v) {
        ImGui::PushFont(F.ui); ImGui::TextUnformatted(label); ImGui::PopFont();
        for (int gi = 0; gi < 4; gi++) {
            ImGui::SameLine(110 * S + gi * col);
            std::string s;
            for (int k = 0; k < 5; k++) s += (char)('0' + v[gi * 5 + k]);
            ImGui::PushFont(F.bold); ImGui::TextUnformatted(s.c_str()); ImGui::PopFont();
        }
    };
    row("Text", padPlain);
    row("Pad", padKey);
    ImGui::PushFont(F.ui); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Cipher"); ImGui::PopFont();
    for (int gi = 0; gi < 4; gi++) {
        ImGui::SameLine(110 * S + gi * col);
        ImGui::SetNextItemWidth(84 * S);
        ImGui::InputText(fstr("##pad%d", gi).c_str(), padIn[gi], 6, ImGuiInputTextFlags_CharsDecimal);
        uiRec(fstr("pad:g%d", gi));
    }
    ImGui::Dummy(ImVec2(1, 14 * S));
    if (uiPrimary("Hand it to the radio room##padgo")) {
        int right = 0;
        for (int i = 0; i < 20; i++) {
            char c = padIn[i / 5][i % 5];
            if (c >= '0' && c <= '9' && (c - '0') == (padPlain[i] + padKey[i]) % 10) right++;
            if (!c) i = (i / 5) * 5 + 4;                                  // a short group: the rest of it is wrong
        }
        note = sim.cipherByHand(right * 5);
        sfx("teleprinter");
        ImGui::CloseCurrentPopup();
    }
    uiRec("pad:go");
    ImGui::SameLine();
    if (uiBtn("Leave it to the cipher clerk##padno")) ImGui::CloseCurrentPopup();
    uiEndModal();
}

// ============================================================================ the numbers station: an illegal's evening
void App::numbersPopup() {
    if (openNums && inGame) ImGui::OpenPopup("The broadcast");
    openNums = false;
    ImVec2 centre = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(centre, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(620 * S, 470 * S), ImGuiCond_Appearing);
    if (!uiModal("The broadcast", nullptr, 0, "The broadcast")) return;
    GameState& g = sim.g;
    if (!inGame || g.numCode < 0 || g.numGroups.size() < 4 || g.numKey.size() < 4) { ImGui::CloseCurrentPopup(); uiEndModal(); return; }
    float W = ImGui::GetContentRegionAvail().x;
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + W);
    ImGui::TextUnformatted(("At 23:40 the woman's voice read out your call sign three times, then a group of four figures, twice. Subtract tonight's pad sheet from it, figure by figure, without borrowing: "
                            "3 take away 7 is 6. Then look the group up in the codebook, and do what it says by " + fmtDay(g.numDay) + ".").c_str());
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(1, 8 * S));
    auto row = [&](const char* label, const std::string& v) {
        ImGui::PushFont(F.ui); ImGui::TextUnformatted(label); ImGui::PopFont();
        ImGui::SameLine(130 * S);
        std::string sp;
        for (char c : v) { sp += c; sp += "  "; }
        ImGui::PushFont(F.bold); ImGui::TextUnformatted(sp.c_str()); ImGui::PopFont();
    };
    row(skin::tr("Heard"), g.numGroups);
    row(skin::tr("Pad sheet"), g.numKey);
    ImGui::PushFont(F.ui); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(skin::tr("Your working")); ImGui::PopFont();
    ImGui::SameLine(130 * S);
    ImGui::SetNextItemWidth(90 * S);
    ImGui::InputText("##numwork", numIn, 5, ImGuiInputTextFlags_CharsDecimal);
    uiRec("nums:work");
    ImGui::Dummy(ImVec2(1, 6 * S));
    ImGui::PushFont(F.uiBold); ImGui::TextUnformatted(skin::tr("THE CODEBOOK")); ImGui::PopFont();
    for (int i = 0; i < N_NUMBOOK; i++) {
        bool mine = std::string(numIn) == NUMBOOK[i].group;
        ImGui::PushID(i);
        if ((mine ? uiPrimary(fstr("%s   %s", NUMBOOK[i].group, NUMBOOK[i].text).c_str(), ImVec2(W, 0)) : uiBtn(fstr("%s   %s", NUMBOOK[i].group, NUMBOOK[i].text).c_str(), ImVec2(W, 0)))) {
            note = sim.numbersAnswer(i);
            sfx("morse");
            ImGui::CloseCurrentPopup();
        }
        uiRec(fstr("nums:%d", i));
        ImGui::PopID();
    }
    ImGui::Dummy(ImVec2(1, 6 * S));
    if (uiBtn("Not tonight##numno")) ImGui::CloseCurrentPopup();
    uiEndModal();
}

// ============================================================================ watcher-spotting: faces seen twice
/** On a street decision: eight faces from the walk, the first four on the way out, the last four near the site. If the
 *  watchers are really there, one of the four near the site was also among the first four. */
void App::spotPanel(const Decision& d, float PW) {
    GameState& g = sim.g;
    if (spotDecision != d.id) { spotDecision = d.id; spotPick = -2; }
    uint32_t base = hsh((uint32_t)g.seed, (uint32_t)d.id * 977u + 13u);
    bool real = g.streetReal == 1;
    int from = (int)(base % 4), to = (int)((base >> 4) % 4);
    static const char* const WHERE1[] = {"the tram stop", "the tobacconist's", "the bridge", "the café window"};
    static const char* const WHERE2[] = {"the kiosk", "the bus shelter", "the corner", "the park gate"};
    auto faceTex = [&](int slot) -> ImTextureID {
        uint32_t s = hsh(base, (uint32_t)(slot + 1) * 7919u);
        if (real && slot == 4 + to) s = hsh(base, (uint32_t)(from + 1) * 7919u);
        art::Face f; f.seed = s; f.female = (s >> 7) % 5 == 0; f.age = 26 + (int)((s >> 11) % 30); f.era = era();
        return tex(fstr("spot:%u", s), [f] { return art::portrait(f, 120, 160); });
    };
    ImGui::PushFont(F.uiMed);
    ImGui::TextColored(rgb4(skin::K_BRASS_HI), "%s", skin::tr("Faces on the way"));
    ImGui::PopFont();
    ImGui::PushTextWrapPos(PW);
    ImGui::TextDisabled("%s", "The top row you passed on the way out; the bottom row is around you now. Pick the face you have seen before, or say you have seen none twice.");
    ImGui::PopTextWrapPos();
    float tw = std::min((PW - 3 * 8 * S) / 4, 74 * S), th = tw * 4 / 3;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (int r = 0; r < 2; r++) {
        for (int i = 0; i < 4; i++) {
            if (i) ImGui::SameLine(0, 8 * S);
            int slot = r * 4 + i;
            ImGui::BeginGroup();
            ImVec2 p = ImGui::GetCursorScreenPos();
            ImGui::PushID(slot + 4000);
            bool clicked = uiInvisibleButton("face", ImVec2(tw, th));
            ImGui::PopID();
            if (r == 1) uiRec(fstr("spot:%d", i));
            dl->AddImage(faceTex(slot), p, p + ImVec2(tw, th));
            bool picked = r == 1 && spotPick == i;
            dl->AddRect(p, p + ImVec2(tw, th), rgb(picked ? skin::K_BRASS_HI : skin::K_BRASS_LO), 0, 0, picked ? 2.5f * S : 1);
            ImGui::PushFont(F.uiSmall);
            ImGui::TextDisabled("%s", r == 0 ? WHERE1[i] : WHERE2[i]);
            ImGui::PopFont();
            ImGui::EndGroup();
            if (clicked && r == 1 && spotPick == -2) spotPick = i;
        }
    }
    if (spotPick == -2) {
        if (uiBtn("None of them twice")) spotPick = -1;
        uiRec("spot:none");
    } else {
        std::string verdict;
        if (spotPick >= 0 && real && spotPick == to) verdict = std::string("Yes. The face at ") + WHERE2[to] + " was at " + WHERE1[from] + " twenty minutes ago. They are there.";
        else if (spotPick >= 0) verdict = "You look again, and you are not sure. A grey coat is a grey coat.";
        else if (!real) verdict = "Strangers, all of them. It may be nerves.";
        else verdict = "Nobody you have seen before. Which proves less than you would like.";
        ImGui::PushTextWrapPos(PW);
        ImGui::TextColored(rgb4(skin::K_TEXT), "%s", verdict.c_str());
        ImGui::PopTextWrapPos();
    }
    ImGui::Dummy(ImVec2(1, 6 * S));
}
