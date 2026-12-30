// MIT License - Copyright (c) fintonlabs.com
#include "StepEditor.h"
#include "Style.h"
using namespace juce;
using namespace minim;
using namespace look;

StepEditor::StepEditor(MinimProcessor& p) : proc(p) { setTitle("Step editor"); setWantsKeyboardFocus(true); }

StepEditor::Held StepEditor::chord() const {
    Held c {}; const uint64_t v = proc.player.dispChord.load(std::memory_order_relaxed); c.count = (int) (v & 15u); c.held = c.count > 0;
    for (int i = 0; i < c.count; ++i) c.played[i] = c.low[i] = (int) ((v >> (4 + 7 * i)) & 127u);
    if (!c.held) { const int a[] = { 57, 60, 64 }; c.count = 3; for (int i = 0; i < 3; ++i) c.played[i] = c.low[i] = a[i]; } // A minor until a chord is held
    std::sort(c.low, c.low + c.count);
    return c;
}

// What a step sends for the chord held now, by the player's own rule.
int StepEditor::notesOf(const Phrase& ph, const PhraseStep& s, const Held& c, int* out, bool* lowered) const {
    const int limit = patternTop(c.low[0], c.low[c.count - 1], reachSemitones((int) proc.value(pReach)), 0);
    const int n = phraseNotes(ph, s, c.low, c.played, c.count, (int) proc.value(pKey), 0, out, 32, limit);
    if (lowered) { int free[32]; const int m = phraseNotes(ph, s, c.low, c.played, c.count, (int) proc.value(pKey), 0, free, 32); *lowered = m != n || !std::equal(free, free + m, out); }
    for (int i = 0; i < n; ++i) { out[i] += 12 * (int) proc.value(pShift); while (out[i] > 127) out[i] -= 12; while (out[i] < 0) out[i] += 12; }
    return n;
}

void StepEditor::tick() {
    const auto ph = proc.phrase(); if (ph == nullptr) return;
    uint32_t h = 2166136261u; auto mix = [&h](uint32_t v) { h = (h ^ v) * 16777619u; };
    for (int id : { pOn, pRate, pKey, pReach, pShift }) mix((uint32_t) (int) proc.value(id));
    const uint64_t c = proc.player.dispChord.load(std::memory_order_relaxed); mix((uint32_t) c); mix((uint32_t) (c >> 32));
    const int step = proc.player.dispStep.load(std::memory_order_relaxed); const long long at = proc.player.dispCount.load(std::memory_order_relaxed); mix((uint32_t) (int) proc.value(pControl));
    if (ph != shown) {
        const bool elsewhere = ph != wrote; shown = ph; cursor = jmin(cursor, count() - 1);
        if (elsewhere) { base = nullptr; fitOctaves(); } // loaded, undone or copied in: bring its notes into view
        repaint();
    }
    if (h != hash || step != shownStep || at != shownCount) { hash = h; shownStep = step; shownCount = at; repaint(); }
}

void StepEditor::fitOctaves() {
    const auto ph = proc.phrase(); if (ph == nullptr) return;
    int lo = 6, hi = -1; for (const auto& s : ph->steps) if (s.kind == pkNote) for (int o = 0; o < kOctaveRows; ++o) if (s.octaves & (1 << o)) { lo = jmin(lo, o); hi = jmax(hi, o); }
    if (hi < 0) lowest = 1; else if (lo < lowest) lowest = jmin(lo, kOctaveRows - kShown); else if (hi >= lowest + kShown) lowest = hi - kShown + 1;
    cursorRow = jlimit(lowest * kKeyRows, (lowest + kShown) * kKeyRows - 1, cursorRow == 0 ? 2 * kKeyRows : cursorRow);
}

void StepEditor::scroll(int octaves) {
    const int now = jlimit(0, kOctaveRows - kShown, lowest + octaves); if (now == lowest) return;
    lowest = now; cursorRow = jlimit(lowest * kKeyRows, (lowest + kShown) * kKeyRows - 1, cursorRow); repaint();
}

