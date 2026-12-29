// MIT License - Copyright (c) fintonlabs.com
#pragma once
#include "Arp.h"
#include "Generate.h"
#include "Patterns.h"
#include <juce_audio_utils/juce_audio_utils.h>

// An instrument that makes no sound of its own: keys in, the pattern's notes out as MIDI for whatever is listening.
class MinimProcessor : public juce::AudioProcessor, private juce::AsyncUpdater {
public:
    MinimProcessor();
    ~MinimProcessor() override { cancelPendingUpdate(); }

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
    juce::String patternName() const { const int i = patternIndex(); return i < 0 ? juce::String("Custom") : juce::String(minim::namedPatterns()[(size_t) i].name); }
    void newPattern();                        // writes a fresh grid in the chosen style
    void allNotesOff() { stopAll.store(true); }
    const minim::Phrase* phrase() const { const auto& all = minim::phrases(); const int i = (int) value(minim::pPhrase); return i >= 1 && i <= (int) all.size() && !all[(size_t) (i - 1)].steps.empty() ? &all[(size_t) (i - 1)] : nullptr; }

    juce::AudioProcessorValueTreeState apvts;

    // Favourites are kept by name in one small file, so every project and every copy of Minim shares them.
    static juce::File& favouritesFile();      // the tests point this somewhere else
    void loadFavourites();
    bool isFavourite(int index) const { return juce::isPositiveAndBelow(index, (int) minim::namedPatterns().size()) && favourites.contains(minim::namedPatterns()[(size_t) index].name); }
    void toggleFavourite(int index);
    int favouriteCount() const { int n = 0; for (int i = 0; i < (int) minim::namedPatterns().size(); ++i) n += isFavourite(i); return n; }
    bool favouritesSaved = true;              // false when the file could not be written: the window says so
    juce::String browse() const { return apvts.state.getProperty("group").toString(); }   // the group the pattern list was left showing: saved with the session
    void setBrowse(const juce::String& g) { apvts.state.setProperty("group", g, nullptr); }

    minim::Player player;
    std::atomic<int> editorWidth { 1220 };
    static constexpr int kMinWidth = 915, kMaxWidth = 2440;

private:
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

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MinimProcessor)
};
