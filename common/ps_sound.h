// TyFMCGFX 1.6.9 - menu sounds (both builds).
// The sounds live inside the mod: at start-up it loads files/TyFMCGFX/sounds/<name>.ogg (click.ogg, select.ogg, back.ogg,
// open.ogg, close.ogg - replace them with your own if you like) and, if a file is missing, synthesizes the same sound itself
// (no mp3, no extra library). Playback: AAudio (Android 8+, loaded with dlopen so older phones simply stay silent), one small
// low-latency stream mixed in a callback - it never touches the game's own OpenAL / OpenSL audio.
//   click  - PS2-style menu cursor tick (short bright blip, fast pitch drop)
//   select - two-note confirm blip (row toggled / page opened)
//   back   - the same two notes falling
//   open   - nostalgic console intro swell (soft major-9 pad, shimmer and air, like a PS2 boot / PS5 start screen)
//   close  - short soft falling chord
#pragma once
#include <stdint.h>
#include <vector>

enum PSSound { PSSND_CLICK, PSSND_SELECT, PSSND_BACK, PSSND_OPEN, PSSND_CLOSE, PSSND_COUNT };

namespace pssnd {

constexpr int kRate = 48000;                                     // synth / file sample rate (mono)
inline const char* const kNames[PSSND_COUNT] = { "click", "select", "back", "open", "close" };

// ---- synthesizer (also used by tools/gen_sounds.cpp to write the shipped .ogg files) ----
std::vector<float> Synth(int id);

// ---- runtime ----
void Init(const char* modFolder);         // loads <modFolder>/sounds/*.ogg, synthesizes what is missing; opens no stream yet
void Configure(bool on, float volume);    // [Interface] ClickSounds / SoundVolume
void Play(int id);                        // any thread
void Tick(float dt);                      // render thread, once per frame: opens / closes the stream as needed
struct Stats { bool aaudio = false, open = false; int fromFile = 0, synthesized = 0, played = 0; char note[96] = ""; };
const Stats& S();

} // namespace pssnd
