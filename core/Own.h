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
        if (s.chance != 100) out += "%" + std::to_string((int) s.chance);
        if (s.repeats != 1) out += "x" + std::to_string((int) s.repeats);
    }
    return out;
}

// Scale, key order, root and humanise, a bar, then the steps. A lane with a length of its own follows after another bar: its letter, then
// its values. The control lane is written with = when it is as long as the notes. 0.4 wrote none of these, and never will need to.
constexpr char kLaneLetters[] = "LMCRT";
inline std::string writeLanes(const Phrase& ph) {
    std::string out;
    for (int l = 0; l < kLaneCount; ++l) {
        if (l == lnControl ? !ph.control : ph.lanes[l].length == 0) continue;
        out += std::string(" | ") + kLaneLetters[l] + (ph.lanes[l].length == 0 ? "=" : "");
        for (int i = 0; i < laneLength(ph, l); ++i) out += " " + std::to_string(ph.lanes[l].v[i]);
    }
    return out;
}
inline std::string writePhrase(const Phrase& ph) {
    return std::to_string((int) ph.scale) + " " + std::to_string((int) ph.order) + " " + std::to_string(ph.root) + " " + std::to_string(ph.humanise) + " | " + writeSteps(ph) + writeLanes(ph);
}

inline bool readLane(const std::string& t, Phrase& ph) {
    size_t i = 0; while (i < t.size() && t[i] == ' ') ++i;
    if (i >= t.size()) return false;
    int lane = 0; while (lane < kLaneCount && kLaneLetters[lane] != t[i]) ++lane;
    if (lane == kLaneCount) return false;
    ++i; const bool follows = i < t.size() && t[i] == '='; if (follows) ++i;
    if ((follows && lane != lnControl) || (lane == lnControl ? ph.control : ph.lanes[lane].length > 0)) return false;
    Lane l; int n = 0; const LaneRange r = laneRange(lane);
    while (i < t.size()) {
        if (t[i] == ' ') { ++i; continue; }
        const bool minus = t[i] == '-'; if (minus) ++i;
        int v = 0, digits = 0; while (i < t.size() && t[i] >= '0' && t[i] <= '9') { v = std::min(v * 10 + (t[i++] - '0'), 999); ++digits; }
        if (minus) v = -v;
        if (digits == 0 || v < r.min || v > r.max || n >= kMaxPhraseSteps) return false;
        l.v[n++] = (int16_t) v;
    }
    if (n == 0 || (follows && n != (int) ph.steps.size())) return false;
    l.length = follows ? 0 : n; ph.lanes[lane] = l; if (lane == lnControl) ph.control = true;
    return true;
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
    auto end = text.find('|', bar + 1);
    if (!parsePhrase(text.substr(bar + 1, end == std::string::npos ? end : end - bar - 1).c_str(), p.steps)) return false;
    while (end != std::string::npos) { const auto next = text.find('|', end + 1); if (!readLane(text.substr(end + 1, next == std::string::npos ? next : next - end - 1), p)) return false; end = next; }
    for (const auto& s : p.steps) if (std::abs(s.shift) > 48) return false;
    out = p; return true;
}

