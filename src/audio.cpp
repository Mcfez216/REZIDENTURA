// audio.cpp - see audio.h.
#include "audio.h"
#include <algorithm>
// ============================================================================ sound effects, made in code
#include <cmath>
#include <cstdint>
#include <map>
#include <fstream>

namespace audio {
static const int RATE = 22050;
static uint32_t nseed = 22222;
static float noise() { nseed = nseed * 1664525u + 1013904223u; return ((nseed >> 9) & 0xFFFF) / 32768.f - 1.f; }
static void addHit(std::vector<float>& b, double at, double len, float amp, float lp, float tone) {
    // a short strike: filtered noise with an optional tone under it, falling off fast
    int a = (int)(at * RATE), n = (int)(len * RATE);
    float y = 0;
    for (int i = 0; i < n && a + i < (int)b.size(); i++) {
        float e = std::exp(-6.f * i / n);
        y += lp * (noise() - y);
        float t = tone > 0 ? std::sin(6.2831853f * tone * i / RATE) : 0;
        b[a + i] += amp * e * (0.8f * y + 0.5f * t);
    }
}
static void addTone(std::vector<float>& b, double at, double len, float f, float amp, float decay) {
    int a = (int)(at * RATE), n = (int)(len * RATE);
    for (int i = 0; i < n && a + i < (int)b.size(); i++) {
        float t = (float)i / RATE;
        b[a + i] += amp * std::exp(-decay * t) * (std::sin(6.2831853f * f * t) + 0.3f * std::sin(6.2831853f * f * 2.01f * t)) * std::min(1.f, t * 400);
    }
}
static std::vector<float> make(const std::string& n) {
    std::vector<float> b;
    auto len = [&](double sec) { b.assign((size_t)(sec * RATE), 0.f); };
    nseed = 1234567u + (uint32_t)n.size() * 7919u;
    if (n == "click") { len(0.03); addHit(b, 0, 0.012, 0.35f, 0.5f, 1800); }
    else if (n == "typewriter") {
        len(1.9);
        double t = 0.02;
        for (int k = 0; k < 14; k++) { addHit(b, t, 0.035, 0.55f, 0.6f, 900 + 60 * (k % 3)); addHit(b, t + 0.012, 0.05, 0.25f, 0.08f, 0); t += 0.06 + (noise() + 1) * 0.035; }
        addTone(b, t + 0.05, 0.6, 2100, 0.25f, 7);                  // the bell at the end of the line
        for (int k = 0; k < 6; k++) addHit(b, t + 0.12 + k * 0.025, 0.02, 0.2f, 0.5f, 0);   // and the carriage coming back
    } else if (n == "teleprinter") {
        len(1.5);
        for (int i = 0; i < (int)b.size(); i++) b[i] += 0.05f * std::sin(6.2831853f * 55 * i / RATE) * std::min(1.f, (b.size() - i) / 2000.f);
        for (int k = 0; k < 17; k++) addHit(b, 0.05 + k * 0.075, 0.03, 0.4f, 0.7f, 600);
    } else if (n == "stamp") { len(0.5); addHit(b, 0, 0.02, 0.8f, 0.9f, 0); addTone(b, 0.004, 0.4, 68, 0.9f, 14); addHit(b, 0.01, 0.15, 0.35f, 0.05f, 0); }
    else if (n == "phone") {
        len(1.25);
        for (int r = 0; r < 2; r++)
            for (int i = 0; i < (int)(0.4 * RATE); i++) {
                float t = (float)i / RATE, gate = std::sin(6.2831853f * 20 * t) > 0 ? 1.f : 0.25f;
                int at = (int)((r * 0.6) * RATE) + i;
                if (at < (int)b.size()) b[at] += 0.3f * gate * (std::sin(6.2831853f * 400 * t) + std::sin(6.2831853f * 450 * t)) * std::min(1.f, (0.4f - t) * 60);
            }
    } else if (n == "step") { len(0.55); for (int k = 0; k < 2; k++) { addHit(b, 0.03 + k * 0.24, 0.05, 0.45f, 0.12f, 90); addHit(b, 0.07 + k * 0.24, 0.04, 0.2f, 0.25f, 0); } }
    else if (n == "bell") { len(0.9); addTone(b, 0, 0.9, 1318.5f, 0.18f, 6.f); addTone(b, 0.12, 0.78, 1568.f, 0.14f, 6.f); }
    else if (n == "footsteps") { len(1.9); for (int k = 0; k < 4; k++) { addHit(b, 0.05 + k * 0.45, 0.06, 0.7f, 0.12f, 90); addHit(b, 0.1 + k * 0.45, 0.05, 0.35f, 0.25f, 0); } }
    else if (n == "car") {
        len(1.8);
        float y = 0;
        for (int i = 0; i < (int)b.size(); i++) {
            float t = (float)i / RATE, f = 38 + 20 * std::min(1.f, t / 1.2f), env = std::min(1.f, t * 3) * std::min(1.f, (1.8f - t) * 2.5f);
            float saw = 2 * std::fmod(f * t, 1.f) - 1;
            y += 0.05f * (noise() - y);
            b[i] += env * (0.35f * saw + 0.4f * y);
        }
    } else if (n == "static") {
        len(0.9);
        float y = 0;
        for (int i = 0; i < (int)b.size(); i++) {
            y += 0.45f * (noise() - y);
            float env = std::min(1.f, i / 600.f) * std::min(1.f, (b.size() - i) / 3000.f);
            b[i] += env * 0.25f * y * (0.6f + 0.4f * std::sin(6.2831853f * 7 * i / RATE));
            if ((nseed & 0x3FF) == 0) b[i] += 0.6f * noise();       // the crackle
        }
    } else if (n == "knock") {                               // three on the door of the flat, then one more
        len(1.4);
        for (double t0 : {0.05, 0.28, 0.51, 1.05}) { addHit(b, t0, 0.05, 0.8f, 0.1f, 140); addTone(b, t0, 0.12, 95, 0.5f, 30); }
    } else if (n == "cipher") {                              // the cipher machine in the secure room: rotors stepping, a motor
        len(1.6);
        for (int i = 0; i < (int)b.size(); i++) b[i] += 0.04f * std::sin(6.2831853f * 100 * i / RATE) * std::min(1.f, (b.size() - i) / 3000.f);
        for (int k = 0; k < 26; k++) { addHit(b, 0.04 + k * 0.055, 0.02, 0.35f, 0.8f, 1400 + 90 * (k % 4)); if (k % 5 == 4) addHit(b, 0.06 + k * 0.055, 0.04, 0.5f, 0.2f, 300); }
    } else if (n == "numbers") {                             // a numbers station: the interval signal, then the groups
        len(3.2);
        const float tune[] = {523.3f, 659.3f, 587.3f, 784.f, 523.3f};
        for (int k = 0; k < 5; k++) addTone(b, k * 0.26, 0.24, tune[k], 0.22f, 3);
        for (int k = 0; k < 10; k++) addTone(b, 1.5 + k * 0.16, 0.08, k % 5 == 4 ? 880.f : 1000.f, 0.18f, 2);
        float y = 0;
        for (int i = 0; i < (int)b.size(); i++) { y += 0.3f * (noise() - y); b[i] += 0.03f * y; }       // the hiss of short wave
    } else if (n == "chime") { len(2.2); addTone(b, 0, 2.2, 659.3f, 0.35f, 2.2f); addTone(b, 0.55, 1.65, 523.3f, 0.35f, 2.2f); }
    else if (n == "page") {
        len(0.3);
        float y = 0;
        for (int i = 0; i < (int)b.size(); i++) { y += 0.3f * (noise() - y); float t = (float)i / b.size(); b[i] += 0.3f * y * std::sin(3.14159f * t) * (0.5f + 0.5f * std::sin(40 * t)); }
    } else if (n.rfind("amb_", 0) == 0) {
        // twenty seconds of a city, made to loop: traffic far off, and what belongs to the place
        len(20.0);
        bool rain = n.find("_rain") != std::string::npos;
        float y = 0, y2 = 0;
        for (int i = 0; i < (int)b.size(); i++) {
            y += 0.004f * (noise() - y);                     // the low roar of traffic, a long way off
            y2 += 0.25f * (noise() - y2);
            float t = (float)i / RATE;
            float swell = 0.7f + 0.3f * std::sin(6.2831853f * t / 10.f);     // exactly two cycles in twenty seconds: it loops cleanly
            b[i] += 2.2f * y * swell + (rain ? 0.07f * y2 * (0.8f + 0.2f * std::sin(6.2831853f * t / 5.f)) : 0.f);
        }
        auto horn = [&](double at, float f1, float f2) { addTone(b, at, 0.25, f1, 0.05f, 6); addTone(b, at + 0.27, 0.3, f2, 0.05f, 6); };
        if (n.find("delhi") != std::string::npos) {           // horns, and the birds in the trees
            horn(2.3, 440, 392); horn(7.1, 494, 494); horn(13.6, 392, 440);
            for (double t0 : {1.0, 4.4, 9.8, 15.2, 17.9}) for (int k = 0; k < 3; k++) addTone(b, t0 + k * 0.28, 0.22, 1650 + 220 * k, 0.03f, 10);
        } else if (n.find("vienna") != std::string::npos || n.find("berlin") != std::string::npos || n.find("moscow") != std::string::npos) {   // a tram's bell
            for (double t0 : {3.2, 12.5}) { addTone(b, t0, 0.8, 1320, 0.05f, 5); addTone(b, t0 + 0.18, 0.8, 1320, 0.04f, 5); }
            horn(8.4, 330, 330);
        } else if (n.find("washington") != std::string::npos) { horn(4.0, 415, 330); horn(14.5, 392, 392); addTone(b, 10.0, 2.5, 740, 0.012f, 1.2f); }   // and a siren, far off
        else { horn(5.5, 392, 330); for (double t0 : {9.0, 9.9}) addTone(b, t0, 1.6, 523, 0.025f, 2.5f); }      // London: a church clock somewhere
        // the start and the end meet without a click
        for (int i = 0; i < 2000; i++) { float k = i / 2000.f; b[i] = b[i] * k + b[b.size() - 2000 + i] * (1 - k); }
        b.resize(b.size() - 2000);
    } else if (n == "mood_tense" || n == "mood_climax") {
        // a cue under the city when the street turns against you: a low drone and a pulse, sixteen seconds that loop.
        // tense: a slow heartbeat on a minor second; climax: a quicker ostinato and a high tremolo over it
        bool hi = n == "mood_climax";
        len(16.0);
        const float root = hi ? 61.74f : 55.f;                  // B1 or A1
        for (int i = 0; i < (int)b.size(); i++) {
            float t = (float)i / RATE;
            float sw = 0.75f + 0.25f * std::sin(6.2831853f * t / 8.f);          // two swells in sixteen seconds
            b[i] += 0.10f * sw * (std::sin(6.2831853f * root * t) + 0.5f * std::sin(6.2831853f * root * 1.5f * t) + 0.35f * std::sin(6.2831853f * root * 2.12f * t));
            if (hi) b[i] += 0.025f * std::sin(6.2831853f * root * 8.f * t) * (0.5f + 0.5f * std::sin(6.2831853f * 8.f * t)) * sw;
        }
        double beat = hi ? 0.25 : 0.8333;                         // 120 or 72 to the minute, a whole number of beats in the loop
        int beats = (int)std::lround(16.0 / beat);
        for (int k = 0; k < beats; k++) {
            double at = k * 16.0 / beats;
            if (hi) addTone(b, at, 0.22, (k % 8 == 6 || k % 8 == 7) ? root * 2.f * 1.0595f : root * 2.f, 0.22f, 14);
            else { addHit(b, at, 0.12, 0.45f, 0.04f, root); addHit(b, at + 0.22, 0.1, 0.3f, 0.04f, root); }
        }
        if (hi) for (double t0 : {0.0, 8.0}) addTone(b, t0, 3.5, root * 4.f, 0.05f, 0.8f);
        for (int i = 0; i < 1500; i++) { float k = i / 1500.f; b[i] = b[i] * k + b[b.size() - 1500 + i] * (1 - k); }
        b.resize(b.size() - 1500);
    } else len(0.01);
    return b;
}

static std::vector<std::string> playedNames;
const std::vector<std::string>& played() { return playedNames; }
}  // namespace audio

