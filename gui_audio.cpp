#include "gui_audio.h"

#include <raylib.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace audio {
namespace {

constexpr int SAMPLE_RATE = 44100;
constexpr int CUE_COUNT = static_cast<int>(Cue::Lose) + 1;
constexpr double TAU = 6.283185307179586;

// Per-cue levels keep the busy board sounds below the win chime.
constexpr float VOLUME[CUE_COUNT] = {.5f, .55f, .7f, .8f, .85f, .55f, .8f, .75f};

struct Slot {
    Sound sound{};
    std::vector<short> pcm;
};

Slot slots[CUE_COUNT];
bool initialized = false;
bool ready = false;
bool silenced = false;

// Mix a sine tone with a short linear attack and exponential decay.
void addTone(std::vector<float>& out, double start, double length, double frequency, double gain,
             double decay, double harmonic = 0.0) {
    const int first = int(start * SAMPLE_RATE);
    const int count = int(length * SAMPLE_RATE);
    const int attack = std::min(count, int(.004 * SAMPLE_RATE));
    for (int i = 0; i < count && first + i < int(out.size()); ++i) {
        const double t = double(i) / SAMPLE_RATE;
        double value = std::sin(TAU * frequency * t);
        if (harmonic > 0) value += harmonic * std::sin(TAU * 2 * frequency * t);
        const double shape = (i < attack ? double(i) / attack : 1.0) * std::exp(-decay * t);
        out[first + i] += float(gain * shape * value);
    }
}

// Mix a sine tone whose pitch glides from one frequency to another.
void addSweep(std::vector<float>& out, double start, double length, double from, double to, double gain,
              double decay) {
    const int first = int(start * SAMPLE_RATE);
    const int count = int(length * SAMPLE_RATE);
    const int attack = std::min(count, int(.003 * SAMPLE_RATE));
    double phase = 0;
    for (int i = 0; i < count && first + i < int(out.size()); ++i) {
        const double t = double(i) / SAMPLE_RATE;
        phase += TAU * (from + (to - from) * i / count) / SAMPLE_RATE;
        const double shape = (i < attack ? double(i) / attack : 1.0) * std::exp(-decay * t);
        out[first + i] += float(gain * shape * std::sin(phase));
    }
}

// Mix a deterministic white-noise burst with a short attack and exponential decay.
void addNoise(std::vector<float>& out, double start, double length, double gain, double decay,
              std::uint32_t seed) {
    const int first = int(start * SAMPLE_RATE);
    const int count = int(length * SAMPLE_RATE);
    const int attack = std::min(count, int(.002 * SAMPLE_RATE));
    std::uint32_t state = seed ? seed : 1;
    for (int i = 0; i < count && first + i < int(out.size()); ++i) {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        const float white = float(state >> 8) / float(1 << 23) - 1.f;
        const double t = double(i) / SAMPLE_RATE;
        const double shape = (i < attack ? double(i) / attack : 1.0) * std::exp(-decay * t);
        out[first + i] += float(gain * shape * white);
    }
}

// Synthesize one cue's waveform and trim its trailing silence.
std::vector<float> synthesize(Cue cue) {
    std::vector<float> out(std::size_t(1.25 * SAMPLE_RATE), 0.f);
    switch (cue) {
    case Cue::Click:
        addTone(out, 0, .05, 1100, .22, 70);
        addNoise(out, 0, .012, .10, 160, 11);
        break;
    case Cue::Select:
        addTone(out, 0, .08, 1320, .20, 55, .25);
        addTone(out, 0, .08, 660, .10, 55);
        break;
    case Cue::Roll: {
        // Taps slow down and fade like a die settling on stone.
        double at = 0, gap = .045;
        float level = .34f;
        for (int tap = 0; tap < 7; ++tap) {
            addNoise(out, at, .022, level, 150, 101 + tap * 17);
            addTone(out, at, .05, 240 + 40 * (tap % 3), level * .9, 70);
            addTone(out, at, .03, 1900 + 180 * (tap % 2), level * .35, 110);
            at += gap;
            gap *= 1.16;
            level *= .82f;
        }
        addNoise(out, at, .03, .16, 100, 999);
        addTone(out, at, .08, 150, .22, 45);
        break;
    }
    case Cue::Move:
        addTone(out, 0, .16, 150, .55, 38);
        addTone(out, 0, .08, 300, .16, 60);
        addNoise(out, 0, .014, .18, 170, 23);
        break;
    case Cue::Capture:
        addNoise(out, 0, .16, .48, 26, 37);
        addTone(out, 0, .12, 150, .42, 35);
        for (int i = 0; i < 6; ++i) {
            const double freq[] = {2140, 2680, 3310, 4190, 5120, 6230};
            addTone(out, .012 + i * .016, .34, freq[i], .13 - i * .012, 10 + i * 2);
        }
        break;
    case Cue::Undo:
        addSweep(out, 0, .16, 720, 320, .27, 18);
        break;
    case Cue::Win: {
        const double notes[] = {523.25, 659.25, 783.99, 1046.5};
        for (int i = 0; i < 4; ++i) {
            addTone(out, i * .105, .75, notes[i], .21, 4.2, .2);
            addTone(out, i * .105, .55, notes[i] * 2, .05, 6);
        }
        break;
    }
    case Cue::Lose: {
        const double notes[] = {392.0, 329.63, 261.63};
        for (int i = 0; i < 3; ++i) addTone(out, i * .13, .6, notes[i], .2, 4.5, .15);
        break;
    }
    }
    std::size_t last = 0;
    for (std::size_t i = 0; i < out.size(); ++i)
        if (std::fabs(out[i]) > 1e-4f) last = i + 1;
    out.resize(std::max<std::size_t>(last, 1));
    return out;
}

} // namespace

// Open the audio device and synthesize every cue into a static 16-bit mono wave.
// Return false and leave playback silent when no audio device is available.
bool init() {
    if (initialized) return ready;
    initialized = true;
    InitAudioDevice();
    if (!IsAudioDeviceReady()) return false;
    for (int i = 0; i < CUE_COUNT; ++i) {
        const auto samples = synthesize(static_cast<Cue>(i));
        auto& slot = slots[i];
        slot.pcm.resize(samples.size());
        for (std::size_t j = 0; j < samples.size(); ++j)
            slot.pcm[j] = short(std::clamp(samples[j], -1.f, 1.f) * 32767.f);
        Wave wave{unsigned(slot.pcm.size()), SAMPLE_RATE, 16, 1, slot.pcm.data()};
        slot.sound = LoadSoundFromWave(wave);
        if (IsSoundValid(slot.sound)) SetSoundVolume(slot.sound, VOLUME[i]);
    }
    ready = true;
    return true;
}

// Release every sound before closing the device, then clear the sample storage.
void shutdown() {
    if (ready) {
        for (auto& slot : slots) UnloadSound(slot.sound);
    }
    if (initialized && IsAudioDeviceReady()) CloseAudioDevice();
    for (auto& slot : slots) slot = {};
    initialized = false;
    ready = false;
}

// Play a synthesized cue. Calls before init() or without a device do nothing.
void play(Cue cue) {
    if (!ready || silenced) return;
    const int index = static_cast<int>(cue);
    if (index < 0 || index >= CUE_COUNT) return;
    if (IsSoundValid(slots[index].sound)) PlaySound(slots[index].sound);
}

void setMuted(bool muted) { silenced = muted; }
bool muted() { return silenced; }

} // namespace audio
