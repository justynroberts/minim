// MIT License - Copyright (c) fintonlabs.com
#include "Editor.h"
#include "Style.h"
using namespace juce;
using namespace minim;

using namespace look;

namespace {
Path starPath(Point<float> centre, float radius) { Path p; p.addStar(centre, 5, radius * 0.45f, radius); return p; }
const String& idOf(int param) { static StringArray ids = [] { StringArray a; for (int i = 0; i < kNumParams; ++i) a.add(paramDef(i).id); return a; }(); return ids.getReference(param); }
}

// ---- look ----
MinimLook::MinimLook() {
    setColour(PopupMenu::backgroundColourId, kRaised); setColour(PopupMenu::textColourId, kText);
    setColour(PopupMenu::highlightedBackgroundColourId, kLine); setColour(PopupMenu::highlightedTextColourId, kText); setColour(PopupMenu::headerTextColourId, kSoft);
    setColour(ComboBox::textColourId, kText); setColour(Label::textColourId, kText);
    setColour(Slider::textBoxTextColourId, kText); setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack); setColour(Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour(TextEditor::textColourId, kText); setColour(TextEditor::highlightColourId, kPlay.withAlpha(0.4f)); setColour(TextEditor::highlightedTextColourId, kText);
    setColour(CaretComponent::caretColourId, kText);
    setColour(ScrollBar::thumbColourId, kLine); setColour(ListBox::backgroundColourId, Colours::transparentBlack);
    setColour(TextButton::textColourOffId, kText); setColour(TextButton::textColourOnId, kText);
}
Font MinimLook::getComboBoxFont(ComboBox&) { return font(14); }
Font MinimLook::getPopupMenuFont() { return font(14); }
Font MinimLook::getLabelFont(Label&) { return font(14); }
Font MinimLook::getTextButtonFont(TextButton&, int) { return font(14); }

void MinimLook::drawLinearSlider(Graphics& g, int x, int y, int w, int h, float pos, float, float, Slider::SliderStyle, Slider& s) {
    const float cy = (float) y + (float) h * 0.5f, left = (float) x, a = s.isEnabled() ? 1.0f : 0.35f;
    g.setColour(kLine.withAlpha(a)); g.fillRect(left, cy - 1.5f, (float) w, 3.0f);
    g.setColour(kPlay.withAlpha(a)); g.fillRect(left, cy - 1.5f, pos - left, 3.0f);
    g.setColour(kText.withAlpha(a)); g.fillEllipse(pos - 6, cy - 6, 12, 12);
    if (s.hasKeyboardFocus(true)) { g.setColour(kText); g.drawEllipse(pos - 9, cy - 9, 18, 18, 1.5f); }
}

void MinimLook::drawButtonBackground(Graphics& g, Button& b, const Colour&, bool over, bool down) {
    const auto r = b.getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(down ? kLine : over ? kRaised.brighter(0.08f) : kRaised); g.fillRoundedRectangle(r, 5.0f);
    g.setColour(kLine); g.drawRoundedRectangle(r, 5.0f, 1.0f);
    focusRing(g, b, r);
}

void MinimLook::drawButtonText(Graphics& g, TextButton& b, bool, bool) {
    const String t = b.getButtonText(); const auto r = b.getLocalBounds().toFloat();
    g.setColour(kText.withAlpha(b.isEnabled() ? 1.0f : 0.4f));
    if (t == "<" || t == ">") { // a drawn chevron: the same on every system
        const float cx = r.getCentreX(), cy = r.getCentreY(), d = t == "<" ? -1.0f : 1.0f; Path p;
        p.startNewSubPath(cx - 3 * d, cy - 6); p.lineTo(cx + 3 * d, cy); p.lineTo(cx - 3 * d, cy + 6);
        g.strokePath(p, PathStrokeType(1.8f, PathStrokeType::curved, PathStrokeType::rounded)); return;
    }
    if (t == "*") { // the favourite star: filled once the pattern is one
        const Path star = starPath(r.getCentre(), 7.5f);
        if (b.getToggleState()) g.fillPath(star); else g.strokePath(star, PathStrokeType(1.2f));
        return;
    }
    g.setFont(font(14, t == "i")); g.drawText(t, r, Justification::centred, false);
}

void MinimLook::drawToggleButton(Graphics& g, ToggleButton& b, bool, bool) {
    const Rectangle<float> box(1.0f, ((float) b.getHeight() - 16.0f) * 0.5f, 16.0f, 16.0f);
    if (b.getToggleState()) {
        g.setColour(kPlay); g.fillRoundedRectangle(box, 3.0f);
        Path tick; tick.startNewSubPath(box.getX() + 4, box.getCentreY()); tick.lineTo(box.getX() + 7, box.getBottom() - 5); tick.lineTo(box.getRight() - 4, box.getY() + 5);
        g.setColour(kText); g.strokePath(tick, PathStrokeType(1.8f, PathStrokeType::curved, PathStrokeType::rounded));
    } else { g.setColour(kSoft); g.drawRoundedRectangle(box.reduced(0.5f), 3.0f, 1.0f); }
    g.setColour(kText); g.setFont(font(14)); g.drawText(b.getButtonText(), 24, 0, b.getWidth() - 24, b.getHeight(), Justification::centredLeft, false);
    focusRing(g, b, b.getLocalBounds().toFloat().reduced(0.5f).withTrimmedLeft(-0.0f));
}

void MinimLook::drawComboBox(Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& c) {
    const Rectangle<float> r(0.5f, 0.5f, (float) w - 1.0f, (float) h - 1.0f); const float a = c.isEnabled() ? 1.0f : 0.35f;
    g.setColour(kRaised.withAlpha(a)); g.fillRoundedRectangle(r, 5.0f);
    g.setColour(kLine.withAlpha(a)); g.drawRoundedRectangle(r, 5.0f, 1.0f);
    Path p; const float cx = (float) w - 14.0f, cy = (float) h * 0.5f; p.startNewSubPath(cx - 4, cy - 2); p.lineTo(cx, cy + 2); p.lineTo(cx + 4, cy - 2);
    g.setColour(kSoft.withAlpha(a)); g.strokePath(p, PathStrokeType(1.5f, PathStrokeType::curved, PathStrokeType::rounded));
    focusRing(g, c, r);
}
void MinimLook::positionComboBoxText(ComboBox& c, Label& l) { l.setBounds(9, 1, c.getWidth() - 32, c.getHeight() - 2); l.setFont(font(14)); l.setAlpha(c.isEnabled() ? 1.0f : 0.4f); }
void MinimLook::fillTextEditorBackground(Graphics& g, int w, int h, TextEditor&) { g.setColour(kRaised); g.fillRoundedRectangle(0.5f, 0.5f, (float) w - 1.0f, (float) h - 1.0f, 5.0f); }
void MinimLook::drawTextEditorOutline(Graphics& g, int w, int h, TextEditor& t) { g.setColour(t.hasKeyboardFocus(true) ? kText : kLine); g.drawRoundedRectangle(0.5f, 0.5f, (float) w - 1.0f, (float) h - 1.0f, 5.0f, t.hasKeyboardFocus(true) ? 1.5f : 1.0f); }

