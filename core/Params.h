// MIT License - Copyright (c) fintonlabs.com
// Every parameter is defined once here. The JUCE layout, the player and the named patterns all come from this table.
// IDs are for ever, and so is the order of every choice list: sessions save the index. Add to the end.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
#include "Phrases.h"

namespace minim {

constexpr int kSteps = 16;
constexpr int kRungs = 8;

enum StepParam { tNote, tAccent, tTie, kStepParamCount };

enum ParamId : int {
    pOn, pLatch, pMode, pRate, pStyle, pGate, pSwing, pOct, pLen, pRise,
    pPhrase, pKey, pReach,
    pChannel, pShift,
    pStepBase,
    pSlotKeys = pStepBase + kSteps * kStepParamCount, pSlotWhen, pControl, pSmooth, // from 0.5
    kNumParams
};
inline int stepParam(int step, int which) { return pStepBase + step * kStepParamCount + which; }

enum Mode { amUp, amDown, amUpDown, amPlayed, amRandom, amChord, amPattern };
inline const std::vector<std::string>& modeNames() { static const std::vector<std::string> v{"Up", "Down", "Up-down", "Played", "Random", "Chord", "Pattern"}; return v; }
inline const std::vector<std::string>& keyNames() { static const std::vector<std::string> v{"As written", "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B", "Your chord"}; return v; }
inline const std::vector<std::string>& reachNames() { static const std::vector<std::string> v{"No limit", "1 octave", "1.5 octaves", "2 octaves", "3 octaves"}; return v; }
inline int reachSemitones(int i) { static const int s[] = {0, 12, 19, 24, 36}; return s[std::clamp(i, 0, 4)]; }
inline const std::vector<std::string>& rateNames() { static const std::vector<std::string> v{"1/4", "1/8", "1/8 T", "1/16", "1/16 T", "1/32"}; return v; }
inline float rateBeats(int i) { static const float b[] = {1.0f, 0.5f, 1.0f / 3, 0.25f, 1.0f / 6, 0.125f}; return b[std::clamp(i, 0, 5)]; }
inline const std::vector<std::string>& styleNames() { static const std::vector<std::string> v{"Rolling", "Anthem", "Pluck", "Offbeat", "Gated", "Random", "Triplet", "Psy bass", "Stabs", "Call", "Climb", "Euclid"}; return v; }
inline bool styleIsChord(int style) { return style == 4 || style == 8; } // these write a rhythm for the whole chord
inline const std::vector<std::string>& channelNames() {
    static const std::vector<std::string> v = [] { std::vector<std::string> c{"As played"}; for (int i = 1; i <= 16; ++i) c.push_back(std::to_string(i)); return c; }();
    return v;
}

inline const std::vector<std::string>& slotKeyNames() { static const std::vector<std::string> v{"Off", "C-2 to G-2", "C-1 to G-1", "C0 to G0"}; return v; }
inline int slotKeyBase(int i) { return i < 1 ? -1 : 12 * (std::min(i, 3) - 1); } // the MIDI note that chooses slot 1
enum SlotWhen { swNow, swBeat, swBar, swFourBars };
inline const std::vector<std::string>& slotWhenNames() { static const std::vector<std::string> v{"At once", "Next beat", "Next bar", "Next 4 bars"}; return v; }

enum class Kind { Float, Int, Bool, Choice };

struct ParamDef {
    std::string id, name, unit;
    Kind kind = Kind::Float;
    float min = 0, max = 1, def = 0;
    const std::vector<std::string>* choices = nullptr;

