// MIT License - Copyright (c) fintonlabs.com
// Checks the notes themselves. No JUCE:  clang++ -std=c++17 -O2 -Icore tests/engine_tests.cpp -o /tmp/et && /tmp/et
#include "Arp.h"
#include "Own.h"
#include "Generate.h"
#include "Patterns.h"
#include "Slots.h"
#include <chrono>
#include <cstdio>
#include <map>
#include <random>
#include <set>
#include <vector>
using namespace minim;

static int checks = 0, failures = 0;
static void check(bool ok, const char* what, double got = 0) { ++checks; if (!ok) ++failures; std::printf("%s %s (%g)\n", ok ? "ok:  " : "FAIL:", what, got); }

struct Rec { long long time; int channel, note, velocity; bool on; bool operator==(const Rec& o) const { return time == o.time && channel == o.channel && note == o.note && velocity == o.velocity && on == o.on; } };
struct Key { long long time; int note; bool down; float velocity = 0.8f; int channel = 1; };

// Drives a player as a host would: blocks of any size, keys on their own samples, a tempo and a song position.
struct Host {
    Player p; Slots slots; bool useSlots = false; double bar = 4; std::vector<Rec> rec, controls; MidiOut out; long long clock = 0; double rate = 48000, bpm = 120, ppq = 0; bool playing = true; bool bad = false;
    Host() { p.prepare(rate); }
    void block(int n, const std::vector<Key>& keys = {}) {
        out.clear(); if (useSlots) { float raw[kNumParams]; std::copy(p.params, p.params + kNumParams, raw); slots.beginBlock(p, raw, bar, std::floor(ppq / bar) * bar); } p.beginBlock(bpm, playing, ppq, out);
        auto run = [&](int a, int b) { if (useSlots) slots.run(p, a, b, out); else p.run(a, b, out); };
        int done = 0;
        for (const auto& k : keys) {
            if (k.time < clock || k.time >= clock + n) continue;
            const int at = (int) (k.time - clock); run(done, at); done = at;
            if (useSlots && slots.key(p, k.note, k.down)) continue;
            if (k.down) p.keyDown(k.note, k.velocity, k.channel, at, out); else p.keyUp(k.note, k.channel, at, out);
        }
        run(done, n); take(n);
        clock += n; if (playing) ppq += n * bpm / 60.0 / rate;
    }
    void take(int n) {
        int last = 0;
        for (int i = 0; i < out.count; ++i) {
            const auto& e = out.e[i];
            if (e.control) { if (e.offset < last || e.offset >= std::max(n, 1) || e.note < 1 || e.note > 119 || e.velocity < 0 || e.velocity > 127) bad = true; last = e.offset; controls.push_back({clock + e.offset, e.channel, e.note, e.velocity, false}); continue; }
            if (e.offset < last || e.offset >= std::max(n, 1) || e.note < 0 || e.note > 127 || e.channel < 1 || e.channel > 16 || e.velocity < 1 || e.velocity > 127) bad = true;
            last = e.offset; rec.push_back({clock + e.offset, e.channel, e.note, e.velocity, e.on});
        }
        out.clear();
    }
    void play(long long samples, int size, const std::vector<Key>& keys = {}) { while (samples > 0) { const int n = (int) std::min<long long>(size, samples); block(n, keys); samples -= n; } }
    void allOff() { out.clear(); p.allOff(0, out); take(1); }
    void load(int pattern) { const auto& np = namedPatterns()[(size_t) pattern]; float v[kNumParams]; applyNamedPattern(np, v); for (int i = 0; i < kNumParams; ++i) if (np.sets(i)) p.params[i] = v[i]; }
};
static std::vector<Key> chord(long long at, std::initializer_list<int> notes) { std::vector<Key> k; for (int n : notes) k.push_back({at, n, true}); return k; }
static std::vector<Key> aMinor() { return chord(0, {57, 60, 64}); }

// Every note that starts also ends, none starts twice, and nothing is left sounding. Returns the number of notes, or -1.
static int balanced(const std::vector<Rec>& rec) {
    std::map<int, int> open; int notes = 0;
    for (const auto& r : rec) {
        int& o = open[r.channel * 128 + r.note];
        if (r.on) { if (o != 0) return -1; o = 1; ++notes; } else { if (o != 1) return -1; o = 0; }
    }
    for (const auto& o : open) if (o.second != 0) return -1;
    return notes;
}
static std::vector<long long> onTimes(const std::vector<Rec>& rec) { std::vector<long long> t; for (const auto& r : rec) if (r.on) t.push_back(r.time); return t; }
static bool same(const std::vector<Rec>& a, const std::vector<Rec>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) if (a[i].time != b[i].time || a[i].note != b[i].note || a[i].on != b[i].on || a[i].velocity != b[i].velocity || a[i].channel != b[i].channel) return false;
    return true;
}