// ---- the grid ----
StepGrid::StepGrid(MinimProcessor& p) : proc(p) { setTitle("Pattern grid"); setWantsKeyboardFocus(true); }

StepGrid::Chord StepGrid::chord() const {
    Chord c {}; const uint64_t v = proc.player.dispChord.load(std::memory_order_relaxed); c.count = (int) (v & 15u); c.held = c.count > 0;
    for (int i = 0; i < c.count; ++i) c.played[i] = c.low[i] = (int) ((v >> (4 + 7 * i)) & 127u);
    if (!c.held) { const int a[] = { 57, 60, 64 }; c.count = 3; for (int i = 0; i < 3; ++i) c.played[i] = c.low[i] = a[i]; } // A minor until a chord is held
    std::sort(c.low, c.low + c.count);
    return c;
}

void StepGrid::tick() {
    uint32_t h = 2166136261u; auto mix = [&h](uint32_t v) { h = (h ^ v) * 16777619u; };
    for (int i = 0; i < kNumParams; ++i) if (i != pGate && i != pSwing && i != pLatch) mix((uint32_t) (int) proc.value(i));
    const uint64_t c = proc.player.dispChord.load(std::memory_order_relaxed); mix((uint32_t) c); mix((uint32_t) (c >> 32));
    const int step = proc.player.dispStep.load(std::memory_order_relaxed);
    if (h != hash || step != shownStep) { hash = h; shownStep = step; repaint(); }
}

void StepGrid::paint(Graphics& g) {
    if (const auto ph = proc.phrase()) { paintPhrase(g, *ph); focusRing(g, *this, getLocalBounds().toFloat().reduced(0.75f)); return; }
    const bool on = proc.value(pOn) > 0.5f; const int modeNow = (int) proc.value(pMode); const bool pitched = modeNow == amPattern;
    const int len = (int) proc.value(pLen), kRow = rowH(); const float dim = on ? 1.0f : 0.45f;
    const Chord c = chord(); const int limit = patternTop(c.low[0], c.low[c.count - 1], reachSemitones((int) proc.value(pReach)), 0);
    for (int r = 0; r < kRungs; ++r) {
        const int rung = kRungs - r;
        g.setFont(font(12)); g.setColour(kSoft.withAlpha(dim)); g.drawText(String(rung), 0, rowY(r), 14, kRow, Justification::centredRight, false);
        if (pitched) { // the note this rung sends for the chord held now, from the player's own rule
            const int note = jlimit(0, 127, foldUnder(c.low[(rung - 1) % c.count] + 12 * ((rung - 1) / c.count), limit) + 12 * (int) proc.value(pShift));
            g.setColour((c.held ? kHold : kSoft).withAlpha(dim)); g.drawText(noteName(note), 18, rowY(r), kGutter - 26, kRow, Justification::centredRight, false);
        }
    }
    g.setFont(font(12)); g.setColour(kSoft.withAlpha(dim));
    g.drawText("Accent", 0, laneY(0), kGutter - 8, kRow, Justification::centredRight, false);
    g.drawText("Tie", 0, laneY(1), kGutter - 8, kRow, Justification::centredRight, false);
    const float gridH = (float) (laneY(1) + kRow - rowY(0));
    int prevRung = 0;
    for (int t = 0; t < kSteps; ++t) {
        const float x = colX(t), w = colW();
        const int rung = (int) proc.value(stepParam(t, tNote));
        const bool accent = proc.value(stepParam(t, tAccent)) > 0.5f, tie = proc.value(stepParam(t, tTie)) > 0.5f;
        const float a = dim * (t < len ? 1.0f : 0.3f);
        if (t % 4 == 0) { g.setColour(kBeat); g.fillRect(x, (float) rowY(0), w - 1.0f, gridH); }
        if (t == shownStep && on) { g.setColour(kRaised); g.fillRect(x, (float) rowY(0), w - 1.0f, gridH); g.setColour(kPlay); g.fillRect(x, 0.0f, w - 1.0f, 3.0f); }
        g.setFont(font(12, t % 4 == 0)); g.setColour((t % 4 == 0 ? kText : kSoft).withAlpha(a));
        g.drawText(String(t + 1), (int) x, 5, (int) w - 1, 14, Justification::centred, false);
        for (int r = 0; r < kRungs; ++r) { g.setColour(kLine.withAlpha(0.6f * a)); g.fillRect(x + 3.0f, (float) rowY(r) + (float) kRow - 1.0f, w - 7.0f, 1.0f); }
        const int sounding = tie ? prevRung : rung;
        if (sounding > 0) {
            const float y = (float) rowY(kRungs - sounding);
            const Colour col = pitched ? kPlay : kIvory; // in the walking modes and Chord the grid is only the rhythm
            if (tie) { g.setColour(col.withAlpha(0.45f * a)); g.fillRect(x - 1.0f, y + 5.0f, w, (float) kRow - 11.0f); }
            else { g.setColour(col.withAlpha((accent ? 1.0f : 0.6f) * a)); g.fillRoundedRectangle(x + 2.0f, y + 2.0f, w - 5.0f, (float) kRow - 5.0f, 2.0f); }
        }
        prevRung = sounding;
        auto lane = [&](int which, bool set) {
            const float side = 12.0f;
            const Rectangle<float> box(x + (w - 1.0f - side) * 0.5f, (float) laneY(which) + ((float) kRow - side) * 0.5f, side, side);
            g.setColour((set ? kText : kLine).withAlpha(a));
            if (set) g.fillRoundedRectangle(box, 2.0f); else g.drawRoundedRectangle(box, 2.0f, 1.0f);
        };
        lane(0, accent); lane(1, tie);
        if (hasKeyboardFocus(false) && t == cursor) { g.setColour(kText); g.drawRect(Rectangle<float>(x, (float) rowY(0), w - 1.0f, gridH), 1.5f); }
    }
}

