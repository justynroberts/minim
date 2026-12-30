// MIT License - Copyright (c) fintonlabs.com
// Checks the notes themselves. No JUCE:  clang++ -std=c++17 -O2 -Icore tests/engine_tests.cpp -o /tmp/et && /tmp/et
#include "Arp.h"
#include "Own.h"
#include "Generate.h"
#include "Patterns.h"
#include <chrono>
#include <cstdio>
#include <map>
#include <random>
#include <set>
#include <vector>
using namespace minim;

static int checks = 0, failures = 0;
static void check(bool ok, const char* what, double got = 0) { ++checks; if (!ok) ++failures; std::printf("%s %s (%g)\n", ok ? "ok:  " : "FAIL:", what, got); }

struct Rec { long long time; int channel, note, velocity; bool on; };
struct Key { long long time; int note; bool down; float velocity = 0.8f; int channel = 1; };

// Drives a player as a host would: blocks of any size, keys on their own samples, a tempo and a song position.
struct Host {
    Player p; std::vector<Rec> rec; MidiOut out; long long clock = 0; double rate = 48000, bpm = 120, ppq = 0; bool playing = true; bool bad = false;
    Host() { p.prepare(rate); }
    void block(int n, const std::vector<Key>& keys = {}) {
        out.clear(); p.beginBlock(bpm, playing, ppq, out);
        int done = 0;
        for (const auto& k : keys) {
            if (k.time < clock || k.time >= clock + n) continue;
            const int at = (int) (k.time - clock); p.run(done, at, out); done = at;
            if (k.down) p.keyDown(k.note, k.velocity, k.channel, at, out); else p.keyUp(k.note, k.channel, at, out);
        }
        p.run(done, n, out); take(n);
        clock += n; if (playing) ppq += n * bpm / 60.0 / rate;
    }
    void take(int n) {
        int last = 0;
        for (int i = 0; i < out.count; ++i) {
            const auto& e = out.e[i];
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

    // Next to nothing, but measured: a fast pattern in small blocks, best of three.
    { double best = 1e9; for (int k = 0; k < 3; ++k) { Host h; h.bpm = 180; h.p.params[pRate] = 5; h.block(64, aMinor()); const auto t0 = std::chrono::steady_clock::now();
          for (int i = 0; i < 48000 * 20 / 64; ++i) { h.rec.clear(); h.block(64); } best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / 20 * 100); }
      check(best < 1, "it uses under 1% of one core", best); }

    std::printf("%d checks, %d failed\n", checks, failures); return failures != 0;
}
