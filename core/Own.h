// MIT License - Copyright (c) fintonlabs.com
// The player's own sequences: written as text, edited a step at a time, made from a grid, and rendered as a clip.
// No JUCE. The window, the saved files and the tests all use these.
#pragma once
#include <memory>
#include <numeric>
#include "Arp.h"

namespace minim {

// ---- as text ----
inline std::string writeSteps(const Phrase& ph) {
    std::string out;
    auto keysOf = [](int keys, int octaves) {
        std::string t; for (int k = 0; k < 4; ++k) if (keys & (1 << k)) t += (char) ('1' + k);
        return std::pair<std::string, std::string>(t, [octaves] { std::string o; if (octaves != 4) { o = "o"; for (int i = 0; i < 6; ++i) if (octaves & (1 << i)) o += (char) ('a' + i); } return o; }());
    };
    for (const auto& s : ph.steps) {
        if (!out.empty()) out += ' ';
        if (s.kind == pkSilent) { out += '.'; continue; }
        if (s.kind == pkHold) { out += '_'; continue; }
        if (s.slide) out += '~';
        const std::string shift = s.shift == 0 ? "" : (s.shift > 0 ? "+" : "") + std::to_string(s.shift);
        if (s.cells != 0) {
            bool first = true;
            for (int o = 0; o < 6; ++o) if (const int keys = (int) (s.cells >> (4 * o) & 15u)) { const auto t = keysOf(keys, 1 << o); out += (first ? "" : "&") + t.first + (first ? shift : "") + t.second; first = false; }
        } else { const auto t = keysOf(s.keys, s.octaves); out += (s.chord ? "*" : s.fixedRoot ? "r" : t.first) + shift + t.second; }
        if (s.velocity != 96) out += "@" + std::to_string(s.velocity);
    }
    return out;
}

// Scale, key order, root and humanise, a bar, then the steps.
inline std::string writePhrase(const Phrase& ph) {
    return std::to_string((int) ph.scale) + " " + std::to_string((int) ph.order) + " " + std::to_string(ph.root) + " " + std::to_string(ph.humanise) + " | " + writeSteps(ph);
}

inline bool readPhrase(const std::string& text, Phrase& out) {
    const auto bar = text.find('|');
    if (bar == std::string::npos || text.size() > 8192) return false;
    int v[4] = {}, n = 0; bool in = false;
    for (size_t i = 0; i < bar; ++i) {
        const char c = text[i];
        if (c >= '0' && c <= '9') { if (!in) { if (n == 4) return false; ++n; in = true; } v[n - 1] = std::min(v[n - 1] * 10 + (c - '0'), 9999); }
        else if (c == ' ') in = false; else return false;
    }
    if (n != 4 || v[0] > skHarmonicMinor || v[1] > koPlayed || v[2] > 127 || v[3] > 127) return false;
    Phrase p = blankPhrase(); p.scale = (StepScale) v[0]; p.order = (KeyOrder) v[1]; p.root = v[2]; p.humanise = v[3];
    if (!parsePhrase(text.c_str() + bar + 1, p.steps)) return false;
    for (const auto& s : p.steps) if (std::abs(s.shift) > 48) return false;
    out = p; return true;
}

inline bool samePhrase(const Phrase& a, const Phrase& b) { return a.scale == b.scale && a.order == b.order && a.root == b.root && a.humanise == b.humanise && a.steps == b.steps; }

// ---- one step ----
constexpr int kKeyRows = 4, kOctaveRows = 6;
inline uint32_t cellBit(int key, int octave) { return 1u << (key + kKeyRows * octave); }
inline uint32_t cellsOf(const PhraseStep& s) { // which key plays in which octave; a chord or root step has none
    if (s.kind != pkNote || s.chord || s.fixedRoot) return 0;
    if (s.cells != 0) return s.cells;
    uint32_t m = 0; for (int o = 0; o < kOctaveRows; ++o) if (s.octaves & (1 << o)) m |= (uint32_t) s.keys << (kKeyRows * o);
    return m;
}
inline void setCells(PhraseStep& s, uint32_t m) {
    if (m == 0) { s = PhraseStep(); return; }
    if (s.kind != pkNote) s = PhraseStep();
    s.kind = pkNote; s.chord = s.fixedRoot = false; s.keys = 0; s.octaves = 0;
    for (int o = 0; o < kOctaveRows; ++o) if (const uint32_t k = m >> (kKeyRows * o) & 15u) { s.keys = (uint8_t) (s.keys | k); s.octaves = (uint8_t) (s.octaves | (1 << o)); }
    s.cells = 0; if (cellsOf(s) != m) s.cells = m;
}
inline bool cellOn(const PhraseStep& s, int key, int octave) {
    if (s.kind != pkNote) return false;
    if (s.chord) return (s.octaves & (1 << octave)) != 0;
    if (s.fixedRoot) return key == 0 && (s.octaves & (1 << octave)) != 0;
    return (cellsOf(s) & cellBit(key, octave)) != 0;
}
// A whole-chord step works an octave at a time. Adding a key to a root step makes it an ordinary one.
inline void setCell(PhraseStep& s, int key, int octave, bool on) {
    if (s.kind == pkNote && (s.chord || (s.fixedRoot && (!on || key == 0)))) {
        if (s.fixedRoot && key != 0) return;
        const int o = on ? s.octaves | (1 << octave) : s.octaves & ~(1 << octave);
        if (o == 0) s = PhraseStep(); else s.octaves = (uint8_t) o;
        return;
    }
    const uint32_t m = cellsOf(s), bit = cellBit(key, octave);
    if (on) setCells(s, m | bit); else if (m & bit) setCells(s, m & ~bit);
}
inline void setChord(PhraseStep& s, bool on, int heldKeys) {
    if (on == (s.kind == pkNote && s.chord)) return;
    if (s.kind != pkNote) { if (!on) return; s = PhraseStep(); s.kind = pkNote; }
    s.fixedRoot = false; s.cells = 0; s.chord = on; s.keys = on ? (uint8_t) 0 : (uint8_t) ((1 << std::clamp(heldKeys, 1, 4)) - 1);
}

// ---- the whole sequence ----
inline void setHold(Phrase& ph, int t, bool on) {
    const int n = (int) ph.steps.size(); auto& s = ph.steps[(size_t) t];
    if (on) { if (n > 1 && ph.steps[(size_t) ((t + n - 1) % n)].kind != pkSilent) { s = PhraseStep(); s.kind = pkHold; } }
    else if (s.kind == pkHold) s = PhraseStep();
}
// A hold with nothing before it holds nothing, so it becomes a rest and the picture stays honest.
inline void tidyHolds(Phrase& ph) {
    const int n = (int) ph.steps.size(); if (n == 0) return;
    for (int i = 0; i < 2 * n; ++i) { auto& s = ph.steps[(size_t) (i % n)]; if (s.kind == pkHold && ph.steps[(size_t) ((i + n - 1) % n)].kind == pkSilent) s = PhraseStep(); }
    bool note = false; for (const auto& s : ph.steps) note = note || s.kind == pkNote;
    if (!note) for (auto& s : ph.steps) s = PhraseStep();
}
// Longer goes on repeating what is there, so lengthening alone never changes what is heard.
inline void setPhraseLength(Phrase& ph, int length) {
    length = std::clamp(length, 1, kMaxPhraseSteps); const size_t n = ph.steps.size();
    if (n == 0) { ph.steps.resize((size_t) length); return; }
    ph.steps.reserve((size_t) length);
    while ((int) ph.steps.size() < length) { const PhraseStep s = ph.steps[ph.steps.size() - n]; ph.steps.push_back(s); }
    ph.steps.resize((size_t) length);
}
inline bool phraseEmpty(const Phrase& ph) { for (const auto& s : ph.steps) if (s.kind == pkNote) return false; return true; }

// How many steps until the grid, and the walk over it, come round together.
inline int gridLoopSteps(const float* params, int keys, int most) {
    const int len = std::clamp((int) params[pLen], 1, kSteps), mode = (int) params[pMode], total = keys * std::clamp((int) params[pOct], 1, 4);
    if (mode >= amChord) return std::min(len, most);
    int hits = 0; for (int t = 0; t < len; ++t) hits += params[stepParam(t, tNote)] > 0.5f && params[stepParam(t, tTie)] < 0.5f;
    if (hits == 0) return std::min(len, most);
    const int period = mode == amUpDown ? std::max(1, 2 * total - 2) : total, loops = mode == amRandom ? 4 : period / std::gcd(hits, period);
    return std::min(len * loops, std::max(len, most / len * len));
}

// The grid as a sequence, sounding as it does now for a chord of this many keys. A walk is written out in full, up to 64 steps.
inline Phrase phraseFromGrid(const float* params, int keys) {
    keys = std::clamp(keys, 1, 16);
    Phrase ph = blankPhrase(); const int mode = (int) params[pMode], len = std::clamp((int) params[pLen], 1, kSteps), total = keys * std::clamp((int) params[pOct], 1, 4);
    const int count = gridLoopSteps(params, keys, kMaxPhraseSteps); int seq = 0; Rng rng;
    if (mode == amPlayed) ph.order = koPlayed;
    if (keys > 4 && mode != amChord) ph.scale = skChord; // the higher keys are reached by walking up the chord
    for (int i = 0; i < count; ++i) {
        const int t = i % len, rung = (int) params[stepParam(t, tNote)]; PhraseStep s;
        if (params[stepParam(t, tTie)] > 0.5f) s.kind = pkHold;
        else if (rung > 0) {
            int at = rung - 1;
            switch (mode) {
                case amChord: case amPattern: break;
                case amDown: at = total - 1 - seq % total; break;
                case amUpDown: { const int period = std::max(1, 2 * total - 2), p = seq % period; at = p < total ? p : period - p; break; }
                case amRandom: at = (int) (rng.next() % (uint32_t) total); break;
                default: at = seq % total; break;
            }
            ++seq; s.kind = pkNote;
            if (mode == amChord) s.chord = true;
            else if (keys > 4) { s.keys = 1; s.shift = at; }
            else setCells(s, cellBit(at % keys, std::min(5, 2 + at / keys)));
            s.velocity = params[stepParam(t, tAccent)] > 0.5f ? 154 : 96; // as much louder as an accent is in the grid
        }
        ph.steps.push_back(s);
    }
    tidyHolds(ph);
    return ph;
}

// ---- as a clip ----
constexpr int kTicksPerBeat = 960;
struct Clip { std::vector<MidiEvent> events; int ticks = 0; }; // offsets are ticks

// One time round, played by the real Player, so the clip cannot differ from what is heard. played: the keys in the order they were pressed.
inline Clip renderClip(const float* params, const Phrase& own, const int* played, int keys, float velocity) {
    Clip clip; auto p = std::make_unique<Player>(); auto out = std::make_unique<MidiOut>();
    std::copy(params, params + kNumParams, p->params); p->params[pOn] = 1; p->params[pLatch] = 0;
    p->setOwn(own); p->prepare(2 * kTicksPerBeat); // at 120 bpm one sample is one tick
    const Phrase* ph = p->currentPhrase();
    const int step = (int) std::lround(rateBeats((int) params[pRate]) * (float) kTicksPerBeat), loop = ph ? (int) ph->steps.size() : gridLoopSteps(params, std::max(1, keys), 256);
    int steps = loop;
    if (params[pSwing] > 0.001f && (steps & 1)) steps *= 2; // swing falls on every other step, so an odd loop comes round after two
    while (steps * step < (int) params[pRise] * 4 * kTicksPerBeat) steps += loop;
    clip.ticks = steps * step;
    auto take = [&](int at) { for (int i = 0; i < out->count; ++i) { clip.events.push_back(out->e[i]); clip.events.back().offset += at; } out->clear(); };
    for (int at = 0; at < clip.ticks; at += 60) {
        p->beginBlock(120, true, (double) at / kTicksPerBeat, *out);
        if (at == 0) for (int i = 0; i < keys; ++i) p->keyDown(played[i], velocity, 1, 0, *out);
        p->run(0, 60, *out); take(at);
    }
    p->allOff(0, *out); take(clip.ticks);
    return clip;
}

} // namespace minim