// The first change of a gesture is what Undo goes back past.
void StepEditor::apply(Phrase&& ph) {
    tidyHolds(ph);
    if (const auto now = proc.phrase(); now && samePhrase(*now, ph)) return;
    proc.setOwn(ph, !moved); moved = true; wrote = proc.phrase(); tick();
}

Point<int> StepEditor::cellAt(int t, int key, int octave) const { return { roundToInt((float) kGutter + colW() * ((float) t + 0.5f)), roundToInt(rowY((octave - lowest) * kKeyRows + key) + rowH() * 0.5f) }; }
Point<int> StepEditor::laneAt(int t, int l, float up) const { return { roundToInt((float) kGutter + colW() * ((float) t + 0.5f)), laneY(l) + roundToInt((1.0f - up) * (float) laneH(l)) }; }

void StepEditor::setLength(int l, int length) {
    const auto now = proc.phrase(); if (now == nullptr || !proc.ownActive() || model(l) < 0) return;
    Phrase ph = *(part >= kLengthDrag && base != nullptr ? base : now); setLaneLength(ph, model(l), length); lane = l; apply(std::move(ph)); // from where the drag began, so going back up loses nothing
}

void StepEditor::mouseDown(const MouseEvent& e) {
    base = proc.phrase(); moved = pulled = false; part = -1;
    if (base == nullptr) return;
    int l = kHoldLane; for (int i = 1; i < kLanes; ++i) if (e.y >= laneY(i)) l = i;
    if (e.x < kGutter) { // the two arrows beside the rows, and the length of each lane
        if (e.x < 24 && e.y >= kTop && e.y < lanesTop() - 4) { if (e.y < kTop + 28) scroll(1); else if (e.y > lanesTop() - 36) scroll(-1); }
        else if (e.x > kGutter - 40 && e.y >= laneY(kLoud) && (l != kControl || base->control)) { part = kLengthDrag + l; from = laneLength(*base, model(l)); lane = l; }
        repaint(); return;
    }
    cursor = lastStep = stepAt(e.x); const int t = cursor % noteCount(); const auto& s = base->steps[(size_t) t];
    if (e.y < lanesTop() - 4) { part = kLanes; const int row = jlimit(0, kRows - 1, (int) ((float) (lanesTop() - 8 - e.y) / rowH())) + lowest * kKeyRows; cursorRow = row; setting = !cellOn(s, row % kKeyRows, row / kKeyRows); }
    else {
        part = l; if (model(l) >= 0) { lane = l; from = laneValue(*base, model(l), cursor); }
        setting = part == kHoldLane ? s.kind != pkHold : part == kSlide ? !s.slide : part == kChord ? !(s.kind == pkNote && s.chord) : true;
    }
    mouseDrag(e); repaint();
}

