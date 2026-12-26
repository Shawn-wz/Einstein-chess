#pragma once

// Short sound cues for the GUI. Audio is optional: every call is safe when the
// device could not be opened, and playback is silent while muted.
enum class Cue { Click, Select, Roll, Move, Capture, Undo, Win, Lose };

namespace audio {
// Open the audio device and synthesize the cue waveforms.
// Return true when sounds are ready to play.
bool init();
// Stop and free all sounds, then close the audio device.
void shutdown();
// Play one cue unless sound is muted or audio is unavailable.
void play(Cue cue);
void setMuted(bool muted);
bool muted();
} // namespace audio