// Every note of a fixed sequence at the pitch it will be sent, for the chord held now. The notes come from the player's own function.
void StepGrid::paintPhrase(Graphics& g, const Phrase& ph) {
    const bool on = proc.value(pOn) > 0.5f; const float dim = on ? 1.0f : 0.45f;
    const int count = (int) ph.steps.size(), perBeat = jmax(2, roundToInt(1.0f / rateBeats((int) proc.value(pRate))));
    const Chord c = chord(); const int keyNow = (int) proc.value(pKey), shift = 12 * (int) proc.value(pShift);
    const int limit = patternTop(c.low[0], c.low[c.count - 1], reachSemitones((int) proc.value(pReach)), 0);
    std::vector<std::array<int, 16>> notes((size_t) count); std::vector<int> n((size_t) count);
    int lo = 127, hi = 0;
    for (int t = 0; t < count; ++t) {
        n[(size_t) t] = phraseNotes(ph, ph.steps[(size_t) t], c.low, c.played, c.count, keyNow, 0, notes[(size_t) t].data(), 16, limit);
        for (int i = 0; i < n[(size_t) t]; ++i) { int& v = notes[(size_t) t][(size_t) i]; v += shift; while (v > 127) v -= 12; while (v < 0) v += 12; lo = jmin(lo, v); hi = jmax(hi, v); }
    }
    const int captionY = laneY(1);
    g.setFont(font(13)); g.setColour(kSoft.withAlpha(dim));
    g.drawText(String("A fixed sequence of ") + String(count) + " steps, shown for " + (c.held ? "the chord you are holding" : "an A minor chord") + ". Edit steps makes a copy you can change.",
               kGutter, captionY, getWidth() - kGutter, rowH(), Justification::centredLeft, false);
    if (hi < lo) return;
    while (hi - lo < 14) { ++hi; if (hi - lo < 14) --lo; } // a few notes should not fill the height
    const float top = (float) kTop, bottom = (float) captionY - 8.0f, w = (float) (getWidth() - kGutter) / (float) count, noteH = (bottom - top) / (float) (hi - lo + 1), bar = jmax(4.0f, noteH - 2.0f);
    auto yOf = [&](int note) { return top + (float) (hi - note) * noteH + (noteH - bar) * 0.5f; };
    for (int t = 0; t < count; ++t) {
        const float x = (float) kGutter + w * (float) t; const bool beat = t % perBeat == 0;
        if (beat) { g.setColour(kBeat); g.fillRect(x, top, w - 1.0f, bottom - top); }
        if (t == shownStep && on) { g.setColour(kRaised); g.fillRect(x, top, w - 1.0f, bottom - top); g.setColour(kPlay); g.fillRect(x, 0.0f, jmax(2.0f, w - 1.0f), 3.0f); }
        if (beat || count <= 16) { g.setFont(font(12, beat)); g.setColour((beat ? kText : kSoft).withAlpha(dim)); g.drawText(String(t + 1), Rectangle<float>(x + (w - 24.0f) * 0.5f, 5.0f, 24.0f, 14.0f), Justification::centred, false); }
    }
    for (int k = (lo + 11) / 12 * 12; k <= hi; k += 12) { // each C
        g.setColour(kLine.withAlpha(0.8f * dim)); g.fillRect((float) kGutter, yOf(k) + bar * 0.5f, (float) (getWidth() - kGutter), 1.0f);
        g.setFont(font(12)); g.setColour(kSoft.withAlpha(dim)); g.drawText(noteName(k), 0, (int) (yOf(k) + bar * 0.5f) - 8, kGutter - 8, 16, Justification::centredRight, false);
    }
    int from = -1; // the step whose notes are still sounding
    for (int t = 0; t < count; ++t) {
        const auto& s = ph.steps[(size_t) t]; const float x = (float) kGutter + w * (float) t;
        if (s.kind == pkSilent) { from = -1; continue; }
        if (s.kind == pkHold) { if (from >= 0) for (int i = 0; i < n[(size_t) from]; ++i) { g.setColour(kPlay.withAlpha(0.4f * dim)); g.fillRect(x - 2.0f, yOf(notes[(size_t) from][(size_t) i]), w, bar); } continue; }
        if (s.slide && from >= 0 && n[(size_t) from] > 0 && n[(size_t) t] > 0) {
            g.setColour(kText.withAlpha(0.8f * dim)); g.drawLine(x - w * 0.35f, yOf(notes[(size_t) from][0]) + bar * 0.5f, x + 3.0f, yOf(notes[(size_t) t][0]) + bar * 0.5f, 1.5f);
        }
        const float loud = jmap((float) jlimit(45, 115, s.velocity), 45.0f, 115.0f, 0.4f, 1.0f);
        for (int i = 0; i < n[(size_t) t]; ++i) { g.setColour(kPlay.withAlpha(loud * dim)); g.fillRect(x + 1.0f, yOf(notes[(size_t) t][(size_t) i]), jmax(2.0f, w - 3.0f), bar); }
        from = t;
    }
}

bool StepGrid::keyPressed(const KeyPress& k) {
    if (proc.phrase() != nullptr) return false;
    const int rung = (int) proc.value(stepParam(cursor, tNote));
    if (k == KeyPress::leftKey) cursor = (cursor + kSteps - 1) % kSteps;
    else if (k == KeyPress::rightKey) cursor = (cursor + 1) % kSteps;
    else if (k == KeyPress::upKey) proc.setValue(stepParam(cursor, tNote), (float) jmin(kRungs, rung + 1));
    else if (k == KeyPress::downKey) proc.setValue(stepParam(cursor, tNote), (float) jmax(0, rung - 1));
    else if (k.getTextCharacter() == 'a') toggle(cursor, tAccent);
    else if (k.getTextCharacter() == 't') toggle(cursor, tTie);
    else return false;
    repaint(); return true;
}

void StepGrid::edit(const MouseEvent& e, bool first) {
    if (e.x < kGutter || proc.phrase() != nullptr) return;
    const int t = jlimit(0, kSteps - 1, (int) ((float) (e.x - kGutter) / colW()));
    cursor = t;
    if (e.y >= laneY(0)) { if (first) toggle(t, e.y >= laneY(1) ? tTie : tAccent); return; }
    const int r = jlimit(0, kRungs - 1, (e.y - kTop) / rowH()), rung = kRungs - r;
    const int cur = (int) proc.value(stepParam(t, tNote));
    if (first) paintNote = cur == rung ? 0 : 1; // the first click decides whether this drag writes notes or rests
    const int want = paintNote == 0 ? (cur == rung ? 0 : cur) : rung;
    if (want != cur) proc.setValue(stepParam(t, tNote), (float) want);
    if (paintNote == 1 && proc.value(stepParam(t, tTie)) > 0.5f) proc.setValue(stepParam(t, tTie), 0.0f);
}

// ---- the groups ----
GroupList::GroupList(MinimProcessor& p) : proc(p) {
    names = { PatternList::kFavourites, MinimProcessor::kMine, PatternList::kAll }; counts = { 0, 0, 0 }; // these three are counted as they are drawn
    for (const auto& n : namedPatterns()) { const int at = names.indexOf(n.group); if (at < 0) { names.add(n.group); counts.push_back(1); } else ++counts[(size_t) at]; }
    setTitle("Pattern groups"); setModel(this); setRowHeight(26); setWantsKeyboardFocus(true);
    setColour(ListBox::backgroundColourId, Colours::transparentBlack);
}

// While a search is on it looks through every group, so none is marked.
void GroupList::show(const String& group, bool searching) {
    const ScopedValueSetter<bool> quiet(following, true);
    const int row = searching ? -1 : names.indexOf(group);
    if (row < 0) deselectAllRows(); else if (row != getSelectedRow()) selectRow(row);
    repaint();
}

