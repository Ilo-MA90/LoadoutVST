#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include "Cores.h"
#include "Engines.h"
#include "Engines3.h"

class LoadoutProcessor : public juce::AudioProcessor
{
public:
    LoadoutProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return true; }   // Possess plays its synth from MIDI notes
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // Parameter IDs
    static juce::String typeId (int slot)             { return "s" + juce::String (slot + 1) + "_core"; }
    static juce::String knobId (int slot, int ctrl)   { return "s" + juce::String (slot + 1) + "_c" + juce::String (ctrl + 1); }
    static juce::String linkId (int pair)             { return "p" + juce::String (pair + 1) + "_linked"; }
    static juce::String fusionId (int pair, int knob) { return "p" + juce::String (pair + 1) + "_f" + juce::String (knob + 1); }
    static juce::String modId (int pair, const char* name) { return "p" + juce::String (pair + 1) + "_" + name; }

    int getSlotType (int slot) const;
    bool isLinked (int pair) const;

    // Instantly silences everything and clears all tails and feedback
    void panic() { panicRequest.store (true); }

    // Quality: 0 = Eco (1x), 1 = Standard (2x), 2 = High (4x) oversampling on the stones that distort.
    // Not automatable; changed from the window only.
    int getQuality() const { return juce::jlimit (0, 2, (int) apvts.state.getProperty ("quality", 1)); }
    void setQuality (int q);

    // UI-thread helpers
    void setSlotType (int slot, int type);
    void swapSlots (int a, int b);
    void setLinked (int pair, bool linked);

private:
    // Declared before apvts: parameter text lambdas read these.
    std::array<std::atomic<float>*, loadout::numSlots> typeValues {};

public:
    juce::AudioProcessorValueTreeState apvts;

