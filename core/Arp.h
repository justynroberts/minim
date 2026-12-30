// MIT License - Copyright (c) fintonlabs.com
// The player. Keys go in, the pattern's notes come out as MIDI events, each on its own sample. No JUCE, no allocation.
// While the host plays, steps lock to the song position. Stopped, the pattern starts on the first key.
#pragma once
#include <atomic>
#include "Params.h"

namespace minim {

struct MidiEvent { int offset; int channel; int note; int velocity; bool on; bool control = false; }; // channel 1 to 16, velocity 1 to 127. A control change has its number in note and its value in velocity

// Filled by the player during one block. Note-offs always fit: note-ons stop being added before it is full.
struct MidiOut {
    static constexpr int kMax = 1024;
    MidiEvent e[kMax];
    int count = 0;
    void clear() { count = 0; }
    bool roomForOn() const { return count < kMax - 160; }
    void add(int offset, int channel, int note, int velocity, bool on) { if (count < kMax) e[count++] = {offset, channel, note, velocity, on}; }
};

// Into a sequence that already has its room, so nothing is allocated.
inline void copyPhrase(Phrase& to, const Phrase& p) {
    to.order = p.order; to.scale = p.scale; to.root = p.root; to.humanise = p.humanise; to.control = p.control; std::copy(p.lanes, p.lanes + kLaneCount, to.lanes);
    to.steps.assign(p.steps.begin(), p.steps.begin() + std::min<std::ptrdiff_t>((std::ptrdiff_t) p.steps.size(), kMaxPhraseSteps));
}

class Player {
public:
    static constexpr int kHeld = 16;
    float params[kNumParams];

    // For the window. Read from any thread.
    std::atomic<int> dispStep{-1};
    std::atomic<long long> dispCount{-1};    // the same step counted from the start of the song, for lanes of other lengths
    std::atomic<uint64_t> dispOut[2] = {};   // the notes sounding now, one bit each
    std::atomic<uint64_t> dispChord{0};      // the held keys in the order they were pressed: a count in the low 4 bits, then 7 bits a key, up to 8

    Player() { for (int i = 0; i < kNumParams; ++i) params[i] = paramDef(i).def; own.steps.reserve(kMaxPhraseSteps); }

    // Can be called again with another rate. Nothing is sent: the host has already stopped every note.
    void prepare(double sampleRate) { rate = sampleRate > 1000 ? sampleRate : 48000; reset(); }
    void reset() {
        heldCount = keysDown = noteCount = 0; pos = 0; lastStep = kNoStep; gateOff = kNever; seq = 0; hitsLeft = 0; sentControl = -1; rampAt = kNever; dice = Rng{0x2545F491u};
        wasOn = params[pOn] > 0.5f; hostPlaying = false; rng = Rng(); lastChannel = 1;
        for (auto& t : thru) t = 0;
        show();
    }

    // Once per host block, before anything else. ppq is the song position at the first sample.
    void beginBlock(double bpm, bool playing, double ppq, MidiOut& out) {
        beatsPerSample = (bpm > 20 ? bpm : 120.0) / 60.0 / rate;
        if (playing != hostPlaying) lastStep = kNoStep;
        hostPlaying = playing;
        if (playing) pos = ppq;
        const bool on = params[pOn] > 0.5f;
        if (on != wasOn) {
            if (!on) { release(0, out); heldCount = keysDown = 0; }
            wasOn = on; lastStep = kNoStep; gateOff = kNever; hitsLeft = 0; rampAt = kNever;
        }
    }