void GroupList::paintListBoxItem(int r, Graphics& g, int w, int h, bool selected) {
    if (!isPositiveAndBelow(r, names.size())) return;
    if (selected) { g.setColour(kRaised); g.fillRoundedRectangle(0.0f, 1.0f, (float) w, (float) h - 2.0f, 4.0f); }
    g.setFont(font(14)); g.setColour(selected ? kText : kText.withAlpha(0.82f)); g.drawText(names[r], 8, 0, w - 40, h, Justification::centredLeft, true);
    g.setFont(font(12)); g.setColour(kSoft); const int mine = proc.patternCount() - (int) namedPatterns().size();
    g.drawText(String(r == 0 ? proc.favouriteCount() : r == 1 ? mine : r == 2 ? proc.patternCount() : counts[(size_t) r]), w - 36, 0, 28, h, Justification::centredRight, false);
    if (r == 2) { g.setColour(kLine); g.fillRect(0, h - 1, w, 1); } // the three above are views, the rest are the groups
}

void GroupList::selectedRowsChanged(int r) { if (!following && isPositiveAndBelow(r, names.size()) && onChoose) onChoose(names[r]); }
void GroupList::paintOverChildren(Graphics& g) { focusRing(g, *this, getLocalBounds().toFloat().reduced(0.75f)); }

// ---- the list ----
const String PatternList::kFavourites { "Favourites" }, PatternList::kAll { "All" };

// Sits over a row to take its clicks, so the star can be clicked without loading the pattern.
struct PatternList::Catcher : Component {
    explicit Catcher(PatternList& o) : owner(o) {}
    void mouseDown(const MouseEvent& e) override { owner.clicked(row, e.x >= getWidth() - 30); }
    void mouseEnter(const MouseEvent&) override { owner.hover = row; owner.repaint(); }
    void mouseExit(const MouseEvent&) override { if (owner.hover == row) { owner.hover = -1; owner.repaint(); } }
    PatternList& owner; int row = -1;
};

PatternList::PatternList(MinimProcessor& p) : proc(p) {
    setTitle("Patterns"); setModel(this); setRowHeight(24); setWantsKeyboardFocus(true);
    setColour(ListBox::backgroundColourId, Colours::transparentBlack);
    shown = proc.patternIndex();
    String g = proc.browse(); // where the list was left, or else wherever the pattern lives
    bool known = g == kFavourites || g == kAll || g == MinimProcessor::kMine; for (const auto& n : namedPatterns()) known = known || g == n.group;
    if (!known) g = proc.patternInfo(jmax(0, shown)).group;
    version = proc.savedVersion;
    shownGroup = g; rebuild();
}

void PatternList::setFilter(const String& text) { filter = text.trim(); rebuild(); }
void PatternList::setGroup(const String& g) { shownGroup = g; proc.setBrowse(g); rebuild(); }

void PatternList::rebuild() {
    rows.clear(); hover = -1;
    const int count = proc.patternCount();
    if (!searching() && shownGroup == kFavourites) { for (int i = 0; i < count; ++i) if (proc.isFavourite(i)) rows.push_back({ i, proc.patternInfo(i).name }); }
    else {
        std::vector<MinimProcessor::Info> all; StringArray groups; for (int i = 0; i < count; ++i) { all.push_back(proc.patternInfo(i)); groups.addIfNotAlreadyThere(all.back().group); }
        for (const auto& grp : groups) {
            if (!searching() && shownGroup != kAll && grp != shownGroup) continue;
            const bool whole = searching() && grp.containsIgnoreCase(filter);
            bool header = !searching() && shownGroup != kAll; // one group on its own needs no heading
            for (int i = 0; i < count; ++i) {
                if (grp != all[(size_t) i].group || !(!searching() || whole || all[(size_t) i].name.containsIgnoreCase(filter))) continue;
                if (!header) { rows.push_back({ -1, grp }); header = true; }
                rows.push_back({ i, all[(size_t) i].name });
            }
        }
    }
    updateContent(); select(); repaint();
    if (onView) onView();
}

void PatternList::select() {
    const int row = rowOf(shown);
    const ScopedValueSetter<bool> quiet(following, true);
    if (row < 0) deselectAllRows(); else if (row != getSelectedRow()) selectRow(row);
}

// Follows a pattern chosen anywhere else, and shows nothing chosen once the grid has been edited.
void PatternList::tick() {
    const int now = proc.patternIndex();
    if (version != proc.savedVersion) { version = proc.savedVersion; shown = now; rebuild(); } // the folder was read again, so the indexes have moved
    if (now == shown) return;
    shown = now;
    if (now >= 0 && rowOf(now) < 0 && !searching() && shownGroup != kAll) { setGroup(proc.patternInfo(now).group); return; } // chosen somewhere else: show where it lives
    select();
}

void PatternList::step(int delta) {
    std::vector<int> listed; for (const auto& r : rows) if (r.index >= 0) listed.push_back(r.index);
    if (listed.empty()) { proc.stepPattern(delta); return; }
    const int n = (int) listed.size(), now = proc.patternIndex(); int at = -1;
    for (int i = 0; i < n; ++i) if (listed[(size_t) i] == now) at = i;
    proc.loadPattern(listed[(size_t) (at < 0 ? (delta > 0 ? 0 : n - 1) : (at + delta + n) % n)]);
}

void PatternList::toggleFavourite(int index) {
    if (index < 0) return;
    proc.toggleFavourite(index);
    if (shownGroup == kFavourites && !searching()) rebuild(); else { repaint(); if (onView) onView(); }
}

void PatternList::clicked(int r, bool star) {
    if (patternAt(r) < 0) return;
    grabKeyboardFocus();
    if (star) toggleFavourite(patternAt(r)); else selectRow(r);
}

bool PatternList::keyPressed(const KeyPress& k) {
    if (k.getTextCharacter() == 'f' && patternAt(getSelectedRow()) >= 0) { toggleFavourite(patternAt(getSelectedRow())); return true; }
    return ListBox::keyPressed(k);
}

Component* PatternList::refreshComponentForRow(int r, bool, Component* existing) {
    auto* c = dynamic_cast<Catcher*>(existing);
    if (c == nullptr) { delete existing; c = new Catcher(*this); }
    c->row = r; return c;
}

void PatternList::paintListBoxItem(int r, Graphics& g, int w, int h, bool selected) {
    if (!isPositiveAndBelow(r, (int) rows.size())) return;
    const Row& row = rows[(size_t) r];
    if (row.index < 0) { g.setFont(font(13, true)); g.setColour(kSoft); g.drawText(row.name, 8, 0, w - 8, h, Justification::centredLeft, true); return; }
    if (selected) { g.setColour(kRaised); g.fillRoundedRectangle(0.0f, 1.0f, (float) w - 4.0f, (float) h - 2.0f, 4.0f); }
    const int steps = proc.patternInfo(row.index).steps;
    g.setFont(font(14)); g.setColour(selected ? kText : kText.withAlpha(0.82f));
    g.drawText(row.name, 8, 0, w - (steps > 0 ? 70 : 42), h, Justification::centredLeft, true);
    if (steps > 0) { g.setFont(font(12)); g.setColour(kSoft); g.drawText(String(steps), w - 62, 0, 26, h, Justification::centredRight, false); } // a fixed sequence: its length in steps
    const Path star = starPath({ (float) w - 18.0f, (float) h * 0.5f }, 6.5f);
    if (proc.isFavourite(row.index)) { g.setColour(kText); g.fillPath(star); }
    else if (selected || r == hover) { g.setColour(kSoft); g.strokePath(star, PathStrokeType(1.0f)); } // an empty star only where you are, so the list stays quiet
}

