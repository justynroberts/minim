// MIT License - Copyright (c) fintonlabs.com
// Fixed sequences: patterns that need more than the 16-step grid can hold. Up to 64 steps, with octaves, stacked keys,
// chords, slides, scale steps, notes in a fixed key and a velocity for every step.
//
// One token per step:
//   .  silence      _  hold the note before      ~  before a note: slide into it from the note before
//   1 to 4  held keys, together if there are several (13)      *  every held key      r  the root of the key, whatever is held
//   +2 -1  steps up or down the sequence's scale      oabcdef  octaves, a = two down, c = as held, f = three up (obc plays two)
//   &  joins keys that sit in different octaves: 1ob&3od plays key 1 an octave down and key 3 an octave up
//   %60  chance in a hundred of playing, always if it is left out      x3  struck three times inside the step
//   @112  velocity, 96 if it is left out, up to 160 for a step that is pushed as hard as an accent in the grid
#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace minim {

enum KeyOrder { koLow, koHigh, koPlayed };                                     // which held key counts as 1
enum StepScale { skSemitones, skChord, skMajor, skMinor, skHarmonicMinor };    // what a step up or down means
enum PhraseKind { pkSilent, pkHold, pkNote };
constexpr int kMaxPhraseSteps = 64;
constexpr int kMaxPhrases = 511; // the range of the parameter, with room to add
constexpr int kOwnPhrase = kMaxPhrases; // this place is the player's own sequence, never a factory one
constexpr int kMaxLoud = 160;
constexpr int kMaxRepeats = 8;

struct PhraseStep { PhraseKind kind = pkSilent; bool slide = false, chord = false, fixedRoot = false; uint8_t keys = 0, octaves = 4; int shift = 0, velocity = 96;
    uint8_t chance = 100, repeats = 1;
    uint32_t cells = 0; // only when keys and octaves cannot say it: bit key + 4 * octave
    bool operator==(const PhraseStep& o) const { return kind == o.kind && slide == o.slide && chord == o.chord && fixedRoot == o.fixedRoot && keys == o.keys && octaves == o.octaves && shift == o.shift && velocity == o.velocity && chance == o.chance && repeats == o.repeats && cells == o.cells; }
};

// Lanes that can go round at a length of their own, whatever the notes do. Only the player's own sequences use them.
enum LaneId { lnLoud, lnMove, lnChance, lnRepeat, lnControl, kLaneCount };
struct LaneRange { int min, max, def; };
inline LaneRange laneRange(int lane) { static const LaneRange r[] = {{1, kMaxLoud, 96}, {-48, 48, 0}, {1, 100, 100}, {1, kMaxRepeats, 1}, {-1, 127, -1}}; return r[lane]; } // control: -1 sends nothing
struct Lane {
    int length = 0;                      // 0: as long as the notes. The first four then live in the steps themselves
    int16_t v[kMaxPhraseSteps] = {};
    bool operator==(const Lane& o) const { return length == o.length && std::equal(v, v + kMaxPhraseSteps, o.v); }
};

struct Phrase {
    const char* name; const char* group;
    int rate; float gate;
    KeyOrder order; StepScale scale;
    int root;        // MIDI note of the key it was written in
    int humanise;    // random velocity, plus or minus
    const char* grid;
    std::vector<PhraseStep> steps = {};
    bool control = false;                // the control lane sends something
    Lane lanes[kLaneCount] = {};
    bool usesKey() const { if (scale >= skMajor) return true; for (const auto& s : steps) if (s.fixedRoot) return true; return false; }
};

inline Phrase blankPhrase() { return {"", "", 3, 0.55f, koLow, skSemitones, 57, 0, ""}; }

// False if any token cannot be read.
inline bool parsePhrase(const char* grid, std::vector<PhraseStep>& out) {
    out.clear();
    for (const char* c = grid; *c;) {
        if (*c == ' ') { ++c; continue; }
        PhraseStep s;
        if (*c == '.') ++c;
        else if (*c == '_') { s.kind = pkHold; ++c; }
        else {
            s.kind = pkNote;
            if (*c == '~') { s.slide = true; ++c; }
            if (*c == '*') { s.chord = true; ++c; }
            else if (*c == 'r') { s.fixedRoot = true; ++c; }
            else while (*c >= '1' && *c <= '4') s.keys = (uint8_t) (s.keys | (1 << (*c++ - '1')));
            if (!s.chord && !s.fixedRoot && s.keys == 0) return false;
            auto number = [&] { int v = 0; while (*c >= '0' && *c <= '9') v = std::min(v * 10 + (*c++ - '0'), 999); return v; };
            if (*c == '+' || *c == '-') { const int sign = *c++ == '-' ? -1 : 1; s.shift = sign * number(); }
            if (*c == 'o') { ++c; s.octaves = 0; while (*c >= 'a' && *c <= 'f') s.octaves = (uint8_t) (s.octaves | (1 << (*c++ - 'a'))); if (s.octaves == 0) return false; }
            if (*c == '&') {
                if (s.keys == 0) return false;
                auto add = [&s](int keys, int octaves) { for (int o = 0; o < 6; ++o) if (octaves & (1 << o)) s.cells |= (uint32_t) keys << (4 * o); };
                add(s.keys, s.octaves);
                while (*c == '&') {
                    int keys = 0, octaves = 0; ++c;
                    while (*c >= '1' && *c <= '4') keys |= 1 << (*c++ - '1');
                    if (*c == 'o') { ++c; while (*c >= 'a' && *c <= 'f') octaves |= 1 << (*c++ - 'a'); if (octaves == 0) return false; } else octaves = 4;
                    if (keys == 0) return false;
                    add(keys, octaves); s.keys = (uint8_t) (s.keys | keys); s.octaves = (uint8_t) (s.octaves | octaves);
                }
            }
            if (*c == '@') { ++c; s.velocity = number(); if (s.velocity < 1 || s.velocity > kMaxLoud) return false; }
            if (*c == '%') { ++c; const int n = number(); if (n < 1 || n > 100) return false; s.chance = (uint8_t) n; }
            if (*c == 'x') { ++c; const int n = number(); if (n < 1 || n > kMaxRepeats) return false; s.repeats = (uint8_t) n; }
        }
        if (*c != ' ' && *c != 0) return false;
        out.push_back(s);
    }
    return !out.empty() && (int) out.size() <= kMaxPhraseSteps;
}

inline int laneLength(const Phrase& ph, int lane) { return ph.lanes[lane].length > 0 ? ph.lanes[lane].length : (int) ph.steps.size(); }

// The step that falls on beat-grid step k, with each lane read at its own length. The player, the clip and the window all ask here.
inline PhraseStep phraseStepAt(const Phrase& ph, long long k) {
    auto wrap = [k](int n) { return (size_t) (((k % n) + n) % n); };
    PhraseStep s = ph.steps[wrap((int) ph.steps.size())];
    if (s.kind != pkNote) return s;
    if (const int n = ph.lanes[lnLoud].length) s.velocity = ph.lanes[lnLoud].v[wrap(n)];
    if (const int n = ph.lanes[lnMove].length) s.shift = ph.lanes[lnMove].v[wrap(n)];
    if (const int n = ph.lanes[lnChance].length) s.chance = (uint8_t) ph.lanes[lnChance].v[wrap(n)];
    if (const int n = ph.lanes[lnRepeat].length) s.repeats = (uint8_t) ph.lanes[lnRepeat].v[wrap(n)];
    return s;
}
inline int controlAt(const Phrase& ph, long long k) { if (!ph.control || ph.steps.empty()) return -1; const int n = laneLength(ph, lnControl); return ph.lanes[lnControl].v[((k % n) + n) % n]; }

