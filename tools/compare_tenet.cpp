// MIT License - Copyright (c) fintonlabs.com
// Proves the patterns came across whole: plays every pattern in Tenet's own engine and in Minim and compares note for note.
// Minim has more patterns after Tenet's: those have nothing to be compared with and are left to the engine tests.
// Needs a checkout of Tenet beside this one, so it is not part of ctest:
//   clang++ -std=c++17 -O2 -I<tenet>/core tools/compare_tenet.cpp -o compare && ./compare
#include "Engine.h"          // Tenet's
#include "Patterns.h"        // Tenet's
#include "../core/Arp.h"
#include "../core/Patterns.h"
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>

struct Note { int note, velocity; };

static std::vector<Note> tenetPlays(const tenet::NamedPattern& np, const std::vector<int>& keys, int reach, int key, int rise, float gate) {
    using namespace tenet;
    static std::unique_ptr<Wavetable> table = makeFactoryTable(0);
    auto e = std::make_unique<Engine>(); e->prepare(8000);
    for (int i = 0; i < kNumParams; ++i) e->params[i] = paramDef(i).def;
    std::vector<float> v((size_t) kNumParams, 0.0f); applyNamedPattern(np, v.data());
    for (int i = 0; i < kNumParams; ++i) if (np.sets(i)) e->params[i] = v[(size_t) i];
    for (int o = 0; o < kNumOscs; ++o) { e->params[oscParam(o, oOn)] = 0; e->setWavetable(o, table.get()); }
    e->params[pFltOn] = 0; e->params[pReach] = (float) reach; e->params[pPhraseKey] = (float) key; e->params[pArpRise] = (float) rise; if (gate > 0) e->params[pArpGate] = gate;
    e->setTempo(240); for (int k : keys) e->noteOn(k, 0.8f);
    std::vector<Note> out; float l[32], r[32]; uint32_t at = 0;
    for (int b = 0; b < 1000; ++b) { e->process(l, r, 32); for (const uint32_t n = e->arpLogCount.load(); at < n; ++at) out.push_back({e->arpLog[at & 63u].note, std::clamp((int) std::lround(e->arpLog[at & 63u].velocity * 127.0f), 1, 127)}); }
    return out;
}

static std::vector<Note> minimPlays(const minim::NamedPattern& np, const std::vector<int>& keys, int reach, int key, int rise, float gate) {
    using namespace minim;
    Player p; p.prepare(8000);
    float v[kNumParams]; applyNamedPattern(np, v);
    for (int i = 0; i < kNumParams; ++i) if (np.sets(i)) p.params[i] = v[i];
    p.params[pReach] = (float) reach; p.params[pKey] = (float) key; p.params[pRise] = (float) rise; if (gate > 0) p.params[pGate] = gate;
    MidiOut m; std::vector<Note> out;
    for (int b = 0; b < 1000; ++b) {
        m.clear(); p.beginBlock(240, false, 0, m);
        if (b == 0) for (int k : keys) p.keyDown(k, 0.8f, 1, 0, m);
        p.run(0, 32, m);
        for (int i = 0; i < m.count; ++i) if (m.e[i].on) out.push_back({m.e[i].note, m.e[i].velocity});
    }
    return out;
}

int main(int argc, char** argv) { // compare 2 4: the second of four shares, to run side by side
    const size_t share = argc > 2 ? (size_t) std::atoi(argv[1]) - 1 : 0, shares = argc > 2 ? (size_t) std::max(1, std::atoi(argv[2])) : 1;
    const auto& theirs = tenet::namedPatterns(); const auto& ours = minim::namedPatterns();
    if (theirs.size() > ours.size()) { std::printf("FAIL: Tenet has %zu patterns, Minim only %zu\n", theirs.size(), ours.size()); return 1; }
    const std::vector<std::vector<int>> chords{{60}, {57, 60, 64}, {64, 57, 60}, {52, 55, 59, 62}, {48, 60, 67, 70, 75}};
    long long compared = 0, notes = 0; int wrong = 0, skipped = 0;
    for (size_t i = 0; i < theirs.size(); ++i) {
        if (std::string(theirs[i].name) != ours[i].name) { std::printf("FAIL: pattern %zu is %s there and %s here\n", i, theirs[i].name, ours[i].name); return 1; }
        if (i % shares != share) continue;
        if (theirs[i].mode == tenet::amRandom) { ++skipped; continue; } // Tenet's dice are shared with its voices
        for (const auto& c : chords) for (int reach : {0, 2, 4}) for (int key : {13, 0, 4}) for (int rise : {0, 3}) for (float gate : {0.0f, 1.0f}) {
            const auto a = tenetPlays(theirs[i], c, reach, key, rise, gate), b = minimPlays(ours[i], c, reach, key, rise, gate);
            // Tenet works in blocks of 16 samples, so the two can end a note apart.
            const size_t n = std::min(a.size(), b.size()); bool same = n > 4 && std::max(a.size(), b.size()) - n <= 4;
            for (size_t k = 0; k < n && same; ++k) same = a[k].note == b[k].note && a[k].velocity == b[k].velocity;
            ++compared; notes += (long long) n;
            if (!same && ++wrong <= 10) std::printf("FAIL: %s, %zu keys, range %d, key %d, rise %d, gate %.0f: %zu notes there, %zu here\n", theirs[i].name, c.size(), reach, key, rise, gate, a.size(), b.size());
        }
    }
    std::printf("%lld runs of %zu patterns compared (%d random ones skipped), %lld notes, %d differ\n", compared, theirs.size(), skipped, notes, wrong);
    return wrong != 0;
}