    // A key from the player, at a sample of this block. Call run() up to that sample first.
    void keyDown(int note, float velocity, int channel, int offset, MidiOut& out) {
        note = std::clamp(note, 0, 127); channel = std::clamp(channel, 1, 16);
        if (params[pOn] < 0.5f) { // switched off: keys pass straight through
            thru[note] = (uint8_t) channel; out.add(offset, channel, note, std::clamp((int) std::lround(velocity * 127.0f), 1, 127), true); return;
        }
        lastChannel = channel;
        if (keysDown == 0 && (params[pLatch] > 0.5f || heldCount == 0)) { heldCount = 0; seq = 0; if (!hostPlaying) { pos = 0; lastStep = kNoStep; } }
        ++keysDown;
        for (int i = 0; i < heldCount; ++i) if (held[i].note == note) { held[i].velocity = velocity; return; }
        if (heldCount < kHeld) held[heldCount++] = {note, velocity};
    }
    void keyUp(int note, int channel, int offset, MidiOut& out) {
        note = std::clamp(note, 0, 127);
        if (thru[note] != 0) { out.add(offset, thru[note], note, 64, false); thru[note] = 0; return; } // it went through, so its end does too
        if (params[pOn] < 0.5f) { out.add(offset, std::clamp(channel, 1, 16), note, 64, false); return; }
        keysDown = std::max(0, keysDown - 1);
        if (params[pLatch] > 0.5f) return;
        for (int i = 0; i < heldCount; ++i) if (held[i].note == note) { for (int j = i; j < heldCount - 1; ++j) held[j] = held[j + 1]; --heldCount; break; }
    }
    // Lets go of every key and ends every note that is sounding.
    void allOff(int offset, MidiOut& out) {
        release(offset, out); heldCount = keysDown = 0; lastStep = kNoStep; gateOff = kNever; hitsLeft = 0; rampAt = kNever;
        for (int n = 0; n < 128; ++n) if (thru[n] != 0) { out.add(offset, thru[n], n, 64, false); thru[n] = 0; }
        show();
    }

    // Plays the samples from..to of this block.
    void run(int from, int to, MidiOut& out) {
        if (to <= from) return;
        if (params[pOn] > 0.5f) {
            int at = from;
            double p = pos;
            for (;;) {
                if (heldCount == 0) {
                    if (noteCount > 0) release(at, out);
                    lastStep = kNoStep; gateOff = kNever; hitsLeft = 0; rampAt = kNever; sentControl = -1; dispStep.store(-1, std::memory_order_relaxed); dispCount.store(-1, std::memory_order_relaxed);
                    break;
                }
                const double S = (double) rateBeats((int) params[pRate]);
                const double swing = (double) params[pSwing] * 0.5 * S; // late 16ths, up to 3/8 of a step
                const double pe = p + kSlack;
                long long k = (long long) std::floor(pe / S);
                if ((k & 1) && pe < (double) k * S + swing) --k;
                now = p;
                if (k != lastStep) step(k, S, swing, at, out);
                if (pe >= gateOff) { release(at, out); gateOff = kNever; }
                const double nextStep = (double) (k + 1) * S + (((k + 1) & 1) ? swing : 0.0);
                if (hitsLeft > 0 && pe >= hitAt) { // the step is struck again
                    release(at, out); if (const Phrase* ph = currentPhrase()) phraseTrigger(*ph, current, k, at, out);
                    --hitsLeft; gateOff = hitsLeft == 0 && holdLast ? kNever : hitGate(hitAt); hitAt = hitsLeft > 0 ? hitAt + hitLength : kNever;
                }
                if (pe >= rampAt) { sendControl(rampFrom + (int) std::lround((double) (rampTo - rampFrom) * std::clamp((pe - rampStart) / rampLength, 0.0, 1.0)), at, out); setRamp(S); }
                const double next = std::min(std::min(nextStep, gateOff), std::min(hitsLeft > 0 ? hitAt : kNever, rampAt));
                const double ahead = std::ceil((next - pos) / beatsPerSample - 1e-6);
                if (ahead >= (double) (to - from)) break;
                at = std::max(at + 1, from + (int) ahead);
                if (at >= to) break;
                p = pos + (double) (at - from) * beatsPerSample;
            }
        }
        pos += (double) (to - from) * beatsPerSample;
        show();
    }

    // The player's own sequence. Never allocates: the steps were given their room when the Player was made.
    void setOwn(const Phrase& p) {
        copyPhrase(own, p);
    }
    const Phrase& ownPhrase() const { return own; }