void PatternList::selectedRowsChanged(int r) {
    if (following || patternAt(r) < 0) return;
    shown = patternAt(r); proc.loadPattern(shown);
}
void PatternList::paintOverChildren(Graphics& g) {
    g.setFont(font(14)); g.setColour(kSoft);
    if (rows.empty() && searching()) g.drawFittedText("No pattern or group has \"" + filter + "\" in its name.", 8, 6, getWidth() - 20, 44, Justification::topLeft, 2);
    else if (rows.empty() && shownGroup == MinimProcessor::kMine) g.drawFittedText("Nothing saved yet. Make a pattern, then press Save to keep it here for every project.", 8, 6, getWidth() - 20, 64, Justification::topLeft, 3);
    else if (rows.empty()) g.drawFittedText("No favourites yet. Click the star beside a pattern, or press F on one, to keep it here.", 8, 6, getWidth() - 20, 64, Justification::topLeft, 3);
    if (shownGroup == MinimProcessor::kMine && proc.unreadable > 0 && !searching()) g.drawFittedText(String(proc.unreadable) + (proc.unreadable == 1 ? " file" : " files") + " could not be read in " + MinimProcessor::patternsFolder().getFullPathName(), 8, getHeight() - 70, getWidth() - 20, 64, Justification::bottomLeft, 4);
    else if (!proc.favouritesSaved) g.drawFittedText("Favourites could not be saved to " + MinimProcessor::favouritesFile().getFullPathName(), 8, getHeight() - 70, getWidth() - 20, 64, Justification::bottomLeft, 4);
    focusRing(g, *this, getLocalBounds().toFloat().reduced(0.75f));
}

// ---- the keyboard ----
void Keys::tick() {
    uint64_t o[2] = { proc.player.dispOut[0].load(std::memory_order_relaxed), proc.player.dispOut[1].load(std::memory_order_relaxed) }, i[2] = { 0, 0 };
    const uint64_t c = proc.player.dispChord.load(std::memory_order_relaxed);
    for (int k = 0; k < (int) (c & 15u); ++k) { const int n = (int) ((c >> (4 + 7 * k)) & 127u); i[n >> 6] |= 1ULL << (n & 63); }
    if (o[0] != out[0] || o[1] != out[1] || i[0] != in[0] || i[1] != in[1]) { out[0] = o[0]; out[1] = o[1]; in[0] = i[0]; in[1] = i[1]; repaint(); }
}

void Keys::paint(Graphics& g) {
    auto isBlack = [](int n) { const int p = n % 12; return p == 1 || p == 3 || p == 6 || p == 8 || p == 10; };
    auto has = [](const uint64_t* m, int n) { return (m[n >> 6] >> (n & 63)) & 1ULL; };
    int whites = 0; for (int n = kLow; n <= kHigh; ++n) whites += !isBlack(n);
    const float w = (float) getWidth() / (float) whites, h = (float) getHeight() - 16.0f;
    auto colourOf = [&](int n, Colour plain) { return has(out, n) ? kPlay : has(in, n) ? kHold : plain; };
    int at = 0;
    for (int n = kLow; n <= kHigh; ++n) {
        if (isBlack(n)) continue;
        const float x = w * (float) at++;
        g.setColour(colourOf(n, kIvory)); g.fillRect(x, 0.0f, w - 1.0f, h);
        if (has(out, n) && has(in, n)) { g.setColour(kHold); g.fillRect(x, h - 5.0f, w - 1.0f, 5.0f); } // held and sounding
        if (n % 12 == 0) { g.setColour(kSoft); g.setFont(font(12)); g.drawText(noteName(n), Rectangle<float>(x, h + 2.0f, 34.0f, 14.0f), Justification::centredLeft, false); }
    }
    at = 0;
    for (int n = kLow; n <= kHigh; ++n) {
        if (!isBlack(n)) { ++at; continue; }
        const float x = w * (float) at - w * 0.3f;
        g.setColour(kGround); g.fillRect(x - 1.0f, 0.0f, w * 0.6f + 2.0f, h * 0.62f + 1.0f);
        g.setColour(colourOf(n, Colour(0xff0f0f11))); g.fillRect(x, 0.0f, w * 0.6f, h * 0.62f);
    }
}

// ---- the slots ----
void SlotRow::tick() {
    String now; now << proc.slot() << "/" << proc.waitingSlot(); for (int i = 0; i < kSlots; ++i) now << "|" << (proc.slotFilled(i) ? proc.slotName(i) : String()) << (proc.slotFilled(i) ? "+" : "-");
    if (now != shown) { shown = now; repaint(); }
}

void SlotRow::choose(int i) {
    cursor = i; const String from = proc.patternName(); const auto what = proc.chooseSlot(i);
    if (onSay && what == MinimProcessor::Chose::copied) onSay("Slot " + String(i + 1) + " starts as a copy of " + from + ". Choose or change a pattern and it stays here.");
    tick(); repaint();
}

void SlotRow::empty(int i) {
    if (!proc.slotFilled(i)) return;
    if (i == proc.slot()) { if (onSay) onSay("Slot " + String(i + 1) + " is playing. Change to another before emptying it."); return; }
    proc.emptySlot(i); if (onSay) onSay("Emptied slot " + String(i + 1) + ". Undo brings it back."); tick();
}

void SlotRow::mouseDown(const MouseEvent& e) {
    const int i = slotAt(e.x); cursor = i;
    if (!e.mods.isPopupMenu()) { choose(i); return; }
    PopupMenu m; m.setLookAndFeel(&getLookAndFeel());
    m.addItem("Empty slot " + String(i + 1), proc.slotFilled(i) && i != proc.slot(), false, [safe = SafePointer<SlotRow>(this), i] { if (safe) safe->empty(i); });
    m.showMenuAsync(PopupMenu::Options().withTargetScreenArea(localAreaToGlobal(slotBounds(i))));
}

bool SlotRow::keyPressed(const KeyPress& k) {
    const int digit = (int) k.getTextCharacter() - '1';
    if (k == KeyPress::leftKey || k == KeyPress::rightKey) cursor = (cursor + (k == KeyPress::leftKey ? kSlots - 1 : 1)) % kSlots;
    else if (k == KeyPress::returnKey || k == KeyPress::spaceKey) choose(cursor);
    else if (k == KeyPress::backspaceKey || k == KeyPress::deleteKey) empty(cursor);
    else if (isPositiveAndBelow(digit, kSlots) && !k.getModifiers().isAnyModifierKeyDown()) choose(digit);
    else return false;
    repaint(); return true;
}

