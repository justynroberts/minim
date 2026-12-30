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

int StepEditor::moveSpan(const Phrase& ph) { for (int i = 0; i < laneLength(ph, lnMove); ++i) if (std::abs(laneValue(ph, lnMove, i)) > 12) return 24; return 12; }

int StepEditor::valueAt(int l, int y) const {
    const float up = (float) (barsY() + kBarsH - 2 - y) / (float) (kBarsH - 4);
    switch (l) {
        case kMove: return jlimit(-24, 24, roundToInt((up - 0.5f) * 2.0f * (float) moveSpan(base != nullptr ? *base : *proc.phrase()))); // drag on past the edge for more than an octave
        case kChance: return jlimit(5, 100, 5 * roundToInt(up * 20.0f));
        case kRepeat: return jlimit(1, kMaxRepeats, (int) std::ceil(up * (float) kMaxRepeats));
        case kControl: return jlimit(0, 127, roundToInt(up * 127.0f));
        default: return jlimit(1, kMaxLoud, roundToInt(up * (float) kMaxLoud));
    }
}

void StepEditor::mouseDown(const MouseEvent& e) {
    base = proc.phrase(); moved = pulled = false; part = -1;
    if (base == nullptr) return;
    if (e.y >= preview(kLoud).getY() - 3 && e.y < barsY() - 3) { for (int i = kLoud; i < kLanes; ++i) if (e.x < preview(i).getRight() + 3) { lane = i; break; } repaint(); return; }
    const int l = e.y >= barsY() - 3 ? lane : jlimit(0, (int) kChord, (e.y - lanesTop()) / kLaneH);
    if (e.x < kGutter) { // the two arrows beside the rows, and the length of the open lane
        if (e.x < 24 && e.y >= kTop && e.y < lanesTop() - 4) { if (e.y < kTop + 28) scroll(1); else if (e.y > lanesTop() - 36) scroll(-1); }
        else if (lengthButton().contains(e.getPosition()) && (l != kControl || base->control)) { part = kLengthDrag + l; from = laneLength(*base, model(l)); }
        repaint(); return;
    }
    if (e.y > barsY() + kBarsH) return; // the numbers are only for reading
    cursor = lastStep = stepAt(e.x); const int t = cursor % noteCount(); const auto& s = base->steps[(size_t) t];
    if (e.y < lanesTop() - 4) { part = kLanes; const int row = jlimit(0, kRows - 1, (int) ((float) (lanesTop() - 8 - e.y) / rowH())) + lowest * kKeyRows; cursorRow = row; setting = !cellOn(s, row % kKeyRows, row / kKeyRows); }
    else {
        part = l;
        setting = part == kHoldLane ? s.kind != pkHold : part == kSlide ? !s.slide : part == kChord ? !(s.kind == pkNote && s.chord) : true;
    }
    mouseDrag(e); repaint();
}

void StepEditor::mouseDrag(const MouseEvent& e) {
    if (part < 0 || base == nullptr) return;
    const auto now = proc.phrase(); if (now == nullptr || !proc.ownActive() || now->steps.size() != base->steps.size()) { base = nullptr; return; } // something else was loaded meanwhile
    const int up = -e.getDistanceFromDragStartY(); pulled = pulled || std::abs(up) >= 4;
    if (part >= kLengthDrag) { if (pulled) setLength(part - kLengthDrag, jlimit(1, kMaxPhraseSteps, from + roundToInt((float) up / 6.0f))); return; }
    Phrase ph = *now; const int to = stepAt(e.x), notes = (int) ph.steps.size();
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
            default: setLaneValue(ph, model(part), c, valueAt(part, e.y)); break;
        }
        if (c == to) break;
    }
    lastStep = cursor = to;
    apply(std::move(ph));
}