    // Another pattern takes over here. A step of it that starts at this moment plays; one already under way is left out, not played late.
    void patternChanged() {
        hitsLeft = 0; rampAt = kNever; lastStep = kNoStep; seq = 0;
        const double S = (double) rateBeats((int) params[pRate]), swing = (double) params[pSwing] * 0.5 * S, pe = pos + kSlack;
        long long k = (long long) std::floor(pe / S); if ((k & 1) && pe < (double) k * S + swing) --k;
        const double start = (double) k * S + ((k & 1) ? swing : 0.0);
        if (heldCount > 0 && pos - start > beatsPerSample * 1.5) { lastStep = k; if (gateOff >= kNever) gateOff = pos + 0.5 * S; }
    }
    double position() const { return pos; }
    double beatsEachSample() const { return beatsPerSample; }
    int soundingCount() const { return noteCount; }
    int heldKeys() const { return heldCount; }

    const Phrase* currentPhrase() const {
        const int i = (int) params[pPhrase];
        if (i == kOwnPhrase) return own.steps.empty() ? nullptr : &own;
        return i >= 1 && i <= (int) phraseList.size() && !phraseList[(size_t) (i - 1)].steps.empty() ? &phraseList[(size_t) (i - 1)] : nullptr;
    }

private:
    static constexpr long long kNoStep = -(1LL << 62);
    static constexpr double kNever = 1e300, kSlack = 1e-9; // the slack is a hundred-thousandth of a sample: it absorbs rounding, nothing more
    struct Held { int note; float velocity; };
    struct Sounding { int note, channel; };

    Phrase own = blankPhrase();
    Held held[kHeld] = {};
    Sounding notes[kHeld] = {}, old[kHeld] = {};
    int heldCount = 0, keysDown = 0, noteCount = 0, oldCount = 0, seq = 0, lastChannel = 1;
    PhraseStep current;                                       // the step being struck again, as it was rolled
    int hitsLeft = 0, sentControl = -1, rampFrom = 0, rampTo = 0; bool holdLast = false;
    double hitAt = kNever, hitLength = 0, rampAt = kNever, rampStart = 0, rampLength = 1;
    double rate = 48000, beatsPerSample = 120.0 / 60.0 / 48000.0, pos = 0, now = 0, gateOff = kNever;
    long long lastStep = kNoStep;
    bool hostPlaying = false, wasOn = true;
    uint8_t thru[128] = {};
    Rng rng, dice{0x2545F491u};                               // dice runs on from step to step, so a loop in the song is not the same twice
    static constexpr double kRampSeconds = 0.01;                 // how often a smooth control may move
    const std::vector<Phrase>& phraseList = phrases(); // built here, so the audio thread never has to

    void release(int at, MidiOut& out) { for (int i = 0; i < noteCount; ++i) out.add(at, notes[i].channel, notes[i].note, 64, false); noteCount = 0; }

    void show() {
        uint64_t m[2] = {0, 0};
        for (int i = 0; i < noteCount; ++i) m[notes[i].note >> 6] |= 1ULL << (notes[i].note & 63);
        dispOut[0].store(m[0], std::memory_order_relaxed); dispOut[1].store(m[1], std::memory_order_relaxed);
        uint64_t c = (uint64_t) std::min(heldCount, 8);
        for (int i = 0; i < std::min(heldCount, 8); ++i) c |= (uint64_t) held[i].note << (4 + 7 * i);
        dispChord.store(c, std::memory_order_relaxed);
    }