void StepEditor::mouseDrag(const MouseEvent& e) {
    if (part < 0 || base == nullptr) return;
    const auto now = proc.phrase(); if (now == nullptr || !proc.ownActive() || now->steps.size() != base->steps.size()) { base = nullptr; return; } // something else was loaded meanwhile
    const int up = -e.getDistanceFromDragStartY(); pulled = pulled || std::abs(up) >= 4;
    if (part >= kLengthDrag) { if (pulled) setLength(part - kLengthDrag, jlimit(1, kMaxPhraseSteps, from + roundToInt((float) up / 6.0f))); return; }
    const bool turn = part == kMove || part == kChance || part == kRepeat; if (turn && !pulled) return; // these are pulled up and down, one step at a time
    Phrase ph = *now; const int to = turn ? cursor : stepAt(e.x), notes = (int) ph.steps.size(), low = part < kLanes ? laneY(part) + laneH(part) : 0;
    // A quick drag skips columns, so every step between the last one and this one gets it too. Past its own length a lane shows itself again.
    for (int c = lastStep;; c += to > c ? 1 : -1) {
        const int t = c % notes; auto& s = ph.steps[(size_t) t];
        switch (part) {
            case kLanes: {
                const int row = jlimit(0, kRows - 1, (int) ((float) (lanesTop() - 8 - e.y) / rowH())) + lowest * kKeyRows;
                if (setting) s = base->steps[(size_t) t]; // moving up or down in a step moves the note being drawn
                setCell(s, row % kKeyRows, row / kKeyRows, setting); cursorRow = row; break;
            }
            case kHoldLane: setHold(ph, t, setting); break;
            case kSlide: if (s.kind == pkNote) s.slide = setting; break;
            case kChord: if (setting || s.kind == pkNote) setChord(s, setting, chord().count); break;
            case kLoud: setLaneValue(ph, lnLoud, c, roundToInt((float) (low - 2 - e.y) / (float) (kLoudH - 4) * (float) kMaxLoud)); break;
            case kControl: setLaneValue(ph, lnControl, c, jlimit(0, 127, roundToInt((float) (low - 2 - e.y) / (float) (kControlH - 4) * 127.0f))); break;
            case kMove: setLaneValue(ph, lnMove, c, jlimit(-24, 24, from + roundToInt((float) up / 6.0f))); break;
            case kChance: setLaneValue(ph, lnChance, c, jmax(5, 5 * roundToInt((float) (from + up) / 5.0f))); break;
            case kRepeat: setLaneValue(ph, lnRepeat, c, from + roundToInt((float) up / 10.0f)); break;
            default: break;
        }
        if (c == to) break;
    }
    lastStep = cursor = to;
    apply(std::move(ph));
}

// A plain click steps Chance and Repeats through the values people use most, and on a length opens the list.
void StepEditor::mouseUp(const MouseEvent& e) {
    const int was = part; const bool click = !pulled && base != nullptr && e.getNumberOfClicks() < 2; part = -1; base = nullptr;
    const auto now = proc.phrase(); if (!click || now == nullptr || !proc.ownActive()) return;
    if (was == kChance || was == kRepeat) {
        Phrase ph = *now; const int v = laneValue(ph, model(was), cursor);
        setLaneValue(ph, model(was), cursor, was == kChance ? (v > 75 ? 75 : v > 50 ? 50 : v > 25 ? 25 : 100) : v >= 4 ? 1 : v + 1); moved = false; apply(std::move(ph));
    } else if (was >= kLengthDrag) {
        const int l = was - kLengthDrag, set = now->lanes[model(l)].length; PopupMenu m; m.setLookAndFeel(&getLookAndFeel());
        m.addItem("As long as the notes", true, set == 0, [safe = SafePointer<StepEditor>(this), l] { if (safe) { safe->moved = false; safe->setLength(l, 0); } }); m.addSeparator();
        for (int n = 1; n <= kMaxPhraseSteps; n += n < 16 ? 1 : n < 32 ? 4 : 16) m.addItem(String(n) + (n == 1 ? " step" : " steps"), true, set == n, [safe = SafePointer<StepEditor>(this), l, n] { if (safe) { safe->moved = false; safe->setLength(l, n); } });
        if (isShowing()) m.showMenuAsync(PopupMenu::Options().withTargetScreenArea(localAreaToGlobal(Rectangle<int>(kGutter - 40, laneY(l), 34, laneH(l)))));
    }
}

void StepEditor::mouseDoubleClick(const MouseEvent& e) {
    const auto now = proc.phrase(); if (now == nullptr || e.x < kGutter || e.y < laneY(kMove)) return;
    int l = kMove; for (int i = kChance; i < kLanes; ++i) if (e.y >= laneY(i)) l = i;
    Phrase ph = *now; setLaneValue(ph, model(l), stepAt(e.x), laneRange(model(l)).def); moved = false; apply(std::move(ph));
}

void StepEditor::mouseWheelMove(const MouseEvent&, const MouseWheelDetails& w) {
    wheel += w.isReversed ? -w.deltaY : w.deltaY;
    if (std::abs(wheel) > 0.25f) { scroll(wheel > 0 ? 1 : -1); wheel = 0; }
}