// Projects store a sequence by its place in this list, so add to the end only.
inline const std::vector<Phrase>& phrases() {
    static const std::vector<Phrase> all = [] {
        std::vector<Phrase> p = {
            {"Riff Climb", "Runs", 3, 0.9f, koLow, skSemitones, 57, 0, "1 2 3 4  2 3 4 1od  3 4 1od 2od  4 1od 2od 3od"},
            {"Riff Descent", "Runs", 3, 0.9f, koLow, skSemitones, 57, 0, "4od 3od 2od 1od  3od 2od 1od 4  2od 1od 4 3  1od 4 3 2"},
            {"Riff There and Back", "Runs", 3, 0.9f, koLow, skSemitones, 57, 0, "1 2 3 4  2 3 4 1od  3 4 1od 2od  4 1od 2od 3od  3od 2od 1od 4  2od 1od 4 3  1od 4 3 2  4 3 2 1"},
            {"Riff Long Way Round", "Runs", 3, 0.9f, koLow, skSemitones, 57, 0, "1 2 3 4  2 3 4 1od  3 4 1od 2od  4 1od 2od 3od  1od 2od 3od 4od  2od 3od 4od 1oe  3od 4od 1oe 2oe  4od 1oe 2oe 3oe  4oe 3oe 2oe 1oe  3oe 2oe 1oe 4od  2oe 1oe 4od 3od  1oe 4od 3od 2od  4od 3od 2od 1od  3od 2od 1od 4  2od 1od 4 3  1od 4 3 2"},
            {"Broken Thirds Climb", "Runs", 3, 0.9f, koLow, skSemitones, 57, 0, "1 2 3 2  3 1od 3 1od  2od 1od 2od 3od  2od 3od 1oe 3od  1oe 2oe 1oe 2oe  3oe 2oe 3oe 1of  3oe 1of 2of 1of  2of 3of 2of 3of"},
            {"Broken Thirds Return", "Runs", 3, 0.9f, koLow, skSemitones, 57, 0, "1 2 3 2  3 1od 3 1od  2od 1od 2od 3od  2od 3od 1oe 3od  1oe 2oe 3oe 2oe  1oe 2oe 1oe 3od  1oe 3od 2od 3od  2od 1od 2od 1od"},
            {"Broken Thirds Long Way", "Runs", 3, 0.9f, koLow, skSemitones, 57, 0, "1 2 3 2  3 1od 3 1od  2od 1od 2od 3od  2od 3od 1oe 3od  1oe 2oe 1oe 2oe  3oe 2oe 3oe 1of  3oe 1of 2of 1of  2of 3of 2of 3of  3of 2of 1of 2of  1of 3oe 1of 3oe  2oe 3oe 2oe 1oe  2oe 1oe 3od 1oe  3od 2od 3od 2od  1od 2od 1od 3  1od 3 2 3  2 1 2 1"},
            {"Thunder Pedal", "Runs", 3, 0.78f, koLow, skSemitones, 57, 0, "2 3ob 1 3ob  2 3ob 1 3ob"},
            {"Classic Gate Wide", "Chords", 3, 0.33f, koLow, skSemitones, 57, 0, "*obc *obc *obc _  *obc *obc *obc _"},
            {"Classic Gate Full", "Chords", 3, 0.95f, koLow, skSemitones, 57, 0, "*obc *obc *obc _  *obc *obc *obc _"},
            {"Dancefloor Push", "Chords", 3, 0.74f, koLow, skSemitones, 57, 0, "* . . *obc  . . * .  . *obc . .  * . *obc ."},
            {"Dancefloor Push Wide", "Chords", 3, 0.74f, koLow, skSemitones, 57, 0, "*oabc . . *oabc  . . *oabc .  . *oabc . .  *oabc . *oabc ."},
            {"Dancefloor Push Held", "Chords", 3, 0.52f, koLow, skSemitones, 57, 0, "*oabc _ _ *oabc  _ _ *oabc _  _ *oabc _ _  *oabc _ *oabc _"},
            {"Dancefloor Answer Wide", "Chords", 3, 0.74f, koLow, skSemitones, 57, 0, ". . *obc .  * * 1obc .  * . 1obc *  . . *obc ."},
            {"Pairs and Bass", "Chords", 3, 0.5f, koLow, skSemitones, 57, 0, "*obc *obc 1ob *obc  *obc . *obc *obc  . *obc *obc .  *obc . *obc ."},
            {"Pairs Three Deep", "Chords", 3, 0.5f, koLow, skSemitones, 57, 0, "*oabc *obc 1oab *obc  *oabc . *oabc *obc  . *obc *oabc .  *oabc . *oabc ."},
            {"Five Then Eighths Deep", "Chords", 3, 0.5f, koLow, skSemitones, 57, 0, "*obc * *oabc *  *obc . *oabc .  *obc . *oabc .  *obc . *oabc ."},
            {"Pumped Eighths", "Chords", 3, 0.8f, koLow, skSemitones, 57, 0, "*@112 . *oabc .  * . *oabc .  *@112 . *oabc .  * . *oabc ."},
            {"Pumped Eighths Wide", "Chords", 3, 0.8f, koLow, skSemitones, 57, 0, "*oabc@112 . *oabc .  *oabc . *oabc .  *oabc@112 . *oabc .  *oabc . *oabc ."},
            {"Pumped Eighths Held", "Chords", 3, 0.8f, koLow, skSemitones, 57, 0, "*oabc@112 _ *oabc _  *oabc _ *oabc _  *oabc@112 _ *oabc _  *oabc _ *oabc _"},
            {"Iron Arp", "Arps", 3, 0.5f, koHigh, skSemitones, 57, 0, "3ob 2 1 3ob  2 1 3ob 2  1 3ob 1 3ob  2 1 3ob 2"},
            {"Low Anchor", "Arps", 3, 0.58f, koLow, skSemitones, 57, 0, "1ob . 3 1ob  1 2 1ob 3"},
            {"Low Anchor Turn", "Arps", 3, 0.58f, koLow, skSemitones, 57, 0, "1ob 3 2 1ob  1 1ob 2 3"},
            {"Two Key Answer", "Arps", 3, 0.58f, koLow, skSemitones, 57, 0, "1 _ 1ob .  1ob . 1 _  2 _ 1ob .  1 _ 1ob 1+1"},
            {"Two Key Weave", "Arps", 3, 0.58f, koLow, skSemitones, 57, 0, "2 1ob 1 3  1ob 1 3 1  2 1ob 1 3  1ob 1 3 1ob"},
            {"Mirage", "Arps", 3, 0.56f, koLow, skSemitones, 57, 0, "1 2 * 2"},
            {"Opening Titles", "Arps", 3, 0.5f, koLow, skSemitones, 57, 0, "1ob 2 3 1ob  3 2 3 4  1ob 4 3 1ob  1 2 1ob 3"},
            {"Pedal Thirty-Two", "Arps", 3, 0.61f, koLow, skSemitones, 57, 0, "1 1ob 2 1ob  3 1ob 1 1ob  2 1ob 3 1ob  1 1ob 2 1ob  3 1ob 1 1ob  2 1ob 3 1ob  1 1ob 2 1ob  3 1ob 3 2"},
            {"Signal", "Arps", 3, 0.9f, koLow, skSemitones, 57, 0, "1ob _ 2 _  1ob 2 _ 1ob  2 _ 1ob 2  _ 1ob 2 _"},
            {"Signal Three Deep", "Arps", 3, 0.8f, koLow, skSemitones, 57, 0, "1oa 1ob 2 1oa  1ob 2 1oa 1ob  2 1oa 1ob 2  1oa 1ob 2 1ob"},
            {"One Fine Day", "Arps", 3, 0.61f, koLow, skSemitones, 57, 0, "2 1oa 1ob 3  1oa 1ob 3 1ob  2 1oa 1ob 3  1ob 1oa 3 1ob"},
            {"Deep Stagger", "Arps", 3, 0.53f, koLow, skSemitones, 57, 0, "3 1oa 2 1oa  2 1oa 1ob 3  1oa 1ob 2 1oa  2 1oa 1ob 1oa"},
            {"Loose Wire", "Arps", 3, 0.95f, koLow, skSemitones, 57, 0, "1ob@112 2@80 1ob@64 4ob  2@80 _ 3ob@127 1ob  _ 2@80 1ob _  2@112 1ob 3@80 1ob@112"},
            {"Stage Two", "Arps", 3, 0.65f, koLow, skSemitones, 57, 0, "13ob . 12ob .  1ob 2 1ob 3  1ob 2 1ob .  1ob 2 1ob 2"},
            {"Stage Two Deep", "Arps", 3, 0.66f, koLow, skSemitones, 57, 0, "3 1ob 2 1oa  1ob 2 1oa 3  1ob 2 1oa 1ob  2 2 1oa 2"},
            {"Piano Eighths", "Arps", 1, 0.82f, koLow, skMinor, 57, 0, "1ob 1 2 3  1ob 1 2 3+1"},
            {"Daylight", "Arps", 3, 0.7f, koHigh, skMinor, 69, 0, ". r+4 . .  r+6 . r+4 .  1 . . 1  . . r+6 ."},
            {"Daylight Deep", "Arps", 3, 0.7f, koLow, skMinor, 69, 0, "1ob r+4 1oa 1ob  r+6 1oa r+4 1ob  2 1oa 1ob 2  1oa 1ob r+6 1oa"},
            {"Dust Trail", "Arps", 3, 0.8f, koLow, skSemitones, 57, 0, "1@64 3 2 1  1ob . 3 ."},
            {"Minor Steps One", "Scales", 3, 0.8f, koLow, skMinor, 57, 0, ". 2+2 2+3@100 .  2+5 2+4 . 2@97  2+2@97 . 2@97 2+2@97  . 2+1@92 . 2@100"},
            {"Minor Steps One with Bass", "Scales", 3, 0.7f, koLow, skMinor, 57, 0, "1ob@92 2+2 2+3@100 1ob  2+5 2+4 1ob@97 2@97  2+2@97 1ob@97 2@97 2+2@97  1ob@95 2+1@92 1ob@92 2@100"},
            {"Minor Steps Two", "Scales", 3, 0.74f, koLow, skMinor, 57, 0, "1 . 2+5@97 .  2+5 1@94 . 2+4  . 1 2+5 .  2+7 . 1 2+4"},
            {"Minor Steps Two with Bass", "Scales", 3, 0.74f, koLow, skMinor, 57, 0, "1ob 1ob 2+5@97 1ob  2+5 1ob@94 1ob 2+4  1ob@100 1ob 2+5 1ob  2+7 1ob@94 1ob 2+4"},
            {"Minor Steps Three", "Scales", 3, 0.74f, koLow, skMinor, 57, 0, ". 1 2+2 .  2+6 . 2+5 1  . 2 . 1  2+5 . 1 2"},
            {"Minor Steps Three with Bass", "Scales", 3, 0.74f, koLow, skMinor, 57, 0, "1ob 1 2+2 1ob  2+6 1ob 2+5 1  1ob 2 1ob 1  2+5 1ob 1 2"},
            {"Minor Call", "Scales", 3, 0.9f, koLow, skMinor, 45, 0, "r+5 . . .  r+3 . r+4 .  . . r .  r+3 . r+4 ."},
            {"Minor Call Long", "Scales", 3, 0.9f, koLow, skSemitones, 45, 0, "r-2 . r .  r+3 . . .  r . r+5 .  r+3 . . .  r-2 . r .  r+3 . r .  . . r-2 .  r . . ."},
            {"Octave Pulse", "Scales", 3, 0.63f, koLow, skSemitones, 57, 0, "1 _ _ .  1 . 1 _  1od . 1od _  1 . 1+1od ."},
            {"Minor Steps Four", "Scales", 3, 0.74f, koLow, skMinor, 57, 0, "1 . 1+2 .  1 . 2+3 .  . . 2+4 .  2+2 . . ."},
            {"Shifting Sands", "Scales", 3, 0.73f, koLow, skMinor, 57, 0, "3+1@81 . 3+2@91 2@102  . 2-2@91 . 3+1@95  . . 3+2@105 .  2@91 . 2-2@95 .  3+1 3+2 . 2-2@92  . 2-2@98 2 2-2  3+1@91 . 3+2@93 2-2@78  . 2@97 . 2-2@102"},
            {"Shifting Sands with Bass", "Scales", 3, 0.73f, koLow, skMinor, 57, 0, "3+1@81 1ob@93 3+2@91 2@102  1ob@78 2-2@91 1ob@78 3+1@95  1ob@68 1ob@83 3+2@105 1ob@106  2@91 1ob@106 2-2@95 1ob@83  3+1 3+2 1ob@103 2-2@92  1ob@101 2-2@98 2 2-2  3+1@91 1ob@91 3+2@93 2-2@78  1ob@98 2@97 1ob@94 2-2@102"},
            {"Twelve Turn", "Scales", 3, 0.69f, koLow, skMinor, 57, 0, "r+4 r+5 r+4@82 r+2  r 1@108 r+4 r+5@107  r+4 r+2@101 r 1@83"},
            {"Long Thread", "Scales", 3, 0.81f, koLow, skMinor, 48, 0, "r+2@63 . r+4@82 .  . r@78 . r-2@77  r-1@83 . r+5@66 .  . r@83 . r+4@83  . . r+5@62 .  r@62 . r-1@81 .  r+5@80 r+2@59 . r-2@82  . r-2@82 r@68 r-1@83"},
            {"Picked Strings", "Scales", 3, 0.9f, koLow, skMinor, 57, 0, "1@93 . 2@81 .  1@94 . 2@115 .  1@80 . 2-1@98 .  2 . 3+2@107 ."},
            {"Picked Eighths", "Scales", 1, 0.5f, koLow, skMinor, 45, 0, "1@68 2od@83 r+4@77 1@56  r 2od@72 1@63 1od@86  2od@87 1@58 r+4@81 2od@73  1@59 r+4@81 _ 1@77"},
            {"Long Road", "Scales", 3, 0.9f, koLow, skMinor, 48, 0, "r+2@92 . r+4@99 .  1@92 . 1@92 .  r@78 . r+5@77 .  1@81 . . r+4@89  r@97 . r+5@83 .  r@92 . 1@98 .  r+5@93 . 1@93 .  . r-2@91 1@82 ."},
            {"Long Road with Bass", "Scales", 3, 0.9f, koLow, skMinor, 48, 0, "r+2@92 1ob@63 r+4@95 1ob@52  1@77 1ob@49 1@73 1ob@57  r@93 1ob@54 r+5@91 1ob@49  1@78 1ob@59 1ob@71 r+4@99  r@91 1ob@53 r+5@83 1ob@48  r@91 1ob@51 1@87 1ob@50  r+5@93 1ob@45 1@69 1ob@51  1ob@63 r-2@98 1@86 1ob@58"},
            {"Small Bells", "Arps", 1, 0.31f, koLow, skSemitones, 57, 0, "3 1 2 1@80  3 1 2 1@80"},
            {"Soft Bells Rising", "Arps", 1, 0.77f, koLow, skSemitones, 57, 0, "1ob 1 2 3  1ob 1 2 1od"},
            {"Soft Bells Leaping", "Arps", 1, 0.66f, koLow, skSemitones, 57, 0, "1ob 1od 1 2  1ob 1od 1 3"},
            {"Acid Switch", "Bass", 3, 0.72f, koLow, skSemitones, 57, 0, "1ob . 1ob .  . 1ob ~1 .  1 1ob . 1  . 1ob ~1+1 ."},
            {"Acid Slide", "Bass", 3, 0.66f, koLow, skSemitones, 57, 0, "1ob . . 1ob  . . 1 ~1+7ob  . 1ob ~2ob .  1ob _ 1 ~2ob"},
            {"Acid Liquid", "Bass", 3, 0.58f, koLow, skSemitones, 57, 0, "1 1ob 1 ~1od  1ob 1 ~2 ~1  1ob ~1 1 ~2  1ob _ 1ob 2"},
            {"Acid Ladder", "Bass", 3, 0.58f, koLow, skSemitones, 57, 0, "1 1od ~1 1ob  2 ~1 1ob ~1  1 ~2 1ob 1  1ob 2 1+1 1ob"},
            {"Octave Hop", "Bass", 3, 0.64f, koLow, skSemitones, 57, 0, "1 _ 1od 1od"},
            {"Octave Gallop", "Bass", 3, 0.72f, koLow, skSemitones, 57, 0, "1 1 1od 1od"},
            {"Octave Halves", "Bass", 3, 0.72f, koLow, skSemitones, 57, 0, "1 _ 1od _"},
            {"Techno Thirty-Two", "Bass", 3, 0.72f, koLow, skSemitones, 57, 0, ". . 1 .  . . 1 .  . . 1 .  . . 1 .  . . 1 .  . . 1 .  . . 1 .  . 1 . 1"},
            {"Burst", "Bass", 3, 0.65f, koLow, skSemitones, 57, 10, "1@112 1 1 1@80  1 1 1@112 1  . . . .  . . . ."},
            {"Neon City", "Bass", 3, 0.7f, koLow, skSemitones, 57, 15, "1 1 . 1  1 . 1 1  1 1 . 1  1 . 1 1"},
            {"House Roll", "Bass", 3, 0.9f, koLow, skSemitones, 57, 15, "1 . . 1  . . 1 .  . 1 . .  1 . 1 1  1 . . 1  . . 1 .  . 1 . .  1 . 1 ."},
            {"Eighties Eighths", "Bass", 1, 0.68f, koLow, skSemitones, 57, 23, "1 1 1 1  1 1 1 1"},
            {"Dancefloor Bass", "Bass", 3, 0.9f, koLow, skSemitones, 57, 21, "1 _ . .  1 _ . 1  _ 1 2 .  1 . 1@112 ."},
            {"Triple Cross", "Bass", 3, 0.74f, koLow, skSemitones, 57, 0, "1@93 . . 1@110  . . 1@88 .  . 1@111 . .  1 . . 1@113  . . 1 .  . 1@108 . .  1 . . 1@98  . . 1@111 ."},
            {"Trance Octaves", "Bass", 3, 0.67f, koLow, skSemitones, 57, 0, ". 1od 1 1od  . 1 1od 1"},
            {"Trance Drive", "Bass", 3, 0.5f, koPlayed, skSemitones, 57, 0, "2od _ 1od 1od  1 _ 1od 1  1od _ 1od 1od  1 _ 1od 1"},
            {"Night Shift", "Bass", 3, 0.9f, koLow, skSemitones, 57, 0, "1 _ 1@111 1od  _ . 1@112 _  . 1 _ .  1@110 . 1od ."},
            {"Night Shift Loose", "Bass", 3, 0.9f, koLow, skSemitones, 57, 0, "1@78 . 1@100 .  1@79 . 1od@95 1@107  . 1 1@95 .  . 1 . 1od@107"},
            {"Night Shift Offset", "Bass", 3, 0.9f, koLow, skSemitones, 57, 0, ". 1@100 . 1@108  . . 1@88 1od  . 1 . 1  . . 1od@80 ."},
            {"Triplet Octaves", "Bass", 4, 0.66f, koLow, skSemitones, 57, 10, "1 . 1  1od . 1od  1 . 1  1od 1 1od"},
            {"Triplet Pump", "Bass", 4, 0.66f, koLow, skSemitones, 57, 0, "1 1 1  1od 1 1od"},
            {"Triplet Lift", "Bass", 4, 0.62f, koLow, skSemitones, 57, 8, "1 1 1od  1 1 1od"},
            {"Eighths with a Turn", "Bass", 3, 0.93f, koPlayed, skSemitones, 57, 0, "1 . 1 .  1 . 1 .  1 . 1 .  2 . 1 ."},
            {"Octave Skip", "Bass", 3, 0.81f, koLow, skSemitones, 57, 0, "1 . 1 .  1od _ . 1  . . 1 .  1od _ 1 ."},
            {"Octave Strut", "Bass", 3, 0.84f, koLow, skSemitones, 57, 0, "1 . 1 1  1od . 1 .  1od . 1 .  1od . 1 ."},
            {"Octave Runaway", "Bass", 3, 0.76f, koLow, skSemitones, 57, 0, "1 . 1od .  1 1od . 1  1od . 1 1od  . 1 1od .  1 1od 1oe 1  1od 1oe 1 1od  1oe 1 1od 1oe  1 1od 1oe 1od"},
            {"Scale Weave", "Scales", 3, 0.46f, koLow, skMinor, 57, 0, "1ob . 1+2 .  1+4 . 1+3 1  . 1+2 . 1ob  1+3 . . 1+4"},
            {"Scale Skip", "Scales", 3, 0.66f, koLow, skMinor, 57, 0, "1 _ 1ob 1+2  1ob 1ob 1+4 _"},
            {"Scale Gaps", "Scales", 3, 0.71f, koLow, skMinor, 57, 0, ". 1 . 1+2  . 1+4 . .  1 1+2 . .  1 1+2 . 1+3"},
            {"Scale and Bass", "Scales", 3, 1.0f, koLow, skMinor, 57, 0, "1ob 2 . 1ob  1+6 . 1ob 2  . 1ob 2+5 .  1ob 2+4 . 1"},
            {"Overtones One", "Riffs", 3, 0.67f, koLow, skSemitones, 57, 0, "1 _ 1 2  1ob 1ob 1+7 _"},
            {"Overtones Two", "Riffs", 3, 0.67f, koLow, skSemitones, 57, 0, "1ob 2 1+7 2+5  1ob 1+7 2+5 1"},
            {"Overtones Three", "Riffs", 3, 0.71f, koLow, skSemitones, 57, 0, "1ob 2 1+7 2+7  1 1ob 2 1+7"},
            {"Overtones Four", "Riffs", 3, 0.66f, koLow, skSemitones, 57, 0, "1 1ob 2 1+7  1ob 2 1ob 1ob"},
            {"Any Note Minor", "Scales", 3, 0.9f, koPlayed, skHarmonicMinor, 57, 9, "1+5 2ob 2ob 1+3  2ob 2ob 1+4 2ob  2ob 1+2 2ob 2ob  1+4 2ob 1+2 2ob"},
            {"Any Note Minor Held", "Scales", 3, 0.9f, koPlayed, skHarmonicMinor, 57, 0, "1+5 _ 2ob 1+3  _ 2 1+4 _  2 1+2 _ 2  1+4 2ob 1+2 2ob"},
            {"Any Note Major", "Scales", 3, 0.9f, koPlayed, skMajor, 48, 9, "1+7 2ob 2ob 1+2  2ob 2ob 1+4 2ob  2ob 1+2 2ob 2ob  1+4 2ob 1+2 2ob"},
            {"Any Note Major Held", "Scales", 3, 0.9f, koPlayed, skMajor, 48, 9, "1+7 _ 2ob 1+2  _ 2ob 1+4 _  2ob 1+2 _ 2ob  1+4 2ob 1+2 2ob"},
            {"Chord Line", "Scales", 3, 0.9f, koLow, skChord, 57, 0, "1+1 1ob 1+2 1ob  1+4 1ob 1ob 1+2  1ob 1ob 1+1 1ob  1+6 1ob 1ob 1ob"},
            {"Chord Line Four Keys", "Runs", 3, 0.9f, koLow, skSemitones, 57, 0, "2 1ob 3 1ob  4 1ob 1ob 3  1ob 1ob 2 1ob  4 1ob 1ob 1ob"},
            {"Falling over Bass", "Runs", 3, 0.9f, koHigh, skSemitones, 57, 0, "1 3ob 3ob 2  3ob 3ob 1 3ob  3ob 2 3ob 3ob  1 3ob 2 3ob"},
            {"Falling over Deep Bass", "Runs", 3, 0.9f, koHigh, skSemitones, 57, 0, "1 3oa 3ob 2  3oa 3ob 1 3oa  3ob 2 3oa 3ob  1 3ob 2 3oa"},
            {"Chord Ladder", "Scales", 3, 0.9f, koLow, skChord, 57, 0, "1 1ob 1+1 1ob  1+2 1ob 1+3 1ob  1+4 1ob 1+5 1ob  1+6 1ob 1+7 1ob"},
            {"Minor Ladder", "Scales", 3, 0.9f, koLow, skMinor, 57, 0, "1 1ob 1+1 1ob  1+2 1ob 1+3 1ob  1+4 1ob 1+5 1ob  1+6 1ob 1+7 1ob"},
            {"Major Ladder", "Scales", 3, 0.9f, koLow, skMajor, 57, 0, "1 1ob 1+1 1ob  1+2 1ob 1+3 1ob  1+4 1ob 1+5 1ob  1+6 1ob 1+7 1ob"},
            // Drum grooves: key 1 is the kick, 2 the snare and toms, 3 the closed hat or ride, 4 the open hat or crash. Hold C1 D1 F#1 A#1 for a
            // General MIDI kit, or any chord to play the rhythm across it. Guitar and octave figures follow.
            {"Rock Beat", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 . 3@90 .  23@101 . 3@90 .  13@112 . 3@90 .  23@101 . 4@90 ."},
            {"Rock Late Kick", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 . 3@90 .  23@101 . 3@90 .  3@112 . 13@112 .  23@101 . 4@90 ."},
            {"Rock Skip Kick", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 . 3@90 .  23@101 . 3@90 1@112  3@112 . 13@112 .  23@101 . 4@90 ."},
            {"Rock Early Kick", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 . 3@90 .  23@101 . 13@112 .  3@112 . 13@112 .  23@101 . 4@90 ."},
            {"Rock Double Kick", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 . 3@90 .  23@101 . 3@90 .  13@112 . 13@112 .  23@101 . 4@90 ."},
            {"Rock Busy Kick", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 . 3@90 .  23@101 . 3@90 1@112  3@112 . 13@112 .  23@101 1@95 4@90 ."},
            {"Rock Fill", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "14@112 . . .  24@90 . 1@112 2@101  4@78 1@112 2@84 .  24@106 1@112 2@90 24@112"},
            {"Rock Fill Busy", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@107 . 3@80 1@107  24@85 . 1@107 2@75  4@85 1@107 2@85 .  24 2 12@112 24@91"},
            {"Rock Ending", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "14@112 . . .  2@85 . 14@107 .  . 1@107 2@85 .  14@107 . . ."},
            {"Rock Intro", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "3@66 . . .  3@107 . . 3@36  3@112 . . 2@87  3@97 2@36 2@92 2@66"},
            {"Rock Toms", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 . 23@90 .  123@112 2@73 3@90 .  13@112 2@73 3@90 2@73  123@112 . 24@90 ."},
            {"Four on the Floor", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 . 3@90 .  123@112 . 3@90 .  13@112 . 3@90 .  123@112 . 4@90 ."},
            {"Eighth Hats", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "3@95 . 3@90 .  3@101 . 3@90 .  3@112 . 3@90 .  3@101 . 4@90 ."},
            {"Ghosted Hats", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "3@112 3@50 3@75 .  3@93 3@44 3@75 .  3@93 3@44 3@81 .  3@106 3@37 3@81 ."},
            {"Ballad Beat", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 3@73 3@56 3@67  23@95 3@78 3@90 14@112  3@95 3@84 13@112 4@73  23@101 3@78 3@95 3@90"},
            {"Ballad Beat Straight", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 3@73 3@56 3@67  23@95 3@78 3@90 4@73  13@112 3@84 3@90 4@73  23@101 3@78 3@95 3@90"},
            {"Ballad Fill", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 3@73 3@56 3@67  23@95 3@78 13@112 24@90  3@95 3@84 24@90 13@90  23@90 14@112 2@101 23@90"},
            {"Ballad Fill Late", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 3@73 3@56 3@67  23@95 3@78 3@90 14@112  3@95 23@90 13@112 4@73  23@101 3@78 23@95 23@90"},
            {"Sixteenth Hats", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "3@112 3@73 3@56 3@67  3@101 3@78 3@90 4@73  3@101 3@84 3@90 4@73  3@101 3@78 3@95 3@90"},
            {"Ballad Beat Toms", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 3@73 3@56 3@67  23@95 3@78 23@90 14@112  3@95 23@84 13@112 4@73  23@101 3@78 23@95 23@90"},
            {"Ballad Beat Open Hats", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 . 3@73 .  23@95 . 4@78 1@112  3@90 . 13@112 .  24@90 . 3@106 ."},
            {"Triplet Beat", "Drums", 2, 0.5f, koLow, skSemitones, 57, 0, "13@112 3@78 3@90  23@101 3@78 3@90  13@112 3@90 3@90  23@95 3@78 4@78"},
            {"Triplet Beat Late Kick", "Drums", 2, 0.5f, koLow, skSemitones, 57, 0, "13@112 3@78 3@90  23@101 3@78 3@90  3@95 3@90 13@90  23@95 3@78 4@78"},
            {"Triplet Fill", "Drums", 2, 0.5f, koLow, skSemitones, 57, 0, "14@112 . .  24@90 . .  14@112 2@90 1@90  24@95 2@67 24@95"},
            {"Triplet Fill Toms", "Drums", 2, 0.5f, koLow, skSemitones, 57, 0, "13@112 3@78 3@90  23@101 3@78 3@90  13@112 23@90 123@90  24@95 2@73 24@90"},
            {"Triplet Hats", "Drums", 2, 0.5f, koLow, skSemitones, 57, 0, "3@112 3@92 3@105  4@105 3@92 3@105  3@112 3@105 4@92  3@105 3@86 4@99"},
            {"Triplet Ride", "Drums", 2, 0.5f, koLow, skSemitones, 57, 0, "3@112 . .  3@112 . .  3@112 . .  3@112 . 3@73"},
            {"Triplet Beat Dense", "Drums", 2, 0.5f, koLow, skSemitones, 57, 0, "13@112 . 13@90  23@101 1@90 23@90  13@95 . 13@90  23@95 1@84 24@101"},
            {"Triplet Beat Loose", "Drums", 2, 0.5f, koLow, skSemitones, 57, 0, "13@112 . 3@90  23@101 . 3@90  3@95 . 13@90  23@95 . 4@90"},
            {"Stomp Beat", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 . 13@112 .  23@95 . 3@84 .  13@112 . 13@112 .  23@95 . 3@95 ."},
            {"Stomp Beat Light", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 . 3@78 .  23@95 . 3@84 .  13@112 . 13@112 .  23@95 . 3@95 ."},
            {"Stomp Fill", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 . 3@78 2@73  3@95 . 23@84 .  13@112 2@73 13@112 .  23@95 . 23@95 24@95"},
            {"Stomp Break", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 . 3@78 .  24@90 . . .  . 2@62 . .  2@95 . 24@95 2@95"},
            {"Double Time Beat", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 . 23@90 .  13@112 . 23@90 .  13@112 . 23@90 .  13@112 . 23@95 ."},
            {"Double Time Toms", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 . 23@90 .  13@112 . 23@90 .  13@112 2@73 123@112 2@67  13@112 2@67 23@101 2@78"},
            {"Double Time Kick Roll", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "14@107 1@80 12@91 1@85  14@107 1@80 12@91 1@85  14@112 . 2@85 .  14@107 . 2@85 ."},
            {"Dotted Fill", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "124@112 . . .  . 1@56 124@95 .  . . . 1@62  124@112 . . ."},
            {"Bossa Beat", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "123@112 3@73 3@78 123@112  13@112 3@78 23@90 13@112  13@112 23@90 3@90 13@112  123@112 3@78 23@90 13@112"},
            {"Bossa Beat Full", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "123@112 3@73 23@90 123@112  13@112 3@78 23@90 13@112  13@112 23@90 23@90 13@112  123@112 3@78 23@90 13@112"},
            {"Bossa Fill", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "123@112 3@73 3@78 123@112  13@112 3@78 23@90 13@112  13@112 23@90 3@90 123@112  123@112 23@90 23@90 123@112"},
            {"Bossa Fill Break", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "124@112 . 14@112 .  . . . .  13@112 23@90 3@90 123@112  123@112 23@90 23@90 123@112"},
            {"Lazy Sixteenths", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 3@112 3@90 13@112  23@101 3@112 3@90 13@112  13@112 3@112 3@90 13@112  23@101 3@112 3@90 24@95"},
            {"Lazy Swing", "Drums", 4, 0.5f, koLow, skSemitones, 57, 0, "13@112 3@67 3@90  3@112 3@67 13@112  23@90 3@73 3@112  3@112 3@62 3@112"},
            {"Lazy Swing Fill", "Drums", 4, 0.5f, koLow, skSemitones, 57, 0, "13@112 3@67 3@90  3@112 3@67 13@112  23@90 3@73 3@112  3@112 3@62 13@112  13@112 3@112 3@90  4@95 3@95 13@112  23@90 3@101 23@84  23@101 23@78 123@101"},
            {"Lazy Swing Fill Busy", "Drums", 4, 0.5f, koLow, skSemitones, 57, 0, "123@97 3@58 3@78  23@97 3@58 13@97  23@78 3@63 3@97  23@97 3@54 13@97  123@97 3@97 3@78  24@83 3@83 123@97  23@93 23@88 23@88  23@97 23@83 123@112"},
            {"Techno Beat", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 3@90 4@90 .  123@112 . 4@90 .  13@112 3@90 4@90 .  123@112 . 4@90 .  13@112 3@90 4@90 .  123@112 . 4@90 .  13@112 3@90 4@90 2@78  13@112 . 24@90 ."},
            {"Techno Beat Eighth Hats", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 . 3@101 .  123@112 . 3@101 .  13@112 . 3@101 .  123@112 . 3@90 .  13@112 . 3@101 .  123@112 . 3@101 .  13@112 . 3@101 2@78  13@112 . 24@90 ."},
            {"Techno Beat Kick Roll", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@107 3@85 4@85 .  123@107 . 4@85 .  13@107 3@85 4@85 .  123@107 . 4@85 .  13@107 3@85 4@85 .  123@107 . 4@85 .  13@107 13@101 14@112 1@91  13@107 1@85 14 1"},
            {"Techno Snare Roll", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "123@107 23@85 24@85 2@59  123@107 2@64 24@85 2@75  123@107 23@85 24@85 2@80  123@107 2@91 24@112 2@101"},
            {"Techno Snare Build", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "123@112 3@85 4@85 .  123@107 . 4@85 .  123@107 3@85 4@85 .  123@107 . 4@85 .  123@107 3@85 24@107 .  123@112 . 24 .  123@107 23@91 24 2@101  123@107 2@101 24@101 2@85"},
            {"Techno Hats", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "23@112 3@112 4@112 .  23@112 . 4@112 ."},
            {"House Beat", "Drums", 1, 0.5f, koLow, skSemitones, 57, 0, "13@112 3@73 123@112 3@67  13@112 3@73 123@112 3@67  13@112 3@67 123@112 3@67  13@112 3@73 123@112 3@73"},
            {"House Beat Shuffled Clap", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 . 3@78 .  123@112 . 3@78 .  13@112 . 3@78 .  123@112 . 3@78 .  13@112 . 3@78 .  123@112 . 3@73 .  13@112 2@67 3@78 .  123@112 . 23@73 2@101"},
            {"House Beat Toms", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 . 3@78 2@90  123@112 . 23@90 .  13@112 . 3@78 2@90  123@112 . 23@90 .  13@112 2@95 3@78 2@84  123@112 . 3@73 2@90  13@112 2@67 3@78 2@90  123@112 . 23@90 2@101"},
            {"House Clap Build", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "1234@107 . 3@75 .  123@107 . 3@75 .  1234@107 . 3@75 .  123@107 . 3@75 .  1234@107 . 23@91 .  123@107 . 23 .  1234@112 2 23@75 2@101  123@107 2@112 23@91 2@107"},
            {"House Clap Build Short", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "1234@107 . 23@91 .  123@107 . 23 .  1234@112 2 23@75 2@101  123@107 2@112 23@91 2@107"},
            {"House Fill", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "134@112 . 23@95 .  13@112 2@84 3@73 .  134@112 2@101 23@78 .  134@112 2@106 23@95 2@106"},
            {"Electro Beat", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 3@67 3@78 .  123@112 3@62 3@78 .  13@112 3@67 3@84 .  123@112 3@56 3@73 ."},
            {"Electro Beat Toms", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 3@67 3@78 2@67  123@112 23@67 3@78 2@67  13@112 3@67 23@84 .  123@112 23@67 3@73 ."},
            {"Electro Fill No Kick", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "34@112 3@79 3@92 2@105  34@99 3@72 23@105 .  34@112 23@105 3@99 2@79  234@112 3@66 23@112 2@72"},
            {"Electro Fill", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 3@67 3@78 2@90  13@112 3@62 23@90 .  13@112 23@90 3@84 2@84  123@112 23@101 23@112 2@73"},
            {"Electro Groove", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 . 3@78 1@101  23@90 . 13@112 .  3@95 . 13@112 .  23@90 1@112 3@78 23@90"},
            {"Electro Groove Cowbell", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 . 3@78 1@101  23@90 3@90 13@112 3@90  3@95 3@90 13@112 3@90  23@90 13@112 3@73 2@62"},
            {"Electro Groove Toms", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 . 23@90 1@101  23@90 23@90 13@112 3@90  23@95 3@90 13@112 23@90  23@90 13@112 23@90 2@62"},
            {"Electro Groove Fill", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@107 . 3@75 1  234@85 . 13@107 2@75  3@91 . 123@107 .  234@85 12@107 23@112 23@85"},
            {"Pop Kick and Hats", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 . 3@84 .  3@98 . 3@84 3@112  3@103 . 13@112 .  3@98 . 3@89 ."},
            {"Pop Fill Sparse", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 . 3@84 .  3@98 . 3@84 34@112  23@103 2@79 23@89 .  23@103 2@89 23@98 2@93"},
            {"Pop Beat Ride", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 . 3@89 .  2@98 . 3@112 1@84  3@112 . 1@112 .  23@98 . 3@103 ."},
            {"Pop Fill Ride", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@112 . 3@89 1@112  2@89 . 13@112 2@93  3@112 2@93 1@112 .  23@93 1@112 23@103 2@103"},
            {"Pop Beat Four Bars", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@108 . 3@95 .  23@103 . 3@103 13@95  13@112 . 13@103 .  23@108 . 3@95 .  13@108 3@78 3@95 .  23@103 . 13@103 .  3@112 . 13@103 .  23@108 . 4@95 .  13@108 . 3@95 .  23@103 . 3@103 13@95  3@112 . 13@103 .  23@108 . 3@95 .  13@108 3@78 3@95 .  23@103 . 13@103 .  3@112 . 3@95 .  23@108 4@95 2@86 2@90"},
            {"Pop Fill", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "14@112 . 2@112 .  24@112 . . 12@98  124@112 . 12@112 .  124@93 2@103 12@112 1@98"},
            {"Pop Beat Sixteenths", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "13@108 3@103 3@95 3@103  23@103 3@103 3@103 13@95  13@112 3@103 13@103 3@103  23@108 3@103 3@95 3@103  13@108 3@78 3@95 3@103  23@103 3@103 13@103 3@95  3@112 3@103 13@103 3@103  23@108 3@103 3@95 3@103"},
            {"Pop Break", "Drums", 3, 0.5f, koLow, skSemitones, 57, 0, "124@112 . . 2@93  . . 124@112 .  . 1@112 2@98 .  124@112 2@89 12@112 2@98"},
            {"Ballad Strum Long", "Guitar", 3, 0.9f, koLow, skSemitones, 57, 0, "*@108 _ *@95 _  234@102 _ _ 234@102  234@107 234@102 *@102 _  234@102 _ 234@108 234@102  *@107 234@93 *@105 234@86  *@107 _ 234@98 *@112  _ 234@91 *@110 234  *@102 234@95 *@95 234"},
            {"Ballad Strum", "Guitar", 3, 0.9f, koLow, skSemitones, 57, 0, "*@112 _ _ 234@100  _ _ *@105 _  _ 234@105 *@99 _  234@103 _ *@106 234@88"},
            {"Ballad Strum Busy", "Guitar", 3, 0.9f, koLow, skSemitones, 57, 0, "*@112 _ _ *  234@102 _ 234@104 *@103  _ 234@99 *@102 _  *@112 234 *@88 234@98"},
            {"Ballad Strum Sparse", "Guitar", 3, 0.9f, koLow, skSemitones, 57, 0, "*@112 _ _ 234@101  _ _ *@112 _  _ 234@112 _ _  *@111 34@94 234@106 234@99"},
            {"Alternating Thumb", "Guitar", 3, 0.9f, koLow, skSemitones, 57, 0, "1ob@112 _ 234@95 _  3ob@102 _ 234@102 _  1ob@112 _ 234@99 _  3ob@100 3@100 234@102 4@100"},
            {"Fingerpicked Eight", "Guitar", 3, 0.9f, koLow, skSemitones, 57, 0, "1ob@112 2@92 234@100 3@90  3ob@106 3@88 234@102 2@93"},
            {"Fingerpicked Ringing", "Guitar", 3, 0.9f, koLow, skSemitones, 57, 0, "1ob@112 _ 234@100 .  3ob@106 _ 234@102 ."},
            {"Thumb and Chord", "Guitar", 3, 0.9f, koLow, skSemitones, 57, 0, "1ob@112 _ 234@100 _  3ob@106 _ 234@102 _  1ob@112 _ 234@99 _  3ob@100 _ 234@100 234@91"},
            {"Thumb and Chord Choked", "Guitar", 3, 0.9f, koLow, skSemitones, 57, 0, "1ob@112 _ 234@100 .  3ob@106 _ 234@102 .  1ob@112 _ 234@99 .  3ob@100 _ 234@107 34"},
            {"Banjo Roll", "Guitar", 3, 0.9f, koLow, skSemitones, 57, 0, "1ob@108 2@105 4@112 3@105  3ob@106 3@105 4@110 2@107"},
            {"Waltz Pick", "Guitar", 2, 0.9f, koLow, skSemitones, 57, 0, "1ob@111 234@58 234@101  3ob@112 234@58 234@100  1ob@110 234@58 234@103  3ob@112 234@61 234@102"},
            {"Triplet Roll Down", "Guitar", 2, 0.9f, koLow, skSemitones, 57, 0, "1ob@111 2 3@101  3ob@112 2 4@100  1ob@110 2 3@103  3ob@112 2@101 4@102"},
            {"Triplet Roll and Back", "Guitar", 2, 0.9f, koLow, skSemitones, 57, 0, "1ob@112 2@105 3@107  4@98 3@98 2@107  1ob@107 2@99 3@104  4@94 3@104 2@99"},
            {"Triplet Roll High", "Guitar", 2, 0.9f, koLow, skSemitones, 57, 0, "1ob@112 2@105 3@107  1@98 3@98 2@107  3ob@107 2@99 3@104  1@57 3@99 2@99"},
            {"Triplet Strum", "Guitar", 2, 0.9f, koLow, skSemitones, 57, 0, "*@104 _ *@102  234@112 _ 234  *@106 _ *@99  234@105 *@100 234@105"},
            {"Bossa Guitar", "Guitar", 3, 0.9f, koLow, skSemitones, 57, 0, "1ob@112 _ 234@103 34@109  3ob@101 234@104 _ 234@103  1ob@108 234@112 _ 34@104  3ob@111 _ 234@106 _"},
            {"One Strum a Bar", "Guitar", 3, 0.9f, koLow, skSemitones, 57, 0, "*@112 _ _ _  _ _ _ _  _ _ _ _  _ _ _ _"},
            {"Campfire Strum", "Guitar", 3, 0.9f, koLow, skSemitones, 57, 0, "234@112 _ *@110 _  . _ *@103 _"},
            {"Campfire Strum Full", "Guitar", 3, 0.9f, koLow, skSemitones, 57, 0, "*@110 _ 234@102 _  . _ *@104 _  234@112 _ *@105 _  . _ _ _"},
            {"Campfire Strum Loose", "Guitar", 3, 0.9f, koLow, skSemitones, 57, 0, "*@112 _ _ _  . _ *@103 _  _ _ 234@109 _  *@102 _ 34@103 234@102"},
            {"Low Strum", "Guitar", 3, 0.9f, koLow, skSemitones, 57, 0, "1@112 _ 123@89 _  1234@92 _ 1@102 _  123@89 _ 1234@90 _  12@104 _ 12@104 _"},
            {"Low Strum Even", "Guitar", 3, 0.9f, koLow, skSemitones, 57, 0, "12@112 _ 123@89 _  1234@92 _ 12@102 _  123@89 _ 1234@90 _  12@104 _ 123@104 _"},
            {"Octave Step Off", "Bass", 1, 0.9f, koLow, skSemitones, 57, 0, "1 1 1od 1  . 1 1od ."},
            {"Triplet Octave Swell", "Bass", 4, 0.9f, koLow, skSemitones, 57, 0, "1 . .  1 . .  1od _ _  _ _ .  1 . .  1od _ _  _ _ .  1od . ."},
            {"Octave Chase", "Bass", 1, 0.9f, koLow, skSemitones, 57, 0, "1 1 1od 1  . 1 1od 1  . 1od 1 1  1od 1 1od 1"},
            {"Octave Pick Up", "Bass", 1, 0.9f, koLow, skSemitones, 57, 0, "1 . . 1  1od 1 1 1od"},
            {"Octave Patter", "Bass", 1, 0.9f, koLow, skSemitones, 57, 0, "1 1od 1 1  1od 1 1od 1"},
            {"Octave Relay", "Bass", 1, 0.9f, koLow, skSemitones, 57, 0, "1 1 1 1  1od . 1 .  1 1od 1 1  1od . 1 1"},
            {"Stacked Octave Accents", "Bass", 3, 0.9f, koLow, skSemitones, 57, 0, "1ocd 1 1 1ocd  1 1 1 1"},
            {"Octave Flicker", "Bass", 3, 0.9f, koLow, skSemitones, 57, 0, "1 . 1 1  . 1 1 1  1 . 1 .  1od 1 . 1"},
            {"Octave Long Stride", "Bass", 3, 0.9f, koLow, skSemitones, 57, 0, "1 . 1 .  1od . . 1od  1 1od 1 .  1od . . 1od  1 . 1 .  1od . . 1od  1 1od 1 .  1od 1 . 1od"},
            {"Octave Hiccup", "Bass", 3, 0.9f, koLow, skSemitones, 57, 0, "1 . 1od .  1 1od . 1  1od . 1 1od  . 1 1od ."},
            {"Octave Side Step", "Bass", 1, 0.9f, koLow, skSemitones, 57, 0, "1 . 1od 1  . 1 1od ."},
            {"Octave Echo", "Bass", 3, 0.9f, koLow, skSemitones, 57, 0, "1 1od . 1od  1od . . .  . . . .  . . 1 1od"},
            {"Octave Tail Off", "Bass", 3, 0.9f, koLow, skSemitones, 57, 0, "1 1 1 .  1 . 1 1  . 1 1 .  1 1od 1od@80 1od@80"},
            {"Overtones Five", "Riffs", 3, 0.67f, koLow, skSemitones, 57, 0, "1ob 1+7 2 1  1ob 2+5 1+7 2"},
            {"Overtones Six", "Riffs", 3, 0.67f, koLow, skSemitones, 57, 0, "1 1+7 1ob 2  1+7 1ob 2+7 2"},
            {"Overtones Seven", "Riffs", 3, 0.66f, koLow, skSemitones, 57, 0, "1ob 1 1+7 2+7  2 1+7 1 1ob"},
            {"Overtones Eight", "Riffs", 3, 0.71f, koLow, skSemitones, 57, 0, "1ob _ 1+7 2  1ob 2+5 _ 1+7"},
            {"Overtones Nine", "Riffs", 3, 0.66f, koLow, skSemitones, 57, 0, "1ob 1 1+7 1ob  1 2 1ob 1+7  2+7 1ob 1+7 2  1ob 1 1+7 2+5"},
            {"Overtones Ten", "Riffs", 3, 0.67f, koLow, skSemitones, 57, 0, "2+7 1+7 1 1ob  2+5 1+7 1 1ob"},
            {"Overtones Eleven", "Riffs", 3, 0.62f, koLow, skSemitones, 57, 0, "1 1ob 1+7 1ob  2 1ob 1+7 1ob  2+5 1ob 2 1ob  1+7 1ob 1 1ob"},
            {"Overtones Twelve", "Riffs", 3, 0.67f, koLow, skSemitones, 57, 0, "1ob 1ob 1+7 1  2 1ob 2+7 _"},
            {"Overtones Thirteen", "Riffs", 3, 0.67f, koLow, skSemitones, 57, 0, "1ob 1+7 2  1 2+7 1+7  1ob 2 1+7  1 2+5 2"},
            {"Overtones Fourteen", "Riffs", 3, 0.71f, koLow, skSemitones, 57, 0, "1ob 1 2 1+7  2+5 2+7 1+7 2  1ob 1+7 1 2  2+5 1+7 2 1"},
            {"Stab and Run", "Chords", 3, 0.6f, koLow, skSemitones, 57, 0, "*@112 . 1 2  3 1od 3 2  *@112 . 3 2  1 2 3 1od"},
            {"Push and Answer", "Chords", 3, 0.7f, koLow, skSemitones, 57, 0, "*@112 _ . 3  1od 3 . *@108  _ . 2 3  1od . 3 2"},
            {"Run to a Chord", "Chords", 3, 0.7f, koLow, skSemitones, 57, 0, "1 2 3 1od  3 2 1 2  3 1od 2od 1od  *@112 _ _ ."},
            {"Bass and Stabs", "Chords", 3, 0.6f, koLow, skSemitones, 57, 0, "1ob@112 . *@100 1ob  . 1ob *@100 .  1ob@112 . *@100 1ob  . 1ob *@100 1od"},
            {"Dotted Top", "Arps", 3, 0.65f, koLow, skSemitones, 57, 0, "1ob@108 . . 3  1ob . 1od .  1ob@108 3 . .  1od . 1ob 3"},
            {"Low Asks High Replies", "Arps", 3, 0.65f, koLow, skSemitones, 57, 0, "1ob@108 1ob 2ob 3ob  . . 1od@108 3  2 3 . .  3ob 2ob 1ob ."},
            {"Left Hand Right Hand", "Arps", 3, 0.6f, koLow, skSemitones, 57, 0, "1ob@112 . 23 .  . 23 . 1ob@104  . 23 . 23  1ob@104 . 23 ."},
            {"Wide Piano Roll", "Arps", 3, 0.95f, koLow, skSemitones, 57, 0, "1ob@108 3ob 2@84 1od@90  3@84 2@80 3ob@84 2@80  1ob@104 3ob 2@84 1od@90  2od@100 1od@90 3@84 2@80"},
            {"Five Step Drift", "Threes", 3, 0.6f, koLow, skSemitones, 57, 0, "1@112 . 2od@84 3 1od@100"},
            {"Seven Step Drift", "Threes", 3, 0.6f, koLow, skSemitones, 57, 0, "1@112 2 3 1od  . 3 2"},
            {"Ten Step Weave", "Threes", 3, 0.6f, koLow, skSemitones, 57, 0, "1@112 . 3 1od 2  1@104 3 . 2 1od"},
            {"Twelve Step Turn", "Threes", 3, 0.6f, koLow, skSemitones, 57, 0, "1ob@112 3 1od 2  1ob@104 1od 3 2od  1ob@104 2 3 1od"},
            {"Mono Glide", "Bass", 3, 0.9f, koLow, skSemitones, 57, 0, "1@112 _ _ ~3ob  _ _ 1 _  ~1od _ 1 .  1 ~3ob _ ~1"},
            {"Sliding Fifths", "Bass", 3, 0.75f, koLow, skSemitones, 57, 0, "1ob@112 . 1ob ~1+7ob  _ . 1ob .  1ob@108 . ~1 _  1+7ob . 1ob ."},
            {"Long Low Short High", "Bass", 3, 0.7f, koLow, skSemitones, 57, 0, "1ob@112 _ _ _  _ . 1 1od  . 1 1ob@108 _  _ . 1od 1"},
            {"Accent Three Three Two", "Runs", 3, 0.55f, koLow, skSemitones, 57, 0, "1@120 2@64 3@64 1od@120  3@64 2@64 1@120 2@64"},
            {"Ghost Note Bass", "Bass", 3, 0.5f, koLow, skSemitones, 57, 0, "1@118 1@48 1ob@70 1@48  1@90 1@48 1ob@70 1@104  1@48 1@60 1ob@112 1@48  1@90 1@48 1ob@100 1od@70"},
            {"Build Up", "Runs", 3, 0.6f, koLow, skSemitones, 57, 0, "1@44 2@50 1@56 2@62  3@68 2@74 3@80 1od@86  3@92 1od@98 2od@104 1od@110  2od@116 3od@120 2od@124 3od@127"},
            {"Fading Echoes", "Arps", 3, 0.5f, koLow, skSemitones, 57, 0, "1od@120 . . 1od@84  . . 1od@60 .  . 3@112 . .  3@78 . . 3@52"},
            {"Offbeat Sparkle", "Runs", 3, 0.5f, koLow, skSemitones, 57, 0, "1@60 1od@112 1@60 3@108  2@60 2od@112 2@60 1od@108  3@60 3od@112 3@60 2od@108  2@60 1od@112 1@60 3@108"},
        };
        for (auto& x : p) if (!parsePhrase(x.grid, x.steps)) x.steps.clear(); // a test looks for these
        return p;
    }();
    return all;
}

// A note moved by scale steps. key is the scale's root as a pitch class.
inline int scaleShift(int note, int steps, StepScale scale, int key) {
    if (steps == 0 || scale < skMajor) return note + steps;
    static const int maj[7] = {0, 2, 4, 5, 7, 9, 11}, min[7] = {0, 2, 3, 5, 7, 8, 10}, harm[7] = {0, 2, 3, 5, 7, 8, 11};
    const int* deg = scale == skMajor ? maj : scale == skMinor ? min : harm;
    const int rel = ((note - key) % 12 + 12) % 12, base = note - rel;
    int d = 6; while (d > 0 && deg[d] > rel) --d; // a note outside the scale counts from the one below it
    d += steps;
    const int oct = (d >= 0 ? d : d - 6) / 7;
    return base + 12 * oct + deg[d - 7 * oct];
}

// ---- how high a pattern may go ----
// The rungs past the top of a chord carry on an octave up, so a high rung over one or two keys used to land octaves above the hand.
// span: semitones above the lowest held note, 0 for no limit. octaveUp: how far the sound itself plays above its keys.
// The notes you hold are never moved, so the limit is at least the highest of them.
constexpr int kTopNote = 84; // C6
inline int patternTop(int lowest, int highest, int span, int octaveUp) { return span <= 0 ? 127 : std::max(highest, std::min(lowest + span, kTopNote - 12 * octaveUp)); }
inline int foldUnder(int note, int top) { while (note > top) note -= 12; return note; } // down by octaves, so it stays in the chord

// ---- the key a sequence plays in ----
constexpr int kKeyFromChord = 13; // after "As written" and the twelve names
struct ChordKey { int root; int third; }; // pitch class; 3 minor, 4 major, 0 when the chord does not say
inline ChordKey chordKey(const int* low, int n) {
    bool pc[12] = {}; for (int i = 0; i < n; ++i) pc[((low[i] % 12) + 12) % 12] = true;
    const int bottom = ((low[0] % 12) + 12) % 12;
    int best = bottom, bestScore = -1;
    for (int r = 0; r < 12; ++r) {
        if (!pc[r]) continue;
        const int score = (pc[(r + 7) % 12] ? 3 : 0) + (pc[(r + 3) % 12] || pc[(r + 4) % 12] ? 2 : 0) + (r == bottom ? 1 : 0);
        if (score > bestScore) { best = r; bestScore = score; }
    }
    const bool minor = pc[(best + 3) % 12], major = pc[(best + 4) % 12];
    return {best, minor == major ? 0 : minor ? 3 : 4};
}

// The notes one step plays, written to out. Shared by the engine and the picture of the pattern, so they cannot disagree.
// low: the held notes from the bottom up. played: the same notes in the order they were pressed.
// key: 0 plays it in the key it was written in, 1 to 12 moves that key to C, C# and so on, 13 takes the key from the held chord.
// lift: chord tones to climb. top: the highest note allowed, from patternTop.
inline int phraseNotes(const Phrase& ph, const PhraseStep& s, const int* low, const int* played, int n, int key, int lift, int* out, int maxOut, int top = 127) {
    if (s.kind != pkNote || n < 1) return 0;
    int root = ph.root;
    StepScale scale = ph.scale;
    const bool follow = key == kKeyFromChord;
    if (follow) {
        const ChordKey c = chordKey(low, n);
        key = c.root + 1;
        if (scale != skChord && c.third == 4) scale = skMajor;
        else if (scale == skSemitones || (scale == skMajor && c.third == 3)) scale = skMinor;
    }
    if (key > 0) root += ((key - 1 - root) % 12 + 18) % 12 - 6; // the nearest note of that name
    int count = 0, octaves = s.octaves;
    auto put = [&](int note) {
        for (int o = 0; o < 6; ++o) {
            if (!(octaves & (1 << o))) continue;
            int v = note + 12 * (o - 2);
            v = foldUnder(v, std::min(top, 127));
            while (v < 0) v += 12;
            bool have = false; for (int i = 0; i < count; ++i) have = have || out[i] == v;
            if (!have && count < maxOut) out[count++] = v;
        }
    };
    auto onLadder = [&](const int* src, int i) { const int oct = (i >= 0 ? i : i - n + 1) / n; return src[i - n * oct] + 12 * oct; }; // past the top of the chord: an octave up
    auto shifted = [&](int note) {
        if (!follow || ph.scale != skSemitones || s.shift == 0) return scaleShift(note, s.shift, scale, root % 12);
        const int v = note + s.shift; // written in semitones: a note outside the scale moves up to the next one inside it
        static const int maj[12] = {0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0}, min[12] = {0, 1, 0, 0, 1, 0, 1, 0, 0, 1, 0, 1};
        return v + (scale == skMajor ? maj : min)[((v - root) % 12 + 12) % 12];
    };
    if (s.fixedRoot) { put(shifted(root)); return count; }
    const int walk = ph.scale == skChord ? s.shift : 0;
    auto keyNote = [&](int i) {
        const int v = ph.order == koPlayed ? onLadder(played, i + lift + walk) : onLadder(low, (ph.order == koHigh ? n - 1 - i : i) + lift + walk);
        return walk != 0 || ph.scale == skChord ? v : shifted(v);
    };
    if (s.chord) { for (int i = 0; i < n; ++i) put(ph.scale == skChord ? low[i] : shifted(low[i])); return count; }
    if (s.cells != 0) { for (int k = 0; k < 4; ++k) { octaves = 0; for (int o = 0; o < 6; ++o) if (s.cells >> (k + 4 * o) & 1u) octaves |= 1 << o; if (octaves != 0) put(keyNote(k)); } return count; }
    for (int k = 0; k < 4; ++k) if (s.keys & (1 << k)) put(keyNote(k));
    return count;
}

} // namespace minim
