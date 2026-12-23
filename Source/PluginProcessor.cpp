#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

//==============================================================================
// Presets (only the values that differ from the defaults are listed)
//==============================================================================
namespace
{
    struct PresetValue { const char* id; float value; };
    struct Preset      { const char* name; std::vector<PresetValue> values; };

    // Parameters that a preset resets before applying its own values
    // (key / scale / target / MIDI settings are never touched by presets)
    const char* const kPresetResetIds[] =
    {
        "retune", "amount", "tolerance", "mix",
        "hpf", "gate", "deess", "eqLow", "eqMud", "eqPres", "eqAir",
        "compThresh", "compRatio", "compAttack", "compRelease", "compMakeup", "sat",
        "double", "revMix", "revDecay", "revPre", "revTone",
        "dlyMix", "dlyTime", "dlyFb", "gain"
    };

    const std::vector<Preset>& getPresets()
    {
        static const std::vector<Preset> presets =
        {
            { "Init", {} },

            { "Natural Polish", {
                { "retune", 80 }, { "amount", 70 }, { "tolerance", 15 },
                { "hpf", 80 }, { "eqAir", 1.5f },
                { "compRatio", 2.0f }, { "compThresh", -16 }, { "compMakeup", 2 },
                { "revMix", 8 }, { "revDecay", 40 } } },

            { "Pop Vocal", {
                { "retune", 20 }, { "amount", 100 }, { "tolerance", 5 },
                { "hpf", 100 }, { "gate", -55 }, { "deess", 40 },
                { "eqMud", -2.5f }, { "eqPres", 2.0f }, { "eqAir", 3.0f },
                { "compRatio", 3.5f }, { "compThresh", -20 }, { "compAttack", 8 }, { "compRelease", 90 }, { "compMakeup", 4 },
                { "sat", 15 }, { "double", 20 },
                { "revMix", 14 }, { "revDecay", 45 }, { "dlyMix", 8 }, { "dlyTime", 1 }, { "dlyFb", 25 } } },

            { "Trap Tune", {
                { "retune", 0 }, { "amount", 100 }, { "tolerance", 0 },
                { "hpf", 110 }, { "deess", 35 },
                { "eqLow", -1.0f }, { "eqPres", 2.5f }, { "eqAir", 2.0f },
                { "compRatio", 4.0f }, { "compThresh", -22 }, { "compAttack", 5 }, { "compRelease", 70 }, { "compMakeup", 5 },
                { "sat", 20 }, { "double", 30 },
                { "revMix", 18 }, { "revDecay", 60 }, { "revPre", 30 },
                { "dlyMix", 15 }, { "dlyTime", 4 }, { "dlyFb", 40 } } },

            { "Rock Vocal", {
                { "retune", 40 }, { "amount", 85 }, { "tolerance", 8 },
                { "hpf", 90 }, { "eqLow", 1.0f }, { "eqMud", -2.0f }, { "eqPres", 3.0f },
                { "compRatio", 4.0f }, { "compThresh", -22 }, { "compAttack", 4 }, { "compRelease", 80 }, { "compMakeup", 5 },
                { "sat", 35 }, { "double", 10 }, { "revMix", 8 }, { "revDecay", 35 } } },

            { "Ballad", {
                { "retune", 120 }, { "amount", 80 }, { "tolerance", 10 },
                { "hpf", 80 }, { "eqLow", 1.0f }, { "eqMud", -1.0f }, { "eqAir", 2.0f },
                { "compRatio", 2.5f }, { "compThresh", -18 }, { "compAttack", 15 }, { "compRelease", 150 }, { "compMakeup", 3 },
                { "double", 15 },
                { "revMix", 25 }, { "revDecay", 70 }, { "revPre", 35 }, { "revTone", 60 },
                { "dlyMix", 8 }, { "dlyTime", 3 }, { "dlyFb", 30 } } },

            { "Voice-over (no tuning)", {
                { "amount", 0 },
                { "hpf", 90 }, { "gate", -52 }, { "deess", 30 },
                { "eqLow", 2.0f }, { "eqMud", -2.0f }, { "eqPres", 2.0f },
                { "compRatio", 3.5f }, { "compThresh", -20 }, { "compMakeup", 5 }, { "sat", 10 } } },
        };
        return presets;
    }