void SlotRow::paint(Graphics& g) {
    for (int i = 0; i < kSlots; ++i) {
        const auto r = slotBounds(i).toFloat().reduced(0.5f); const bool playing = i == proc.slot(), has = proc.slotFilled(i), waiting = i == proc.waitingSlot();
        if (playing || i == hover) { g.setColour(playing ? kRaised : kBeat); g.fillRoundedRectangle(r, 5.0f); }
        g.setColour(playing ? kPlay : waiting ? kText : has ? kLine : kLine.withAlpha(0.5f)); g.drawRoundedRectangle(r, 5.0f, playing || waiting ? 1.5f : 1.0f);
        g.setFont(font(13, true)); g.setColour(playing ? kText : kSoft.withAlpha(has ? 1.0f : 0.5f)); g.drawText(String(i + 1), r.withWidth(20.0f).translated(3.0f, 0.0f), Justification::centred, false);
        g.setFont(font(12)); g.setColour((playing || waiting ? kText : kSoft).withAlpha(has ? 1.0f : 0.5f)); if (has) g.drawText(waiting ? String("next") : proc.slotName(i), r.withTrimmedLeft(24.0f).withTrimmedRight(4.0f), Justification::centredLeft, true);
    }
    if (hasKeyboardFocus(false)) { g.setColour(kText); g.drawRoundedRectangle(slotBounds(cursor).toFloat().reduced(3.0f), 3.0f, 1.5f); }
}

// ---- the clip button ----
void ClipButton::mouseDrag(const MouseEvent& e) {
    if (dragged || !isEnabled() || e.getDistanceFromDragStart() < 6) return;
    dragged = true; String problem; const File f = proc.writeClip(problem);
    if (problem.isNotEmpty()) { if (onProblem) onProblem(problem); return; }
    if (!DragAndDropContainer::performExternalDragDropOfFiles({ f.getFullPathName() }, false, this) && onProblem) onProblem("The drag could not be started");
}

// ---- the window ----
namespace { constexpr int kMainX = 408, kMainW = 792, kSlotsY = 100, kGridY = 138, kFieldsY = 578, kRowPitch = 52, kColW = 146, kGroupsW = 116, kBarY = 64, kKeysY = 740, kFootY = 813; int columnX(int c) { return kMainX + roundToInt((float) c * 161.5f); } }