private:
    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void setParamNorm (const juce::String& id, float norm);

    struct SlotDSP
    {
        int currentType = loadout::None;
        float lastMix = 0.0f;

        loadout::engine::EmberEngine ember;
        loadout::engine::ChronoEngine chrono;
        loadout::engine::AbyssEngine abyss;
        loadout::engine::VeilEngine veil2;
        loadout::engine::TideEngine tide;
        loadout::engine::RuinEngine ruin;
        loadout::engine::FuryEngine fury;
        loadout::engine::PrismEngine prism;
        loadout::engine::SwarmEngine swarm;
        loadout::engine::ShardEngine shard;
        loadout::engine::MistEngine mist;
        loadout::engine::PossessEngine possess;
        loadout::engine::FrostEngine frost;
        loadout::engine::TransformEngine transform;
        loadout::engine::GrowthEngine growth;
        loadout::engine::RecallEngine recall;
        loadout::engine::LensEngine lens;
        loadout::engine::TeleportEngine teleport;
        loadout::engine::BellEngine bell;
        loadout::engine::RingEngine ring;
        loadout::engine::AnchorEngine anchor;

        juce::dsp::FirstOrderTPTFilter<float> emberTone;      // Ember
        juce::AudioBuffer<float> delayBuf;                    // Chrono
        int writePos = 0;
        float smoothedDelay = 0.0f;
        float writeFade = 0.0f;                               // eases echoes in after a clear
        juce::dsp::Reverb reverb;                             // Abyss
        juce::dsp::StateVariableTPTFilter<float> veil;        // Veil
        double lfoPhase = 0.0;                                // Tide
        bool fastGlide = false;                               // set while Flux drives Chrono

        // Oversampling for the stones that distort (Ember, Shroud, Spark)
        std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
        int osFactor = 1;

        // Switch crossfade (see processSlot)
        loadout::Controls held {};
        int heldType = -1;
        bool switching = false;
        float switchGain = 1.0f;
        std::array<std::array<float, 64>, 2> switchDry {};

        void prepare (const juce::dsp::ProcessSpec& spec, int qualityLog2);
        void reset();
    };

    struct PairDSP
    {
        juce::AudioBuffer<float> feedback, input, aOut;
        int feedbackLen = 0;
        float env = 0.0f;
        std::array<float, 2> dcX {}, dcY {};
        bool wasLinked = false;

        // Aura
        juce::dsp::LinkwitzRileyFilter<float> crossover;
        juce::AudioBuffer<float> rest, spreadBuf;
        int spreadPos = 0;
        float envFast = 0.0f, envSlow = 0.0f, gateGain = 1.0f;

        // Safety: runaway guard and Bond decay
        juce::AudioBuffer<float> pre;
        float inEnv = 0.0f, outEnv = 0.0f, hotTime = 0.0f, duck = 1.0f, silentTime = 0.0f;
        float loopComp = 1.0f, checkTimer = 0.0f, checkRef = 0.0f, slowOutEnv = 0.0f;
        bool runaway = false;
        bool sustaining = false;

        // Flux
        double fluxPhase = 0.0;
        float fluxSlew = 0.0f, fluxUser = 0.0f, followEnv = 0.0f, trigFast = 0.0f, trigSlow = 0.0f;
        bool trigArmed = true;

        // Aura echo
        juce::AudioBuffer<float> echoBuf;
        int echoPos = 0;

        // Fusion quirks
        juce::AudioBuffer<float> shadowBuf;
        int shadowPos = 0;
        float catchTimer = 0.0f, subState = 1.0f, subPrev = 0.0f, subLp = 0.0f, quirkPh = 0.0f, crushHold[2] {}, crushCount = 0.0f;

        // Fate
        loadout::Controls fateOffset {}, fateTarget {};
        double fateLastTick = -1.0;
        float fateLastRoll = 0.0f;
        bool fateArmed = true;

        // Morph and Sense
        float morphSmooth = -1.0f;
        float senseEnv = 0.0f, senseLevel = 0.0f, senseDepth1 = 0.0f, senseDepth2 = 0.0f;
        std::array<float, loadout::numKnobs> fusionSmooth {};
        bool fusionPrimed = false;
        float weaveNow = 0.0f, weaveLast = 0.0f, fbLast = 0.0f, keepLast = 1.0f;
        bool rampPrimed = false;
        float ratchetPos = 0.0f;
        float mirrorOnly = 1.0f, mirrorMix = 1.0f;
        bool mirrorPrimed = false;
        loadout::engine::Biquad senseFilter;
        int senseBand = -1;

        // Mirror (reverse)
        juce::AudioBuffer<float> revBuf, revDry;
        int revWrite = 0;
        float revWriteFade = 0.0f, revWriteGain = 0.0f;
        int grainPos[2] { 0, 0 }, grainLen[2] { 0, 0 }, grainStart[2] { 0, 0 };
        float randPrev = 0.0f, randNext = 0.0f;
        juce::Random rng;

        void prepare (int channels, int maxBlock, double sampleRate);
        void reset();
    };

    void processSlot (SlotDSP&, int type, juce::dsp::AudioBlock<float>&, const loadout::Controls& c);
    void processSlotEngine (SlotDSP&, int type, juce::dsp::AudioBlock<float>&, const loadout::Controls& c);
    std::array<loadout::Controls, loadout::numSlots> knobSmooth {};
    std::array<int, loadout::numSlots> knobSmoothType {};
    void processFusion (int pair, juce::dsp::AudioBlock<float>&, const std::array<int, loadout::numSlots>&,
                        std::array<loadout::Controls, loadout::numSlots>&);
    void processFlux (int pair, int effectSlot, int type, juce::dsp::AudioBlock<float>&, const loadout::Controls& k);
    void processAura (int pair, int effectSlot, int type, juce::dsp::AudioBlock<float>&, const loadout::Controls& k);
    float fluxValue (PairDSP&, int shape, double phase, bool wrapped);
    float param (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }
    void processPair (int pair, juce::dsp::AudioBlock<float>&,
                      const std::array<int, loadout::numSlots>& types,
                      std::array<loadout::Controls, loadout::numSlots>& k);

    std::array<SlotDSP, loadout::numSlots> slots;
    std::array<PairDSP, loadout::numPairs> pairs;
    std::array<std::array<std::atomic<float>*, loadout::numControls>, loadout::numSlots> knobValues {};
    std::array<std::atomic<float>*, loadout::numPairs> linkedValues {};
    std::array<std::array<std::atomic<float>*, loadout::numKnobs>, loadout::numPairs> fusionValues {};
    std::atomic<float>* outputValue = nullptr;

    juce::AudioBuffer<float> dryBuf;
    juce::dsp::Gain<float> outputGain;

    struct ModParams
    {
        std::atomic<float>* fluxTarget; std::atomic<float>* fluxShape; std::atomic<float>* fluxSync;
        std::atomic<float>* fluxRate;   std::atomic<float>* fluxDiv;   std::atomic<float>* fluxDepth;
        std::atomic<float>* splitOn;    std::atomic<float>* xover;     std::atomic<float>* band;
        std::atomic<float>* spreadOn;   std::atomic<float>* width;
        std::atomic<float>* invertOn;   std::atomic<float>* sens;
        std::atomic<float>* gateOn;     std::atomic<float>* thresh;    std::atomic<float>* gateMode;
        // Flux extras
        std::atomic<float>* fluxTarget2; std::atomic<float>* fluxDepth2; std::atomic<float>* fluxMode;
        std::atomic<float>* fluxRetrig;  std::atomic<float>* fluxSmooth;
        std::array<std::atomic<float>*, 16> steps;
        // Aura extras
        std::atomic<float>* echoOn; std::atomic<float>* echoTime;
        std::atomic<float>* ampOn;  std::atomic<float>* ampAmount;
        std::atomic<float>* msOn;   std::atomic<float>* msMode;
        std::atomic<float>* soloOn;
    };
    std::array<ModParams, loadout::numPairs> mods {};

    // Notes held on the MIDI input (for Possess)
    loadout::engine::NoteList heldNotes;
    // Side chain audio for the whole block (empty when the host sends none)
    juce::AudioBuffer<float> sideBuf;
    int sideChannels = 0;

    void processFate (int pair, int fx, int type, juce::dsp::AudioBlock<float>&, const loadout::Controls& k);
    void processMirror (int pair, int fx, int type, juce::dsp::AudioBlock<float>&, const loadout::Controls& k);
    void processMorph (int pair, int fx, int type, juce::dsp::AudioBlock<float>&, const loadout::Controls& k);
    void processSense (int pair, int fx, int type, juce::dsp::AudioBlock<float>&, const loadout::Controls& k);

