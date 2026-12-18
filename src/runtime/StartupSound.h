#pragma once
// Startup sound and menu-music hold of the Mojang intro (Windows: SoundEngine::playFromMemory / pauseMusic).
//
// Android has no direct handle on the game's sound engine, so this talks to FMOD (libfmod.so, the library the game
// itself uses; its C++ API is exported):
//   * the startup sound plays on a private FMOD system, so the game's own file-system callbacks and mixer are left
//     alone; its volume is multiplied by the game's master volume (read from the game's FMOD system);
//   * "hold menu music" pauses the game's channel groups whose name contains "music". They are found by hooking
//     FMOD::System::createChannelGroup in libminecraftpe.so, which also reveals the game's System* (hook on
//     FMOD::System::update). If the game names its music group differently, nothing is held and the sound still plays.
// Every function is a no-op when FMOD cannot be resolved; failures are reported by return value / log, never thrown.
#include <filesystem>

namespace animated_mojang::audio {

void installGameAudioHooks();                          // once, from the mod's start
bool prepare(std::filesystem::path const& file);       // create the private system and load the sound (idempotent)
bool start(float volume);                              // true when playback began
bool playing();                                        // true while the sound is audible
void fadeOut(double durationMs);                       // linear fade of the running sound, then stop
void update(double nowMs);                             // render thread, every frame: pumps FMOD and the fade
void holdMenuMusic(bool hold);                         // pause / resume the game's music groups
void shutdown();

} // namespace animated_mojang::audio