Content::Content(MinimProcessor& p) : groups(p), list((p.loadFavourites(), p.loadSaved(), p)), grid(p), editor(p), slots(p), keys(p), clip(p), proc(p) {
    setLookAndFeel(&look);
    // Where each setting sits beside the grid, then beside the step editor. A column of -1: not shown there, because it would do nothing.
    auto place = [&](Component& c, const char* label, Place onGrid, Place onSteps) { c.setWantsKeyboardFocus(true); addChildComponent(c); fields.push_back({ &c, label, { onGrid, onSteps } }); };
    auto combo = [&](ComboBox& c, int id, const char* label, Place onGrid, Place onSteps) {
        for (int i = 0; i < (int) paramDef(id).choices->size(); ++i) c.addItem((*paramDef(id).choices)[(size_t) i], i + 1);
        c.setTitle(paramDef(id).name); place(c, label, onGrid, onSteps);
        comboLinks.push_back(std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment>(p.apvts, idOf(id), c));
    };
    auto dress = [&](Slider& s) { s.setSliderStyle(Slider::LinearHorizontal); s.setTextBoxStyle(Slider::TextBoxRight, false, 58, 24); s.setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack); s.setColour(Slider::textBoxBackgroundColourId, Colours::transparentBlack); };
    auto slider = [&](Slider& s, int id, const char* label, Place onGrid, Place onSteps) {
        dress(s); s.setTitle(paramDef(id).name); place(s, label, onGrid, onSteps);
        sliderLinks.push_back(std::make_unique<AudioProcessorValueTreeState::SliderAttachment>(p.apvts, idOf(id), s));
        s.setDoubleClickReturnValue(true, paramDef(id).def);
    };
    const Place none { -1, 0 };
    combo(mode, pMode, "Mode", { 0, 0 }, none);         slider(gate, pGate, "Gate", { 1, 0 }, { 1, 0 });      slider(rise, pRise, "Rise", { 2, 0 }, { 3, 0 });  combo(style, pStyle, "Style for new patterns", { 3, 0 }, none); combo(channel, pChannel, "Output channel", { 4, 0 }, { 4, 0 });
    combo(rate, pRate, "Rate", { 0, 1 }, { 0, 0 });     slider(swing, pSwing, "Swing", { 1, 1 }, { 2, 0 });   combo(key, pKey, "Key", { 2, 1 }, { 2, 1 });      slider(shift, pShift, "Output octave", { 4, 1 }, { 4, 1 });
    slider(length, pLen, "Length", { 0, 2 }, none);     slider(octaves, pOct, "Octaves", { 1, 2 }, none);     combo(reach, pReach, "Range", { 2, 2 }, { 3, 1 });
    combo(slotKeys, pSlotKeys, "Keys that choose a slot", { 3, 2 }, { 3, 2 }); combo(slotWhen, pSlotWhen, "Change slot", { 4, 2 }, { 4, 2 });
    slider(control, pControl, "Control number (CC)", none, { 0, 2 });
    smooth.setTitle("Smooth control between steps"); place(smooth, "Between control steps", none, { 1, 2 }); buttonLinks.push_back(std::make_unique<AudioProcessorValueTreeState::ButtonAttachment>(p.apvts, idOf(pSmooth), smooth));
    slots.onSay = [this](const String& t) { say(t); };
    // These two belong to the sequence itself, not to the host's parameters.
    dress(steps); steps.setTitle("Steps"); steps.setRange(1, kMaxPhraseSteps, 1); steps.setTextValueSuffix(" steps"); place(steps, "Length", none, { 0, 1 });
    steps.onDragStart = [this] { stepsFrom = proc.phrase(); stepsMoved = false; };
    steps.onDragEnd = [this] { stepsFrom = nullptr; };
    steps.onValueChange = [this] {
        const auto from = stepsFrom != nullptr ? stepsFrom : proc.phrase(); // a drag down and back up again loses nothing
        if (from == nullptr || !proc.ownActive()) return;
        Phrase ph = *from; setPhraseLength(ph, (int) steps.getValue()); tidyHolds(ph);
        proc.setOwn(ph, stepsFrom == nullptr || !stepsMoved); stepsMoved = true;
    };
    for (const char* n : { "Semitones", "Chord notes", "Major scale", "Minor scale", "Harmonic minor" }) moveBy.addItem(n, moveBy.getNumItems() + 1);
    moveBy.setTitle("Move counts in"); place(moveBy, "Move counts in", none, { 1, 1 });
    moveBy.onChange = [this] { if (const auto now = proc.phrase(); now && proc.ownActive() && (int) now->scale != moveBy.getSelectedId() - 1) { Phrase ph = *now; ph.scale = (StepScale) (moveBy.getSelectedId() - 1); proc.setOwn(ph, true); } };

    for (auto* b : { &on, &latch }) { b->setWantsKeyboardFocus(true); addAndMakeVisible(b); }
    on.setTitle("On"); latch.setTitle("Latch");
    buttonLinks.push_back(std::make_unique<AudioProcessorValueTreeState::ButtonAttachment>(p.apvts, idOf(pOn), on));
    buttonLinks.push_back(std::make_unique<AudioProcessorValueTreeState::ButtonAttachment>(p.apvts, idOf(pLatch), latch));

    previous.setTitle("Previous pattern in the list"); next.setTitle("Next pattern in the list"); favourite.setTitle("Favourite"); info.setTitle("About this app"); fresh.setTitle("New pattern"); panic.setTitle("All notes off");
    edit.setTitle("Edit steps"); save.setTitle("Save"); remove.setTitle("Delete saved pattern"); undo.setTitle("Undo"); clear.setTitle("Clear every step"); clip.setTitle("Drag this pattern to a track as MIDI"); keep.setTitle("Save under this name"); cancel.setTitle("Cancel saving"); nameBox.setTitle("Pattern name");
    previous.onClick = [this] { list.step(-1); timerCallback(); }; next.onClick = [this] { list.step(1); timerCallback(); };
    favourite.onClick = [this] { list.toggleFavourite(proc.patternIndex()); timerCallback(); };
    info.onClick = [this] { showAbout(); }; fresh.onClick = [this] { proc.newPattern(); timerCallback(); }; panic.onClick = [this] { proc.allNotesOff(); };
    edit.onClick = [this] { proc.editSteps(); timerCallback(); if (editor.isShowing()) editor.grabKeyboardFocus(); };
    undo.onClick = [this] { proc.undo(); timerCallback(); };
    clear.onClick = [this] { if (const auto now = proc.phrase(); now && proc.ownActive()) { Phrase ph = *now; clearPhrase(ph); proc.setOwn(ph, true); } timerCallback(); };
    save.onClick = [this] { setNaming(true); }; cancel.onClick = [this] { setNaming(false); }; keep.onClick = [this] { finishSave(); };
    remove.onClick = [this] { const String name = proc.patternName(); say(proc.deletePattern(proc.patternIndex()) ? "Moved " + name + " to the " + (SystemStats::getOperatingSystemType() & SystemStats::Windows ? "Recycle Bin" : "Trash") + ". It is still playing here." : name + " could not be deleted"); timerCallback(); };
    clip.onClick = [this] { if (!clip.dragged) say("Drag this button onto a track to drop the pattern there as a MIDI clip"); }; clip.onProblem = [this](const String& t) { say(t); };
    for (Button* b : std::initializer_list<Button*> { &previous, &next, &favourite, &info, &fresh, &panic, &edit, &save, &remove, &undo, &clear, &clip }) { b->setWantsKeyboardFocus(true); addAndMakeVisible(b); }
    for (Button* b : std::initializer_list<Button*> { &keep, &cancel }) { b->setWantsKeyboardFocus(true); addChildComponent(b); }
    nameBox.setFont(font(14)); nameBox.setIndents(9, 5); nameBox.setWantsKeyboardFocus(true); nameBox.setEscapeAndReturnKeysConsumed(true); nameBox.setInputRestrictions(40); addChildComponent(nameBox);
    nameBox.onReturnKey = [this] { finishSave(); }; nameBox.onEscapeKey = [this] { setNaming(false); }; nameBox.onTextChange = [this] { repaint(kMainX, 53, kMainW, 46); };

    search.setTitle("Search patterns"); search.setTextToShowWhenEmpty("Search patterns", kSoft); search.setFont(font(14)); search.setIndents(9, 6);
    search.setWantsKeyboardFocus(true); search.setEscapeAndReturnKeysConsumed(true);
    search.onTextChange = [this] { list.setFilter(search.getText()); }; search.onEscapeKey = [this] { search.clear(); list.setFilter({}); };
    list.onView = [this] { groups.show(list.group(), list.searching()); };
    groups.onChoose = [this](const String& g) { if (list.searching()) { search.setText({}, false); list.setFilter({}); } list.setGroup(g); };
    groups.show(list.group(), false);
    addAndMakeVisible(search); addAndMakeVisible(groups); addAndMakeVisible(list); addAndMakeVisible(grid); addChildComponent(editor); addAndMakeVisible(slots); addAndMakeVisible(keys);

    setSize(kWidth, kHeight); timerCallback(); startTimerHz(30);
}

void Content::say(const String& text) { notice = text; noticeLeft = 30 * 6; repaint(kMainX - 8, kFootY - 4, kWidth - kMainX + 8, 28); }

void Content::setNaming(bool now) {
    naming = now;
    for (Component* c : std::initializer_list<Component*> { &edit, &save, &remove, &undo, &clear }) c->setVisible(!now);
    for (Component* c : std::initializer_list<Component*> { &nameBox, &keep, &cancel }) c->setVisible(now);
    if (now) { nameBox.setText(proc.suggestedName(), false); nameBox.selectAll(); if (isShowing()) nameBox.grabKeyboardFocus(); } else if (save.isShowing()) save.grabKeyboardFocus();
    repaint(kMainX, 53, kMainW, 46);
}

void Content::finishSave() {
    if (const auto problem = proc.savePattern(nameBox.getText()); problem.isNotEmpty()) { say(problem); return; }
    setNaming(false); say("Saved. It is under My patterns in every project.");
    if (list.searching()) { search.setText({}, false); list.setFilter({}); }
    list.setGroup(MinimProcessor::kMine); timerCallback();
}

// One timer. Each part repaints only when what it shows has changed.
void Content::timerCallback() {
    proc.followSlots();
    const auto ph = proc.phrase(); const bool own = ph != nullptr && proc.ownActive();
    if (own != shownOwn) { shownOwn = own; grid.setVisible(!own); editor.setVisible(own); resized(); repaint(); }
    list.tick(); if (own) editor.tick(); else grid.tick(); keys.tick(); slots.tick();
    if (own) {
        if (stepsFrom == nullptr) steps.setValue((double) ph->steps.size(), dontSendNotification);
        moveBy.setSelectedId((int) ph->scale + 1, dontSendNotification);
    }
    const String foot = noticeLeft > 0 && --noticeLeft > 0 ? notice : own ? editor.status() : String("Minim makes no sound itself: it sends MIDI. In Live, set another track's MIDI From to this track.");
    if (foot != shownFoot) { shownFoot = foot; repaint(kMainX - 8, kFootY - 4, kWidth - kMainX + 8, 28); }
    const int index = proc.patternIndex(); const bool kept = proc.isFavourite(index), fixed = ph != nullptr; const int modeNow = (int) proc.value(pMode); const String name = proc.patternName();
    edit.setEnabled(!own); clear.setEnabled(own && (!phraseEmpty(*ph) || ph->control)); undo.setEnabled(proc.canUndo()); remove.setEnabled(proc.isMine(index)); clip.setEnabled(!own || !phraseEmpty(*ph));
    if (name == shownName && index == shownIndex && fixed == shownFixed && modeNow == shownMode && kept == shownFavourite) return;
    shownName = name; shownIndex = index; shownFixed = fixed; shownMode = modeNow; shownFavourite = kept;
    favourite.setToggleState(kept, dontSendNotification); favourite.setEnabled(index >= 0); // a pattern has to have a name to be kept under
    // A sequence carries its own notes and length. Octaves belongs to the walking modes.
    mode.setEnabled(!fixed); length.setEnabled(!fixed); octaves.setEnabled(!fixed && modeNow < amChord);
    repaint(0, 0, kWidth, 52); repaint(kMainX - 8, kFieldsY - 12, kWidth - kMainX + 8, 180);
}

