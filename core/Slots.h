// MIT License - Copyright (c) fintonlabs.com
// Eight patterns side by side, changed by a key on the beat or the bar. The audio thread keeps its own copy of each, so a change lands on its
// sample without waiting for the window. The window and the host's parameters catch up afterwards: see followSlots() in the processor.
#pragma once
#include "Arp.h"
#include "Patterns.h"

namespace minim {

constexpr int kSlots = 8;
// A slot holds what choosing a pattern can change, and which sequence plays. Key, range, latch and the output belong to the player.
inline bool inSlot(int id) { static const NamedPattern grid{}; return id == pPhrase || grid.sets(id); }

struct SlotCopy { bool filled = false; float v[kNumParams] = {}; Phrase own = blankPhrase(); SlotCopy() { own.steps.reserve(kMaxPhraseSteps); } };

class Slots {
public:
    // Written here, read by the window.
    std::atomic<uint32_t> switched{0};       // counts every change, with the slot now playing in the low three bits
    std::atomic<int> dispPending{-1};        // chosen, and waiting for its moment
    std::atomic<uint32_t> taken{0};          // written by the window's side: the change the parameters have caught up with

    SlotCopy copy[kSlots];                   // audio thread only

    int active() const { return now; }
    bool ahead() const { return over; }      // playing a slot the parameters do not show yet

    // Before Player::beginBlock. bar: beats in a bar, and where the last one began.
    void beginBlock(Player& p, const float* raw, double barLength, double barStart) {
        if (over && taken.load(std::memory_order_acquire) == switched.load(std::memory_order_relaxed)) over = false;
        for (int i = 0; i < kNumParams; ++i) p.params[i] = over && inSlot(i) ? copy[now].v[i] : raw[i];
        bar = barLength > 0 ? barLength : 4.0; origin = barStart;
    }
    // The window's side has already put this slot's settings in the parameters.
    void adopt(int slot) { now = slot; setPending(-1); over = false; publish(); }
    void request(int slot) { if (slot == now) setPending(-1); else if (copy[slot].filled) setPending(slot); } // an empty one plays on

    // True when the key belongs to the slots and must go no further. A key pressed before they were switched on still ends as a note.
    bool key(const Player& p, int note, bool down) {
        const int base = slotKeyBase((int) p.params[pSlotKeys]);
        if (down) { if (base < 0 || note < base || note >= base + kSlots) return false; keys[note >> 6] |= 1ULL << (note & 63); request(note - base); return true; }
        const uint64_t bit = 1ULL << (note & 63); if (!(keys[note >> 6] & bit)) return false;
        keys[note >> 6] &= ~bit; return true;
    }

    void run(Player& p, int from, int to, MidiOut& out) {
        while (pending >= 0) {
            const double wait = samplesUntil(p); if (wait >= (double) (to - from)) break;
            const int at = from + (int) wait; p.run(from, at, out); from = at; change(p);
        }
        p.run(from, to, out);
    }

private:
    int now = 0, pending = -1; bool over = false; double bar = 4, origin = 0; uint64_t keys[2] = {};

    void setPending(int s) { pending = s; dispPending.store(s, std::memory_order_relaxed); }
    void publish() { switched.store((((switched.load(std::memory_order_relaxed) >> 3) + 1) << 3) | (uint32_t) now, std::memory_order_release); }
    double samplesUntil(const Player& p) const {
        const int when = (int) p.params[pSlotWhen];
        if (p.heldKeys() == 0 || when == swNow || p.params[pOn] < 0.5f) return 0; // nothing is playing to be interrupted
        const double length = when == swBeat ? 1.0 : when == swBar ? bar : 4 * bar, start = when == swBar ? origin : 0.0, each = p.beatsEachSample();
        const double next = start + std::ceil((p.position() - start - 1.5 * each) / length) * length; // a key written exactly on the line may arrive a sample late
        return std::max(0.0, std::ceil((next - p.position()) / each - 1e-6));
    }
    void change(Player& p) {
        SlotCopy& old = copy[now]; for (int i = 0; i < kNumParams; ++i) old.v[i] = p.params[i];
        copyPhrase(old.own, p.ownPhrase()); old.filled = true; // what was changed in it stays in it
        now = pending; for (int i = 0; i < kNumParams; ++i) if (inSlot(i)) p.params[i] = copy[now].v[i];
        p.setOwn(copy[now].own); over = true; setPending(-1); publish(); p.patternChanged();
    }
};

} // namespace minim
