// audio.cpp - see audio.h.
#include "audio.h"
#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>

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
void shutdown() {
    if (opened) { mci(L"close rezmusic"); opened = false; playing = false; openPath.clear(); }
}
}  // namespace audio
#else
namespace audio {
void music(const std::string&, bool, int) {}
void shutdown() {}
}  // namespace audio
#endif