public:
    // Morph's two saved setups (per pair). Saved from the window, used on the audio thread, kept with the project.
    void morphSave (int pair, int which);       // which: 0 = A, 1 = B
    bool morphHas (int pair, int which) const { return morphSaved[(size_t) pair][(size_t) which].load(); }
private:
    std::array<std::array<std::array<std::atomic<float>, loadout::numControls>, 2>, loadout::numPairs> morphSnap {};
    std::array<std::array<std::atomic<bool>, 2>, loadout::numPairs> morphSaved {};
    // Safety layer
    void resetAll();
    void applySafetyOutput (juce::AudioBuffer<float>&);
    std::atomic<bool> panicRequest { false };
    bool panicPending = false;
    std::array<int, loadout::numSlots> activeTypes {};
    std::array<bool, loadout::numPairs> activeLinked {};
    float morph = 1.0f;          // 0 = dry, 1 = fully processed; dips briefly on swaps
    int morphState = 0;          // 0 steady, 1 fading out, 2 fading in
    juce::AudioBuffer<float> subDry;
    std::array<float, 2> dcX {}, dcY {};
    float limGain = 1.0f;

    // Look-ahead true-peak limiter (the last stage). Its fixed delay is reported to the host.
    struct Limiter
    {
        static constexpr int histLen = 16;            // taps for estimating peaks between samples
        int look = 72;                                // look-ahead in samples (1.5 ms)
        int delayLen = 0;
        std::vector<float> delay[2];
        int delayPos = 0;
        float hist[2][histLen] {};
        int histPos = 0;
        std::vector<float> req, held;                 // required gain, then the held minimum
        int ringPos = 0;
        double heldSum = 0.0;
        float gain = 1.0f, release = 0.001f;
        float phase[3][histLen] {};                   // interpolation filters at 1/4, 1/2, 3/4
        void prepare (double sr);
        void reset();
        int latency() const { return delayLen; }
        float process (float* l, float* r, int numCh, bool active);   // returns gain used
    } limiter;
    double preparedRate = 0.0;
    int preparedBlock = 0;

    double sr = 44100.0;
    double bpm = 120.0, ppqAtBlock = 0.0;
    bool hostPlaying = false;
    int sampleInBlock = 0;

    static constexpr int subBlock = 32;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LoadoutProcessor)
};