// A plain click on the length opens the list.
void StepEditor::mouseUp(const MouseEvent& e) {
    const int was = part; const bool click = !pulled && base != nullptr && e.getNumberOfClicks() < 2; part = -1; base = nullptr;
    const auto now = proc.phrase(); if (!click || now == nullptr || !proc.ownActive()) return;
    if (was >= kLengthDrag) {
        const int l = was - kLengthDrag, set = now->lanes[model(l)].length; PopupMenu m; m.setLookAndFeel(&getLookAndFeel());
        m.addItem("As long as the notes", true, set == 0, [safe = SafePointer<StepEditor>(this), l] { if (safe) { safe->moved = false; safe->setLength(l, 0); } }); m.addSeparator();
        for (int n = 1; n <= kMaxPhraseSteps; n += n < 16 ? 1 : n < 32 ? 4 : 16) m.addItem(String(n) + (n == 1 ? " step" : " steps"), true, set == n, [safe = SafePointer<StepEditor>(this), l, n] { if (safe) { safe->moved = false; safe->setLength(l, n); } });
        if (isShowing()) m.showMenuAsync(PopupMenu::Options().withTargetScreenArea(localAreaToGlobal(lengthButton())));
    }
}

void StepEditor::mouseDoubleClick(const MouseEvent& e) {
    const auto now = proc.phrase(); if (now == nullptr || e.x < kGutter || e.y < barsY() - 3) return;
    Phrase ph = *now; setLaneValue(ph, model(lane), stepAt(e.x), laneRange(model(lane)).def); moved = false; apply(std::move(ph));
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
    else if (c == '+' || c == '=' || c == '-') { lane = kLoud; setLaneValue(ph, lnLoud, cursor, laneValue(ph, lnLoud, cursor) + (c == '-' ? -8 : 8)); apply(std::move(ph)); }
    else if (c == '[' || c == ']') { lane = kMove; setLaneValue(ph, lnMove, cursor, jlimit(-24, 24, laneValue(ph, lnMove, cursor) + (c == '[' ? -1 : 1))); apply(std::move(ph)); }
    else if (c == 'p') { lane = kChance; const int v = laneValue(ph, lnChance, cursor); setLaneValue(ph, lnChance, cursor, v > 75 ? 75 : v > 50 ? 50 : v > 25 ? 25 : 100); apply(std::move(ph)); }
    else if (c == 'r') { lane = kRepeat; const int v = laneValue(ph, lnRepeat, cursor); setLaneValue(ph, lnRepeat, cursor, v >= kMaxRepeats ? 1 : v + 1); apply(std::move(ph)); }
    else if (c == '<' || c == '>') { lane = kControl; const int v = laneValue(ph, lnControl, cursor); setLaneValue(ph, lnControl, cursor, v < 0 ? 64 : v + (c == '<' ? -8 : 8)); apply(std::move(ph)); }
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

static const char* const kLaneNames[] = { "Hold", "Slide", "Chord", "Loudness", "Move", "Chance", "Repeats", "Control" };

// Every lane's shape at a glance, so nothing is out of sight behind the one that is open.
void StepEditor::paintPreviews(Graphics& g, const Phrase& ph, float dim) {
    for (int l = kLoud; l < kLanes; ++l) {
        const auto r = preview(l).toFloat().reduced(0.5f); const int m = model(l), len = laneLength(ph, m), span = moveSpan(ph); const bool own = ph.lanes[m].length > 0, open = l == lane;
        if (open) { g.setColour(kRaised); g.fillRoundedRectangle(r, 5.0f); }
        g.setColour((open ? kSoft : kLine).withAlpha(dim)); g.drawRoundedRectangle(r, 5.0f, 1.0f);
        const String name = kLaneNames[l] + (own ? "  " + String(len) : String()); // with its length, when it has one of its own
        g.setFont(font(13)); g.setColour((open ? kText : kSoft).withAlpha(dim)); g.drawText(name, r.withTrimmedLeft(9.0f), Justification::centredLeft, false);
        const Rectangle<float> shape(r.getX() + 82.0f, r.getY() + 6.0f, r.getWidth() - 91.0f, r.getHeight() - 12.0f); const float each = shape.getWidth() / (float) len;
        for (int i = 0; i < len; ++i) {
            const int v = laneValue(ph, m, i); if (!laneHas(ph, m, i) || (v < 0 && l == kControl)) continue;
            const float up = heightOf(l, v, span), h = jmax(1.0f, std::abs(up) * shape.getHeight() * (l == kMove ? 0.5f : 1.0f)), y = l != kMove ? shape.getBottom() - h : up > 0 ? shape.getCentreY() - h : shape.getCentreY();
            g.setColour(kIvory.withAlpha(dim * (l != kLoud && v == laneRange(m).def ? 0.3f : open ? 0.95f : 0.7f))); g.fillRect(shape.getX() + each * (float) i, y, jmax(0.7f, each - (each > 3.0f ? 1.0f : 0.0f)), h);
        }
    }
}

void StepEditor::paintLane(Graphics& g, const Phrase& ph, float dim) {
    const int m = model(lane), len = laneLength(ph, m), span = moveSpan(part == kMove && base != nullptr ? *base : ph); const float w = colW(), top = (float) barsY(), floor = top + (float) kBarsH, centre = top + (float) kBarsH * 0.5f; const bool own = ph.lanes[m].length > 0, can = lane != kControl || ph.control;
    g.setFont(font(14, true)); g.setColour(kText.withAlpha(dim)); g.drawText(kLaneNames[lane], 0, barsY(), kGutter - 10, 18, Justification::centredLeft, false);
    g.setFont(font(12)); g.setColour(kSoft.withAlpha(dim * (can ? 1.0f : 0.45f))); g.drawText("Length", 0, barsY() + 21, kGutter - 10, 15, Justification::centredLeft, false);
    const auto b = lengthButton().toFloat().reduced(0.5f); g.setColour(kRaised.withAlpha(dim)); g.fillRoundedRectangle(b, 5.0f); g.setColour(kLine.withAlpha(dim)); g.drawRoundedRectangle(b, 5.0f, 1.0f);
    g.setColour(kText.withAlpha(dim * (can ? 1.0f : 0.45f))); g.drawText(own ? String(len) + (len == 1 ? " step" : " steps") : String("Same as notes"), b.withTrimmedLeft(8.0f), Justification::centredLeft, false);
    Path chevron; chevron.startNewSubPath(b.getRight() - 15.0f, b.getCentreY() - 2.0f); chevron.lineTo(b.getRight() - 11.0f, b.getCentreY() + 2.0f); chevron.lineTo(b.getRight() - 7.0f, b.getCentreY() - 2.0f); g.setColour(kSoft.withAlpha(dim * (can ? 1.0f : 0.45f))); g.strokePath(chevron, PathStrokeType(1.3f));
    g.setColour(kLine.withAlpha(dim)); g.fillRect((float) kGutter, (lane == kMove ? centre : floor) - 0.5f, (float) (getWidth() - kGutter), 1.0f);
    if (lane == kControl && !ph.control) { g.setColour(kSoft.withAlpha(dim)); g.setFont(font(13)); g.drawText("Draw here to send a MIDI control, to open a filter for example.", kGutter + 10, barsY(), getWidth() - kGutter - 10, kBarsH, Justification::centredLeft, false); return; }
    for (int t = 0; t < count(); ++t) {
        const int v = laneValue(ph, m, t); if (!laneHas(ph, m, t) || (lane == kControl && v < 0)) continue;
        const bool plain = lane != kLoud && v == laneRange(m).def; const float a = dim * (t < len ? 1.0f : 0.35f), x = (float) kGutter + w * (float) t, wide = jmax(2.0f, w - 5.0f), tall = (float) (kBarsH - 4), up = heightOf(lane, v, span); // what is as it was is quieter than what was set
        g.setColour(kIvory.withAlpha(a * (plain ? 0.28f : 0.85f)));
        if (lane == kMove) { const float h = jmin(tall * 0.5f, std::abs(up) * tall * 0.5f); if (v == 0) g.fillRect(x + 2.0f, centre - 1.0f, wide, 2.0f); else g.fillRect(x + 2.0f, v > 0 ? centre - h : centre, wide, h); }
        else if (lane == kRepeat) { const float each = tall / (float) kMaxRepeats; for (int i = 0; i < v; ++i) g.fillRect(x + 2.0f, floor - 1.0f - each * (float) (i + 1), wide, each - 1.5f); }
        else { const float h = jmax(1.0f, up * tall); g.fillRect(x + 2.0f, floor - 1.0f - h, wide, h); }
        if (w <= 23.0f) continue; // too narrow for a number: the foot of the window says it
        g.setFont(font(12)); g.setColour((plain ? kSoft : kText).withAlpha(a)); g.drawText(lane == kMove && v > 0 ? "+" + String(v) : String(lane == kLoud ? roundToInt((float) v / 96.0f * 100.0f) : v), Rectangle<float>(x, floor + 1.0f, w - 1.0f, (float) kValuesH - 1.0f), Justification::centred, false);
    }
}

void StepEditor::paint(Graphics& g) {
    const auto ph = proc.phrase(); if (ph == nullptr) return;
    const bool on = proc.value(pOn) > 0.5f; const float dim = on ? 1.0f : 0.45f, w = colW(), rh = rowH(); const int n = count(), notes = (int) ph->steps.size(), perBeat = jmax(2, roundToInt(1.0f / rateBeats((int) proc.value(pRate)))), bottom = lanesTop() + 3 * kLaneH;
    const Held c = chord(); const auto x = [&](int t) { return (float) kGutter + w * (float) t; };
    for (int t = 0; t < n; ++t) {
        const bool beat = t % perBeat == 0;
        if (beat) { g.setColour(kBeat); g.fillRect(x(t), (float) kTop, w - 1.0f, (float) (bottom - kTop)); g.fillRect(x(t), (float) barsY(), w - 1.0f, (float) kBarsH); }
        if ((beat && w * (float) perBeat > 18.0f) || w > 22.0f) { g.setFont(font(12, beat)); g.setColour((beat ? kText : kSoft).withAlpha(dim)); g.drawText(String(t + 1), Rectangle<float>(x(t) + (w - 24.0f) * 0.5f, 5.0f, 24.0f, 14.0f), Justification::centred, false); }
    }
    if (on && shownStep >= 0) { // the notes and the open lane each have a playing step
        const auto lit = [&](int t, int y, int h) { g.setColour(kRaised); g.fillRect(x(t), (float) y, w - 1.0f, (float) h); };
        lit(shownStep, kTop, bottom - kTop); g.setColour(kPlay); g.fillRect(x(shownStep), 0.0f, jmax(2.0f, w - 1.0f), 3.0f);
        const int len = laneLength(*ph, model(lane)); lit((int) (((shownCount % len) + len) % len), barsY(), kBarsH);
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
    g.setColour(kSoft.withAlpha(dim)); for (int l : { kHoldLane, kSlide, kChord }) g.drawText(kLaneNames[l], 0, laneY(l), kGutter - 10, kLaneH, Justification::centredRight, false);
    paintPreviews(g, *ph, dim); paintLane(g, *ph, dim);

    const PhraseStep* sounding = nullptr; int loud = 96; PhraseStep struck;
    for (int i = notes - 1; i >= 0 && ph->steps[0].kind == pkHold; --i) if (ph->steps[(size_t) i].kind != pkHold) { sounding = &ph->steps[(size_t) i]; loud = sounding->velocity; break; } // held over from the end of the loop
    // A repeated note is split into its strikes, and one that only sometimes plays has a dashed edge.
    const auto note = [&](Rectangle<float> r, Colour colour) {
        const int parts = r.getWidth() >= 3.0f * (float) struck.repeats ? struck.repeats : 1; const bool maybe = struck.chance < 100 && r.getWidth() > 8.0f; const float each = (r.getWidth() + 1.5f) / (float) parts;
        g.setColour(maybe ? colour.withMultipliedAlpha(0.4f) : colour); for (int i = 0; i < parts; ++i) g.fillRect(r.getX() + each * (float) i, r.getY(), each - 1.5f, r.getHeight());
        if (!maybe) return;
        const float dash[] = { 3.0f, 2.5f }; const auto e = r.reduced(0.5f); g.setColour(kPlay.withAlpha(colour.getFloatAlpha()));
        for (const Line<float>& line : { Line<float>(e.getTopLeft(), e.getTopRight()), Line<float>(e.getBottomLeft(), e.getBottomRight()), Line<float>(e.getTopLeft(), e.getBottomLeft()), Line<float>(e.getTopRight(), e.getBottomRight()) }) g.drawDashedLine(line, dash, 2, 1.0f);
    };
    for (int t = 0; t < n; ++t) {
        const auto& s = ph->steps[(size_t) (t % notes)]; const bool isNote = s.kind == pkNote, hold = s.kind == pkHold; if (!hold) { sounding = &s; struck = phraseStepAt(*ph, t); loud = struck.velocity; }
        const float again = t < notes ? 1.0f : 0.35f; // past its length, a sequence or a lane shows itself again, faintly
        if (sounding != nullptr && sounding->kind == pkNote) {
            const auto& from_ = *sounding; const float a = again * dim * jmap((float) jlimit(20, 154, loud), 20.0f, 154.0f, 0.35f, 1.0f) * (hold ? 0.5f : 1.0f);
            for (int o = 0; o < kOctaveRows; ++o) for (int k = 0; k < kKeyRows; ++k) {
                if (!cellOn(from_, k, o)) continue;
                const int row = (o - lowest) * kKeyRows + k; g.setColour(kPlay.withAlpha(a));
                if (row < 0 || row >= kRows) { g.fillRect(x(t) + 1.0f, row < 0 ? (float) lanesTop() - 8.0f : (float) kTop - 3.0f, w - 3.0f, 2.0f); continue; } // out of view that way
                if (from_.chord && !hold) { if (k == 0) { const float top = rowY(jmin(kRows - 1, row + kKeyRows - 1)); note({ x(t) + 1.0f, top + 1.0f, jmax(2.0f, w - 3.0f), rowY(row) + rh - 3.0f - top }, kPlay.withAlpha(a)); } continue; } // one block for the octave
                const Rectangle<float> r = hold ? Rectangle<float>(x(t) - 2.0f, rowY(row) + 3.0f, w, rh - 7.0f) : Rectangle<float>(x(t) + 1.0f, rowY(row) + 1.0f, jmax(2.0f, w - 3.0f), rh - 3.0f);
                if (hold) g.fillRect(r); else note(r, kPlay.withAlpha(a));
                if (from_.fixedRoot && !hold && w > 14.0f) { g.setColour(kText.withAlpha(dim)); g.drawText("R", r, Justification::centred, false); }
            }
        }
        // the lanes
        auto box = [&](int l, bool set, bool can) {
            const float side = jmin(11.0f, w - 3.0f); const Rectangle<float> r(x(t) + (w - 1.0f - side) * 0.5f, (float) laneY(l) + ((float) kLaneH - side) * 0.5f, side, side);
            g.setColour((set ? kText : kLine).withAlpha(again * dim * (set || can ? 1.0f : 0.4f))); if (set) g.fillRoundedRectangle(r, 2.0f); else g.drawRoundedRectangle(r, 2.0f, 1.0f);
        };
        box(kHoldLane, hold, ph->steps[(size_t) ((t + notes - 1) % notes)].kind != pkSilent && notes > 1); box(kSlide, isNote && s.slide, isNote); box(kChord, isNote && s.chord, true);
    }
    if (hasKeyboardFocus(false)) {
        g.setColour(kText); g.drawRect(Rectangle<float>(x(cursor), (float) kTop, w - 1.0f, (float) (bottom - kTop)), 1.0f); g.drawRect(Rectangle<float>(x(cursor), (float) barsY(), w - 1.0f, (float) kBarsH), 1.0f);
        const int row = cursorRow - lowest * kKeyRows; if (row >= 0 && row < kRows) g.drawRect(Rectangle<float>(x(cursor), rowY(row), w - 1.0f, rh - 1.0f), 1.5f);
    }
}
