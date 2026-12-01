// audio.h - the title music. On Windows it plays through MCI (winmm, part of Windows: no library to ship); elsewhere
// (the Linux test build) it does nothing. Call music() every frame with what you want; it acts only on a change.
#pragma once
#include <string>
#include <vector>

namespace audio {
/** path: an .mp3 or .wav file (empty: none). play: whether it should be heard now. volume: 0-100. Loops. */
void music(const std::string& path, bool play, int volume);
void shutdown();

/**
 * A sound effect, by name: typewriter, teleprinter, stamp, phone, footsteps, car, static, chime, page, click.
 * Each is made in code; a file dir/<name>.wav (16-bit PCM) takes its place if there is one. volume: 0-100.
 * Several can sound at once. On Linux (the tests) nothing is heard, and the names are kept in played().
 */
void sfx(const std::string& dir, const std::string& name, int volume);
const std::vector<std::string>& played();
/**
 * The city's ambience, looped quietly under everything: name "amb_<city>" (london vienna delhi washington berlin bonn
 * moscow), with "_rain" for wet weather. Made in code; dir/<name>.wav replaces it. Empty name or play false: silence.
 */
void ambience(const std::string& dir, const std::string& name, bool play, int volume);
const std::string& ambiencePlaying();
}