    juce::String percentText (float v, int) { return juce::String (juce::roundToInt (v)); }
}

//==============================================================================
VoxTuneAudioProcessor::VoxTuneAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    bypassParam = dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter ("bypass"));
}

VoxTuneAudioProcessor::~VoxTuneAudioProcessor()
{
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout VoxTuneAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    const auto addFloat = [&params] (const char* id, const char* name, float lo, float hi, float step,
                                     float def, const char* label, float skew = 1.0f,
                                     std::function<juce::String (float, int)> text = nullptr)
    {
        auto attrs = juce::AudioParameterFloatAttributes().withLabel (label);
        if (text) attrs = attrs.withStringFromValueFunction (text);
        params.push_back (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (lo, hi, step, skew), def, attrs));
    };

    const auto addChoice = [&params] (const char* id, const char* name, const juce::StringArray& items, int def)
    {
        params.push_back (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def));
    };

    const auto addBool = [&params] (const char* id, const char* name, bool def)
    {
        params.push_back (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def));
    };

    // ---- pitch -------------------------------------------------------------------
    addChoice ("target", "Target", { "Scale", "MIDI Input", "MIDI File" }, 0);

    juce::StringArray keys { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    addChoice ("key", "Key", keys, 0);

    int numScales = 0;
    const voxtune::ScaleInfo* scales = voxtune::getScaleTable (numScales);
    juce::StringArray scaleNames;
    for (int i = 0; i < numScales; ++i)
        scaleNames.add (scales[i].name);
    addChoice ("scale", "Scale", scaleNames, 1);

    addFloat ("retune",    "Retune Speed",       0.0f, 400.0f, 0.1f, 25.0f, "ms", 0.4f);
    addFloat ("amount",    "Correction Amount",  0.0f, 100.0f, 0.1f, 100.0f, "%");
    addFloat ("tolerance", "Tolerance",          0.0f, 50.0f,  0.5f, 0.0f,  "ct");
    addFloat ("mix",       "Pitch Mix",          0.0f, 100.0f, 0.1f, 100.0f, "%");
    params.push_back (std::make_unique<juce::AudioParameterInt> (
        juce::ParameterID { "transpose", 1 }, "Transpose", -12, 12, 0));
    addBool ("formant", "Preserve Formants", true);
    addBool ("octave",  "Octave Match",      true);

    juce::StringArray tracks { "All tracks" };
    for (int i = 1; i <= 32; ++i) tracks.add ("Track " + juce::String (i));
    addChoice ("midiTrack", "MIDI Track", tracks, 0);
    addFloat ("midiOffset", "MIDI Offset", -500.0f, 500.0f, 1.0f, 0.0f, "ms");

    // ---- tone ----------------------------------------------------------------------
    addFloat ("hpf",  "High-pass",     20.0f, 300.0f, 1.0f, 80.0f, "Hz", 0.4f);
    addFloat ("gate", "Gate",          -80.0f, -20.0f, 0.5f, -80.0f, "dB", 1.0f,
              [] (float v, int) { return v <= -79.5f ? juce::String ("Off") : juce::String (v, 1); });
    addFloat ("deess",   "De-esser",   0.0f, 100.0f, 0.5f, 0.0f, "%", 1.0f, percentText);
    addFloat ("eqLow",   "EQ Low",     -12.0f, 12.0f, 0.1f, 0.0f, "dB");
    addFloat ("eqMud",   "EQ Mud",     -12.0f, 12.0f, 0.1f, 0.0f, "dB");
    addFloat ("eqPres",  "EQ Presence", -12.0f, 12.0f, 0.1f, 0.0f, "dB");
    addFloat ("eqAir",   "EQ Air",     -12.0f, 12.0f, 0.1f, 0.0f, "dB");
    addFloat ("compThresh",  "Comp Threshold", -40.0f, 0.0f, 0.5f, -18.0f, "dB");
    addFloat ("compRatio",   "Comp Ratio",     1.0f, 10.0f, 0.1f, 1.0f, ":1", 1.0f,
              [] (float v, int) { return v < 1.05f ? juce::String ("Off") : juce::String (v, 1); });
    addFloat ("compAttack",  "Comp Attack",    0.5f, 50.0f, 0.1f, 10.0f, "ms", 0.5f);
    addFloat ("compRelease", "Comp Release",   20.0f, 500.0f, 1.0f, 100.0f, "ms", 0.5f);
    addFloat ("compMakeup",  "Comp Makeup",    0.0f, 18.0f, 0.1f, 0.0f, "dB");
    addFloat ("sat",     "Saturation", 0.0f, 100.0f, 0.5f, 0.0f, "%", 1.0f, percentText);

    // ---- fx -------------------------------------------------------------------------
    addFloat ("double",  "Doubler",    0.0f, 100.0f, 0.5f, 0.0f, "%", 1.0f, percentText);
    addFloat ("revMix",  "Reverb Mix", 0.0f, 100.0f, 0.5f, 0.0f, "%", 1.0f, percentText);
    addFloat ("revDecay", "Reverb Decay", 0.0f, 100.0f, 0.5f, 50.0f, "%", 1.0f, percentText);
    addFloat ("revPre",  "Reverb Pre-delay", 0.0f, 100.0f, 0.5f, 20.0f, "ms");
    addFloat ("revTone", "Reverb Damping",   0.0f, 100.0f, 0.5f, 50.0f, "%", 1.0f, percentText);
    addFloat ("dlyMix",  "Delay Mix",  0.0f, 100.0f, 0.5f, 0.0f, "%", 1.0f, percentText);
    addChoice ("dlyTime", "Delay Time", { "1/16", "1/8", "1/8 dotted", "1/4", "1/4 dotted", "1/2" }, 1);
    addFloat ("dlyFb",   "Delay Feedback", 0.0f, 90.0f, 0.5f, 30.0f, "%", 1.0f, percentText);
    addFloat ("gain",    "Output Gain", -12.0f, 12.0f, 0.1f, 0.0f, "dB");
    addBool  ("bypass",  "Bypass", false);

    return { params.begin(), params.end() };
}