    void step(long long k, double S, double swing, int at, MidiOut& out) {
        const Phrase* ph = currentPhrase();
        const int len = ph ? (int) ph->steps.size() : std::clamp((int) params[pLen], 1, kSteps);
        const int st = (int) (((k % len) + len) % len);
        PhraseStep now_; const PhraseStep* ps = nullptr; hitsLeft = 0;
        if (ph) {
            now_ = phraseStepAt(*ph, k); ps = &now_;
            if (now_.kind == pkNote && now_.chance < 100 && dice.uni() * 100.0f >= (float) now_.chance) { now_.kind = pkSilent; now_.slide = false; }
        }
        const int rung = ps ? (ps->kind == pkSilent ? 0 : 1) : (int) params[stepParam(st, tNote)];
        const bool accent = ps ? ps->velocity >= 104 : params[stepParam(st, tAccent)] > 0.5f, tie = ps ? ps->kind == pkHold : params[stepParam(st, tTie)] > 0.5f;
        const float gate = params[pGate];
        if (!(tie && noteCount > 0)) {
            const bool legato = gate >= 0.995f || (ps && ps->slide); // the new note starts before the old one ends, which glides on a legato sound
            oldCount = 0;
            if (legato) { oldCount = noteCount; std::copy(notes, notes + noteCount, old); noteCount = 0; }
            else release(at, out);
            if (rung > 0 && !tie) { if (ph) phraseTrigger(*ph, now_, k, at, out); else gridTrigger(rung, accent, at, out); }
            for (int i = 0; i < oldCount; ++i) out.add(at, old[i].channel, old[i].note, 64, false);
            oldCount = 0;
        }
        const double start = (double) k * S + ((k & 1) ? swing : 0.0);
        const int next = (st + 1) % len;
        const bool nextTies = ph ? ph->steps[(size_t) next].kind == pkHold || ph->steps[(size_t) next].slide : params[stepParam(next, tTie)] > 0.5f;
        gateOff = (gate >= 0.995f || nextTies) ? kNever : start + (double) gate * S;
        if (ps && ps->kind == pkNote && ps->repeats > 1) { // the real length of the step, which swing changes
            const double end = (double) (k + 1) * S + (((k + 1) & 1) ? swing : 0.0);
            current = now_; hitLength = (end - start) / ps->repeats; hitsLeft = ps->repeats - 1; holdLast = nextTies; hitAt = start + hitLength; gateOff = hitGate(start);
            while (hitsLeft > 0 && hitAt <= now + kSlack) { --hitsLeft; hitAt += hitLength; } // joined part way through: do not hurry the ones missed
            if (hitsLeft == 0 && holdLast) gateOff = kNever;
        }
        rampAt = kNever;
        if (const int c = ph ? controlAt(*ph, k) : -1; c >= 0) {
            sendControl(c, at, out);
            if (const int to = controlAt(*ph, k + 1); params[pSmooth] > 0.5f && to >= 0 && to != c) { rampFrom = c; rampTo = to; rampStart = start; rampLength = (double) (k + 1) * S + (((k + 1) & 1) ? swing : 0.0) - start; setRamp(S); }
        }
        lastStep = k;
        dispStep.store(st, std::memory_order_relaxed); dispCount.store(k, std::memory_order_relaxed);
    }

    // The next moment a smooth control moves, counted from the start of its step so that block size cannot shift it.
    void setRamp(double S) { const double every = std::max(kRampSeconds * beatsPerSample * rate, S / 32); rampAt = rampStart + every * (std::floor((now + 2 * kSlack - rampStart) / every) + 1); if (rampAt >= rampStart + rampLength - kSlack) rampAt = kNever; }
    double hitGate(double from) const { const double g = (double) params[pGate]; return g >= 0.995 ? kNever : from + g * hitLength; }
    int outChannel() const { const int set = (int) params[pChannel]; return set >= 1 && set <= 16 ? set : lastChannel; }
    void sendControl(int value, int at, MidiOut& out) { if (value == sentControl || !out.roomForOn()) return; sentControl = value; out.e[out.count++] = {at, outChannel(), (int) params[pControl], value, false, true}; }

    // rise: the whole figure climbs one chord tone per bar, then starts again
    int riseLift() const { const int bars = (int) params[pRise]; return bars > 0 ? (int) (((long long) std::floor((now + kSlack) / 4.0) % bars + bars) % bars) : 0; }

