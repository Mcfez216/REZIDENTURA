// audio.h - the title music. On Windows it plays through MCI (winmm, part of Windows: no library to ship); elsewhere
// (the Linux test build) it does nothing. Call music() every frame with what you want; it acts only on a change.
#pragma once
#include <string>

namespace audio {
/** path: an .mp3 or .wav file (empty: none). play: whether it should be heard now. volume: 0-100. Loops. */
void music(const std::string& path, bool play, int volume);
void shutdown();
}