//==============================================================================
void VoxTuneAudioProcessor::prepareToPlay (double sampleRate, int /*samplesPerBlock*/)
{
    engine.prepare (sampleRate);
    chain.prepare (sampleRate);
    setLatencySamples (engine.getLatencySamples() + chain.getLatencySamples());

    queueHead = queueTail = 0;
    heldNotes.fill (false);
    delayedNote = -1;
    sampleCounter = 0;

    live.detectedHz.store (0.0f);
    live.detectionMidi.store (0.0f);
    live.outMidi.store (0.0f);
    live.targetMidi.store (0.0f);
    live.confidence.store (0.0f);
    live.inputRms.store (0.0f);
    live.compReduction.store (0.0f);
    live.deessReduction.store (0.0f);
    live.outputPeak.store (0.0f);
    live.voiced.store (false);
    live.externalActive.store (false);
}

void VoxTuneAudioProcessor::releaseResources()
{
    engine.reset();
    chain.reset();
}

bool VoxTuneAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& mainIn  = layouts.getMainInputChannelSet();
    const auto& mainOut = layouts.getMainOutputChannelSet();

    if (mainIn != mainOut)
        return false;

    return mainOut == juce::AudioChannelSet::mono()
        || mainOut == juce::AudioChannelSet::stereo();
}