    float toNorm(float v) const { v = std::clamp(v, min, max); return max > min ? (v - min) / (max - min) : 0.0f; }
    // Snapped to a fine decimal grid so that fromNorm(toNorm(v)) == v exactly, however often a host round-trips it.
    float fromNorm(float n) const {
        n = std::clamp(n, 0.0f, 1.0f);
        if (kind != Kind::Float) return std::round(min + n * (max - min));
        const double step = ((double) max - (double) min) * 1e-6;
        return std::clamp((float) (std::round(((double) min + (double) n * ((double) max - (double) min)) / step) * step), min, max);
    }
};

namespace detail {
inline ParamDef F(std::string id, std::string name, float mn, float mx, float df, std::string unit = "") {
    ParamDef p; p.id = std::move(id); p.name = std::move(name); p.min = mn; p.max = mx; p.def = df; p.unit = std::move(unit); return p;
}
inline ParamDef I(std::string id, std::string name, int mn, int mx, int df, std::string unit = "") {
    ParamDef p = F(std::move(id), std::move(name), (float) mn, (float) mx, (float) df, std::move(unit)); p.kind = Kind::Int; return p;
}
inline ParamDef B(std::string id, std::string name, bool df) {
    ParamDef p = F(std::move(id), std::move(name), 0, 1, df ? 1.0f : 0.0f); p.kind = Kind::Bool; return p;
}
inline ParamDef C(std::string id, std::string name, const std::vector<std::string>& ch, int df) {
    ParamDef p = F(std::move(id), std::move(name), 0, (float) (ch.size() - 1), (float) df); p.kind = Kind::Choice; p.choices = &ch; return p;
}
inline std::vector<ParamDef> build() {
    std::vector<ParamDef> d((size_t) kNumParams);
    d[pOn] = B("on", "On", true);
    d[pLatch] = B("latch", "Latch", false);
    d[pMode] = C("mode", "Mode", modeNames(), amPattern);
    d[pRate] = C("rate", "Rate", rateNames(), 3);
    d[pStyle] = C("style", "Style", styleNames(), 0);
    d[pGate] = F("gate", "Gate", 0.05f, 1, 0.55f, "%");
    d[pSwing] = F("swing", "Swing", 0, 0.75f, 0, "%");
    d[pOct] = I("octaves", "Octaves", 1, 4, 1, "oct");
    d[pLen] = I("length", "Length", 1, kSteps, kSteps, "steps");
    d[pRise] = I("rise", "Rise", 0, 8, 0, "bars");
    d[pPhrase] = I("sequence", "Sequence", 0, kMaxPhrases, 0);
    d[pKey] = C("key", "Key", keyNames(), kKeyFromChord);
    d[pReach] = C("range", "Range", reachNames(), 2);
    d[pChannel] = C("channel", "Output channel", channelNames(), 0);
    d[pShift] = I("octave", "Output octave", -3, 3, 0, "oct");
    static const int roll[kSteps] = {1, 3, 2, 3, 1, 4, 2, 4, 1, 3, 2, 3, 2, 5, 3, 4};
    for (int t = 0; t < kSteps; ++t) {
        const std::string k = "step" + std::to_string(t + 1), n = "Step " + std::to_string(t + 1) + " ";
        d[(size_t) stepParam(t, tNote)] = I(k + "Note", n + "note", 0, kRungs, roll[t]);
        d[(size_t) stepParam(t, tAccent)] = B(k + "Accent", n + "accent", t % 4 == 0);
        d[(size_t) stepParam(t, tTie)] = B(k + "Tie", n + "tie", false);
    }
    d[pSlotKeys] = C("slotKeys", "Slot keys", slotKeyNames(), 0);
    d[pSlotWhen] = C("slotWhen", "Change slot", slotWhenNames(), swBar);
    d[pControl] = I("control", "Control number", 1, 119, 74);
    d[pSmooth] = B("smooth", "Smooth control", false);
    return d;
}
} // namespace detail

inline const std::vector<ParamDef>& paramDefs() { static const std::vector<ParamDef> d = detail::build(); return d; }
inline const ParamDef& paramDef(int id) { return paramDefs()[(size_t) id]; }
inline int findParam(const std::string& id) {
    const auto& d = paramDefs();
    for (int i = 0; i < kNumParams; ++i) if (d[(size_t) i].id == id) return i;
    return -1;
}

struct Rng {
    uint32_t s = 0x9E3779B9u;
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() { return (float) (next() >> 8) * (1.0f / 16777216.0f); }      // 0..1
    float bi() { return uni() * 2.0f - 1.0f; }                                 // -1..1
};

} // namespace minim