inline bool samePhrase(const Phrase& a, const Phrase& b) { return a.scale == b.scale && a.order == b.order && a.root == b.root && a.humanise == b.humanise && a.steps == b.steps && a.control == b.control && std::equal(a.lanes, a.lanes + kLaneCount, b.lanes); }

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
// ---- lanes ----
inline int laneValue(const Phrase& ph, int lane, int i) {
    if (ph.lanes[lane].length > 0) return ph.lanes[lane].v[i % ph.lanes[lane].length];
    if (lane == lnControl) return ph.control ? ph.lanes[lane].v[i % (int) ph.steps.size()] : -1;
    const auto& s = ph.steps[(size_t) (i % (int) ph.steps.size())];
    return s.kind != pkNote ? laneRange(lane).def : lane == lnLoud ? s.velocity : lane == lnMove ? s.shift : lane == lnChance ? s.chance : s.repeats;
}
// Whether there is anything to set at i: a lane as long as the notes has a value only where there is a note. Control can move at any step.
inline bool laneHas(const Phrase& ph, int lane, int i) { return lane == lnControl || ph.lanes[lane].length > 0 || ph.steps[(size_t) (i % (int) ph.steps.size())].kind == pkNote; }
inline void setLaneValue(Phrase& ph, int lane, int i, int v) {
    if (!laneHas(ph, lane, i)) return;
    const LaneRange r = laneRange(lane); v = std::clamp(v, r.min, r.max); const int n = laneLength(ph, lane); i %= n;
    if (lane == lnControl) {
        if (!ph.control) { if (v < 0) return; ph.control = true; std::fill(ph.lanes[lane].v, ph.lanes[lane].v + n, (int16_t) -1); }
        ph.lanes[lane].v[i] = (int16_t) v;
        if (std::all_of(ph.lanes[lane].v, ph.lanes[lane].v + n, [](int16_t x) { return x < 0; })) { ph.control = false; ph.lanes[lane] = {}; } // nothing left to send
        return;
    }
    if (ph.lanes[lane].length > 0) { ph.lanes[lane].v[i] = (int16_t) v; return; }
    auto& s = ph.steps[(size_t) i];
    if (lane == lnLoud) s.velocity = v; else if (lane == lnMove) s.shift = v; else if (lane == lnChance) s.chance = (uint8_t) v; else s.repeats = (uint8_t) v;
}
// 0 makes the lane as long as the notes again, keeping what the first time round played. Longer repeats what is there.
inline void setLaneLength(Phrase& ph, int lane, int length) {
    const int old = laneLength(ph, lane), notes = (int) ph.steps.size(); length = std::clamp(length, 0, kMaxPhraseSteps);
    if (notes == 0 || length == ph.lanes[lane].length) return;
    int v[kMaxPhraseSteps]; for (int i = 0; i < kMaxPhraseSteps; ++i) v[i] = laneValue(ph, lane, i % old);
    if (lane == lnControl && !ph.control) return; // nothing to have a length yet
    ph.lanes[lane] = {}; ph.lanes[lane].length = length;
    if (length > 0 || lane == lnControl) { for (int i = 0; i < (length > 0 ? length : notes); ++i) ph.lanes[lane].v[i] = (int16_t) v[i]; if (lane == lnControl) setLaneValue(ph, lane, 0, v[0]); return; }
    for (int i = 0; i < notes; ++i) setLaneValue(ph, lane, i, v[i]);
}
// How many steps until the notes and every lane come round together.
inline int phraseLoopSteps(const Phrase& ph, int most) {
    const int notes = (int) ph.steps.size(); long long all = notes;
    for (int l = 0; l < kLaneCount; ++l) if (ph.lanes[l].length > 0) all = std::lcm(all, (long long) ph.lanes[l].length);
    return all <= most ? (int) all : std::max(notes, most / notes * notes);
}
inline void clearPhrase(Phrase& ph) { for (auto& s : ph.steps) s = PhraseStep(); ph.control = false; for (auto& l : ph.lanes) l = {}; }

// Longer goes on repeating what is there, so lengthening alone never changes what is heard.
inline void setPhraseLength(Phrase& ph, int length) {
    length = std::clamp(length, 1, kMaxPhraseSteps); const size_t n = ph.steps.size();
    if (n == 0) { ph.steps.resize((size_t) length); return; }
    if (ph.control && ph.lanes[lnControl].length == 0) { auto& v = ph.lanes[lnControl].v; for (int i = 0; i < kMaxPhraseSteps; ++i) v[i] = i < length ? v[(size_t) i % n] : (int16_t) 0; }
    ph.steps.reserve((size_t) length);
    while ((int) ph.steps.size() < length) { const PhraseStep s = ph.steps[ph.steps.size() - n]; ph.steps.push_back(s); }
    ph.steps.resize((size_t) length);
    if (ph.control) setLaneValue(ph, lnControl, 0, ph.lanes[lnControl].v[0]); // cut down to nothing, it is off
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
    const int step = (int) std::lround(rateBeats((int) params[pRate]) * (float) kTicksPerBeat); int loop = ph ? phraseLoopSteps(*ph, 512) : gridLoopSteps(params, std::max(1, keys), 256);
    int steps = loop;
    if (ph && (ph->lanes[lnChance].length > 0 || std::any_of(ph->steps.begin(), ph->steps.end(), [](const PhraseStep& s) { return s.kind == pkNote && s.chance < 100; }))) loop = steps = std::max(loop, std::min(4 * loop, 512 / loop * loop)); // chance: four different times round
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