//==============================================================================
void VoxTuneAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    const int numInputChannels  = getTotalNumInputChannels();
    const int numOutputChannels = getTotalNumOutputChannels();
    const int numSamples        = buffer.getNumSamples();

    for (int i = numInputChannels; i < numOutputChannels; ++i)
        buffer.clear (i, 0, numSamples);

    if (numInputChannels < 1 || numSamples <= 0)
        return;

    const auto fetch = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };

    // ---- parameters ------------------------------------------------------------------
    const bool bypass = bypassParam != nullptr && bypassParam->get();
    const int  targetMode = juce::roundToInt (fetch ("target"));          // 0 scale, 1 MIDI in, 2 MIDI file

    voxtune::EngineParams ep;
    ep.retuneMs         = fetch ("retune");
    ep.amount           = fetch ("amount") * 0.01f;
    ep.toleranceCents   = fetch ("tolerance");
    ep.mix              = fetch ("mix") * 0.01f;
    ep.gainDb           = 0.0f;
    ep.transpose        = juce::roundToInt (fetch ("transpose"));
    ep.key              = juce::roundToInt (fetch ("key"));
    ep.scale            = juce::roundToInt (fetch ("scale"));
    ep.bypass           = bypass;
    ep.preserveFormants = fetch ("formant") > 0.5f;
    ep.targetSource     = targetMode == 0 ? 0 : 1;
    ep.octaveMatch      = fetch ("octave") > 0.5f;

    // host info
    double bpm = 120.0, hostTime = 0.0;
    bool playing = false, haveTime = false;
    if (auto* ph = getPlayHead())
    {
        if (const auto pos = ph->getPosition())
        {
            if (const auto b = pos->getBpm())  bpm = *b;
            playing = pos->getIsPlaying();
            if (const auto t = pos->getTimeInSeconds()) { hostTime = *t; haveTime = true; }
        }
    }

    voxtune::ChainParams cp;
    cp.hpfHz         = fetch ("hpf");
    cp.gateThreshDb  = fetch ("gate");
    cp.deess         = fetch ("deess") * 0.01f;
    cp.eqLowDb       = fetch ("eqLow");
    cp.eqMudDb       = fetch ("eqMud");
    cp.eqPresDb      = fetch ("eqPres");
    cp.eqAirDb       = fetch ("eqAir");
    cp.compThreshDb  = fetch ("compThresh");
    cp.compRatio     = fetch ("compRatio");
    cp.compAttackMs  = fetch ("compAttack");
    cp.compReleaseMs = fetch ("compRelease");
    cp.compMakeupDb  = fetch ("compMakeup");
    cp.saturation    = fetch ("sat") * 0.01f;
    cp.doubler       = fetch ("double") * 0.01f;
    cp.revMix        = fetch ("revMix") * 0.01f;
    cp.revDecay      = fetch ("revDecay") * 0.01f;
    cp.revPreMs      = fetch ("revPre");
    cp.revTone       = fetch ("revTone") * 0.01f;
    cp.dlyMix        = fetch ("dlyMix") * 0.01f;
    cp.dlyDivision   = juce::roundToInt (fetch ("dlyTime"));
    cp.dlyFeedback   = fetch ("dlyFb") * 0.01f;
    cp.bpm           = bpm;
    cp.outGainDb     = fetch ("gain");
    cp.bypass        = bypass;

    const float midiOffsetSec = fetch ("midiOffset") * 0.001f;

    const int numCh = juce::jmin (2, numInputChannels);
    float* ptrs[2] = { buffer.getWritePointer (0), numCh > 1 ? buffer.getWritePointer (1) : nullptr };

    // ---- pre chain (high-pass, gate) --------------------------------------------------
    chain.processPre (ptrs, numCh, numSamples, cp);

    // ---- live MIDI input -> delayed note events -------------------------------------
    const int analysisDelay = engine.getAnalysisDelaySamples();

    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();

        if (msg.isNoteOn())                                   heldNotes[(size_t) msg.getNoteNumber()] = true;
        else if (msg.isNoteOff())                             heldNotes[(size_t) msg.getNoteNumber()] = false;
        else if (msg.isAllNotesOff() || msg.isAllSoundOff())  heldNotes.fill (false);
        else                                                  continue;

        int effective = -1;
        for (int k = 127; k >= 0; --k)
            if (heldNotes[(size_t) k]) { effective = k; break; }

        if (queueTail - queueHead >= kQueueSize)
            ++queueHead;

        auto& ev = eventQueue[(size_t) (queueTail % kQueueSize)];
        ev.time = sampleCounter + meta.samplePosition + analysisDelay;
        ev.note = effective;
        ++queueTail;
    }

    // ---- melody from MIDI file (try-lock swap) ----------------------------------------
    {
        const juce::SpinLock::ScopedTryLockType lock (melodyLock);
        if (lock.isLocked())
            audioMelody = melody;
    }

    // ---- pitch engine in small chunks so that the target note follows the music -----------
    const double sr = engine.getSampleRate();
    constexpr int chunk = 64;
    float lastExt = -1.0f;

    for (int start = 0; start < numSamples; start += chunk)
    {
        const int len = juce::jmin (chunk, numSamples - start);
        const int64_t tAbs = sampleCounter + start;

        while (queueHead < queueTail && eventQueue[(size_t) (queueHead % kQueueSize)].time <= tAbs)
        {
            delayedNote = eventQueue[(size_t) (queueHead % kQueueSize)].note;
            ++queueHead;
        }

        float ext = -1.0f;
        if (targetMode == 1)
        {
            if (delayedNote >= 0) ext = (float) delayedNote;
        }
        else if (targetMode == 2 && audioMelody != nullptr && playing && haveTime)
        {
            const double t = hostTime + (double) (start - analysisDelay) / sr + (double) midiOffsetSec;
            const int pitch = audioMelody->pitchAt (t);
            if (pitch >= 0) ext = (float) pitch;
        }

        ep.externalMidi = ext;
        lastExt = ext;

        const float* inP[2]  = { ptrs[0] + start, numCh > 1 ? ptrs[1] + start : nullptr };
        float*       outP[2] = { ptrs[0] + start, numCh > 1 ? ptrs[1] + start : nullptr };
        engine.processBlock (inP, outP, numCh, len, ep);
    }

    sampleCounter += numSamples;
    juce::ignoreUnused (lastExt);

    // ---- post chain (de-esser ... limiter) --------------------------------------------
    chain.processPost (ptrs, numCh, numSamples, cp);

    // ---- publish values for the editor -----------------------------------------------
    const auto snap = engine.getSnapshot();
    live.detectedHz.store (snap.detectedHz);
    live.detectionMidi.store (snap.detectionMidi);
    live.outMidi.store (snap.outMidi);
    live.targetMidi.store (snap.targetMidi);
    live.confidence.store (snap.confidence);
    live.inputRms.store (snap.inputRms);
    live.voiced.store (snap.voiced);
    live.externalActive.store (snap.externalActive);
    live.compReduction.store (chain.getCompressorReductionDb());
    live.deessReduction.store (chain.getDeEsserReductionDb());
    live.outputPeak.store (chain.getOutputPeak());
}

