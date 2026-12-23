#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <memory>
#include <vector>

#include "dsp/MelodyMap.h"
#include "dsp/PitchEngine.h"
#include "dsp/VocalChain.h"

//==============================================================================
/** VoxTune: vocal pitch correction (to scale / MIDI input / MIDI file) + studio vocal chain. */
class VoxTuneAudioProcessor : public juce::AudioProcessor
{
public:
    VoxTuneAudioProcessor();
    ~VoxTuneAudioProcessor() override;

    //==========================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==========================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    //==========================================================================
    const juce::String getName() const override { return "VoxTune"; }

    bool acceptsMidi()  const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

    //==========================================================================
    // Presets are exposed as host "programs"
    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    //==========================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==========================================================================
    // MIDI file target (message thread only)
    struct MidiFileInfo
    {
        juce::String name;
        int    numTracks = 0;
        int    numNotes  = 0;      // notes in the selected track(s)
        double seconds   = 0.0;
        bool   loaded    = false;
        bool   missing   = false;
    };

    bool loadMidiFile (const juce::File& file);
    void clearMidiFile();
    void rebuildMelodyIfTrackChanged();
    MidiFileInfo getMidiFileInfo() const { return midiInfo; }

    //==========================================================================
    juce::AudioProcessorValueTreeState apvts;

    /** Values published by the audio thread and polled by the editor. */
    struct LiveState
    {
        std::atomic<float> detectedHz     { 0.0f };
        std::atomic<float> detectionMidi  { 0.0f };
        std::atomic<float> outMidi        { 0.0f };
        std::atomic<float> targetMidi     { 0.0f };
        std::atomic<float> confidence     { 0.0f };
        std::atomic<float> inputRms       { 0.0f };
        std::atomic<float> compReduction  { 0.0f };
        std::atomic<float> deessReduction { 0.0f };
        std::atomic<float> outputPeak     { 0.0f };
        std::atomic<bool>  voiced         { false };
        std::atomic<bool>  externalActive { false };
    };
    LiveState live;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

private:
    //==========================================================================
    void rebuildMelody();
    void applyPreset (int index);

    voxtune::PitchEngine engine;
    voxtune::VocalChain  chain;
    juce::AudioParameterBool* bypassParam = nullptr;

    // live MIDI input -> delayed note events
    struct NoteEvent { int64_t time = 0; int note = -1; };
    static constexpr int kQueueSize = 512;
    std::array<NoteEvent, kQueueSize> eventQueue {};
    int64_t queueHead = 0, queueTail = 0;
    std::array<bool, 128> heldNotes {};
    int     delayedNote = -1;
    int64_t sampleCounter = 0;

    // MIDI file melody (shared with the audio thread through a try-lock)
    juce::SpinLock melodyLock;
    std::shared_ptr<const voxtune::MelodyMap> melody;
    std::shared_ptr<const voxtune::MelodyMap> audioMelody;                 // audio thread copy
    std::vector<std::shared_ptr<const voxtune::MelodyMap>> retiredMelodies; // keeps old maps alive
    std::vector<std::vector<voxtune::MelodyNote>> trackNotes;
    MidiFileInfo midiInfo;
    int lastTrackSelection = -1;

    int currentProgram = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VoxTuneAudioProcessor)
};
