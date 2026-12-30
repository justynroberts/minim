// MIT License - Copyright (c) fintonlabs.com
#pragma once
#include "Arp.h"
#include "Generate.h"
#include "Own.h"
#include "Patterns.h"
#include "Slots.h"
#include <juce_audio_utils/juce_audio_utils.h>

// An instrument that makes no sound of its own: keys in, the pattern's notes out as MIDI for whatever is listening.
class MinimProcessor : public juce::AudioProcessor, private juce::AsyncUpdater, private juce::Timer {
public:
    MinimProcessor();
    ~MinimProcessor() override { stopTimer(); cancelPendingUpdate(); }

    void prepareToPlay(double sampleRate, int) override { player.prepare(sampleRate); }
    void releaseResources() override {}
    void reset() override { stopAll.store(true); }
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Minim"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }

    // The host's programs are the factory patterns.
    int getNumPrograms() override { return (int) minim::namedPatterns().size(); }
    int getCurrentProgram() override { return program; }
    void setCurrentProgram(int) override;
    const juce::String getProgramName(int i) override { return juce::isPositiveAndBelow(i, getNumPrograms()) ? minim::namedPatterns()[(size_t) i].name : ""; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    // ---- for the window and the tests; message thread ----
    float value(int id) const { return raw[(size_t) id]->load(); }
    void setValue(int id, float plain);
    void loadPattern(int index);
    void stepPattern(int delta);
    int patternIndex() const;                 // -1 once the grid or its settings have been edited
    juce::String patternName() const { const int i = patternIndex(); if (i >= 0) return patternInfo(i).name; const auto c = chosen(); return c.isEmpty() ? juce::String("Custom") : c; }
    void newPattern();                        // writes a fresh grid in the chosen style
    void allNotesOff() { stopAll.store(true); }
    // The sequence that is playing, a factory one or the player's own, or null while it is the grid.
    std::shared_ptr<const minim::Phrase> phrase() const;
    bool ownActive() const { return (int) value(minim::pPhrase) == minim::kOwnPhrase && phrase() != nullptr; }

    // ---- the player's own sequence ----
    void editSteps();                                        // copies whatever is playing into the step editor
    void setOwn(const minim::Phrase&, bool newGesture);      // one undo step for each gesture, not for each pixel of a drag
    bool canUndo() const { return !history.empty(); }
    void undo();

    // ---- patterns the player has saved: one small text file each, shared by every project ----
    // Their indexes follow the factory patterns', and change when the folder does.
    struct Saved { juce::String name; juce::File file; std::array<float, minim::kNumParams> v {}; minim::Phrase phrase = minim::blankPhrase(); bool sequence = false; };
    struct Info { juce::String name, group; int steps; };    // steps: 0 for a grid
    static juce::File patternsFolder() { return favouritesFile().getSiblingFile("Patterns"); }
    static const juce::String kMine;
    int patternCount() const { return (int) minim::namedPatterns().size() + (int) saved.size(); }
    bool isMine(int index) const { return index >= (int) minim::namedPatterns().size() && index < patternCount(); }
    Info patternInfo(int index) const;
    int findMine(const juce::String& name) const;            // an index, or -1
    void loadSaved();
    juce::String chosen() const { const juce::ScopedLock l(ownLock); return chosenName; } // the saved pattern this one is, or was before it was edited
    juce::String suggestedName() const;
    static juce::String cleanName(const juce::String&);
    juce::String nameProblem(const juce::String& name) const; // empty when it can be used
    juce::String savePattern(const juce::String& name);      // empty when it worked, or else why not
    bool deletePattern(int index);
    int unreadable = 0, savedVersion = 0;
    static bool useTrash;                                    // the tests leave the user's Trash alone

    // ---- eight patterns to change between while playing ----
    // The settings and steps in the window are always those of the slot that is playing, so whatever is changed stays in it.
    int slot() const { return current; }
    int waitingSlot() const { return slots.dispPending.load(std::memory_order_relaxed); }
    bool slotFilled(int i) const { return i == current || filled[(size_t) i].filled; }
    juce::String slotName(int i) const { return i == current ? patternName() : filled[(size_t) i].name; }
    enum class Chose { nothing, now, waiting, copied };
    Chose chooseSlot(int i);                                 // an empty one starts as a copy of what is playing
    void emptySlot(int i);
    void followSlots();                                      // brings the parameters up to a change made by a key

    juce::File writeClip(juce::String& problem);             // the pattern as a MIDI file, for the chord held now

    juce::AudioProcessorValueTreeState apvts;

    // Favourites are kept by name in one small file, so every project and every copy of Minim shares them.
    static juce::File& favouritesFile();      // the tests point this somewhere else
    void loadFavourites();
    bool isFavourite(int index) const { return juce::isPositiveAndBelow(index, patternCount()) && favourites.contains(patternInfo(index).name); }
    void toggleFavourite(int index);
    bool writeFavourites();
    int favouriteCount() const { int n = 0; for (int i = 0; i < patternCount(); ++i) n += isFavourite(i); return n; }
    bool favouritesSaved = true;              // false when the file could not be written: the window says so
    juce::String browse() const { return apvts.state.getProperty("group").toString(); }   // the group the pattern list was left showing: saved with the session
    void setBrowse(const juce::String& g) { apvts.state.setProperty("group", g, nullptr); }

    minim::Player player;
    minim::Slots slots;
    std::atomic<int> editorWidth { 1220 };
    static constexpr int kMinWidth = 915, kMaxWidth = 2440;

private:
    struct Before { bool everything, range; std::array<float, minim::kNumParams> v; std::shared_ptr<const minim::Phrase> own; juce::String chosen, origin; int slot; int emptied = -1; };
    static bool storesParam(int id, bool sequence) { minim::NamedPattern np {}; np.phrase = sequence ? minim::kOwnPhrase : 0; return np.sets(id); }
    static bool readSaved(const juce::File&, Saved&);
    bool matches(const Saved&, const float* params) const;
    struct SlotData { bool filled = false; std::array<float, minim::kNumParams> v {}; std::shared_ptr<const minim::Phrase> own = std::make_shared<minim::Phrase>(minim::blankPhrase()); juce::String name, chosen, origin; };
    SlotData playing() const;
    void keepSlot(int i, const SlotData&);                   // in the list, and in the copy on its way to the audio thread
    void leaveSlot() { keepSlot(current, playing()); }
    void loadSlot(int i);
    void adoptSlot(int i);
    static juce::String slotText(const SlotData&);
    static bool readSlot(const juce::String&, SlotData&);
    void timerCallback() override { followSlots(); }
    void remember(bool everything, bool range = false);
    void replaceOwn(std::shared_ptr<const minim::Phrase>);
    void choose(const juce::String& name) { const juce::ScopedLock l(ownLock); chosenName = name; }
    std::array<float, minim::kNumParams> values() const { std::array<float, minim::kNumParams> v; for (int i = 0; i < minim::kNumParams; ++i) v[(size_t) i] = value(i); return v; }

    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    void handleAsyncUpdate() override { setCurrentProgram(pending.load()); }
    void send(juce::MidiBuffer& to);

    std::vector<std::atomic<float>*> raw;
    std::vector<juce::RangedAudioParameter*> ranged;
    minim::MidiOut out;
    juce::MidiBuffer made;
    std::atomic<int> program { 0 }, pending { 0 };
    std::atomic<bool> stopAll { false };
    juce::StringArray favourites;
    uint32_t seed = 0;

    juce::CriticalSection ownLock;                           // hosts save and restore off the message thread. Never taken on the audio thread
    std::shared_ptr<const minim::Phrase> own = std::make_shared<minim::Phrase>(minim::blankPhrase());
    juce::String chosenName, origin;
    juce::SpinLock audioLock;                                // the audio thread only ever tries it
    minim::Phrase forAudio = minim::blankPhrase(); bool ownChanged = false;
    // Slots on their way to the audio thread, under audioLock with the rest.
    std::array<minim::SlotCopy, minim::kSlots> slotsForAudio; uint32_t slotsChanged = 0; int askedFor = -1, adopted = -1;
    std::array<SlotData, minim::kSlots> filled; std::vector<SlotData> thrownAway; int current = 0; uint32_t seen = 0; // filled[current] is out of date: playing() has it
    std::atomic<juce::uint32> lastBlock { 0 };
    std::vector<Before> history;
    std::vector<Saved> saved;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MinimProcessor)
};