//==============================================================================
// Presets
//==============================================================================
int VoxTuneAudioProcessor::getNumPrograms()
{
    return (int) getPresets().size();
}

const juce::String VoxTuneAudioProcessor::getProgramName (int index)
{
    const auto& p = getPresets();
    return (index >= 0 && index < (int) p.size()) ? juce::String (p[(size_t) index].name) : juce::String();
}

void VoxTuneAudioProcessor::setCurrentProgram (int index)
{
    if (index < 0 || index >= getNumPrograms())
        return;

    currentProgram = index;
    applyPreset (index);
}

void VoxTuneAudioProcessor::applyPreset (int index)
{
    const auto& preset = getPresets()[(size_t) index];

    const auto set = [this] (const char* id, float normalised)
    {
        if (auto* p = apvts.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, normalised));
            p->endChangeGesture();
        }
    };

    for (const char* id : kPresetResetIds)
        if (auto* p = apvts.getParameter (id))
            set (id, p->getDefaultValue());

    for (const auto& v : preset.values)
        if (auto* p = apvts.getParameter (v.id))
            set (v.id, p->convertTo0to1 (v.value));
}

//==============================================================================
// MIDI file handling
//==============================================================================
bool VoxTuneAudioProcessor::loadMidiFile (const juce::File& file)
{
    trackNotes.clear();
    midiInfo = {};
    midiInfo.name = file.getFileName();

    juce::FileInputStream in (file);
    juce::MidiFile mf;

    if (! in.openedOk() || ! mf.readFrom (in))
    {
        midiInfo.missing = true;
        rebuildMelody();
        return false;
    }

    mf.convertTimestampTicksToSeconds();

    for (int t = 0; t < mf.getNumTracks(); ++t)
    {
        juce::MidiMessageSequence seq (*mf.getTrack (t));
        seq.updateMatchedPairs();

        std::vector<voxtune::MelodyNote> notes;
        for (int i = 0; i < seq.getNumEvents(); ++i)
        {
            auto* ev = seq.getEventPointer (i);
            if (! ev->message.isNoteOn() || ev->noteOffObject == nullptr)
                continue;
            if (ev->message.getChannel() == 10)         // GM drums
                continue;

            notes.push_back ({ ev->message.getTimeStamp(),
                               ev->noteOffObject->message.getTimeStamp(),
                               ev->message.getNoteNumber() });
        }
        trackNotes.push_back (std::move (notes));
    }

    midiInfo.loaded = true;
    midiInfo.numTracks = (int) trackNotes.size();
    apvts.state.setProperty ("midiPath", file.getFullPathName(), nullptr);

    lastTrackSelection = -1;
    rebuildMelody();
    return true;
}