void Content::showAbout() {
    PopupMenu m; m.setLookAndFeel(&look);
    m.addSectionHeader("Minim " JucePlugin_VersionString); m.addItem("Made by FintonLabs", [] { URL("https://fintonlabs.com").launchInDefaultBrowser(); });
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(info));
}

void Content::paint(Graphics& g) {
    g.fillAll(kGround);
    g.setColour(kText); g.setFont(font(22, true)); g.drawText("Minim", 16, 12, 80, 28, Justification::centredLeft);
    g.setColour(kSoft); g.setFont(font(13)); g.drawText("by Fintonlabs", 86, 17, 120, 20, Justification::centredLeft);
    const int index = shownIndex;
    const String kind = proc.isMine(index) ? String("your pattern") : index >= 0 ? proc.patternInfo(index).group : proc.chosen().isNotEmpty() ? String("changed, not saved") : shownOwn ? String("your own steps, not saved") : String("your own grid, not saved");
    g.setColour(kText); g.setFont(font(17, true)); g.drawText(shownName, kMainX + 112, 12, 330, 28, Justification::centredLeft);
    const float nameW = GlyphArrangement::getStringWidth(font(17, true), shownName);
    g.setColour(kSoft); g.setFont(font(14)); g.drawText(kind, kMainX + 112 + jmin(330, roundToInt(nameW)) + 12, 13, 170, 28, Justification::centredLeft);
    g.setColour(kLine); g.fillRect(0, 52, kWidth, 1); g.fillRect(kMainX - 20, 53, 1, kHeight - 53); g.fillRect(12 + kGroupsW + 6, 102, 1, kHeight - 114);
    g.setFont(font(13));
    for (const auto& f : fields) if (const Place at = f.at[shownOwn]; at.column >= 0) { g.setColour(kSoft.withAlpha(f.control->isEnabled() ? 1.0f : 0.45f)); g.drawText(f.label, columnX(at.column), kFieldsY + at.row * kRowPitch, kColW + 12, 16, Justification::centredLeft, false); }
    if (naming) {
        const String problem = proc.nameProblem(nameBox.getText());
        g.setColour(kSoft); g.drawText(problem.isNotEmpty() ? problem : proc.findMine(MinimProcessor::cleanName(nameBox.getText())) >= 0 ? String("Replaces the one you saved") : String(), kMainX + 358, kBarY, 208, 28, Justification::centredLeft, true);
    }
    g.setColour(noticeLeft > 0 ? kText : kSoft); g.drawText(shownFoot, kMainX, kFootY, kMainW - 206, 18, Justification::centredLeft, true);
    g.setColour(kHold); g.fillRect(kMainX + kMainW - 196, kFootY + 5, 10, 10); g.setColour(kPlay); g.fillRect(kMainX + kMainW - 96, kFootY + 5, 10, 10);
    g.setColour(kSoft); g.drawText("keys held", kMainX + kMainW - 180, kFootY, 70, 18, Justification::centredLeft, false); g.drawText("notes sent", kMainX + kMainW - 80, kFootY, 80, 18, Justification::centredLeft, false);
}

void Content::resized() {
    previous.setBounds(kMainX, 12, 30, 28); next.setBounds(kMainX + 36, 12, 30, 28); favourite.setBounds(kMainX + 72, 12, 30, 28);
    info.setBounds(kWidth - 46, 12, 30, 28); on.setBounds(kWidth - 196, 12, 56, 28); latch.setBounds(kWidth - 132, 12, 74, 28);
    search.setBounds(12, 64, kMainX - 44, 30); groups.setBounds(12, 102, kGroupsW, kHeight - 114);
    list.setBounds(12 + kGroupsW + 14, 102, kMainX - 20 - (12 + kGroupsW + 14), kHeight - 114);
    grid.setBounds(kMainX, kGridY, kMainW, kFieldsY - 14 - kGridY); editor.setBounds(kMainX, kGridY, kMainW, kFieldsY - 12 - kGridY); slots.setBounds(kMainX, kSlotsY, kMainW, 28);
    for (const auto& f : fields) { const Place at = f.at[shownOwn]; f.control->setVisible(at.column >= 0); if (at.column >= 0) f.control->setBounds(columnX(at.column), kFieldsY + at.row * kRowPitch + 18, kColW, 28); }
    fresh.setVisible(!shownOwn); fresh.setBounds(columnX(3), kFieldsY + kRowPitch + 18, kColW, 28);
    int x = kMainX; for (auto [button, w] : std::initializer_list<std::pair<Component*, int>> { { &edit, 92 }, { &save, 64 }, { &remove, 70 }, { &undo, 64 }, { &clear, 64 } }) { button->setBounds(x, kBarY, w, 28); x += w + 6; }
    nameBox.setBounds(kMainX, kBarY, 212, 28); keep.setBounds(kMainX + 218, kBarY, 62, 28); cancel.setBounds(kMainX + 286, kBarY, 66, 28);
    panic.setBounds(kMainX + kMainW - 108, kBarY, 108, 28); clip.setBounds(kMainX + kMainW - 220, kBarY, 106, 28);
    keys.setBounds(kMainX, kKeysY, kMainW, 66);
}

MinimEditor::MinimEditor(MinimProcessor& p) : AudioProcessorEditor(p), content(p), proc(p) {
    addAndMakeVisible(content); const int w = p.editorWidth.load();
    const double shape = (double) Content::kWidth / Content::kHeight;
    setResizable(true, true); setResizeLimits(MinimProcessor::kMinWidth, roundToInt(MinimProcessor::kMinWidth / shape), MinimProcessor::kMaxWidth, roundToInt(MinimProcessor::kMaxWidth / shape));
    getConstrainer()->setFixedAspectRatio(shape);
    setSize(w, roundToInt(w / shape));
}
void MinimEditor::paint(Graphics& g) { g.fillAll(kGround); }
void MinimEditor::resized() { content.setTransform(AffineTransform::scale((float) getWidth() / Content::kWidth)); proc.editorWidth = getWidth(); }