bool StepEditor::keyPressed(const KeyPress& k) {
    const auto now = proc.phrase(); if (now == nullptr || !proc.ownActive()) return false;
    const int n = count(); cursor = jlimit(0, n - 1, cursor);
    if (k == KeyPress('z', ModifierKeys::commandModifier, 0)) { proc.undo(); return true; }
    if (k.getModifiers().isCommandDown() || k.getModifiers().isAltDown()) return false; // the host's own
    Phrase ph = *now; auto& s = ph.steps[(size_t) (cursor % noteCount())]; const auto c = CharacterFunctions::toLowerCase(k.getTextCharacter()); const int key = cursorRow % kKeyRows, octave = cursorRow / kKeyRows;
    moved = false; base = nullptr;
    if (k == KeyPress::leftKey) cursor = (cursor + n - 1) % n;
    else if (k == KeyPress::rightKey) cursor = (cursor + 1) % n;
    else if (k == KeyPress::upKey || k == KeyPress::downKey) { cursorRow = jlimit(0, kOctaveRows * kKeyRows - 1, cursorRow + (k == KeyPress::upKey ? 1 : -1)); lowest = jlimit(jmax(0, cursorRow / kKeyRows - kShown + 1), jmin(kOctaveRows - kShown, cursorRow / kKeyRows), lowest); }
    else if (k == KeyPress::returnKey) { setCell(s, key, octave, !cellOn(s, key, octave)); apply(std::move(ph)); }
    else if (k == KeyPress::backspaceKey || k == KeyPress::deleteKey) { s = PhraseStep(); apply(std::move(ph)); }
    else if (c == 'h') { setHold(ph, cursor % noteCount(), s.kind != pkHold); apply(std::move(ph)); }
    else if (c == 's') { if (s.kind == pkNote) s.slide = !s.slide; apply(std::move(ph)); }
    else if (c == 'c') { setChord(s, !(s.kind == pkNote && s.chord), chord().count); apply(std::move(ph)); }
    else if (c == '+' || c == '=' || c == '-') { setLaneValue(ph, lnLoud, cursor, laneValue(ph, lnLoud, cursor) + (c == '-' ? -8 : 8)); apply(std::move(ph)); }
    else if (c == '[' || c == ']') { setLaneValue(ph, lnMove, cursor, jlimit(-24, 24, laneValue(ph, lnMove, cursor) + (c == '[' ? -1 : 1))); apply(std::move(ph)); }
    else if (c == 'p') { const int v = laneValue(ph, lnChance, cursor); setLaneValue(ph, lnChance, cursor, v > 75 ? 75 : v > 50 ? 50 : v > 25 ? 25 : 100); apply(std::move(ph)); }
    else if (c == 'r') { const int v = laneValue(ph, lnRepeat, cursor); setLaneValue(ph, lnRepeat, cursor, v >= kMaxRepeats ? 1 : v + 1); apply(std::move(ph)); }
    else if (c == '<' || c == '>') { const int v = laneValue(ph, lnControl, cursor); setLaneValue(ph, lnControl, cursor, v < 0 ? 64 : v + (c == '<' ? -8 : 8)); apply(std::move(ph)); }
    else if (c == 'l') lane = lane >= kControl ? kLoud : lane + 1;
    else if (c == ',' || c == '.') setLength(lane, jlimit(1, kMaxPhraseSteps, laneLength(ph, model(lane)) + (c == ',' ? -1 : 1)));
    else if (c == '/') setLength(lane, 0);
    else return false;
    repaint(); return true;
}