int main() {
    const auto& all = namedPatterns();
    const int total = (int) all.size();

    // ---- the list ----
    { int grids = 0, fixed = 0, unread = 0; std::set<std::string> names;
      for (const auto& np : all) { names.insert(np.name); if (np.phrase) ++fixed; else ++grids; }
      for (const auto& ph : phrases()) if (ph.steps.empty()) ++unread;
      check(total == 366, "366 patterns", total);
      check(total > 223 && std::string(all[0].name) == "Roller" && std::string(all[222].name) == "Major Ladder", "the first 223 keep their places, so stored program numbers still fit");
      check(std::string(all[223].name) == "Rock Beat" && std::string(all[335].name) == "Eight Step Arch", "and so do the 113 that 0.2 added");
      check(grids == 123 && fixed == 243, "123 grids and 243 fixed sequences", grids);
      check((int) names.size() == total, "every name is used once", (double) names.size());
      check(unread == 0, "every fixed sequence can be read", unread); }

    // Two patterns are the same if they play the same notes on the same steps, whatever their speed, gate and loudness.
    // Only the patterns added after the first 223 are held to it: a few of the older ones differ by gate alone on purpose.
    { std::vector<std::vector<int>> plays; int repeats = 0;
      for (int i = 0; i < total; ++i) {
          std::vector<int> notes;
          for (const auto& keys : {aMinor(), chord(0, {48, 52, 55, 59, 62})}) {
              Host h; h.load(i); h.p.params[pRate] = 3; h.p.params[pGate] = 0.5f; h.p.params[pSwing] = h.p.params[pRise] = h.p.params[pReach] = 0;
              for (int s = 0; s < 192; ++s) { const size_t from = h.rec.size(); h.block(6000, s == 0 ? keys : std::vector<Key>{}); std::set<int> now; for (size_t r = from; r < h.rec.size(); ++r) if (h.rec[r].on) now.insert(h.rec[r].note); notes.insert(notes.end(), now.begin(), now.end()); notes.push_back(-1); }
          }
          for (int j = 0; i >= 223 && j < i; ++j) if (plays[(size_t) j] == notes) { ++repeats; std::printf("      %s plays the same as %s\n", all[(size_t) i].name, all[(size_t) j].name); }
          plays.push_back(notes);
      }
      check(repeats == 0, "no added pattern repeats another", repeats); }

    { Host h; h.load(findPattern("Rock Beat")); h.play(96000, 512, chord(0, {36, 38, 42, 46})); std::map<long long, std::set<int>> at; for (const auto& r : h.rec) if (r.on) at[r.time / 6000].insert(r.note);
      check(at[0] == std::set<int>{36, 42} && at[4] == std::set<int>{38, 42} && at[8] == std::set<int>{36, 42} && at[12] == std::set<int>{38, 42} && at[14] == std::set<int>{46}, "a drum groove plays a General MIDI kit from its four keys"); }

    { int lost = 0; for (int i = 0; i < total; ++i) { Host h; h.load(i); if (matchPattern(h.p.params) != i) { ++lost; std::printf("      %s reads back as %d\n", all[(size_t) i].name, matchPattern(h.p.params)); } }
      check(lost == 0, "each pattern, once loaded, is recognised by name", lost);
      Host h; check(matchPattern(h.p.params) == findPattern("Roller"), "a new Minim opens on Roller", matchPattern(h.p.params));
      h.p.params[stepParam(3, tNote)] = 7; check(matchPattern(h.p.params) == -1, "an edited grid is no longer a named pattern"); }

    // ---- every pattern plays ----
    { int silent = 0, broken = 0, invalid = 0; long long notes = 0;
      for (int i = 0; i < total; ++i) {
          Host h; h.bpm = 128; h.load(i); h.play(48000 * 8, 256, aMinor()); h.allOff();
          const int n = balanced(h.rec); if (n < 0) { ++broken; std::printf("      %s leaves a note open\n", all[(size_t) i].name); } else if (n < 8) ++silent; else notes += n;
          if (h.bad) ++invalid;
      }
      check(silent == 0, "every pattern plays over a held chord", silent);
      check(broken == 0, "and every note it starts is ended", broken);
      check(invalid == 0, "and every event is valid MIDI inside its block", invalid);
      std::printf("      %lld notes in all\n", notes); }

    // ---- timing ----
    { bool exact = true; double worst = 0;
      for (double bpm : {120.0, 128.0, 90.0, 174.0, 61.3}) {
          Host h; h.bpm = bpm; h.play(48000 * 4, 480, aMinor());
          const auto t = onTimes(h.rec); const double perStep = 0.25 * 60.0 / bpm * 48000.0;
          for (size_t i = 0; i < t.size(); ++i) { const double late = (double) t[i] - (double) i * perStep; worst = std::max(worst, std::abs(late - 0.5)); if (late < -1e-6 || late >= 1.0) exact = false; }
          if (t.size() < 16) exact = false;
      }
      check(exact, "each step starts on its own sample at five tempos", worst); }

    { std::vector<Rec> first; bool all_same = true;
      for (int size : {1024, 32, 64, 480, 1, 333}) { Host h; h.bpm = 133; h.load(findPattern("Acid Liquid")); h.p.params[pSwing] = 0.4f; h.play(48000 * 3, size, {{0, 57, true}, {0, 60, true}, {0, 64, true}, {70001, 67, true}, {100003, 57, false}});
          if (first.empty()) first = h.rec; else all_same = all_same && same(first, h.rec); }
      check(all_same && first.size() > 20, "the host's block size makes no difference, to the sample", (double) first.size()); }

    { Host h; h.p.params[pSwing] = 0.5f; h.play(48000 * 2, 512, aMinor()); const auto t = onTimes(h.rec);
      check(t.size() > 4 && t[1] - t[0] == 7500 && t[2] - t[0] == 12000, "swing delays every second step", t.size() > 1 ? (double) (t[1] - t[0]) : 0); }

    { Host h; h.p.params[pGate] = 0.5f; h.play(48000, 512, aMinor()); long long on = -1, len = 0; for (const auto& r : h.rec) { if (r.on && on < 0) on = r.time; else if (!r.on && len == 0) len = r.time - on; }
      check(len == 3000, "gate sets the note length", (double) len); }

    // ---- the transport ----
    { Host h; h.playing = false; h.play(48000, 512, chord(12345, {57, 60, 64})); const auto t = onTimes(h.rec);
      check(!t.empty() && t[0] == 12345 && t[1] == 12345 + 6000, "stopped, the pattern starts on the first key", t.empty() ? -1 : (double) t[0]); }

    { Host h; h.play(30000, 512, aMinor()); h.ppq = 16; h.bpm = 140; h.play(30000, 512); h.ppq = 3.9; h.bpm = 97; h.play(30000, 512); h.playing = false; h.play(30000, 512); h.playing = true; h.ppq = 0; h.play(30000, 512);
      const size_t before = h.rec.size(); h.allOff();
      check(balanced(h.rec) > 20, "tempo jumps, loops and a stop leave no note hanging", (double) before); }

    { Host h; h.play(9000, 512, aMinor()); h.ppq = 8.0; h.play(1, 1); const auto t = onTimes(h.rec);
      check(t.back() == 9000, "a jump to a new bar plays its first step at once", (double) t.back()); }

    // ---- keys ----
    { Host h; h.play(48000, 512, {{0, 57, true}, {0, 60, true}, {20000, 57, false}, {20000, 60, false}}); const auto t = onTimes(h.rec);
      check(!t.empty() && t.back() < 20000 && balanced(h.rec) > 0, "letting go stops it and ends the last note", t.empty() ? -1 : (double) t.back()); }

    { Host h; h.p.params[pLatch] = 1; h.play(96000, 512, {{0, 57, true}, {0, 60, true}, {20000, 57, false}, {20000, 60, false}, {60000, 72, true}, {60100, 72, false}});
      bool carried = false, replaced = true; for (const auto& r : h.rec) { if (r.on && r.time > 30000 && r.time < 60000) carried = true; if (r.on && r.time > 66000 && r.note % 12 != 0) replaced = false; }
      check(carried && replaced, "latch keeps playing, and the next chord replaces it"); h.allOff(); check(balanced(h.rec) > 0, "and ends cleanly"); }

    { Host h; h.p.params[pOn] = 0; h.play(4800, 512, {{100, 60, true, 0.5f, 3}, {900, 60, false, 0, 3}});
      check(h.rec.size() == 2 && h.rec[0].on && h.rec[0].time == 100 && h.rec[0].channel == 3 && h.rec[0].velocity == 64 && !h.rec[1].on && h.rec[1].time == 900, "switched off, keys pass straight through", (double) h.rec.size());
      Host g; g.p.params[pOn] = 0; g.play(4800, 512, {{100, 60, true}}); g.p.params[pOn] = 1; g.play(4800, 512, {{6000, 60, false}});
      check(balanced(g.rec) == 1, "a key held while it is switched on still ends");
      Host f; f.play(9000, 512, aMinor()); f.p.params[pOn] = 0; f.play(4800, 512); check(balanced(f.rec) > 0 && f.p.soundingCount() == 0, "switching off ends what was playing"); }

    // ---- what goes out ----
    { Host h; h.p.params[pChannel] = 5; h.p.params[pShift] = 1; h.play(24000, 512, aMinor()); bool ok = !h.rec.empty(); for (const auto& r : h.rec) ok = ok && r.channel == 5 && r.note >= 69;
      check(ok, "the output channel and octave are applied");
      Host g; g.play(24000, 512, {{0, 57, true, 0.8f, 7}}); bool as = !g.rec.empty(); for (const auto& r : g.rec) as = as && r.channel == 7; check(as, "as played, notes go out on the channel the keys came in on"); }

    { Host h; h.play(24000, 512, aMinor()); int accent = 0, plain = 0; for (const auto& r : h.rec) if (r.on) (r.time % 24000 == 0 ? accent : plain) = r.velocity;
      check(accent == 127 && plain == 79, "accents are louder", accent); }

    { Host h; h.p.params[pGate] = 1; h.play(24000, 512, aMinor()); bool overlap = true; int pairs = 0;
      for (size_t i = 1; i < h.rec.size(); ++i) if (!h.rec[i].on && h.rec[i].time > 0) { ++pairs; overlap = overlap && h.rec[i - 1].on && h.rec[i - 1].time == h.rec[i].time; }
      check(overlap && pairs >= 3, "at full gate each note starts before the last one ends", pairs);
      Host g; g.load(findPattern("Straight Sixteens")); g.p.params[pGate] = 1; g.play(24000, 512, {{0, 57, true}}); g.allOff(); check(balanced(g.rec) >= 4, "and a repeated note is struck again, not left hanging", balanced(g.rec)); }

    { Host h; h.load(findPattern("Up")); h.p.params[pOct] = 2; h.p.params[pReach] = 0; h.play(6000 * 6, 512, aMinor()); std::vector<int> n; for (const auto& r : h.rec) if (r.on) n.push_back(r.note);
      check(n.size() >= 6 && n[0] == 57 && n[1] == 60 && n[2] == 64 && n[3] == 69 && n[4] == 72 && n[5] == 76, "Up walks the chord through its octaves", n.size() > 3 ? n[3] : 0);
      Host c; c.load(findPattern("Strobe")); c.play(3000, 512, aMinor()); int at0 = 0; for (const auto& r : c.rec) if (r.on && r.time == 0) ++at0; check(at0 == 3, "Chord plays every held key together", at0); }

    { Host h; h.load(findPattern("Helix")); h.p.params[pReach] = 1; h.play(96000, 512, chord(0, {60})); int top = 0; for (const auto& r : h.rec) top = std::max(top, r.note);
      check(top == 72, "range keeps a pattern within reach of the hand", top); }

    { Host h; h.p.params[pRise] = 2; h.play(96000 * 2, 512, aMinor()); int bar1 = 0, bar2 = 0; for (const auto& r : h.rec) if (r.on) { if (r.time == 0) bar1 = r.note; if (r.time == 96000) bar2 = r.note; }
      check(bar1 == 57 && bar2 == 60, "rise lifts the figure a chord tone on the bar line", bar2); }

    // ---- the pattern writer ----
    { bool ok = true; for (int s = 0; s < (int) styleNames().size(); ++s) for (uint32_t seed = 1; seed < 40; ++seed) {
          Step a[kSteps], b[kSteps]; generatePattern(s, seed, a); generatePattern(s, seed, b); int n = 0;
          for (int i = 0; i < kSteps; ++i) { n += a[i].rung > 0; ok = ok && a[i].rung == b[i].rung && a[i].rung >= 0 && a[i].rung <= kRungs && a[i].accent == b[i].accent && a[i].tie == b[i].tie; }
          ok = ok && n >= 2; }
      check(ok, "all twelve styles write a playable grid, the same one for the same seed"); }

    // ---- rough handling ----
    { std::mt19937 rng(11); auto u = [&](int n) { return (int) (rng() % (uint32_t) n); }; bool ok = true; long long events = 0;
      const double rates[] = {192000, 44100, 96000, 22050, 48000};
      for (int run = 0; run < 60; ++run) {
          Host h; h.rate = rates[run % 5]; h.p.prepare(h.rate);
          for (int b = 0; b < 400; ++b) {
              if (u(12) == 0) for (int i = 0; i < kNumParams; ++i) h.p.params[i] = i == pOn ? 1.0f : paramDef(i).fromNorm((float) u(1001) / 1000.0f); // passing keys through is tested above: it repeats whatever comes in
              if (u(9) == 0) h.load(u(total));
              if (u(25) == 0) h.bpm = 40 + u(260);
              if (u(30) == 0) h.ppq = u(64) + u(1000) / 1000.0;
              if (u(40) == 0) h.playing = !h.playing;
              const int n = 1 + u(700); std::vector<Key> keys; int at = 0;
              for (int k = u(4); k > 0; --k) { at += u(200); if (at >= n) break; keys.push_back({h.clock + at, 36 + u(60), u(2) == 0, (float) (1 + u(127)) / 127.0f, 1 + u(16)}); }
              h.block(n, keys);
          }
          h.p.params[pOn] = 1; h.allOff(); ok = ok && balanced(h.rec) >= 0 && !h.bad; events += (long long) h.rec.size();
      }
      check(ok, "random settings, keys, tempos, jumps and sample rates never leave a note hanging", (double) events); }

    { Host h; h.play(20000, 512, aMinor()); h.p.prepare(44100); check(h.p.soundingCount() == 0 && h.p.heldKeys() == 0, "a new sample rate starts afresh"); }

    // ---- the player's own sequences ----
    { int lost = 0, moved = 0; for (const auto& ph : phrases()) { Phrase back; if (!readPhrase(writePhrase(ph), back) || !samePhrase(ph, back)) { ++lost; std::printf("      %s does not survive being written down\n", ph.name); }
          Phrase cells = ph; for (auto& s : cells.steps) if (const uint32_t m = cellsOf(s)) setCells(s, m); if (!samePhrase(ph, cells)) ++moved; }
      check(lost == 0, "every sequence reads back exactly from its text", lost); check(moved == 0, "and from the rows the editor shows", moved);
      check((int) phrases().size() < kOwnPhrase, "the factory sequences stay clear of the player's own place", (double) phrases().size()); }

    { int bad = 0; Phrase p; for (const char* t : {"", "|", "0 0 57 0", "0 0 57 0 |", "9 0 57 0 | 1", "0 0 57 | 1", "0 0 57 0 0 | 1", "0 0 57 0 | 1o", "0 0 57 0 | 1&", "0 0 57 0 | &1", "0 0 57 0 | *&1", "0 0 57 0 | 1@161", "0 0 57 0 | 1@0", "0 0 57 0 | 1+99999999999", "0 0 57 0 | 1x", "-1 0 57 0 | 1"}) if (readPhrase(t, p)) { ++bad; std::printf("      accepted: %s\n", t); }
      std::string many = "0 0 57 0 |"; for (int i = 0; i < 65; ++i) many += " 1"; bad += readPhrase(many, p);
      check(bad == 0, "damaged text is refused", bad); }

    { Phrase ph; readPhrase("0 0 57 0 | 1ob&3od@100 .", ph); int low[] = {57, 60, 64}, n[16]; const int c = phraseNotes(ph, ph.steps[0], low, low, 3, kKeyFromChord, 0, n, 16);
      check(c == 2 && n[0] == 45 && n[1] == 76 && writeSteps(ph) == "1ob&3od@100 .", "stacked keys can each have their own octave", c); }

    // A grid turned into a sequence plays the same notes at the same moments. Loudness may round differently by one.
    { int differ = 0, tried = 0; const std::vector<std::vector<int>> held = {{57}, {57, 64}, {57, 60, 64}, {48, 52, 55, 59}, {48, 52, 55, 59, 62}, {64, 57, 60}};
      auto compare = [&](Host& a, const std::vector<int>& notes, const std::string& name) {
          Host b; std::copy(a.p.params, a.p.params + kNumParams, b.p.params);
          b.p.setOwn(phraseFromGrid(a.p.params, (int) notes.size())); b.p.params[pPhrase] = (float) kOwnPhrase;
          std::vector<Key> keys; for (int k : notes) keys.push_back({0, k, true});
          a.play(48000 * 6, 512, keys); b.play(48000 * 6, 512, keys); ++tried;
          bool ok = a.rec.size() == b.rec.size(); for (size_t i = 0; ok && i < a.rec.size(); ++i) ok = a.rec[i].time == b.rec[i].time && a.rec[i].note == b.rec[i].note && a.rec[i].on == b.rec[i].on && std::abs(a.rec[i].velocity - b.rec[i].velocity) <= 1;
          if (!ok) { ++differ; if (differ < 8) std::printf("      %s with %d keys\n", name.c_str(), (int) notes.size()); }
      };
      for (int i = 0; i < total; ++i) if (all[(size_t) i].phrase == 0 && all[(size_t) i].mode != amRandom) for (const auto& notes : held) { Host a; a.load(i); compare(a, notes, all[(size_t) i].name); }
      for (int mode : {amUp, amDown, amUpDown, amPlayed}) for (int oct : {2, 3}) for (const auto& notes : held) { Host a; a.p.params[pMode] = (float) mode; a.p.params[pOct] = (float) oct; a.p.params[pReach] = 0; if (gridLoopSteps(a.p.params, (int) notes.size(), 4096) <= 64) compare(a, notes, "mode " + std::to_string(mode)); }
      check(differ == 0 && tried > 700, "a grid copied into the step editor sounds as it did", differ); std::printf("      %d copies compared\n", tried); }

    // The clip against the same player running at a host's sample rate.
    { int differ = 0; const int keys[] = {57, 60, 64};
      for (int i = 0; i < total; ++i) {
          Host h; h.load(i); const Clip c = renderClip(h.p.params, blankPhrase(), keys, 3, 0.8f); const double perTick = 24000.0 / kTicksPerBeat; // 120 bpm
          h.play((long long) (c.ticks * perTick) - 1, 512, aMinor());
          std::vector<MidiEvent> on; int open = 0; bool ok = c.ticks > 0; for (const auto& e : c.events) { if (e.on) on.push_back(e); open += e.on ? 1 : -1; ok = ok && open >= 0 && e.offset <= c.ticks; }
          std::vector<Rec> live; for (const auto& r : h.rec) if (r.on) live.push_back(r);
          ok = ok && open == 0 && on.size() == live.size() && !on.empty(); for (size_t k = 0; ok && k < on.size(); ++k) ok = on[k].note == live[k].note && on[k].velocity == live[k].velocity && std::abs(on[k].offset * perTick - (double) live[k].time) <= perTick + 1;
          if (!ok) { ++differ; if (differ < 8) std::printf("      %s: %d against %d\n", all[(size_t) i].name, (int) on.size(), (int) live.size()); }
      }
      check(differ == 0, "a dragged clip holds exactly the notes that are heard, and ends them all", differ);
      Host h; h.p.params[pLen] = 7; h.p.params[pSwing] = 0.5f; check(renderClip(h.p.params, blankPhrase(), keys, 3, 0.8f).ticks == 14 * 240, "an odd length with swing is written out twice so it loops");
      h.p.params[pLen] = 16; h.p.params[pRise] = 4; check(renderClip(h.p.params, blankPhrase(), keys, 3, 0.8f).ticks == 16 * kTicksPerBeat, "and a rising pattern is as long as its rise"); }

    // Thousands of random edits: always text that reads back, never a hold on nothing, and no note left hanging.
    { std::mt19937 r(11); int bad = 0; auto pick = [&](int n) { return (int) (r() % (unsigned) n); };
      for (int k = 0; k < 60; ++k) {
          Phrase ph = phrases()[(size_t) pick((int) phrases().size())]; Host h; h.p.params[pPhrase] = (float) kOwnPhrase; h.p.params[pGate] = pick(3) == 0 ? 1.0f : 0.6f; bool first = true;
          for (int e = 0; e < 60; ++e) {
              const int t = pick((int) ph.steps.size()); auto& s = ph.steps[(size_t) t];
              switch (pick(6)) { case 0: case 1: { const int key = pick(4), oct = pick(6); setCell(s, key, oct, !cellOn(s, key, oct)); break; } case 2: setHold(ph, t, pick(2) == 0); break; case 3: setChord(s, pick(2) == 0, 3); break; case 4: if (s.kind == pkNote) { s.slide = !s.slide; s.velocity = 1 + pick(kMaxLoud); s.shift = pick(25) - 12; } break; default: if (pick(4) == 0) setPhraseLength(ph, 1 + pick(64)); }
              tidyHolds(ph); Phrase back; if (ph.steps.empty() || !readPhrase(writePhrase(ph), back) || !samePhrase(ph, back)) ++bad;
              for (size_t i = 0; i < ph.steps.size(); ++i) if (ph.steps[i].kind == pkHold && ph.steps[(i + ph.steps.size() - 1) % ph.steps.size()].kind == pkSilent) ++bad;
              h.p.setOwn(ph); h.play(3000, 256, first ? aMinor() : std::vector<Key>{}); first = false;
          }
          h.allOff(); if (balanced(h.rec) < 0 || h.bad) ++bad;
      }
      check(bad == 0, "random editing while it plays never breaks the sequence or hangs a note", bad); }

    { Phrase ph; readPhrase("0 0 57 0 | 1 2 3", ph); setPhraseLength(ph, 8); check(writeSteps(ph) == "1 2 3 1 2 3 1 2", "a longer sequence goes on repeating what was there"); }

    // ---- lanes of their own length, chance, repeats and control ----
    auto own = [](Host& h, const char* text) { Phrase ph; if (!readPhrase(text, ph)) { std::printf("      unreadable: %s\n", text); std::abort(); } h.p.setOwn(ph); h.p.params[pPhrase] = (float) kOwnPhrase; };
    auto ons = [](const std::vector<Rec>& r) { std::vector<Rec> o; for (const auto& e : r) if (e.on) o.push_back(e); return o; };
    { Host h; h.p.params[pReach] = 0; own(h, "0 0 57 0 | 1 2 3 4 | L 60 90 120 | M 0 0 0 0 12"); h.play(6000 * 60 - 1, 512, aMinor()); const auto o = ons(h.rec); bool ok = o.size() == 60; const int loud[] = {60, 90, 120}, base[] = {57, 60, 64, 69};
      for (size_t i = 0; ok && i < o.size(); ++i) ok = o[i].note == base[i % 4] + (i % 5 == 4 ? 12 : 0) && std::abs(o[i].velocity - (int) std::lround(0.8 * 0.78 * loud[i % 3] / 96.0 * 127)) <= 1;
      check(ok, "loudness and move go round at their own lengths against the notes", (double) o.size());
      Phrase ph; readPhrase("0 0 57 0 | 1 2 3 4 | L 60 90 120 | M 0 0 0 0 12", ph); check(phraseLoopSteps(ph, 512) == 60, "and the clip is long enough for them all to come round", phraseLoopSteps(ph, 512)); }
    { Host h; own(h, "0 0 57 0 | 1%50"); h.play(6000 * 4000LL, 4096, aMinor()); const double share = (double) ons(h.rec).size() / 4000; check(std::abs(share - 0.5) < 0.04, "a 50% step plays about half the time", share);
      Host a; own(a, "0 0 57 0 | 1%100 2%1 3 4"); a.play(6000 * 400, 512, aMinor()); int one = 0, two = 0; for (const auto& r : ons(a.rec)) { one += r.note == 57; two += r.note == 60; } check(one == 100 && two < 8, "100% always plays and 1% hardly ever", two);
      Host b; own(b, "0 0 57 0 | 1%50 _ _ 2"); b.play(6000 * 400, 512, aMinor()); b.allOff(); check(balanced(b.rec) >= 100, "a held step that was left out stays silent, and nothing hangs", balanced(b.rec)); }
    { Host h; own(h, "0 0 57 0 | 1x3 . 2x4 _"); h.play(24000 - 1, 512, aMinor()); const auto o = ons(h.rec); const long long want[] = {0, 2000, 4000, 12000, 13500, 15000, 16500}; bool ok = o.size() == 7; for (size_t i = 0; ok && i < 7; ++i) ok = std::llabs(o[i].time - want[i]) <= 1;
      check(ok, "a repeated step is struck evenly inside its own length", (double) o.size()); long long end = 0; for (const auto& r : h.rec) if (!r.on && r.note == 60) end = r.time; check(end > 21000, "and the last strike is the one that is held", (double) end);
      Host s; s.p.params[pSwing] = 0.5f; own(s, "0 0 57 0 | 1x2 2x2"); s.play(12000 - 1, 512, aMinor()); const auto w = ons(s.rec); check(w.size() == 4 && w[1].time == 3750 && w[2].time == 7500 && w[3].time == 9750, "swing moves the strikes with the step", w.size() > 1 ? (double) w[1].time : 0); }
    { Host h; own(h, "0 0 57 0 | 1 . 2 . | T= 10 10 -1 90"); h.play(48000 - 1, 512, aMinor()); const std::vector<Rec> want{{0, 1, 74, 10, false}, {18000, 1, 74, 90, false}, {24000, 1, 74, 10, false}, {42000, 1, 74, 90, false}};
      check(h.controls == want, "the control lane sends each value on its step, once, even on a rest", (double) h.controls.size());
      Host s; s.p.params[pSmooth] = 1; s.p.params[pControl] = 1; own(s, "0 0 57 0 | 1 2 | T= 0 100"); s.play(6000, 512, aMinor()); bool rising = s.controls.size() > 8 && s.controls.size() < 40; for (size_t i = 1; i < s.controls.size(); ++i) rising = rising && s.controls[i].velocity > s.controls[i - 1].velocity && s.controls[i].note == 1;
      check(rising, "smoothed, it climbs between them without flooding the synth", (double) s.controls.size()); }
    { int differ = 0; const char* texts[] = {"0 0 57 0 | 1%70x3 ~2x5 _ 3@120x2 . | L 60 90 120 | C 100 40 80 | T 1 40 90 30 60 120 5", "0 0 57 0 | 1x8 1x7 *x3 ~2 | R 1 2 5 | T= 0 127 64 -1"};
      for (const char* text : texts) for (float gate : {0.45f, 1.0f}) for (float swing : {0.0f, 0.4f}) { std::vector<Rec> notes, cc; for (int size : {1, 37, 512, 4096}) {
          Host h; h.bpm = 133; h.p.params[pGate] = gate; h.p.params[pSwing] = swing; h.p.params[pSmooth] = 1; own(h, text); while (h.clock < 120000) { h.ppq = (double) h.clock * h.bpm / 60.0 / h.rate; h.block((int) std::min<long long>(size, 120000 - h.clock), aMinor()); } if (size == 1) { notes = h.rec; cc = h.controls; } else differ += !(h.rec == notes && h.controls == cc); h.allOff(); differ += balanced(h.rec) < 25 || h.bad; } }
      check(differ == 0, "block size never changes any of it, and nothing hangs", differ); }
    { int bad = 0; Phrase p; for (const char* t : {"0 0 57 0 | 1%0", "0 0 57 0 | 1%101", "0 0 57 0 | 1x0", "0 0 57 0 | 1x9", "0 0 57 0 | 1 |", "0 0 57 0 | 1 | Q 1", "0 0 57 0 | 1 | L", "0 0 57 0 | 1 | L 0", "0 0 57 0 | 1 | L 161", "0 0 57 0 | 1 | L 5 | L 6", "0 0 57 0 | 1 | L= 5", "0 0 57 0 | 1 2 | T= 5", "0 0 57 0 | 1 | T 128", "0 0 57 0 | 1 | T 5 | T= 5", "0 0 57 0 | 1 | M -", "0 0 57 0 | 1 | R 1x"}) bad += readPhrase(t, p); std::string many = "0 0 57 0 | 1 | M"; for (int i = 0; i < 65; ++i) many += " 1"; bad += readPhrase(many, p); check(bad == 0, "damaged lanes are refused", bad); }
    { std::mt19937 r(5); auto pick = [&](int n) { return (int) (r() % (unsigned) n); }; int bad = 0;
      for (int k = 0; k < 80; ++k) { Phrase ph = phrases()[(size_t) pick((int) phrases().size())]; Host h; h.p.params[pPhrase] = (float) kOwnPhrase; h.p.params[pSmooth] = (float) pick(2); h.p.params[pGate] = pick(3) ? 0.5f : 1.0f;
          for (int e = 0; e < 60; ++e) { const int lane = pick(kLaneCount); const auto range = laneRange(lane);
              switch (pick(5)) { case 0: setLaneLength(ph, lane, pick(3) ? pick(65) : 0); break; case 1: setPhraseLength(ph, 1 + pick(64)); break; case 2: setHold(ph, pick((int) ph.steps.size()), pick(2) == 0); break; default: setLaneValue(ph, lane, pick(64), range.min + pick(range.max - range.min + 1)); }
              tidyHolds(ph); Phrase back; if (!readPhrase(writePhrase(ph), back) || !samePhrase(ph, back)) ++bad; h.p.setOwn(ph); h.play(3000, 200, e == 0 ? aMinor() : std::vector<Key>{}); }
          h.allOff(); if (balanced(h.rec) < 0 || h.bad) ++bad; }
      check(bad == 0, "random edits to the lanes always read back and never hang a note", bad);
      Phrase ph; readPhrase("0 0 57 0 | 1@50 2@60 3@70 4@80", ph); const auto was = writePhrase(ph); setLaneLength(ph, lnLoud, 4); setLaneLength(ph, lnLoud, 0); check(writePhrase(ph) == was, "a lane given its own length and put back is as it was"); setLaneLength(ph, lnLoud, 6); check(writePhrase(ph).find("L 50 60 70 80 50 60") != std::string::npos, "and made longer it goes on repeating"); }

    // ---- slots ----
    auto fill = [](Host& h, int slot, const char* text) { auto& c = h.slots.copy[slot]; std::copy(h.p.params, h.p.params + kNumParams, c.v); Phrase ph; readPhrase(text, ph); copyPhrase(c.own, ph); c.v[pPhrase] = (float) kOwnPhrase; c.filled = true; };
    auto slotHost = [&](Host& h, int when) { h.useSlots = true; h.p.params[pSlotKeys] = 1; h.p.params[pSlotWhen] = (float) when; own(h, "0 0 57 0 | 1"); fill(h, 1, "0 0 57 0 | 2"); fill(h, 2, "0 0 57 0 | 3"); };
    auto firstOf = [&](const Host& h, int note) { for (const auto& r : h.rec) if (r.on && r.note == note) return r.time; return -1LL; };
    { auto at = [&](int when, long long press, double bar) { Host h; slotHost(h, when); h.bar = bar; auto k = aMinor(); k.push_back({press, 1, true}); k.push_back({press + 100, 1, false}); h.play(48000 * 9, 512, k); const bool clean = !h.bad && std::none_of(h.rec.begin(), h.rec.end(), [](const Rec& r) { return r.note < 12; }); return clean ? firstOf(h, 60) : -2LL; };
      check(at(swBar, 50000, 4) == 96000, "a slot key changes the pattern exactly on the next bar", (double) at(swBar, 50000, 4)); check(at(swBeat, 50000, 4) == 72000, "or the next beat", (double) at(swBeat, 50000, 4)); check(at(swFourBars, 50000, 4) == 384000, "or the next four bars", (double) at(swFourBars, 50000, 4));
      check(at(swBar, 50000, 3) == 72000, "a bar is three beats in three-four", (double) at(swBar, 50000, 3)); check(at(swNow, 50000, 4) == 54000, "at once, the next step is already the new one", (double) at(swNow, 50000, 4)); check(at(swBar, 96000, 4) == 96000 && at(swBar, 96001, 4) == 96001, "a key on the line itself does not wait another bar", (double) at(swBar, 96001, 4)); }
    { Host h; slotHost(h, swBar); auto k = aMinor(); k.push_back({1000, 5, true}); k.push_back({1100, 5, false}); h.play(200000, 512, k); check(firstOf(h, 60) < 0 && h.slots.active() == 0 && balanced({}) == 0, "the key of an empty slot does nothing"); }
    { Host h; slotHost(h, swBar); auto k = aMinor(); k.push_back({1000, 1, true}); k.push_back({2000, 0, true}); h.play(200000, 512, k); check(firstOf(h, 60) < 0, "going back to the slot that is playing calls the change off"); }
    { Host h; slotHost(h, swNow); auto k = aMinor(); h.play(30000, 512, k); h.p.params[pGate] = 0.3f; Phrase ph; readPhrase("0 0 57 0 | 4", ph); h.p.setOwn(ph); k = {{h.clock, 1, true}, {h.clock + 6000, 0, true}}; h.play(24000, 512, k); check(h.slots.active() == 0 && h.p.params[pGate] == 0.3f && writeSteps(h.p.ownPhrase()) == "4", "a slot keeps what was changed in it"); }
    { std::vector<Rec> one; int differ = 0; for (int size : {1, 64, 511, 4096}) { Host h; slotHost(h, swBeat); h.bpm = 131; std::vector<Key> k = aMinor(); for (int i = 0; i < 40; ++i) k.push_back({3000 + i * 9001, i % 3, true}); h.play(48000 * 8, size, k); if (size == 1) one = h.rec; else differ += !(h.rec == one); h.allOff(); differ += balanced(h.rec) < 60 || h.bad; }
      check(differ == 0, "slots change on the same sample whatever the block size, and no note hangs", differ); }
    { Host h; slotHost(h, swBar); h.p.params[pSlotKeys] = 0; h.play(1000, 512, {{0, 1, true}, {0, 57, true}}); h.p.params[pSlotKeys] = 1; h.play(1000, 512, {{h.clock, 1, false}, {h.clock, 57, false}}); check(h.p.heldKeys() == 0, "a key pressed before slot keys were switched on is still let go"); }

    // Next to nothing, but measured: a fast pattern in small blocks, best of three.
    { double best = 1e9; for (int k = 0; k < 3; ++k) { Host h; h.bpm = 180; h.p.params[pRate] = 5; h.block(64, aMinor()); const auto t0 = std::chrono::steady_clock::now();
          for (int i = 0; i < 48000 * 20 / 64; ++i) { h.rec.clear(); h.block(64); } best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / 20 * 100); }
      check(best < 1, "it uses under 1% of one core", best); }

    std::printf("%d checks, %d failed\n", checks, failures); return failures != 0;
}