void VoxTuneAudioProcessor::clearMidiFile()
{
    trackNotes.clear();
    midiInfo = {};
    apvts.state.removeProperty ("midiPath", nullptr);
    rebuildMelody();
}

void VoxTuneAudioProcessor::rebuildMelodyIfTrackChanged()
{
    const int sel = juce::roundToInt (apvts.getRawParameterValue ("midiTrack")->load());
    if (sel != lastTrackSelection)
        rebuildMelody();
}

void VoxTuneAudioProcessor::rebuildMelody()
{
    const int sel = juce::roundToInt (apvts.getRawParameterValue ("midiTrack")->load());
    lastTrackSelection = sel;

    std::vector<voxtune::MelodyNote> notes;
    if (sel == 0)
    {
        for (const auto& t : trackNotes)
            notes.insert (notes.end(), t.begin(), t.end());
    }
    else if (sel - 1 < (int) trackNotes.size())
    {
        notes = trackNotes[(size_t) (sel - 1)];
    }

    auto map = std::make_shared<const voxtune::MelodyMap> (voxtune::MelodyMap::fromNotes (notes));

    midiInfo.numNotes = (int) notes.size();
    midiInfo.seconds  = map->lengthSeconds();

    {
        const juce::SpinLock::ScopedLockType lock (melodyLock);
        if (melody != nullptr)
            retiredMelodies.push_back (melody);      // never free a map the audio thread might still hold
        melody = map;
    }
}

//==============================================================================
juce::AudioProcessorEditor* VoxTuneAudioProcessor::createEditor()
{
    return new VoxTuneAudioProcessorEditor (*this);
}

//==============================================================================
void VoxTuneAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto state = apvts.copyState(); state.isValid())
        if (const auto xml = state.createXml())
            copyXmlToBinary (*xml, destData);
}

void VoxTuneAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (const auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));

            const auto path = apvts.state.getProperty ("midiPath").toString();
            if (path.isNotEmpty())
                loadMidiFile (juce::File (path));
        }
    }
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VoxTuneAudioProcessor();
}