String StepEditor::status() const {
    const auto ph = proc.phrase(); if (ph == nullptr) return {};
    if (phraseEmpty(*ph)) return "Click a row to add a note. Drag across to draw several.";
    const int t = jlimit(0, count() - 1, cursor); const auto s = phraseStepAt(*ph, t); const int sent = controlAt(*ph, t); const String at = "Step " + String(t + 1) + ": ", control = sent >= 0 ? ", control " + String((int) proc.value(pControl)) + " at " + String(sent) : String();
    if (s.kind == pkSilent) return at + "rest" + control;
    if (s.kind == pkHold) return at + "holds the note before" + control;
    int n[32]; bool lowered = false; const int c = notesOf(*ph, s, chord(), n, &lowered); StringArray names; std::sort(n, n + c); for (int i = 0; i < c; ++i) names.add(noteName(n[i]));
    return at + names.joinIntoString(" ") + ", loudness " + String(roundToInt((float) s.velocity / 96.0f * 100.0f)) + "%" + (s.shift != 0 ? ", moved " + String(s.shift > 0 ? "+" : "") + String(s.shift) : String()) + (s.slide ? ", slides in" : "") + (s.chance < 100 ? ", plays " + String((int) s.chance) + "% of the time" : String()) + (s.repeats > 1 ? ", struck " + String((int) s.repeats) + " times" : String()) + control + (lowered ? ", brought down by Range" : "");
}