#if defined(_WIN32)
#include <windows.h>
#include <mmsystem.h>
#include <cstring>

namespace audio {
static bool opened = false, playing = false, failed = false;
static int vol = -1;
static std::string openPath;

static std::wstring wide(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(n > 0 ? n - 1 : 0, L'\0');
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
    return w;
}
static bool mci(const std::wstring& cmd) { return mciSendStringW(cmd.c_str(), nullptr, 0, nullptr) == 0; }

void music(const std::string& path, bool play, int volume) {
    if (failed) return;
    if (path.empty()) { shutdown(); return; }
    if (!opened || openPath != path) {
        if (!play) return;                                     // nothing to open until it is wanted
        shutdown();
        bool mp3 = path.size() > 4 && (path.substr(path.size() - 4) == ".mp3" || path.substr(path.size() - 4) == ".MP3");
        if (!mci(L"open \"" + wide(path) + L"\" type " + (mp3 ? L"mpegvideo" : L"waveaudio") + L" alias rezmusic")) { failed = true; return; }
        opened = true; openPath = path; playing = false; vol = -1;
    }
    volume = volume < 0 ? 0 : volume > 100 ? 100 : volume;
    if (volume != vol) { mci(L"setaudio rezmusic volume to " + std::to_wstring(volume * 10)); vol = volume; }
    if (play && !playing) { mci(L"play rezmusic repeat"); playing = true; }       // (after a pause, play goes on from where it stopped)
    else if (!play && playing) { mci(L"pause rezmusic"); playing = false; }
}
/** A recording looped through MCI under its own alias (an .mp3 ambience or desk loop). An empty path closes it. */
struct MciLoop { const wchar_t* alias; std::string path; int vol = -1; };
static MciLoop ambMci{L"rezamb"}, deskMci{L"rezdesk"}, moodMci{L"rezmood"};
static bool mciLoop(MciLoop& L, const std::string& path, int volume) {
    if (path.empty() || path != L.path) {
        if (!L.path.empty()) { mci(std::wstring(L"close ") + L.alias); L.path.clear(); }
        if (path.empty()) return true;
        if (!mci(L"open \"" + wide(path) + L"\" type mpegvideo alias " + L.alias)) return false;
        L.path = path; L.vol = -1;
        mci(std::wstring(L"play ") + L.alias + L" repeat");
    }
    volume = volume < 0 ? 0 : volume > 100 ? 100 : volume;
    if (volume != L.vol) { mci(std::wstring(L"setaudio ") + L.alias + L" volume to " + std::to_wstring(volume * 10)); L.vol = volume; }
    return true;
}
static bool fileThere(const std::string& path) { DWORD a = GetFileAttributesW(wide(path).c_str()); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
void shutdown() {
    if (opened) { mci(L"close rezmusic"); opened = false; playing = false; openPath.clear(); }
    mciLoop(ambMci, "", 0); mciLoop(deskMci, "", 0); mciLoop(moodMci, "", 0);
}
}  // namespace audio
namespace audio {
struct Sample { WAVEFORMATEX fmt{}; std::vector<int16_t> pcm; };
struct Voice { HWAVEOUT h = nullptr; WAVEHDR hdr{}; std::vector<int16_t> data; };
static std::map<std::string, Sample> cache;
static std::vector<Voice*> voices;

static bool loadWav(const std::string& path, Sample& s) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::vector<char> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (d.size() < 44 || memcmp(d.data(), "RIFF", 4) || memcmp(d.data() + 8, "WAVE", 4)) return false;
    size_t p = 12;
    bool fmtOk = false;
    while (p + 8 <= d.size()) {
        uint32_t len = *(uint32_t*)(d.data() + p + 4);
        if (!memcmp(d.data() + p, "fmt ", 4) && len >= 16) {
            uint16_t tag = *(uint16_t*)(d.data() + p + 8), ch = *(uint16_t*)(d.data() + p + 10), bits = *(uint16_t*)(d.data() + p + 22);
            uint32_t rate = *(uint32_t*)(d.data() + p + 12);
            if (tag != 1 || bits != 16 || ch < 1 || ch > 2) return false;
            s.fmt.wFormatTag = WAVE_FORMAT_PCM; s.fmt.nChannels = ch; s.fmt.nSamplesPerSec = rate; s.fmt.wBitsPerSample = 16;
            s.fmt.nBlockAlign = (WORD)(ch * 2); s.fmt.nAvgBytesPerSec = rate * ch * 2;
            fmtOk = true;
        } else if (!memcmp(d.data() + p, "data", 4) && fmtOk) {
            size_t n = std::min<size_t>(len, d.size() - p - 8) / 2;
            s.pcm.assign((int16_t*)(d.data() + p + 8), (int16_t*)(d.data() + p + 8) + n);
            return !s.pcm.empty();
        }
        p += 8 + len + (len & 1);
    }
    return false;
}
static void reap() {
    for (size_t i = 0; i < voices.size();) {
        Voice* v = voices[i];
        if (v->hdr.dwFlags & WHDR_DONE) { waveOutUnprepareHeader(v->h, &v->hdr, sizeof v->hdr); waveOutClose(v->h); delete v; voices.erase(voices.begin() + (long)i); }
        else i++;
    }
}
static Voice* amb = nullptr;
static std::string ambName;
static int ambVol = -1;
const std::string& ambiencePlaying() { return ambName; }
void ambience(const std::string& dir, const std::string& name, bool play, int volume) {
    if (!play || name.empty() || volume <= 0) {
        if (amb) { waveOutReset(amb->h); waveOutUnprepareHeader(amb->h, &amb->hdr, sizeof amb->hdr); waveOutClose(amb->h); delete amb; amb = nullptr; }
        mciLoop(ambMci, "", 0);
        ambName.clear();
        return;
    }
    if (ambName == name && !ambMci.path.empty()) { mciLoop(ambMci, ambMci.path, volume); return; }
    if (amb && ambName == name) {
        if (volume != ambVol) { DWORD v = (DWORD)(0xFFFF * std::max(0, std::min(100, volume)) / 100); waveOutSetVolume(amb->h, v | (v << 16)); ambVol = volume; }
        return;
    }
    ambience(dir, "", false, 0);
    if (!dir.empty() && fileThere(dir + "\\" + name + ".mp3") && mciLoop(ambMci, dir + "\\" + name + ".mp3", volume)) { ambName = name; return; }
    Sample s;
    if (dir.empty() || !loadWav(dir + "\\" + name + ".wav", s)) {
        std::vector<float> f = make(name);
        s.fmt.wFormatTag = WAVE_FORMAT_PCM; s.fmt.nChannels = 1; s.fmt.nSamplesPerSec = RATE; s.fmt.wBitsPerSample = 16; s.fmt.nBlockAlign = 2; s.fmt.nAvgBytesPerSec = RATE * 2;
        s.pcm.resize(f.size());
        for (size_t i = 0; i < f.size(); i++) s.pcm[i] = (int16_t)std::max(-32767.f, std::min(32767.f, f[i] * 26000.f));
    }
    Voice* v = new Voice;
    v->data = s.pcm;
    if (waveOutOpen(&v->h, WAVE_MAPPER, &s.fmt, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) { delete v; return; }
    v->hdr.lpData = (LPSTR)v->data.data();
    v->hdr.dwBufferLength = (DWORD)(v->data.size() * 2);
    v->hdr.dwFlags = WHDR_BEGINLOOP | WHDR_ENDLOOP;
    v->hdr.dwLoops = 0xFFFFFFFF;                             // round and round, until it is stopped
    waveOutPrepareHeader(v->h, &v->hdr, sizeof v->hdr);
    DWORD vol = (DWORD)(0xFFFF * std::max(0, std::min(100, volume)) / 100);
    waveOutSetVolume(v->h, vol | (vol << 16));
    waveOutWrite(v->h, &v->hdr, sizeof v->hdr);
    amb = v; ambName = name; ambVol = volume;
}
static Voice* moodV = nullptr;
static std::string moodName;
static int moodVol = -1;
const std::string& moodPlaying() { return moodName; }
void mood(const std::string& dir, const std::string& name, bool play, int volume) {
    if (!play || name.empty() || volume <= 0) {
        if (moodV) { waveOutReset(moodV->h); waveOutUnprepareHeader(moodV->h, &moodV->hdr, sizeof moodV->hdr); waveOutClose(moodV->h); delete moodV; moodV = nullptr; }
        mciLoop(moodMci, "", 0);
        moodName.clear();
        return;
    }
    if (moodName == name && !moodMci.path.empty()) { mciLoop(moodMci, moodMci.path, volume); return; }
    if (moodV && moodName == name) {
        if (volume != moodVol) { DWORD v = (DWORD)(0xFFFF * std::max(0, std::min(100, volume)) / 100); waveOutSetVolume(moodV->h, v | (v << 16)); moodVol = volume; }
        return;
    }
    mood(dir, "", false, 0);
    if (!dir.empty() && fileThere(dir + "\\" + name + ".mp3") && mciLoop(moodMci, dir + "\\" + name + ".mp3", volume)) { moodName = name; return; }
    Sample s;
    if (dir.empty() || !loadWav(dir + "\\" + name + ".wav", s)) {
        std::vector<float> f = make(name);
        s.fmt.wFormatTag = WAVE_FORMAT_PCM; s.fmt.nChannels = 1; s.fmt.nSamplesPerSec = RATE; s.fmt.wBitsPerSample = 16; s.fmt.nBlockAlign = 2; s.fmt.nAvgBytesPerSec = RATE * 2;
        s.pcm.resize(f.size());
        for (size_t i = 0; i < f.size(); i++) s.pcm[i] = (int16_t)std::max(-32767.f, std::min(32767.f, f[i] * 26000.f));
    }
    Voice* v = new Voice;
    v->data = s.pcm;
    if (waveOutOpen(&v->h, WAVE_MAPPER, &s.fmt, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) { delete v; return; }
    v->hdr.lpData = (LPSTR)v->data.data();
    v->hdr.dwBufferLength = (DWORD)(v->data.size() * 2);
    v->hdr.dwFlags = WHDR_BEGINLOOP | WHDR_ENDLOOP;
    v->hdr.dwLoops = 0xFFFFFFFF;
    waveOutPrepareHeader(v->h, &v->hdr, sizeof v->hdr);
    DWORD vol = (DWORD)(0xFFFF * std::max(0, std::min(100, volume)) / 100);
    waveOutSetVolume(v->h, vol | (vol << 16));
    waveOutWrite(v->h, &v->hdr, sizeof v->hdr);
    moodV = v; moodName = name; moodVol = volume;
}
static std::string deskName;
const std::string& deskPlaying() { return deskName; }
void desk(const std::string& dir, const std::string& name, bool play, int volume) {
    if (!play || name.empty() || volume <= 0 || dir.empty()) { mciLoop(deskMci, "", 0); deskName.clear(); return; }
    std::string path = dir + "\\" + name + ".mp3";
    if (name != deskName) {
        mciLoop(deskMci, "", 0); deskName.clear();
        if (!fileThere(path) || !mciLoop(deskMci, path, volume)) return;
        deskName = name;
    } else mciLoop(deskMci, path, volume);
}
void sfx(const std::string& dir, const std::string& name, int volume) {
    reap();
    if (voices.size() >= 8 || volume <= 0) return;
    auto it = cache.find(name);
    if (it == cache.end()) {
        Sample s;
        if (dir.empty() || !loadWav(dir + "\\" + name + ".wav", s)) {
            std::vector<float> f = make(name);
            s.fmt.wFormatTag = WAVE_FORMAT_PCM; s.fmt.nChannels = 1; s.fmt.nSamplesPerSec = RATE; s.fmt.wBitsPerSample = 16; s.fmt.nBlockAlign = 2; s.fmt.nAvgBytesPerSec = RATE * 2;
            s.pcm.resize(f.size());
            for (size_t i = 0; i < f.size(); i++) s.pcm[i] = (int16_t)std::max(-32767.f, std::min(32767.f, f[i] * 26000.f));
        }
        it = cache.emplace(name, s).first;
    }
    Voice* v = new Voice;
    float g = std::max(0, std::min(100, volume)) / 100.f;
    v->data.resize(it->second.pcm.size());
    for (size_t i = 0; i < v->data.size(); i++) v->data[i] = (int16_t)(it->second.pcm[i] * g);
    if (waveOutOpen(&v->h, WAVE_MAPPER, &it->second.fmt, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) { delete v; return; }
    v->hdr.lpData = (LPSTR)v->data.data();
    v->hdr.dwBufferLength = (DWORD)(v->data.size() * 2);
    waveOutPrepareHeader(v->h, &v->hdr, sizeof v->hdr);
    waveOutWrite(v->h, &v->hdr, sizeof v->hdr);
    voices.push_back(v);
}
}  // namespace audio
#elif defined(REZ_SDL_AUDIO)

// ============================================================================ Linux: a small mixer on SDL2's audio device
// Everything is mixed in software at 44.1 kHz stereo: the music and the two loops (decoded from .mp3 with minimp3, or
// read from .wav), and up to eight sound effects at once. Sources at other rates are stepped through at their own rate.
#include <SDL.h>
#include <cstring>
#include <memory>
#include <mutex>
#include <sys/stat.h>
#define MINIMP3_IMPLEMENTATION
#include "minimp3_ex.h"

namespace audio {
struct Pcm { int rate = RATE, ch = 1; std::vector<int16_t> s; };           // interleaved
struct Play { std::shared_ptr<Pcm> p; double pos = 0; float vol = 1; bool loop = false, paused = false; };
static SDL_AudioDeviceID dev = 0;
static bool devFailed = false;
static std::mutex mx;
static Play mus, ambP, deskP, moodP;
static std::vector<Play> fx;
static std::map<std::string, std::shared_ptr<Pcm>> fxCache;

static bool fileThere(const std::string& path) { struct stat st; return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode); }
static void mixOne(Play& pl, float* out, int frames) {
    if (!pl.p || pl.paused || pl.p->s.empty()) return;
    const Pcm& p = *pl.p;
    size_t n = p.s.size() / (size_t)p.ch;
    double step = (double)p.rate / 44100.0;
    for (int i = 0; i < frames; i++) {
        size_t k = (size_t)pl.pos;
        if (k >= n) { if (pl.loop) { pl.pos -= (double)n; k = (size_t)pl.pos; if (k >= n) k = 0; } else { pl.p.reset(); return; } }
        float l = p.s[k * p.ch] / 32768.f, r = p.ch > 1 ? p.s[k * p.ch + 1] / 32768.f : l;
        out[2 * i] += l * pl.vol; out[2 * i + 1] += r * pl.vol;
        pl.pos += step;
    }
}
static void callback(void*, Uint8* stream, int len) {
    float* out = (float*)stream;
    int frames = len / (int)(2 * sizeof(float));
    std::memset(stream, 0, (size_t)len);
    std::lock_guard<std::mutex> g(mx);
    mixOne(mus, out, frames); mixOne(ambP, out, frames); mixOne(deskP, out, frames); mixOne(moodP, out, frames);
    for (auto& f : fx) mixOne(f, out, frames);
    fx.erase(std::remove_if(fx.begin(), fx.end(), [](const Play& p) { return !p.p; }), fx.end());
    for (int i = 0; i < frames * 2; i++) out[i] = std::max(-1.f, std::min(1.f, out[i]));
}
static bool open() {
    if (dev) return true;
    if (devFailed) return false;
    if (SDL_WasInit(SDL_INIT_AUDIO) == 0 && SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) { devFailed = true; return false; }
    SDL_AudioSpec want{}, got{};
    want.freq = 44100; want.format = AUDIO_F32SYS; want.channels = 2; want.samples = 1024; want.callback = callback;
    dev = SDL_OpenAudioDevice(nullptr, 0, &want, &got, 0);
    if (!dev) { devFailed = true; return false; }
    SDL_PauseAudioDevice(dev, 0);
    return true;
}
static std::shared_ptr<Pcm> loadWav(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return nullptr;
    std::vector<char> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (d.size() < 44 || memcmp(d.data(), "RIFF", 4) || memcmp(d.data() + 8, "WAVE", 4)) return nullptr;
    auto p = std::make_shared<Pcm>();
    size_t at = 12;
    bool fmtOk = false;
    while (at + 8 <= d.size()) {
        uint32_t len; memcpy(&len, d.data() + at + 4, 4);
        if (!memcmp(d.data() + at, "fmt ", 4) && len >= 16) {
            uint16_t tag, ch, bits; uint32_t rate;
            memcpy(&tag, d.data() + at + 8, 2); memcpy(&ch, d.data() + at + 10, 2); memcpy(&rate, d.data() + at + 12, 4); memcpy(&bits, d.data() + at + 22, 2);
            if (tag != 1 || bits != 16 || ch < 1 || ch > 2) return nullptr;
            p->ch = ch; p->rate = (int)rate; fmtOk = true;
        } else if (!memcmp(d.data() + at, "data", 4) && fmtOk) {
            size_t n = std::min<size_t>(len, d.size() - at - 8) / 2;
            p->s.resize(n);
            memcpy(p->s.data(), d.data() + at + 8, n * 2);
            return p->s.empty() ? nullptr : p;
        }
        at += 8 + len + (len & 1);
    }
    return nullptr;
}
static std::shared_ptr<Pcm> loadMp3(const std::string& path) {
    mp3dec_t dec;
    mp3dec_file_info_t info{};
    if (mp3dec_load(&dec, path.c_str(), &info, nullptr, nullptr) != 0 || !info.buffer || info.samples == 0) { free(info.buffer); return nullptr; }
    auto p = std::make_shared<Pcm>();
    p->rate = info.hz; p->ch = info.channels;
    p->s.assign(info.buffer, info.buffer + info.samples);
    free(info.buffer);
    return p;
}
static std::shared_ptr<Pcm> loadAny(const std::string& path) {
    if (path.size() > 4) { std::string e = path.substr(path.size() - 4); for (auto& c : e) c = (char)tolower((unsigned char)c); if (e == ".mp3") return loadMp3(path); }
    return loadWav(path);
}
static std::shared_ptr<Pcm> made(const std::string& name) {
    std::vector<float> f = make(name);
    auto p = std::make_shared<Pcm>();
    p->s.resize(f.size());
    for (size_t i = 0; i < f.size(); i++) p->s[i] = (int16_t)std::max(-32767.f, std::min(32767.f, f[i] * 26000.f));
    return p;
}

static std::string musPath;
static bool musFailed = false;
void music(const std::string& path, bool play, int volume) {
    if (path.empty()) { std::lock_guard<std::mutex> g(mx); mus = Play(); musPath.clear(); return; }
    if (path != musPath) {
        if (!play || musFailed || !open()) return;
        auto p = loadAny(path);
        if (!p) { musFailed = true; return; }
        std::lock_guard<std::mutex> g(mx);
        mus = Play(); mus.p = p; mus.loop = true; musPath = path;
    }
    std::lock_guard<std::mutex> g(mx);
    mus.vol = std::max(0, std::min(100, volume)) / 100.f;
    mus.paused = !play;
}
void shutdown() {
    if (dev) { SDL_CloseAudioDevice(dev); dev = 0; }
    mus = ambP = deskP = moodP = Play(); fx.clear(); musPath.clear();
}
static std::string ambName;
const std::string& ambiencePlaying() { return ambName; }
void ambience(const std::string& dir, const std::string& name, bool play, int volume) {
    if (!play || name.empty() || volume <= 0) { std::lock_guard<std::mutex> g(mx); ambP = Play(); ambName.clear(); return; }
    if (name != ambName) {
        if (!open()) return;
        std::shared_ptr<Pcm> p;
        if (!dir.empty() && fileThere(dir + "/" + name + ".mp3")) p = loadMp3(dir + "/" + name + ".mp3");
        if (!p && !dir.empty()) p = loadWav(dir + "/" + name + ".wav");
        if (!p) p = made(name);
        std::lock_guard<std::mutex> g(mx);
        ambP = Play(); ambP.p = p; ambP.loop = true; ambName = name;
    }
    std::lock_guard<std::mutex> g(mx);
    ambP.vol = std::max(0, std::min(100, volume)) / 100.f;
}
static std::string moodName;
const std::string& moodPlaying() { return moodName; }
void mood(const std::string& dir, const std::string& name, bool play, int volume) {
    if (!play || name.empty() || volume <= 0) { std::lock_guard<std::mutex> g(mx); moodP = Play(); moodName.clear(); return; }
    if (name != moodName) {
        if (!open()) return;
        std::shared_ptr<Pcm> p;
        if (!dir.empty() && fileThere(dir + "/" + name + ".mp3")) p = loadMp3(dir + "/" + name + ".mp3");
        if (!p && !dir.empty()) p = loadWav(dir + "/" + name + ".wav");
        if (!p) p = made(name);
        std::lock_guard<std::mutex> g(mx);
        moodP = Play(); moodP.p = p; moodP.loop = true; moodName = name;
    }
    std::lock_guard<std::mutex> g(mx);
    moodP.vol = std::max(0, std::min(100, volume)) / 100.f;
}
static std::string deskName;
const std::string& deskPlaying() { return deskName; }
void desk(const std::string& dir, const std::string& name, bool play, int volume) {
    if (!play || name.empty() || volume <= 0 || dir.empty()) { std::lock_guard<std::mutex> g(mx); deskP = Play(); deskName.clear(); return; }
    if (name != deskName) {
        std::string path = dir + "/" + name + ".mp3";
        { std::lock_guard<std::mutex> g(mx); deskP = Play(); deskName.clear(); }
        if (!fileThere(path) || !open()) return;
        auto p = loadMp3(path);
        if (!p) return;
        std::lock_guard<std::mutex> g(mx);
        deskP.p = p; deskP.loop = true; deskName = name;
    }
    std::lock_guard<std::mutex> g(mx);
    deskP.vol = std::max(0, std::min(100, volume)) / 100.f;
}
void sfx(const std::string& dir, const std::string& name, int volume) {
    if (volume <= 0 || !open()) return;
    auto it = fxCache.find(name);
    if (it == fxCache.end()) {
        std::shared_ptr<Pcm> p = dir.empty() ? nullptr : loadWav(dir + "/" + name + ".wav");
        if (!p) p = made(name);
        it = fxCache.emplace(name, p).first;
    }
    std::lock_guard<std::mutex> g(mx);
    if (fx.size() >= 8) return;
    Play pl; pl.p = it->second; pl.vol = std::max(0, std::min(100, volume)) / 100.f;
    fx.push_back(pl);
}
}  // namespace audio

#else
namespace audio {
void music(const std::string&, bool, int) {}
void shutdown() {}
static std::string ambName;
const std::string& ambiencePlaying() { return ambName; }
void ambience(const std::string&, const std::string& name, bool play, int volume) {
    if (!play || name.empty() || volume <= 0) { ambName.clear(); return; }
    if (name != ambName) { (void)make(name); ambName = name; }       // made all the same, so that the tests run the code
}
static std::string deskName;
const std::string& deskPlaying() { return deskName; }
void desk(const std::string&, const std::string& name, bool play, int volume) { deskName = play && volume > 0 ? name : std::string(); }
static std::string moodName;
const std::string& moodPlaying() { return moodName; }
void mood(const std::string&, const std::string& name, bool play, int volume) {
    if (!play || name.empty() || volume <= 0) { moodName.clear(); return; }
    if (name != moodName) { (void)make(name); moodName = name; }
}
void sfx(const std::string&, const std::string& name, int volume) {
    if (volume <= 0) return;
    (void)make(name);                                        // made all the same, so that the tests run the code
    playedNames.push_back(name);
}
}  // namespace audio
#endif