    // The highest note the pattern may play over the held keys.
    int top(int octaves = 1) const {
        int lowest = 127, highest = 0;
        for (int i = 0; i < heldCount; ++i) { lowest = std::min(lowest, held[i].note); highest = std::max(highest, held[i].note); }
        const int span = reachSemitones((int) params[pReach]);
        if (span > 0 && octaves > 1) return std::max(highest, lowest + std::max(span, 12 * octaves)); // more octaves were asked for
        return patternTop(lowest, highest, span, 0);
    }

    void phraseTrigger(const Phrase& ph, const PhraseStep& s, long long k, int at, MidiOut& out) {
        int played[kHeld], low[kHeld], n[kHeld];
        float base = 0;
        for (int i = 0; i < heldCount; ++i) { played[i] = low[i] = held[i].note; base += held[i].velocity; }
        std::sort(low, low + heldCount);
        float amount = (float) s.velocity;
        if (ph.humanise > 0) { Rng r; r.s = ((uint32_t) k + 1u) * 2654435761u | 1u; r.next(); r.next(); amount += r.bi() * (float) ph.humanise; } // the same every time the song plays
        const float vel = std::clamp(base / (float) heldCount * 0.78f * amount / 96.0f, 0.01f, 1.0f); // 96 is as loud as a plain grid step
        const int count = phraseNotes(ph, s, low, played, heldCount, (int) params[pKey], riseLift(), n, kHeld, top());
        for (int i = 0; i < count; ++i) sound(n[i], vel, at, out);
    }

    void gridTrigger(int rung, bool accent, int at, MidiOut& out) {
        const int n = heldCount, mode = (int) params[pMode], oct = std::clamp((int) params[pOct], 1, 4), total = n * oct;
        Held sorted[kHeld]; std::copy(held, held + n, sorted);
        std::sort(sorted, sorted + n, [](const Held& a, const Held& b) { return a.note < b.note; });
        float base = 0; for (int i = 0; i < n; ++i) base += held[i].velocity; base /= (float) n;
        const float vel = accent ? std::min(1.0f, base * 1.25f) : base * 0.78f;
        const int lift = riseLift(), limit = top(mode < amChord ? oct : 1);
        auto ladder = [&](const Held* src, int r) { return src[r % n].note + 12 * (r / n); };
        auto play = [&](int note) { sound(std::clamp(foldUnder(note, limit), 0, 127), vel, at, out); };
        switch (mode) {
            case amChord: for (int i = 0; i < n; ++i) play(sorted[i].note); break;
            case amPattern: play(ladder(sorted, rung - 1 + lift)); break;
            case amDown: play(ladder(sorted, total - 1 - (seq % total) + lift)); break;
            case amUpDown: { const int period = std::max(1, 2 * total - 2), p = seq % period; play(ladder(sorted, (p < total ? p : period - p) + lift)); break; }
            case amPlayed: play(ladder(held, (seq % total) + lift)); break;
            case amRandom: play(ladder(sorted, (int) (rng.next() % (uint32_t) total) + lift)); break;
            default: play(ladder(sorted, (seq % total) + lift)); break;
        }
        ++seq;
    }

    void sound(int note, float vel, int at, MidiOut& out) {
        note += 12 * (int) params[pShift];
        while (note > 127) note -= 12;
        while (note < 0) note += 12;
        const int channel = outChannel();
        for (int i = 0; i < noteCount; ++i) if (notes[i].note == note && notes[i].channel == channel) return; // already in this step
        if (noteCount >= kHeld || !out.roomForOn()) return;
        // Still sounding from the step before: it ends first, so the note is struck again and not left hanging.
        for (int i = 0; i < oldCount; ++i) if (old[i].note == note && old[i].channel == channel) { out.add(at, channel, note, 64, false); old[i] = old[--oldCount]; break; }
        notes[noteCount++] = {note, channel};
        out.add(at, channel, note, std::clamp((int) std::lround(vel * 127.0f), 1, 127), true);
    }
};

} // namespace minim