void StepEditor::paint(Graphics& g) {
    const auto ph = proc.phrase(); if (ph == nullptr) return;
    const bool on = proc.value(pOn) > 0.5f; const float dim = on ? 1.0f : 0.45f, w = colW(), rh = rowH(); const int n = count(), notes = (int) ph->steps.size(), perBeat = jmax(2, roundToInt(1.0f / rateBeats((int) proc.value(pRate)))), bottom = getHeight();
    const Held c = chord(); const auto x = [&](int t) { return (float) kGutter + w * (float) t; };
    for (int t = 0; t < n; ++t) {
        const bool beat = t % perBeat == 0;
        if (beat) { g.setColour(kBeat); g.fillRect(x(t), (float) kTop, w - 1.0f, (float) (bottom - kTop)); }
        if ((beat && w * (float) perBeat > 18.0f) || w > 22.0f) { g.setFont(font(12, beat)); g.setColour((beat ? kText : kSoft).withAlpha(dim)); g.drawText(String(t + 1), Rectangle<float>(x(t) + (w - 24.0f) * 0.5f, 5.0f, 24.0f, 14.0f), Justification::centred, false); }
    }
    if (on && shownStep >= 0) { // the notes and each lane have a playing step of their own
        const auto lit = [&](int t, int y, int h) { g.setColour(kRaised); g.fillRect(x(t), (float) y, w - 1.0f, (float) h); };
        lit(shownStep, kTop, laneY(kLoud) - 4 - kTop); g.setColour(kPlay); g.fillRect(x(shownStep), 0.0f, jmax(2.0f, w - 1.0f), 3.0f);
        for (int l = kLoud; l < kLanes; ++l) { const int len = laneLength(*ph, model(l)); lit((int) (((shownCount % len) + len) % len), laneY(l), laneH(l)); }
    }
    // the rows, named by the note each one sends
    g.setFont(font(12));
    for (int row = 0; row < kRows; ++row) {
        const int key = row % kKeyRows, octave = lowest + row / kKeyRows; const float y = rowY(row);
        g.setColour(kLine.withAlpha((key == 0 ? 1.0f : 0.35f) * dim)); g.fillRect((float) (key == 0 ? 28 : kGutter), y + rh - 1.0f, (float) (getWidth() - (key == 0 ? 28 : kGutter)), 1.0f);
        PhraseStep s; s.kind = pkNote; s.keys = (uint8_t) (1 << key); s.octaves = (uint8_t) (1 << octave); int note[32]; bool lowered = false;
        g.setColour(kSoft.withAlpha(dim)); g.drawText(String(key + 1), Rectangle<float>(28.0f, y, 14.0f, rh), Justification::centred, false);
        if (notesOf(*ph, s, c, note, &lowered) > 0) { g.setColour((lowered ? kSoft.withMultipliedAlpha(0.55f) : c.held ? kHold : kSoft).withMultipliedAlpha(dim)); // faint: Range brings this row down an octave or more
            g.drawText(noteName(note[0]), Rectangle<float>(44.0f, y, (float) kGutter - 52.0f, rh), Justification::centredRight, false); }
    }
    auto arrow = [&](float y, float d, bool can) { Path p; p.startNewSubPath(6, y + 3 * d); p.lineTo(12, y - 3 * d); p.lineTo(18, y + 3 * d); g.setColour((can ? kText : kLine).withAlpha(dim)); g.strokePath(p, PathStrokeType(1.6f, PathStrokeType::curved, PathStrokeType::rounded)); };
    arrow((float) kTop + 12.0f, 1.0f, lowest < kOctaveRows - kShown); arrow((float) lanesTop() - 20.0f, -1.0f, lowest > 0);
    static const char* laneNames[] = { "Hold", "Slide", "Chord", "Loudness", "Move", "Chance", "Repeats", "Control" };
    for (int l = 0; l < kLanes; ++l) {
        g.setColour(kSoft.withAlpha(dim)); g.drawText(laneNames[l], 0, laneY(l), kGutter - 44, laneH(l), Justification::centredRight, false);
        if (model(l) < 0) continue;
        const bool ownLength = ph->lanes[model(l)].length > 0, can = l != kControl || ph->control; // its length, as a small button
        const Rectangle<float> r((float) kGutter - 38.0f, (float) laneY(l) + (float) laneH(l) * 0.5f - 7.5f, 30.0f, 15.0f);
        g.setColour((ownLength ? kText : kLine).withAlpha(dim * (can ? 1.0f : 0.4f))); g.drawRoundedRectangle(r, 3.0f, 1.0f);
        g.setColour((ownLength ? kText : kSoft).withAlpha(dim * (can ? 1.0f : 0.4f))); g.drawText(String(laneLength(*ph, model(l))), r, Justification::centred, false);
        if (hasKeyboardFocus(false) && l == lane) { g.setColour(kText); g.drawRoundedRectangle(r.expanded(2.0f), 4.0f, 1.5f); }
    }
    g.setColour(kLine.withAlpha(dim)); for (int l : { kLoud, kControl }) g.fillRect((float) kGutter, (float) (laneY(l) + laneH(l)) - 1.0f, (float) (getWidth() - kGutter), 1.0f);

    const PhraseStep* sounding = nullptr; int loud = 96;
    for (int i = notes - 1; i >= 0 && ph->steps[0].kind == pkHold; --i) if (ph->steps[(size_t) i].kind != pkHold) { sounding = &ph->steps[(size_t) i]; loud = sounding->velocity; break; } // held over from the end of the loop
    for (int t = 0; t < n; ++t) {
        const auto& s = ph->steps[(size_t) (t % notes)]; const bool isNote = s.kind == pkNote, hold = s.kind == pkHold; if (!hold) { sounding = &s; loud = phraseStepAt(*ph, t).velocity; }
        const float again = t < notes ? 1.0f : 0.35f; // past its length, a sequence or a lane shows itself again, faintly
        if (sounding != nullptr && sounding->kind == pkNote) {
            const auto& from_ = *sounding; const float a = again * dim * jmap((float) jlimit(20, 154, loud), 20.0f, 154.0f, 0.35f, 1.0f) * (hold ? 0.5f : 1.0f);
            for (int o = 0; o < kOctaveRows; ++o) for (int k = 0; k < kKeyRows; ++k) {
                if (!cellOn(from_, k, o)) continue;
                const int row = (o - lowest) * kKeyRows + k; g.setColour(kPlay.withAlpha(a));
                if (row < 0 || row >= kRows) { g.fillRect(x(t) + 1.0f, row < 0 ? (float) lanesTop() - 8.0f : (float) kTop - 3.0f, w - 3.0f, 2.0f); continue; } // out of view that way
                if (from_.chord && !hold) { if (k == 0) { const float top = rowY(jmin(kRows - 1, row + kKeyRows - 1)); g.fillRect(x(t) + 1.0f, top + 1.0f, jmax(2.0f, w - 3.0f), rowY(row) + rh - 2.0f - top - 1.0f); } continue; } // one block for the octave
                const Rectangle<float> r = hold ? Rectangle<float>(x(t) - 2.0f, rowY(row) + 3.0f, w, rh - 7.0f) : Rectangle<float>(x(t) + 1.0f, rowY(row) + 1.0f, jmax(2.0f, w - 3.0f), rh - 3.0f);
                g.fillRect(r);
                if (from_.fixedRoot && !hold && w > 14.0f) { g.setColour(kText.withAlpha(dim)); g.drawText("R", r, Justification::centred, false); }
            }
        }
        // the lanes
        auto box = [&](int l, bool set, bool can) {
            const float side = jmin(11.0f, w - 3.0f); const Rectangle<float> r(x(t) + (w - 1.0f - side) * 0.5f, (float) laneY(l) + ((float) kLaneH - side) * 0.5f, side, side);
            g.setColour((set ? kText : kLine).withAlpha(again * dim * (set || can ? 1.0f : 0.4f))); if (set) g.fillRoundedRectangle(r, 2.0f); else g.drawRoundedRectangle(r, 2.0f, 1.0f);
        };
        box(kHoldLane, hold, ph->steps[(size_t) ((t + notes - 1) % notes)].kind != pkSilent && notes > 1); box(kSlide, isNote && s.slide, isNote); box(kChord, isNote && s.chord, true);
        for (int l : { kLoud, kControl }) if (laneHas(*ph, model(l), t)) if (const int v = laneValue(*ph, model(l), t); v >= 0) {
            const float h = jmax(1.0f, (float) (laneH(l) - 4) * (float) v / (l == kLoud ? (float) kMaxLoud : 127.0f));
            g.setColour((l == kLoud ? kIvory : kPlay).withAlpha(0.85f * dim * (t < laneLength(*ph, model(l)) ? 1.0f : 0.35f))); g.fillRect(x(t) + 2.0f, (float) (laneY(l) + laneH(l)) - 1.0f - h, jmax(2.0f, w - 5.0f), h);
        }
        for (int l : { kMove, kChance, kRepeat }) {
            const Rectangle<float> m(x(t), (float) laneY(l), w - 1.0f, (float) kLaneH); const bool has = laneHas(*ph, model(l), t); const int v = laneValue(*ph, model(l), t); const float a = dim * (t < laneLength(*ph, model(l)) ? 1.0f : 0.35f);
            if (!has || v == laneRange(model(l)).def) { g.setColour(kLine.withAlpha(a * (has ? 1.0f : 0.4f))); g.fillRect(m.getCentreX() - 2.0f, m.getCentreY(), 4.0f, 1.0f); }
            else if (w > 23.0f) { g.setFont(font(12)); g.setColour(kText.withAlpha(a)); g.drawText(l == kMove && v > 0 ? "+" + String(v) : String(v), m, Justification::centred, false); }
            else { // too narrow for a number: the foot of the window says it
                g.setColour(kText.withAlpha(a)); const float wide = jmax(2.0f, w - 5.0f);
                if (l == kMove) { const float h = jmax(1.5f, (float) std::abs(v) / 24.0f * 8.0f); g.fillRect(m.getX() + 2.0f, v > 0 ? m.getCentreY() - h : m.getCentreY(), wide, h); }
                else { const float h = jmax(2.0f, (float) v / (l == kChance ? 100.0f : (float) kMaxRepeats) * 14.0f); g.fillRect(m.getX() + 2.0f, m.getBottom() - 1.0f - h, wide, h); }
            }
        }
    }
    if (hasKeyboardFocus(false)) {
        g.setColour(kText); g.drawRect(Rectangle<float>(x(cursor), (float) kTop, w - 1.0f, (float) (bottom - kTop)), 1.0f);
        const int row = cursorRow - lowest * kKeyRows; if (row >= 0 && row < kRows) g.drawRect(Rectangle<float>(x(cursor), rowY(row), w - 1.0f, rh - 1.0f), 1.5f);
    }
}
