#include <cstring>
#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace loadout;

LoadoutProcessor::LoadoutProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                        .withInput  ("Side Chain", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "LOADOUT", createLayout())
{
    for (int s = 0; s < numSlots; ++s)
    {
        typeValues[(size_t) s] = apvts.getRawParameterValue (typeId (s));
        for (int k = 0; k < numControls; ++k)
            knobValues[(size_t) s][(size_t) k] = apvts.getRawParameterValue (knobId (s, k));
    }
    for (int p = 0; p < numPairs; ++p)
    {
        linkedValues[(size_t) p] = apvts.getRawParameterValue (linkId (p));
        for (int k = 0; k < numKnobs; ++k)
            fusionValues[(size_t) p][(size_t) k] = apvts.getRawParameterValue (fusionId (p, k));
    }
    outputValue = apvts.getRawParameterValue ("output");

    for (int p = 0; p < numPairs; ++p)
    {
        auto get = [this, p] (const char* n) { return apvts.getRawParameterValue (modId (p, n)); };
        mods[(size_t) p] = { get ("flux_target"), get ("flux_shape"), get ("flux_sync"), get ("flux_rate"), get ("flux_div"), get ("flux_depth"),
                             get ("aura_split"), get ("aura_xover"), get ("aura_band"), get ("aura_spread"), get ("aura_width"),
                             get ("aura_invert"), get ("aura_sens"), get ("aura_gate"), get ("aura_thresh"), get ("aura_gmode"),
                             get ("flux_target2"), get ("flux_depth2"), get ("flux_mode"), get ("flux_retrig"), get ("flux_smooth"), {},
                             get ("aura_echo"), get ("aura_etime"), get ("aura_amp"), get ("aura_amount"),
                             get ("aura_ms"), get ("aura_msmode"), get ("aura_solo") };
        for (int i = 0; i < 16; ++i)
            mods[(size_t) p].steps[(size_t) i] = apvts.getRawParameterValue (modId (p, ("flux_step" + juce::String (i + 1)).toRawUTF8()));
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout LoadoutProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    for (int s = 0; s < numSlots; ++s)
    {
        const auto slotName = "Slot " + juce::String (s + 1);

        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { typeId (s), 1 }, slotName + " Core", coreNames(), 0));

        for (int k = 0; k < numControls; ++k)
        {
            // Text follows whichever core is equipped.
            auto attrs = juce::AudioParameterFloatAttributes().withStringFromValueFunction (
                [this, s, k] (float v, int)
                {
                    auto* t = typeValues[(size_t) s];
                    return formatControl (t != nullptr ? (int) t->load() : None, k, v);
                });

            layout.add (std::make_unique<juce::AudioParameterFloat> (
                juce::ParameterID { knobId (s, k), 1 }, slotName + " Control " + juce::String (k + 1),
                juce::NormalisableRange<float> (0.0f, 1.0f), 0.5f, attrs));
        }
    }

    for (int p = 0; p < numPairs; ++p)
    {
        const auto pairName = "Pair " + juce::String (p + 1);
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { linkId (p), 1 }, pairName + " Linked", false));

        const float defaults[] = { 0.0f, 0.25f, 0.3f, 0.5f };
        for (int k = 0; k < numKnobs; ++k)
            layout.add (std::make_unique<juce::AudioParameterFloat> (
                juce::ParameterID { fusionId (p, k), 1 }, pairName + " " + fusionKnobName (k),
                juce::NormalisableRange<float> (0.0f, 1.0f), defaults[k],
                juce::AudioParameterFloatAttributes().withStringFromValueFunction (
                    [k] (float v, int) { return formatFusionKnob (k, v); })));

        auto id = [p] (const char* n) { return juce::ParameterID { modId (p, n), 1 }; };
        auto pctText = juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return pct (v); });

        // Flux
        layout.add (std::make_unique<juce::AudioParameterChoice> (id ("flux_target"), pairName + " Flux Target", fluxTargets(), 0));
        layout.add (std::make_unique<juce::AudioParameterChoice> (id ("flux_shape"), pairName + " Flux Shape", fluxShapes(), 0));
        layout.add (std::make_unique<juce::AudioParameterBool> (id ("flux_sync"), pairName + " Flux Sync", false));
        layout.add (std::make_unique<juce::AudioParameterFloat> (id ("flux_rate"), pairName + " Flux Rate",
            juce::NormalisableRange<float> (0.0f, 1.0f), 0.35f,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return hz (map::fluxRateHz (v)); })));
        layout.add (std::make_unique<juce::AudioParameterChoice> (id ("flux_div"), pairName + " Flux Division", divisionNames(), 7));
        layout.add (std::make_unique<juce::AudioParameterFloat> (id ("flux_depth"), pairName + " Flux Depth",
            juce::NormalisableRange<float> (-1.0f, 1.0f), 0.5f,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
                { return (v > 0.005f ? "+" : "") + juce::String (juce::roundToInt (v * 100.0f)) + "%"; })));

        // Aura
        layout.add (std::make_unique<juce::AudioParameterBool> (id ("aura_split"), pairName + " Charm Split", false));
        layout.add (std::make_unique<juce::AudioParameterFloat> (id ("aura_xover"), pairName + " Charm Crossover",
            juce::NormalisableRange<float> (0.0f, 1.0f), 0.45f,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return hz (map::auraXoverHz (v)); })));
        layout.add (std::make_unique<juce::AudioParameterChoice> (id ("aura_band"), pairName + " Charm Band", juce::StringArray { "Lows", "Highs" }, 1));
        layout.add (std::make_unique<juce::AudioParameterBool> (id ("aura_spread"), pairName + " Charm Spread", false));
        layout.add (std::make_unique<juce::AudioParameterFloat> (id ("aura_width"), pairName + " Charm Width",
            juce::NormalisableRange<float> (0.0f, 1.0f), 0.5f, pctText));
        layout.add (std::make_unique<juce::AudioParameterBool> (id ("aura_invert"), pairName + " Charm Invert", false));
        layout.add (std::make_unique<juce::AudioParameterFloat> (id ("aura_sens"), pairName + " Charm Sensitivity",
            juce::NormalisableRange<float> (0.0f, 1.0f), 0.7f, pctText));
        layout.add (std::make_unique<juce::AudioParameterBool> (id ("aura_gate"), pairName + " Charm Gate", false));
        layout.add (std::make_unique<juce::AudioParameterFloat> (id ("aura_thresh"), pairName + " Charm Threshold",
            juce::NormalisableRange<float> (0.0f, 1.0f), 0.6f,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
                { return juce::String (map::auraThreshDb (v), 0) + " dB"; })));
        layout.add (std::make_unique<juce::AudioParameterChoice> (id ("aura_gmode"), pairName + " Charm Gate Mode", juce::StringArray { "Hits", "Tails" }, 0));

        // Flux extras: second destination, follower mode, retrigger, smoothing, 16 steps
        auto bipolar = juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
            { return (v > 0.005f ? "+" : "") + juce::String (juce::roundToInt (v * 100.0f)) + "%"; });
        auto targets2 = fluxTargets(); targets2.insert (0, "None");
        layout.add (std::make_unique<juce::AudioParameterChoice> (id ("flux_target2"), pairName + " Flux Target 2", targets2, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (id ("flux_depth2"), pairName + " Flux Depth 2",
            juce::NormalisableRange<float> (-1.0f, 1.0f), -0.5f, bipolar));
        layout.add (std::make_unique<juce::AudioParameterChoice> (id ("flux_mode"), pairName + " Flux Mode", juce::StringArray { "LFO", "Follower" }, 0));
        layout.add (std::make_unique<juce::AudioParameterBool> (id ("flux_retrig"), pairName + " Flux Retrigger", false));
        layout.add (std::make_unique<juce::AudioParameterFloat> (id ("flux_smooth"), pairName + " Flux Smooth",
            juce::NormalisableRange<float> (0.0f, 1.0f), 0.0f,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String ((int) (v * v * 250.0f)) + " ms"; })));
        for (int i = 0; i < 16; ++i)
            layout.add (std::make_unique<juce::AudioParameterFloat> (id (("flux_step" + juce::String (i + 1)).toRawUTF8()),
                pairName + " Flux Step " + juce::String (i + 1), juce::NormalisableRange<float> (-1.0f, 1.0f),
                std::sin ((float) i * 0.9f) * 0.8f, bipolar));

        // Aura extras: Echo, Amplify, Mid/Side, Wet solo
        layout.add (std::make_unique<juce::AudioParameterBool> (id ("aura_echo"), pairName + " Charm Echo", false));
        layout.add (std::make_unique<juce::AudioParameterFloat> (id ("aura_etime"), pairName + " Charm Echo Time",
            juce::NormalisableRange<float> (0.0f, 1.0f), 0.4f,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String ((int) mapLog (v, 20.0f, 800.0f)) + " ms"; })));
        layout.add (std::make_unique<juce::AudioParameterBool> (id ("aura_amp"), pairName + " Charm Amplify", false));
        layout.add (std::make_unique<juce::AudioParameterFloat> (id ("aura_amount"), pairName + " Charm Amplify Amount",
            juce::NormalisableRange<float> (0.0f, 1.0f), 0.5f, pctText));
        layout.add (std::make_unique<juce::AudioParameterBool> (id ("aura_ms"), pairName + " Charm Mid/Side", false));
        layout.add (std::make_unique<juce::AudioParameterChoice> (id ("aura_msmode"), pairName + " Charm Mid/Side Mode", juce::StringArray { "Mid", "Side" }, 0));
        layout.add (std::make_unique<juce::AudioParameterBool> (id ("aura_solo"), pairName + " Charm Wet Solo", false));

        // Dice, Mirror, Morph and Sense
        for (int t : { (int) Fate, (int) Mirror, (int) Morph, (int) Sense })
            for (auto& mp : modifierParams (t))
            {
                if (juce::String (mp.id).contains ("_save")) continue;   // buttons, not parameters
                const auto name = pairName + " " + coreInfo (t).name + " " + mp.def.name;
                if (mp.def.kind == ControlDef::Choice)
                    layout.add (std::make_unique<juce::AudioParameterChoice> (id (mp.id), name, mp.def.options, choiceIndex (mp.def.def, mp.def.options.size())));
                else if (mp.def.kind == ControlDef::Toggle)
                    layout.add (std::make_unique<juce::AudioParameterBool> (id (mp.id), name, mp.def.def >= 0.5f));
                else
                {
                    const char* pid = mp.id;
                    layout.add (std::make_unique<juce::AudioParameterFloat> (id (mp.id), name, juce::NormalisableRange<float> (0.0f, 1.0f), mp.def.def,
                        juce::AudioParameterFloatAttributes().withStringFromValueFunction ([pid] (float v, int) { return formatModParam (pid, v); })));
                }
            }
    }

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "output", 1 }, "Output",
        juce::NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (
            [] (float v, int) { return (v > 0.0f ? "+" : "") + juce::String (v, 1) + " dB"; })));

    return layout;
}

int LoadoutProcessor::getSlotType (int slot) const
{
    return juce::jlimit (0, (int) NumCoreTypes - 1, (int) typeValues[(size_t) slot]->load());
}

bool LoadoutProcessor::isLinked (int pair) const
{
    return linkedValues[(size_t) pair]->load() > 0.5f;
}

void LoadoutProcessor::setParamNorm (const juce::String& id, float norm)
{
    if (auto* p = apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (norm);
        p->endChangeGesture();
    }
}

void LoadoutProcessor::setSlotType (int slot, int type)
{
    if (auto* p = apvts.getParameter (typeId (slot)))
        setParamNorm (typeId (slot), p->convertTo0to1 ((float) type));

    // A freshly equipped core starts from its own defaults
    const auto& bank = coreControls (type);
    for (int i = 0; i < (int) bank.size(); ++i)
        setParamNorm (knobId (slot, i), bank[(size_t) i].def);
}

void LoadoutProcessor::setLinked (int pair, bool linked)
{
    setParamNorm (linkId (pair), linked ? 1.0f : 0.0f);
}

void LoadoutProcessor::swapSlots (int a, int b)
{
    if (a == b) return;

    const int ta = getSlotType (a), tb = getSlotType (b);
    Controls ka {}, kb {};
    for (int k = 0; k < numControls; ++k)
    {
        ka[(size_t) k] = apvts.getParameter (knobId (a, k))->getValue();
        kb[(size_t) k] = apvts.getParameter (knobId (b, k))->getValue();
    }

    if (auto* p = apvts.getParameter (typeId (a))) setParamNorm (typeId (a), p->convertTo0to1 ((float) tb));
    if (auto* p = apvts.getParameter (typeId (b))) setParamNorm (typeId (b), p->convertTo0to1 ((float) ta));
    for (int k = 0; k < numControls; ++k)
    {
        setParamNorm (knobId (a, k), kb[(size_t) k]);
        setParamNorm (knobId (b, k), ka[(size_t) k]);
    }
}

//==============================================================================
void LoadoutProcessor::SlotDSP::prepare (const juce::dsp::ProcessSpec& spec, int qualityLog2)
{
    // The distorting stones run at 2x or 4x the sample rate, so their harmonics
    // don't fold back down as harsh aliasing. Polyphase IIR filters: near-zero delay.
    osFactor = 1 << qualityLog2;
    oversampler.reset();
    if (qualityLog2 > 0)
    {
        oversampler = std::make_unique<juce::dsp::Oversampling<float>> ((size_t) spec.numChannels, (size_t) qualityLog2,
                          juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
        oversampler->initProcessing ((size_t) spec.maximumBlockSize);
    }
    const double osRate = spec.sampleRate * osFactor;
    ember.prepare (osRate);
    veil2.prepare (osRate);
    fury.prepare (osRate);
    lens.prepare (osRate);
    frost.prepare (spec.sampleRate); transform.prepare (spec.sampleRate); growth.prepare (spec.sampleRate);
    recall.prepare (spec.sampleRate); teleport.prepare (spec.sampleRate);
    chrono.prepare (spec.sampleRate);
    abyss.prepare (spec.sampleRate);
    tide.prepare (spec.sampleRate);
    ruin.prepare (spec.sampleRate); prism.prepare (spec.sampleRate);
    swarm.prepare (spec.sampleRate); shard.prepare (spec.sampleRate); mist.prepare (spec.sampleRate);
    bell.prepare (spec.sampleRate); ring.prepare (spec.sampleRate); anchor.prepare (spec.sampleRate); possess.prepare (spec.sampleRate);
    emberTone.prepare (spec);
    emberTone.setType (juce::dsp::FirstOrderTPTFilterType::lowpass);
    delayBuf.setSize ((int) spec.numChannels, (int) (spec.sampleRate * 1.6) + 4);
    reverb.prepare (spec);
    veil.prepare (spec);
    veil.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
    reset();
}

void LoadoutProcessor::SlotDSP::reset()
{
    ember.reset();
    chrono.reset();
    abyss.reset();
    veil2.reset();
    tide.reset();
    ruin.reset(); fury.reset(); prism.reset(); swarm.reset(); shard.reset();
    mist.reset(); bell.reset(); ring.reset(); anchor.reset(); possess.reset();
    frost.reset(); transform.reset(); growth.reset(); recall.reset(); lens.reset(); teleport.reset();
    emberTone.reset();
    if (oversampler != nullptr) oversampler->reset();
    delayBuf.clear();
    writePos = 0;
    smoothedDelay = 0.0f;
    writeFade = 0.0f;
    reverb.reset();
    veil.reset();
    lfoPhase = 0.0;
    lastMix = 0.0f;   // new cores fade in rather than clicking
}

void LoadoutProcessor::PairDSP::prepare (int channels, int maxBlock, double sampleRate)
{
    feedback.setSize (channels, maxBlock);
    input.setSize (channels, maxBlock);
    aOut.setSize (channels, maxBlock);
    rest.setSize (channels, maxBlock);
    pre.setSize (channels, maxBlock);
    echoBuf.setSize (2, (int) (sampleRate * 1.0) + 4);
    shadowBuf.setSize (2, (int) (sampleRate * 0.15) + 4);
    spreadBuf.setSize (1, (int) (sampleRate * 0.05) + 4);
    crossover.prepare ({ sampleRate, (juce::uint32) maxBlock, (juce::uint32) channels });
    revBuf.setSize (2, (int) (sampleRate * (2.0 * mirrorMaxSeconds + 0.1)) + 8);
    revDry.setSize (channels, maxBlock);
    reset();
}

void LoadoutProcessor::PairDSP::reset()
{
    feedback.clear();
    feedbackLen = 0;
    env = 0.0f;
    dcX = {}; dcY = {};
    crossover.reset();
    spreadBuf.clear();
    spreadPos = 0;
    envFast = envSlow = 0.0f;
    gateGain = 1.0f;
    inEnv = outEnv = hotTime = silentTime = 0.0f;
    duck = 1.0f;
    loopComp = 1.0f; checkTimer = 0.0f; checkRef = 0.0f; sustaining = false;
    slowOutEnv = 0.0f; runaway = false;
    fluxSlew = fluxUser = followEnv = trigFast = trigSlow = 0.0f;
    trigArmed = true;
    echoBuf.clear();
    echoPos = 0;
    shadowBuf.clear(); shadowPos = 0;
    catchTimer = 0.0f; subState = 1.0f; subPrev = subLp = quirkPh = 0.0f;
    crushHold[0] = crushHold[1] = 0.0f; crushCount = 0.0f;
    fateOffset = {}; fateTarget = {}; fateLastTick = -1.0; fateLastRoll = 0.0f; fateArmed = true;
    morphSmooth = -1.0f; senseEnv = 0.0f; senseFilter.reset(); senseBand = -1;
    senseLevel = 0.0f; senseDepth1 = senseDepth2 = 0.0f;
    fusionPrimed = false; mirrorPrimed = false; rampPrimed = false; weaveNow = 0.0f; ratchetPos = 0.0f;
    revBuf.clear(); revWrite = 0; revWriteFade = 0.0f; revWriteGain = 0.0f;
    grainPos[0] = grainPos[1] = grainLen[0] = grainLen[1] = grainStart[0] = grainStart[1] = 0;
}

void LoadoutProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    const auto channels = (juce::uint32) juce::jmax (1, getTotalNumOutputChannels());
    juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) subBlock, channels };

    for (auto& s : slots) { s.prepare (spec, getQuality()); s.currentType = None; }
    preparedRate = sampleRate; preparedBlock = samplesPerBlock;
    limiter.prepare (sampleRate);
    setLatencySamples (limiter.latency());
    for (auto& p : pairs) p.prepare ((int) channels, subBlock, sampleRate);

    dryBuf.setSize ((int) channels, juce::jmax (subBlock, samplesPerBlock));
    sideBuf.setSize (2, juce::jmax (subBlock, samplesPerBlock));
    sideBuf.clear();
    heldNotes.count = 0;
    subDry.setSize ((int) channels, subBlock);

    for (int s = 0; s < numSlots; ++s) activeTypes[(size_t) s] = getSlotType (s);
    for (int p = 0; p < numPairs; ++p) activeLinked[(size_t) p] = isLinked (p);
    resetAll();
    dcX = {}; dcY = {};
    limGain = 1.0f;
    morph = 0.0f;
    morphState = 2;   // fade in on start

    outputGain.prepare ({ sampleRate, (juce::uint32) samplesPerBlock, channels });
    outputGain.setRampDurationSeconds (0.02);
}

bool LoadoutProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    if (out != layouts.getMainInputChannelSet())
        return false;
    // The side chain is optional: off, mono or stereo
    if (layouts.inputBuses.size() > 1)
    {
        const auto side = layouts.getChannelSet (true, 1);
        if (! side.isDisabled() && side != juce::AudioChannelSet::mono() && side != juce::AudioChannelSet::stereo())
            return false;
    }
    return true;
}

//==============================================================================
// Switches and choices (a filter type, a mode...) can't glide, so changing one
// would make the sound jump. Instead the stone fades to the dry sound for 4 ms,
// takes the new setting, and fades back in. Live switches (Freeze, Capture,
// Brake) have their own smooth transitions and are left alone.
static bool isLiveSwitch (const ControlDef& d)
{
    const juce::String nm (d.name);
    return nm == "Freeze" || nm == "Capture" || nm == "Brake" || nm == "Roll";
}

static int discreteState (const ControlDef& d, float v)
{
    if (d.kind == ControlDef::Choice) return choiceIndex (v, d.options.size());
    if (d.kind == ControlDef::Toggle) return v >= 0.5f ? 1 : 0;
    return 0;
}

void LoadoutProcessor::processSlot (SlotDSP& dsp, int type, juce::dsp::AudioBlock<float>& block, const Controls& c)
{
    // Empty slots and unlinked modifiers pass audio straight through
    if (! isEffect (type)) return;

    const auto& bank = coreControls (type);
    if (dsp.heldType != type) { dsp.held = c; dsp.heldType = type; dsp.switching = false; dsp.switchGain = 1.0f; }
    Controls k = c;
    bool differs = false;
    for (int j = 0; j < (int) bank.size(); ++j)
    {
        const auto& d = bank[(size_t) j];
        if ((d.kind != ControlDef::Choice && d.kind != ControlDef::Toggle) || isLiveSwitch (d)) continue;
        if (discreteState (d, c[(size_t) j]) != discreteState (d, dsp.held[(size_t) j])) differs = true;
        k[(size_t) j] = dsp.held[(size_t) j];   // keep the old setting until the fade is down
    }
    if (differs) dsp.switching = true;

    const int numCh = (int) block.getNumChannels(), n = (int) block.getNumSamples();
    const float g0 = dsp.switchGain;
    const float step = (float) n / (0.004f * (float) sr);
    const float g1 = dsp.switching ? juce::jmax (0.0f, g0 - step) : juce::jmin (1.0f, g0 + step);
    const bool blend = g0 < 1.0f || g1 < 1.0f;
    if (blend)
        for (int ch = 0; ch < juce::jmin (2, numCh); ++ch)
            juce::FloatVectorOperations::copy (dsp.switchDry[(size_t) ch].data(), block.getChannelPointer ((size_t) ch), juce::jmin (n, (int) dsp.switchDry[0].size()));

    processSlotEngine (dsp, type, block, k);

    if (blend)
        for (int ch = 0; ch < juce::jmin (2, numCh); ++ch)
        {
            auto* d = block.getChannelPointer ((size_t) ch);
            const auto* dry = dsp.switchDry[(size_t) ch].data();
            for (int i = 0; i < juce::jmin (n, (int) dsp.switchDry[0].size()); ++i)
            {
                const float t = (float) (i + 1) / (float) n;
                const float x = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * (g0 + (g1 - g0) * t));
                d[i] = dry[i] + (d[i] - dry[i]) * x;
            }
        }
    dsp.switchGain = g1;
    if (dsp.switching && g1 <= 0.0f)
    {
        for (int j = 0; j < (int) bank.size(); ++j) dsp.held[(size_t) j] = c[(size_t) j];
        dsp.switching = false;
    }
}

void LoadoutProcessor::processSlotEngine (SlotDSP& dsp, int type, juce::dsp::AudioBlock<float>& block, const Controls& c)
{
    engine::Context ctx { sr, bpm, dsp.fastGlide };
    if (sideChannels > 0)
    {
        ctx.side[0] = sideBuf.getReadPointer (0, sampleInBlock);
        ctx.side[1] = sideChannels > 1 ? sideBuf.getReadPointer (1, sampleInBlock) : nullptr;
    }
    ctx.notes = &heldNotes;
    if ((type == Ember || type == Veil || type == Fury || type == Lens) && dsp.oversampler != nullptr)
    {
        auto up = dsp.oversampler->processSamplesUp (block);
        ctx.sr = sr * dsp.osFactor;
        if (type == Ember) dsp.ember.process (up, c, ctx);
        else if (type == Veil) dsp.veil2.process (up, c, ctx);
        else if (type == Lens) dsp.lens.process (up, c, ctx);
        else dsp.fury.process (up, c, ctx);
        dsp.oversampler->processSamplesDown (block);
        return;
    }

    switch (type)
    {
        case Ember:  dsp.ember.process (block, c, ctx);  break;
        case Chrono: dsp.chrono.process (block, c, ctx); break;
        case Abyss:  dsp.abyss.process (block, c, ctx);  break;
        case Veil:   dsp.veil2.process (block, c, ctx);  break;
        case Tide:
        {
            const double ppq = ppqAtBlock + (double) sampleInBlock / sr * (bpm / 60.0);
            dsp.tide.process (block, c, ctx, ppq, hostPlaying);
            break;
        }
        case Shard:
        {
            const double ppq = ppqAtBlock + (double) sampleInBlock / sr * (bpm / 60.0);
            dsp.shard.process (block, c, ctx, ppq, hostPlaying);
            break;
        }
        case Ruin:   dsp.ruin.process (block, c, ctx);   break;
        case Fury:   dsp.fury.process (block, c, ctx);   break;
        case Prism:  dsp.prism.process (block, c, ctx);  break;
        case Swarm:  dsp.swarm.process (block, c, ctx);  break;
        case Mist:   dsp.mist.process (block, c, ctx);   break;
        case Bell:   dsp.bell.process (block, c, ctx);   break;
        case Ring:   dsp.ring.process (block, c, ctx);   break;
        case Anchor: dsp.anchor.process (block, c, ctx); break;
        case Possess: dsp.possess.process (block, c, ctx); break;
        case Frost:     dsp.frost.process (block, c, ctx); break;
        case Transform: dsp.transform.process (block, c, ctx); break;
        case Growth:    dsp.growth.process (block, c, ctx); break;
        case Recall:    dsp.recall.process (block, c, ctx); break;
        case Lens:      dsp.lens.process (block, c, ctx); break;
        case Teleport:  dsp.teleport.process (block, c, ctx); break;
        default: break;
    }
}

//==============================================================================
void LoadoutProcessor::processPair (int p, juce::dsp::AudioBlock<float>& block,
                                    const std::array<int, numSlots>& types,
                                    std::array<Controls, numSlots>& k)
{
    const int a = p * 2, b = a + 1;
    const int ta = types[(size_t) a], tb = types[(size_t) b];
    auto& pd = pairs[(size_t) p];
    const bool linked = activeLinked[(size_t) p];
    const int numCh = (int) block.getNumChannels();
    const int n = (int) block.getNumSamples();

    if (ta == None && tb == None) return;

    // Keep the pair's input so the runaway guard can pull back only what the pair adds
    float inSq = 0.0f;
    for (int ch = 0; ch < numCh; ++ch)
    {
        const auto* d = block.getChannelPointer ((size_t) ch);
        juce::FloatVectorOperations::copy (pd.pre.getWritePointer (ch), d, n);
        for (int i = 0; i < n; ++i) inSq += d[i] * d[i];
    }

    slots[(size_t) a].fastGlide = slots[(size_t) b].fastGlide = false;

    if (linked && isModifier (ta) != isModifier (tb))
    {
        const int mod = isModifier (ta) ? a : b;
        const int fx = partnerOf (mod);
        switch (types[(size_t) mod])
        {
            case Flux:  processFlux  (p, fx, types[(size_t) fx], block, k[(size_t) fx]); break;
            case Aura:  processAura  (p, fx, types[(size_t) fx], block, k[(size_t) fx]); break;
            case Fate:  processFate  (p, fx, types[(size_t) fx], block, k[(size_t) fx]); break;
            case Mirror: processMirror (p, fx, types[(size_t) fx], block, k[(size_t) fx]); break;
            case Morph:  processMorph  (p, fx, types[(size_t) fx], block, k[(size_t) fx]); break;
            case Sense:  processSense  (p, fx, types[(size_t) fx], block, k[(size_t) fx]); break;
            default:    processSlot (slots[(size_t) fx], types[(size_t) fx], block, k[(size_t) fx]); break;
        }
    }
    else if (linked && isEffect (ta) && isEffect (tb))
    {
        processFusion (p, block, types, k);
    }
    else
    {
        processSlot (slots[(size_t) a], ta, block, k[(size_t) a]);
        processSlot (slots[(size_t) b], tb, block, k[(size_t) b]);
    }

    // ---- Runaway guard ----------------------------------------------------
    // Only reacts when the pair is near full volume on its own (far louder than
    // what's going in) for more than ~150 ms. Long tails and quiet infinite
    // holds are left alone. It never touches a parameter.
    float outSq = 0.0f;
    for (int ch = 0; ch < numCh; ++ch)
    {
        const auto* d = block.getChannelPointer ((size_t) ch);
        for (int i = 0; i < n; ++i) outSq += d[i] * d[i];
    }
    const float denom = (float) juce::jmax (1, n * numCh);
    const float inRms = std::sqrt (inSq / denom), outRms = std::sqrt (outSq / denom);
    const float dt = (float) n / (float) sr;
    const float envUp = 1.0f - std::exp (-dt / 0.01f), envDown = 1.0f - std::exp (-dt / 0.2f);
    pd.inEnv  += (inRms  - pd.inEnv)  * (inRms  > pd.inEnv  ? envUp : envDown);
    pd.outEnv += (outRms - pd.outEnv) * (outRms > pd.outEnv ? envUp : envDown);

    const bool silent = pd.inEnv < 0.001f;
    pd.silentTime = silent ? pd.silentTime + dt : 0.0f;

    // Bond must always die away. Every 50 ms, check whether the pair's sound is
    // falling once the input has gone quiet; if it isn't, ease the loop back
    // until it is. Returns to full strength when you play again.
    pd.checkTimer += dt;
    if (pd.checkTimer >= 0.05f)
    {
        pd.sustaining = silent && pd.outEnv > 0.003f && pd.outEnv > pd.checkRef * 0.9f;
        pd.checkRef = pd.outEnv;
        pd.checkTimer = 0.0f;
    }
    if (pd.sustaining)  pd.loopComp *= std::exp (-dt / 0.25f);
    else if (! silent)  pd.loopComp += (1.0f - pd.loopComp) * (1.0f - std::exp (-dt / 0.5f));

    // A runaway is sound that is loud, far louder than the input, AND still
    // climbing on its own. A steady infinite hold never trips it.
    pd.slowOutEnv += (pd.outEnv - pd.slowOutEnv) * (1.0f - std::exp (-dt / 0.5f));
    const bool selfMade = pd.outEnv > 0.5f && pd.outEnv > pd.inEnv * 4.0f;
    if (selfMade && pd.outEnv > pd.slowOutEnv * 1.4f) pd.runaway = true;
    if (pd.outEnv < 0.3f || ! selfMade) pd.runaway = false;
    pd.hotTime = pd.runaway ? pd.hotTime + dt : juce::jmax (0.0f, pd.hotTime - dt);

    const float target = pd.hotTime > 0.15f ? juce::jlimit (0.05f, 1.0f, 0.18f / juce::jmax (pd.outEnv, 1.0e-6f)) : 1.0f;
    const float prevDuck = pd.duck;
    pd.duck += (target - pd.duck) * (target < pd.duck ? 1.0f - std::exp (-dt / 0.05f) : 1.0f - std::exp (-dt / 1.0f));

    if (prevDuck < 0.999f || pd.duck < 0.999f)
        for (int ch = 0; ch < numCh; ++ch)
        {
            auto* d = block.getChannelPointer ((size_t) ch);
            const auto* in = pd.pre.getReadPointer (ch);
            for (int i = 0; i < n; ++i)
            {
                const float g = prevDuck + (pd.duck - prevDuck) * ((float) (i + 1) / (float) n);
                d[i] = in[i] + (d[i] - in[i]) * g;
            }
        }
}

//==============================================================================
// Fusion: A and B joined by Weave (series <-> parallel), Bond (the pair's output
// fed back into its own input) and Pulse (input level pushes A's first knob up
// and B's down).
void LoadoutProcessor::processFusion (int p, juce::dsp::AudioBlock<float>& block,
                                      const std::array<int, numSlots>& types,
                                      std::array<Controls, numSlots>& k)
{
    const int a = p * 2, b = a + 1;
    const int numCh = (int) block.getNumChannels();
    const int n = (int) block.getNumSamples();
    auto& pd = pairs[(size_t) p];
    const float dt = (float) n / (float) sr;

    // The fusion knobs glide (a few ms) so jumps don't click
    {
        const float a = 1.0f - std::exp (-(float) block.getNumSamples() / (0.01f * (float) sr));
        for (int kk = 0; kk < numKnobs; ++kk)
        {
            const float raw = fusionValues[(size_t) p][(size_t) kk]->load();
            auto& v = pd.fusionSmooth[(size_t) kk];
            v = pd.fusionPrimed ? v + (raw - v) * a : raw;
        }
        pd.fusionPrimed = true;
    }
    float weave = pd.fusionSmooth[0];
    const float bond  = pd.fusionSmooth[1];
    const float pulse = pd.fusionSmooth[2];
    const float quirkKnob = pd.fusionSmooth[3];

    // This pairing's hidden quirks (fixed per pairing), scaled by the Quirk knob
    int qs[2]; float qw[2];
    fusionQuirks (types[(size_t) a], types[(size_t) b], qs, qw);
    std::array<float, NumQuirks> q {};
    for (int i = 0; i < 2; ++i) if (qs[i] != QNone) q[(size_t) qs[i]] = qw[i] * quirkKnob;
    pd.quirkPh += dt * 0.15f; pd.quirkPh -= std::floor (pd.quirkPh);

    float sumSq = 0.0f;
    for (int ch = 0; ch < numCh; ++ch)
    {
        const auto* d = block.getChannelPointer ((size_t) ch);
        for (int i = 0; i < n; ++i) sumSq += d[i] * d[i];
    }
    const float rms = std::sqrt (sumSq / (float) juce::jmax (1, n * numCh));
    pd.env += (rms - pd.env) * (rms > pd.env ? 0.35f : 0.04f);
    const float envN = juce::jlimit (0.0f, 1.0f, pd.env * 4.0f);
    k[(size_t) a][0] = juce::jlimit (0.0f, 1.0f, k[(size_t) a][0] + pulse * envN * 0.5f);
    k[(size_t) b][0] = juce::jlimit (0.0f, 1.0f, k[(size_t) b][0] - pulse * envN * 0.5f);

    // Ratchet: the link flips between series and parallel in eighth notes
    if (q[QRatchet] > 0.0f)
    {
        const double beat = hostPlaying ? ppqAtBlock + (double) sampleInBlock / sr * (bpm / 60.0) : (double) pd.quirkPh * 40.0;
        // Each flip is an S-shaped 10 ms crossfade, so the flicker is crisp but never clicks
        const float want = (((int) std::floor (beat * 2.0)) & 1) ? 1.0f : 0.0f;
        pd.ratchetPos += juce::jlimit (-1.0f, 1.0f, (want - pd.ratchetPos)) * juce::jmin (1.0f, (float) block.getNumSamples() / (0.01f * (float) sr));
        pd.ratchetPos = juce::jlimit (0.0f, 1.0f, pd.ratchetPos);
        const float flip = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * pd.ratchetPos);
        weave = weave + ((1.0f - weave) - weave) * q[QRatchet] * flip;
    }

    // Catch: now and then the loop grabs a moment and holds it
    if (pd.catchTimer > 0.0f) pd.catchTimer -= dt;
    else if (q[QCatch] > 0.0f && pd.rng.nextFloat() < 0.25f * dt * q[QCatch]) pd.catchTimer = 0.3f + 0.7f * pd.rng.nextFloat();
    const bool catching = pd.catchTimer > 0.0f;

    // Bond always dies away: once the input goes quiet the loop fades over a few
    // seconds, and the runaway guard pulls it back further if it ever screams.
    float fbGain = bond * 0.85f * std::exp (-pd.silentTime / 2.5f) * pd.duck * pd.loopComp;
    if (q[QBloom] > 0.0f) fbGain *= 1.0f - q[QBloom] * 0.5f * (1.0f + std::sin (pd.quirkPh * juce::MathConstants<float>::twoPi));
    if (catching) fbGain = juce::jmax (fbGain, 0.9f * q[QCatch] * std::exp (-pd.silentTime / 2.5f) * pd.duck * pd.loopComp);
    const float fbSign = 1.0f - 2.0f * q[QInvert];
    const float crushLevels = std::pow (2.0f, 12.0f - 8.0f * q[QErode]);
    const float crushStep = 1.0f / (1.0f + q[QErode] * 8.0f);
    const float inKeep = catching ? 1.0f - 0.8f * q[QCatch] : 1.0f;

    // Weave and the loop gain change smoothly inside each piece of audio (no staircase),
    // and Ratchet's flips are eased over a few ms
    if (! pd.rampPrimed) pd.weaveNow = weave;
    pd.weaveNow += (weave - pd.weaveNow) * (1.0f - std::exp (-(float) n / (0.002f * (float) sr)));
    if (! pd.rampPrimed) { pd.weaveLast = pd.weaveNow; pd.fbLast = fbGain; pd.keepLast = inKeep; pd.rampPrimed = true; }
    // Catch grabs and releases the loop: ease that over ~5 ms rather than one step
    const float qe = 1.0f - std::exp (-(float) n / (0.005f * (float) sr));
    const float fbEased = pd.fbLast + (fbGain - pd.fbLast) * qe;
    const float keepEased = pd.keepLast + (inKeep - pd.keepLast) * qe;
    const float w0 = pd.weaveLast, w1 = pd.weaveNow, g0 = pd.fbLast, g1 = fbEased, k0 = pd.keepLast, k1 = keepEased;
    pd.weaveLast = w1; pd.fbLast = g1; pd.keepLast = k1;

    for (int ch = 0; ch < numCh; ++ch)
    {
        auto* d = block.getChannelPointer ((size_t) ch);
        const auto* fb = pd.feedback.getReadPointer (ch);
        auto* in = pd.input.getWritePointer (ch);
        const auto c = (size_t) juce::jmin (ch, 1);
        for (int i = 0; i < n; ++i)
        {
            float f = i < pd.feedbackLen ? fb[i] : 0.0f;
            if (q[QErode] > 0.0f)
            {
                // Erode: the loop crumbles (fewer bits, held samples)
                pd.crushCount += crushStep;
                if (pd.crushCount >= 1.0f) { pd.crushCount -= 1.0f; pd.crushHold[c] = std::round (f * crushLevels) / crushLevels; }
                f = f + (pd.crushHold[c] - f) * q[QErode];
            }
            const float y = f - pd.dcX[c] + 0.995f * pd.dcY[c];
            pd.dcX[c] = f;
            pd.dcY[c] = y;
            const float t = (float) (i + 1) / (float) n;
            d[i] = d[i] * (k0 + (k1 - k0) * t) + std::tanh (y) * (g0 + (g1 - g0) * t) * fbSign;
            in[i] = d[i];
        }
    }

    processSlot (slots[(size_t) a], types[(size_t) a], block, k[(size_t) a]);
    float aSq = 0.0f;
    for (int ch = 0; ch < numCh; ++ch)
    {
        juce::FloatVectorOperations::copy (pd.aOut.getWritePointer (ch), block.getChannelPointer ((size_t) ch), n);
        const auto* d = block.getChannelPointer ((size_t) ch);
        for (int i = 0; i < n; ++i) aSq += d[i] * d[i];
    }

    // Crossfeed: A's loudness turns B's main dial
    if (q[QCrossfeed] > 0.0f)
    {
        const float aRms = std::sqrt (aSq / (float) juce::jmax (1, n * numCh));
        k[(size_t) b][0] = juce::jlimit (0.0f, 1.0f, k[(size_t) b][0] + q[QCrossfeed] * (juce::jlimit (0.0f, 1.0f, aRms * 5.0f) - 0.3f));
    }

    for (int ch = 0; ch < numCh; ++ch)
    {
        auto* d = block.getChannelPointer ((size_t) ch);
        const auto* in = pd.input.getReadPointer (ch);
        for (int i = 0; i < n; ++i) d[i] = d[i] + (in[i] - d[i]) * (w0 + (w1 - w0) * (float) (i + 1) / (float) n);
    }

    // Shadow: B hears everything a moment late
    if (q[QShadow] > 0.0f)
    {
        const int len = pd.shadowBuf.getNumSamples();
        const int delay = juce::jlimit (1, len - 2, (int) ((0.02f + 0.1f * qw[0]) * (float) sr));
        for (int i = 0; i < n; ++i)
        {
            int rp = pd.shadowPos - delay; if (rp < 0) rp += len;
            for (int ch = 0; ch < juce::jmin (2, numCh); ++ch)
            {
                auto* sb = pd.shadowBuf.getWritePointer (ch);
                const float x = block.getSample (ch, i);
                sb[pd.shadowPos] = x;
                block.setSample (ch, i, x + (sb[rp] - x) * q[QShadow]);
            }
            pd.shadowPos = (pd.shadowPos + 1) % len;
        }
    }

    // Swap: left and right trade places on the way into B
    if (q[QSwap] > 0.0f && numCh > 1)
        for (int i = 0; i < n; ++i)
        {
            const float l = block.getSample (0, i), r = block.getSample (1, i);
            block.setSample (0, i, l + (r - l) * q[QSwap]);
            block.setSample (1, i, r + (l - r) * q[QSwap]);
        }

    processSlot (slots[(size_t) b], types[(size_t) b], block, k[(size_t) b]);

    const float subCoef = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 180.0f / (float) sr);
    for (int i = 0; i < n; ++i)
    {
        float mono = 0.0f;
        for (int ch = 0; ch < numCh; ++ch)
        {
            const float ao = pd.aOut.getSample (ch, i);
            float d = block.getSample (ch, i);
            d = d + (0.5f * (ao + d) - d) * weave;
            block.setSample (ch, i, d);
            mono += d;
        }

        // Undertone: a flip-flop divider grows a voice an octave below
        if (q[QUndertone] > 0.0f)
        {
            if (pd.subPrev <= 0.0f && mono > 0.0f) pd.subState = -pd.subState;
            pd.subPrev = mono;
            pd.subLp += (pd.subState * std::abs (mono) * 0.5f - pd.subLp) * subCoef;
            for (int ch = 0; ch < numCh; ++ch)
                block.setSample (ch, i, block.getSample (ch, i) + pd.subLp * q[QUndertone] * 0.8f);
        }

        for (int ch = 0; ch < numCh; ++ch)
            pd.feedback.setSample (ch, i, block.getSample (ch, i));
    }
    pd.feedbackLen = n;
}

//==============================================================================
// Flux: an LFO that drives one (or all) of its partner's knobs. Rates run from
// a slow swell to audio speed, or lock to the host tempo.
float LoadoutProcessor::fluxValue (PairDSP& pd, int shape, double ph, bool wrapped)
{
    const float x = (float) ph;
    if (wrapped) { pd.randPrev = pd.randNext; pd.randNext = pd.rng.nextFloat() * 2.0f - 1.0f; }

    switch (shape)
    {
        case 0:  return std::sin (x * juce::MathConstants<float>::twoPi);
        case 1:  return 1.0f - 4.0f * std::abs (x - 0.5f);
        case 2:  return x * 2.0f - 1.0f;
        case 3:  return 1.0f - x * 2.0f;
        case 4:  return x < 0.5f ? 1.0f : -1.0f;
        case 5:  return pd.randNext;
        case fluxStepsShape: return 0.0f;   // handled by the caller (needs the step values)
        default:
        {
            const float t = x * x * (3.0f - 2.0f * x);
            return pd.randPrev + (pd.randNext - pd.randPrev) * t;
        }
    }
}

void LoadoutProcessor::processFlux (int p, int fx, int type, juce::dsp::AudioBlock<float>& block,
                                    const Controls& k)
{
    auto& pd = pairs[(size_t) p];
    const auto& m = mods[(size_t) p];
    auto& dsp = slots[(size_t) fx];
    dsp.fastGlide = true;

    const int target  = (int) m.fluxTarget->load();
    const int target2 = (int) m.fluxTarget2->load() - 1;          // -1 = none
    const int shape   = (int) m.fluxShape->load();
    const bool sync   = m.fluxSync->load() > 0.5f;
    const bool follower = m.fluxMode->load() > 0.5f;
    const bool retrig = m.fluxRetrig->load() > 0.5f;
    const float depth = m.fluxDepth->load(), depth2 = m.fluxDepth2->load();
    const float smoothMs = m.fluxSmooth->load() * m.fluxSmooth->load() * 250.0f;

    const double beatsPerCycle = divisions()[juce::jlimit (0, numDivisions - 1, (int) m.fluxDiv->load())].beats;
    const double rate = sync ? (bpm / 60.0) / beatsPerCycle : (double) map::fluxRateHz (m.fluxRate->load());

    // Fast rates run sample by sample so the partner really moves at audio speed
    const int chunk = rate > 400.0 ? 1 : 4;
    const int n = (int) block.getNumSamples();
    const int numCh = (int) block.getNumChannels();
    const auto& bank = coreControls (type);

    for (int off = 0; off < n; off += chunk)
    {
        const int len = juce::jmin (chunk, n - off);
        auto sub = block.getSubBlock ((size_t) off, (size_t) len);
        const float dt = (float) len / (float) sr;

        // Level of what's coming in (for Follower mode and Retrigger)
        float level = 0.0f;
        for (int ch = 0; ch < numCh; ++ch)
            for (int i = 0; i < len; ++i) level = juce::jmax (level, std::abs (sub.getSample (ch, i)));
        pd.trigFast += (level - pd.trigFast) * (1.0f - std::exp (-dt / 0.002f));
        pd.trigSlow += (level - pd.trigSlow) * (1.0f - std::exp (-dt / 0.08f));
        pd.followEnv += (level - pd.followEnv) * (1.0f - std::exp (-dt / (level > pd.followEnv ? 0.005f : 0.15f)));

        bool hit = false;
        if (pd.trigArmed && pd.trigFast > 0.02f && pd.trigFast > pd.trigSlow * 1.6f) { hit = true; pd.trigArmed = false; }
        if (pd.trigFast < pd.trigSlow * 1.1f) pd.trigArmed = true;

        float raw;
        if (follower)
        {
            raw = juce::jlimit (0.0f, 1.0f, pd.followEnv * 4.0f);   // louder playing -> more
        }
        else
        {
            double ph;
            bool wrapped = false;
            if (retrig && hit) { pd.fluxPhase = 0.0; wrapped = true; }
            if (sync && hostPlaying && ! retrig)
            {
                const double ppq = ppqAtBlock + (double) (sampleInBlock + off) / sr * (bpm / 60.0);
                ph = std::fmod (ppq / beatsPerCycle, 1.0);
                wrapped = wrapped || ph < pd.fluxPhase;
                pd.fluxPhase = ph;
            }
            else
            {
                pd.fluxPhase += rate * (double) len / sr;
                wrapped = wrapped || pd.fluxPhase >= 1.0;
                pd.fluxPhase -= std::floor (pd.fluxPhase);
                ph = pd.fluxPhase;
            }

            if (shape == fluxStepsShape)
                raw = m.steps[(size_t) juce::jlimit (0, 15, (int) (ph * 16.0))]->load();
            else
                raw = fluxValue (pd, shape, ph, wrapped);
        }

        // De-click (always on, sub-millisecond), then the user's Smooth on top
        pd.fluxSlew += (raw - pd.fluxSlew) * (1.0f - std::exp (-dt / 0.0004f));
        pd.fluxUser = smoothMs < 0.5f ? pd.fluxSlew
                                      : pd.fluxUser + (pd.fluxSlew - pd.fluxUser) * (1.0f - std::exp (-dt / (smoothMs * 0.001f)));
        const float lfo = pd.fluxUser;

        auto mk = k;
        for (int j = 0; j < (int) bank.size(); ++j)
        {
            float v = k[(size_t) j];
            if (target == j || (target == fluxAllMain && bank[(size_t) j].main && bank[(size_t) j].kind == ControlDef::Knob))
                v += depth * lfo;
            if (target2 == j || (target2 == fluxAllMain && bank[(size_t) j].main && bank[(size_t) j].kind == ControlDef::Knob))
                v += depth2 * lfo;
            mk[(size_t) j] = juce::jlimit (0.0f, 1.0f, v);
        }

        processSlot (dsp, type, sub, mk);
    }
}

//==============================================================================
// Aura: a support stone. Split limits the partner to the lows or highs; Spread
// widens it; Invert makes it retreat while you play; Gate lets it act only on
// hits or only on tails.
void LoadoutProcessor::processAura (int p, int fx, int type, juce::dsp::AudioBlock<float>& block,
                                    const Controls& k)
{
    auto& pd = pairs[(size_t) p];
    const auto& m = mods[(size_t) p];
    const int numCh = (int) block.getNumChannels();
    const int n = (int) block.getNumSamples();

    const bool split  = m.splitOn->load() > 0.5f;
    const bool spread = m.spreadOn->load() > 0.5f && numCh > 1;
    const bool invert = m.invertOn->load() > 0.5f;
    const bool gate   = m.gateOn->load() > 0.5f;
    const bool highs  = m.band->load() > 0.5f;
    const bool tails  = m.gateMode->load() > 0.5f;
    const float sens  = m.sens->load();
    const float thr   = juce::Decibels::decibelsToGain (map::auraThreshDb (m.thresh->load()));
    const int spreadDelay = (int) (m.width->load() * 0.018 * sr);

    // 1. Split: the partner only sees one band; the other band bypasses it
    if (split)
    {
        pd.crossover.setCutoffFrequency (map::auraXoverHz (m.xover->load()));
        for (int ch = 0; ch < numCh; ++ch)
        {
            auto* d = block.getChannelPointer ((size_t) ch);
            auto* rest = pd.rest.getWritePointer (ch);
            for (int i = 0; i < n; ++i)
            {
                float lo = 0.0f, hi = 0.0f;
                pd.crossover.processSample (ch, d[i], lo, hi);
                d[i]    = highs ? hi : lo;
                rest[i] = highs ? lo : hi;
            }
        }
    }

    // Keep what goes into the partner so we can isolate what the partner adds
    for (int ch = 0; ch < numCh; ++ch)
        juce::FloatVectorOperations::copy (pd.input.getWritePointer (ch), block.getChannelPointer ((size_t) ch), n);

    // Amplify (part 1): push the partner's main dials further from centre
    const bool amp = m.ampOn->load() > 0.5f;
    const float ampAmt = m.ampAmount->load();
    auto kk = k;
    if (amp)
    {
        const auto& bank = coreControls (type);
        for (int j = 0; j < (int) bank.size(); ++j)
            if (bank[(size_t) j].main && bank[(size_t) j].kind == ControlDef::Knob && std::strcmp (bank[(size_t) j].name, "Mix") != 0)
                kk[(size_t) j] = juce::jlimit (0.0f, 1.0f, 0.5f + (k[(size_t) j] - 0.5f) * (1.0f + ampAmt * 2.0f));
    }

    processSlot (slots[(size_t) fx], type, block, kk);

    const bool echo = m.echoOn->load() > 0.5f;
    const int echoDelay = juce::jlimit (1, pd.echoBuf.getNumSamples() - 2, (int) (mapLog (m.echoTime->load(), 20.0f, 800.0f) * 0.001f * (float) sr));
    const bool ms = m.msOn->load() > 0.5f && numCh > 1;
    const bool keepSide = m.msMode->load() > 0.5f;
    const bool solo = m.soloOn->load() > 0.5f;
    const float wetGain = amp ? juce::Decibels::decibelsToGain (ampAmt * 12.0f) : 1.0f;   // Amplify (part 2): extra-wet

    // 2. Level followers on the partner's input
    const float aFast = 1.0f - std::exp (-1.0f / (0.001f * (float) sr));
    const float rFast = 1.0f - std::exp (-1.0f / (0.03f * (float) sr));
    const float aSlow = 1.0f - std::exp (-1.0f / (0.03f * (float) sr));
    const float rSlow = 1.0f - std::exp (-1.0f / (0.3f * (float) sr));
    const float gSmooth = 1.0f - std::exp (-1.0f / (0.008f * (float) sr));

    auto* spreadBuf = pd.spreadBuf.getWritePointer (0);
    const int spreadLen = pd.spreadBuf.getNumSamples();

    for (int i = 0; i < n; ++i)
    {
        float level = 0.0f;
        for (int ch = 0; ch < numCh; ++ch)
            level = juce::jmax (level, std::abs (pd.input.getSample (ch, i)));
        pd.envFast += (level - pd.envFast) * (level > pd.envFast ? aFast : rFast);
        pd.envSlow += (level - pd.envSlow) * (level > pd.envSlow ? aSlow : rSlow);

        float g = 1.0f;

        // 3. Invert: the louder you play, the further the effect retreats
        if (invert)
            g *= 1.0f - sens * juce::jlimit (0.0f, 1.0f, pd.envSlow * 4.0f);

        // 4. Gate: only on hits (sharp rises above the threshold) or only on tails
        if (gate)
        {
            const bool open = tails ? (pd.envFast < thr)
                                    : (pd.envFast > thr && pd.envFast > pd.envSlow * 1.3f);
            pd.gateGain += ((open ? 1.0f : 0.0f) - pd.gateGain) * gSmooth;
            g *= pd.gateGain;
        }

        // What the partner adds, scaled by the gains above
        float wetL = (block.getSample (0, i) - pd.input.getSample (0, i)) * g * wetGain;
        float wetR = numCh > 1 ? (block.getSample (1, i) - pd.input.getSample (1, i)) * g * wetGain : wetL;

        // 5. Spread: the right side hears the effect a moment later
        if (spread)
        {
            spreadBuf[pd.spreadPos] = wetR;
            int rp = pd.spreadPos - spreadDelay;
            if (rp < 0) rp += spreadLen;
            wetR = spreadBuf[rp];
            pd.spreadPos = (pd.spreadPos + 1) % spreadLen;
        }

        // 6. Mid/Side: keep the effect only in the centre, or only at the edges
        if (ms)
        {
            const float mid = 0.5f * (wetL + wetR), side = 0.5f * (wetL - wetR);
            wetL = keepSide ? side : mid;
            wetR = keepSide ? -side : mid;
        }

        // 7. Echo: a delayed ghost of what the partner adds
        if (echo)
        {
            auto* el = pd.echoBuf.getWritePointer (0); auto* er = pd.echoBuf.getWritePointer (1);
            const int elen = pd.echoBuf.getNumSamples();
            int rp = pd.echoPos - echoDelay; if (rp < 0) rp += elen;
            const float gl = el[rp], gr = er[rp];
            el[pd.echoPos] = wetL + gl * 0.45f;
            er[pd.echoPos] = wetR + gr * 0.45f;
            pd.echoPos = (pd.echoPos + 1) % elen;
            wetL += gl * 0.7f; wetR += gr * 0.7f;
        }

        // 8. Wet solo: hear only what the partner adds
        const float dryL = solo ? 0.0f : pd.input.getSample (0, i);
        block.setSample (0, i, dryL + wetL);
        if (numCh > 1)
            block.setSample (1, i, (solo ? 0.0f : pd.input.getSample (1, i)) + wetR);
    }

    if (split && ! solo)
        for (int ch = 0; ch < numCh; ++ch)
            juce::FloatVectorOperations::add (block.getChannelPointer ((size_t) ch), pd.rest.getReadPointer (ch), n);
}

//==============================================================================
// Fate: rolls new offsets for its partner's controls on a beat, bar, hit or
// click, then glides to them. Never writes a parameter.
void LoadoutProcessor::processFate (int p, int fx, int type, juce::dsp::AudioBlock<float>& block, const Controls& k)
{
    auto& pd = pairs[(size_t) p];
    const int when  = (int) param (modId (p, "fate_when"));
    const float amount = param (modId (p, "fate_amount"));
    const bool all  = param (modId (p, "fate_scope")) > 0.5f;
    const float glide = param (modId (p, "fate_glide"));
    const float roll = param (modId (p, "fate_roll"));
    const int n = (int) block.getNumSamples();
    const float dt = (float) n / (float) sr;

    bool trigger = false;
    if (roll != pd.fateLastRoll) { trigger = true; pd.fateLastRoll = roll; }   // the Roll button was pressed

    if (when <= 2)
    {
        const double beats = when == 0 ? 1.0 : when == 1 ? 4.0 : 16.0;
        const double ppq = hostPlaying ? ppqAtBlock + (double) sampleInBlock / sr * (bpm / 60.0) : -1.0;
        if (ppq >= 0.0)
        {
            const double tick = std::floor (ppq / beats);
            if (tick != pd.fateLastTick) { if (pd.fateLastTick >= 0.0) trigger = true; pd.fateLastTick = tick; }
        }
        else
        {
            pd.fluxPhase += dt * (bpm / 60.0) / beats;           // free-running when stopped
            if (pd.fluxPhase >= 1.0) { pd.fluxPhase -= 1.0; trigger = true; }
        }
    }
    else if (when == 3)
    {
        float level = 0.0f;
        for (int ch = 0; ch < (int) block.getNumChannels(); ++ch)
            for (int i = 0; i < n; ++i) level = juce::jmax (level, std::abs (block.getSample (ch, i)));
        pd.trigFast += (level - pd.trigFast) * (1.0f - std::exp (-dt / 0.002f));
        pd.trigSlow += (level - pd.trigSlow) * (1.0f - std::exp (-dt / 0.08f));
        if (pd.fateArmed && pd.trigFast > 0.02f && pd.trigFast > pd.trigSlow * 1.6f) { trigger = true; pd.fateArmed = false; }
        if (pd.trigFast < pd.trigSlow * 1.1f) pd.fateArmed = true;
    }

    const auto& bank = coreControls (type);
    if (trigger)
        for (int j = 0; j < (int) bank.size(); ++j)
        {
            const auto& def = bank[(size_t) j];
            const bool eligible = (all || def.main) && def.kind != ControlDef::Pattern;
            pd.fateTarget[(size_t) j] = eligible ? pd.rng.nextFloat() * 2.0f - 1.0f : 0.0f;
        }

    const float g = 1.0f - std::exp (-dt / juce::jmax (0.005f, glide * glide * 0.5f));   // at least 5 ms, never a jump
    auto mk = k;
    for (int j = 0; j < (int) bank.size(); ++j)
    {
        pd.fateOffset[(size_t) j] += (pd.fateTarget[(size_t) j] - pd.fateOffset[(size_t) j]) * g;
        mk[(size_t) j] = juce::jlimit (0.0f, 1.0f, k[(size_t) j] + pd.fateOffset[(size_t) j] * amount);
    }
    processSlot (slots[(size_t) fx], type, block, mk);
}

//==============================================================================
// Mirror: the linked stone's sound is heard backwards. Each piece of the
// recent past is played in reverse; two overlapping pieces with smooth fades
// keep it seamless. "Effect only" reverses just what the stone adds.
void LoadoutProcessor::processMirror (int p, int fx, int type, juce::dsp::AudioBlock<float>& block, const Controls& k)
{
    auto& pd = pairs[(size_t) p];
    const int numCh = (int) block.getNumChannels(), n = (int) block.getNumSamples();
    // Mix and Effect Only glide (a few ms) instead of switching at once
    const float sA = 1.0f - std::exp (-1.0f / (0.006f * (float) sr));
    const float onlyTarget = param (modId (p, "mirror_only")) > 0.5f ? 1.0f : 0.0f;
    const float mixTarget = param (modId (p, "mirror_mix"));
    if (! pd.mirrorPrimed) { pd.mirrorOnly = onlyTarget; pd.mirrorMix = mixTarget; pd.mirrorPrimed = true; }

    for (int ch = 0; ch < numCh; ++ch)
        juce::FloatVectorOperations::copy (pd.revDry.getWritePointer (ch), block.getChannelPointer ((size_t) ch), n);

    processSlot (slots[(size_t) fx], type, block, k);

    double seconds = mirrorLengthSeconds (param (modId (p, "mirror_length")));
    if (param (modId (p, "mirror_sync")) > 0.5f)
        seconds = mirrorDivisionBeats ((int) param (modId (p, "mirror_div"))) * 60.0 / bpm;
    seconds = juce::jlimit (0.03, (double) mirrorMaxSeconds, seconds);
    const int len = juce::jmax (64, (int) (seconds * sr));
    const int size = pd.revBuf.getNumSamples();
    if (pd.grainLen[0] == 0) { pd.grainLen[0] = pd.grainLen[1] = len; pd.grainPos[0] = 0; pd.grainPos[1] = len / 2; pd.grainStart[0] = pd.grainStart[1] = pd.revWrite; }

    for (int i = 0; i < n; ++i)
    {
        pd.mirrorOnly += (onlyTarget - pd.mirrorOnly) * sA;
        pd.mirrorMix += (mixTarget - pd.mirrorMix) * sA;
        const float only = pd.mirrorOnly, mixAmt = pd.mirrorMix;
        // What gets reversed: the stone's whole output, or only what it adds (blended while switching)
        float src[2];
        for (int ch = 0; ch < 2; ++ch)
        {
            const int c = juce::jmin (ch, numCh - 1);
            const float y = block.getSample (c, i);
            src[ch] = y - only * pd.revDry.getSample (c, i);
            pd.revBuf.setSample (ch, pd.revWrite, src[ch] * pd.revWriteGain);
        }

        float rev[2] { 0.0f, 0.0f };
        for (int g = 0; g < 2; ++g)
        {
            if (pd.grainPos[g] >= pd.grainLen[g])
            {
                pd.grainPos[g] = 0;
                pd.grainLen[g] = len;
                pd.grainStart[g] = pd.revWrite;
            }
            const int j = pd.grainPos[g];
            const float w = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) j / (float) pd.grainLen[g]);
            int idx = pd.grainStart[g] - 1 - j;
            while (idx < 0) idx += size;
            for (int ch = 0; ch < 2; ++ch) rev[ch] += pd.revBuf.getSample (ch, idx) * w;
            ++pd.grainPos[g];
        }
        if (++pd.revWrite >= size) pd.revWrite = 0;
        pd.revWriteFade = juce::jmin (1.0f, pd.revWriteFade + 1.0f / (0.01f * (float) sr));
        pd.revWriteGain = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * pd.revWriteFade);

        for (int ch = 0; ch < numCh; ++ch)
        {
            const float y = block.getSample (ch, i);
            const float forward = y - only * pd.revDry.getSample (ch, i);
            const float base = only * pd.revDry.getSample (ch, i);
            block.setSample (ch, i, base + forward * (1.0f - mixAmt) + rev[ch] * mixAmt);
        }
    }
}

//==============================================================================
// Morph: blends between two saved setups (A and B) of the linked stone.
// A setup that hasn't been saved yet is simply the stone's current settings.
void LoadoutProcessor::morphSave (int p, int which)
{
    if (p < 0 || p >= numPairs || which < 0 || which > 1) return;
    const int a = p * 2, b = a + 1;
    const int fx = getSlotType (a) == Morph ? b : a;
    for (int j = 0; j < numControls; ++j)
        morphSnap[(size_t) p][(size_t) which][(size_t) j].store (knobValues[(size_t) fx][(size_t) j]->load());
    morphSaved[(size_t) p][(size_t) which].store (true);
}

void LoadoutProcessor::processMorph (int p, int fx, int type, juce::dsp::AudioBlock<float>& block, const Controls& k)
{
    auto& pd = pairs[(size_t) p];
    const float target = param (modId (p, "morph_amount"));
    const float glide = param (modId (p, "morph_glide"));
    const float dt = (float) block.getNumSamples() / (float) sr;
    if (pd.morphSmooth < 0.0f) pd.morphSmooth = target;
    const float tc = glide * glide * 2.0f;
    pd.morphSmooth += (target - pd.morphSmooth) * (1.0f - std::exp (-dt / juce::jmax (0.005f, tc)));   // at least 5 ms
    const float t = pd.morphSmooth;

    const auto& bank = coreControls (type);
    Controls mk = k;
    const bool hasA = morphSaved[(size_t) p][0].load(), hasB = morphSaved[(size_t) p][1].load();
    for (int j = 0; j < numControls; ++j)
    {
        const float va = hasA ? morphSnap[(size_t) p][0][(size_t) j].load() : k[(size_t) j];
        const float vb = hasB ? morphSnap[(size_t) p][1][(size_t) j].load() : k[(size_t) j];
        const bool stepped = j < (int) bank.size() && bank[(size_t) j].kind != ControlDef::Knob;
        mk[(size_t) j] = stepped ? (t < 0.5f ? va : vb) : va + (vb - va) * t;   // switches and choices change halfway
    }
    processSlot (slots[(size_t) fx], type, block, mk);
}

//==============================================================================
// Sense: the loudness of another track (side chain), or this one, moves up to
// two of the linked stone's controls.
void LoadoutProcessor::processSense (int p, int fx, int type, juce::dsp::AudioBlock<float>& block, const Controls& k)
{
    auto& pd = pairs[(size_t) p];
    const int n = (int) block.getNumSamples();
    const bool fromSide = (int) param (modId (p, "sense_source")) == 0;
    const int band = (int) param (modId (p, "sense_band"));
    if (band != pd.senseBand)
    {
        pd.senseBand = band;
        if (band == 1) pd.senseFilter.lowpass (sr, 150.0f, 0.7f);
        else if (band == 2) pd.senseFilter.highpass (sr, 2500.0f, 0.7f);
        pd.senseFilter.reset();
    }
    const float att = engine::onePole (sr, mapLog (param (modId (p, "sense_attack")), 0.0005f, 0.1f));
    const float rel = engine::onePole (sr, mapLog (param (modId (p, "sense_release")), 0.01f, 2.0f));

    const int numCh = (int) block.getNumChannels();
    for (int i = 0; i < n; ++i)
    {
        float x = 0.0f;
        if (fromSide)
        {
            if (sideChannels > 0)
            {
                x = sideBuf.getSample (0, sampleInBlock + i);
                if (sideChannels > 1) x = 0.5f * (x + sideBuf.getSample (1, sampleInBlock + i));
            }
        }
        else
        {
            for (int ch = 0; ch < numCh; ++ch) x += block.getSample (ch, i);
            x /= (float) juce::jmax (1, numCh);
        }
        if (band > 0) x = pd.senseFilter.process (x, 0);
        const float a = std::abs (x);
        pd.senseEnv += (a - pd.senseEnv) * (a > pd.senseEnv ? att : rel);
    }
    // -50 dB .. 0 dB maps onto 0 .. 1, with a short glide so the controls it moves never jump
    const float rawLevel = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (pd.senseEnv, -100.0f) + 50.0f) / 50.0f);
    pd.senseLevel += (rawLevel - pd.senseLevel) * (1.0f - std::exp (-(float) n / (0.003f * (float) sr)));
    const float level = pd.senseLevel;
    // Changing what it listens to (or the band) fades over a few ms rather than jumping
    const float depthTarget1 = (param (modId (p, "sense_depth")) - 0.5f) * 2.0f;
    const float depthTarget2 = (param (modId (p, "sense_depth2")) - 0.5f) * 2.0f;
    const float dA = 1.0f - std::exp (-(float) n / (0.008f * (float) sr));
    pd.senseDepth1 += (depthTarget1 - pd.senseDepth1) * dA;
    pd.senseDepth2 += (depthTarget2 - pd.senseDepth2) * dA;

    Controls mk = k;
    const auto& bank = coreControls (type);
    auto apply = [&] (int target, float depth)
    {
        auto one = [&] (int j) { if (j >= 0 && j < numControls) mk[(size_t) j] = juce::jlimit (0.0f, 1.0f, mk[(size_t) j] + level * depth); };
        if (target == numControls)
        {
            for (int j = 0; j < (int) bank.size(); ++j) if (bank[(size_t) j].main && bank[(size_t) j].kind == ControlDef::Knob) one (j);
        }
        else one (target);
    };
    apply ((int) param (modId (p, "sense_target")), pd.senseDepth1);
    const int t2 = (int) param (modId (p, "sense_target2"));
    if (t2 > 0) apply (t2 - 1, pd.senseDepth2);
    processSlot (slots[(size_t) fx], type, block, mk);
}


void LoadoutProcessor::processBlock (juce::AudioBuffer<float>& whole, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    // Keep a copy of the side chain (if the host sends one), then work on the main bus only
    sideChannels = 0;
    if (getBusCount (true) > 1)
        if (auto* bus = getBus (true, 1); bus != nullptr && bus->isEnabled())
        {
            auto side = getBusBuffer (whole, true, 1);
            sideChannels = juce::jmin (2, side.getNumChannels());
            const int ns = juce::jmin (side.getNumSamples(), sideBuf.getNumSamples());
            for (int ch = 0; ch < sideChannels; ++ch)
                sideBuf.copyFrom (ch, 0, side, ch, 0, ns);
            if (ns < side.getNumSamples()) sideChannels = 0;   // unexpected block size: ignore rather than read past the end
        }
    auto buffer = getBusBuffer (whole, false, 0);

    juce::dsp::AudioBlock<float> full (buffer);
    const int total = buffer.getNumSamples();

    hostPlaying = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = juce::jmax (20.0, *b);
            if (auto q = pos->getPpqPosition()) ppqAtBlock = *q;
            hostPlaying = pos->getIsPlaying() && pos->getPpqPosition().hasValue();
        }

    // Possess listens to the notes being held
    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        auto& h = heldNotes;
        if (msg.isNoteOn())
        {
            bool found = false;
            for (int i = 0; i < h.count; ++i) if (h.note[i] == msg.getNoteNumber()) { h.velocity[i] = msg.getFloatVelocity(); found = true; }
            if (! found)
            {
                if (h.count == engine::NoteList::maxNotes)   // drop the oldest
                {
                    for (int i = 1; i < h.count; ++i) { h.note[i - 1] = h.note[i]; h.velocity[i - 1] = h.velocity[i]; }
                    --h.count;
                }
                h.note[h.count] = msg.getNoteNumber(); h.velocity[h.count] = msg.getFloatVelocity(); ++h.count;
            }
        }
        else if (msg.isNoteOff())
        {
            for (int i = 0; i < h.count; ++i)
                if (h.note[i] == msg.getNoteNumber())
                {
                    for (int j = i + 1; j < h.count; ++j) { h.note[j - 1] = h.note[j]; h.velocity[j - 1] = h.velocity[j]; }
                    --h.count;
                    break;
                }
        }
        else if (msg.isAllNotesOff() || msg.isAllSoundOff()) h.count = 0;
    }
    // MIDI is only read, never removed, so anything after Loadout still receives it

    if (panicRequest.exchange (false))
        panicPending = true;   // fade out (8 ms), clear everything, fade back in

    // Nothing equipped, nothing fading, output at 0 dB: leave the audio untouched,
    // bit for bit, so Loadout never colours the plug-ins around it.
    {
        bool anything = panicPending;   // (a fade between dry and dry changes nothing, so fades don't count)
        for (int s = 0; s < numSlots && ! anything; ++s)
            anything = getSlotType (s) != None || activeTypes[(size_t) s] != None;
        if (! anything && std::abs (outputValue->load()) < 0.05f)
        {
            // Untouched apart from the limiter's small fixed delay (reported to the host)
            const int nc = juce::jmin (2, buffer.getNumChannels());
            for (int i = 0; i < total; ++i)
                limiter.process (buffer.getWritePointer (0) + i, nc > 1 ? buffer.getWritePointer (1) + i : nullptr, nc, false);
            dcX = {}; dcY = {}; limGain = 1.0f;
            morph = 1.0f; morphState = 0;
            return;
        }
    }

    for (int start = 0; start < total; start += subBlock)
    {
        const int n = juce::jmin (subBlock, total - start);
        auto block = full.getSubBlock ((size_t) start, (size_t) n);
        sampleInBlock = start;
        const int numCh = (int) block.getNumChannels();

        // ---- Smooth swaps: changes to cores or links wait for a quick fade ----
        std::array<int, numSlots> wantTypes {};
        std::array<bool, numPairs> wantLinked {};
        std::array<Controls, numSlots> k {};
        // Knobs glide for a few milliseconds instead of jumping (automation steps, clicks on a knob)
        const float knobGlide = 1.0f - std::exp (-(float) n / (0.008f * (float) sr));
        for (int s = 0; s < numSlots; ++s)
        {
            wantTypes[(size_t) s] = getSlotType (s);
            const int t = activeTypes[(size_t) s];
            const auto& bank = coreControls (t);
            auto& sm = knobSmooth[(size_t) s];
            const bool snap = knobSmoothType[(size_t) s] != t;
            knobSmoothType[(size_t) s] = t;
            for (int j = 0; j < numControls; ++j)
            {
                const float raw = knobValues[(size_t) s][(size_t) j]->load();
                const bool smooth = j < (int) bank.size() && bank[(size_t) j].kind == ControlDef::Knob;
                if (snap || ! smooth) sm[(size_t) j] = raw;
                else sm[(size_t) j] += (raw - sm[(size_t) j]) * knobGlide;
                k[(size_t) s][(size_t) j] = sm[(size_t) j];
            }
        }
        for (int p = 0; p < numPairs; ++p) wantLinked[(size_t) p] = isLinked (p);

        bool pending = false;
        for (int s = 0; s < numSlots; ++s) pending |= wantTypes[(size_t) s] != activeTypes[(size_t) s];
        for (int p = 0; p < numPairs; ++p) pending |= wantLinked[(size_t) p] != activeLinked[(size_t) p];

        if ((pending || panicPending) && morphState != 1 && morph > 0.0f) morphState = 1;
        if (panicPending && morph <= 0.0f)
        {
            resetAll();
            panicPending = false;
            morphState = 2;
        }
        if (pending && (morph <= 0.0f))
        {
            for (int s = 0; s < numSlots; ++s)
            {
                const int t = wantTypes[(size_t) s];
                if (t != activeTypes[(size_t) s])
                {
                    slots[(size_t) s].reset();
                    slots[(size_t) s].currentType = t;
                    activeTypes[(size_t) s] = t;
                    pairs[(size_t) pairOf (s)].reset();
                }
            }
            for (int p = 0; p < numPairs; ++p)
            {
                const bool l = wantLinked[(size_t) p];
                if (l != activeLinked[(size_t) p]) { pairs[(size_t) p].reset(); activeLinked[(size_t) p] = l; }
            }
            morphState = 2;
        }

        for (int ch = 0; ch < numCh; ++ch)
            juce::FloatVectorOperations::copy (subDry.getWritePointer (ch), block.getChannelPointer ((size_t) ch), n);

        for (int p = 0; p < numPairs; ++p)
            processPair (p, block, activeTypes, k);

        // Fade between dry and processed while a swap happens (8 ms out, 15 ms in)
        const float m0 = morph;
        if (morphState == 1) morph = juce::jmax (0.0f, morph - (float) n / (0.008f * (float) sr));
        if (morphState == 2) morph = juce::jmin (1.0f, morph + (float) n / (0.015f * (float) sr));
        if (morphState == 2 && morph >= 1.0f) morphState = 0;

        if (m0 < 1.0f || morph < 1.0f)
            for (int ch = 0; ch < numCh; ++ch)
            {
                auto* d = block.getChannelPointer ((size_t) ch);
                const auto* dry = subDry.getReadPointer (ch);
                for (int i = 0; i < n; ++i)
                {
                    const float m = m0 + (morph - m0) * ((float) (i + 1) / (float) n);
                    d[i] = dry[i] + (d[i] - dry[i]) * m;
                }
            }
    }

    outputGain.setGainDecibels (outputValue->load());
    outputGain.process (juce::dsp::ProcessContextReplacing<float> (full));

    applySafetyOutput (buffer);
}

void LoadoutProcessor::resetAll()
{
    for (int s = 0; s < numSlots; ++s)
    {
        slots[(size_t) s].reset();
        slots[(size_t) s].currentType = activeTypes[(size_t) s];
    }
    for (int p = 0; p < numPairs; ++p)
    {
        pairs[(size_t) p].reset();
        pairs[(size_t) p].wasLinked = activeLinked[(size_t) p];
    }
}

// The invisible last stage. It can't be bypassed or switched off.
void LoadoutProcessor::applySafetyOutput (juce::AudioBuffer<float>& buffer)
{
    const int numCh = juce::jmin (2, buffer.getNumChannels());
    const int total = buffer.getNumSamples();

    // 1. Corrupted audio: if anything invalid appears, silence it, reset and fade back in
    bool bad = false;
    for (int ch = 0; ch < numCh && ! bad; ++ch)
    {
        const auto* d = buffer.getReadPointer (ch);
        for (int i = 0; i < total; ++i)
            if (! std::isfinite (d[i])) { bad = true; break; }
    }
    if (bad)
    {
        buffer.clear();
        resetAll();
        dcX = {}; dcY = {};
        limGain = 1.0f;
        limiter.reset();
        morph = 0.0f;
        morphState = 2;
        return;
    }

    // 2. DC filter (~5 Hz) so nothing can push a constant offset into speakers
    const float R = 1.0f - (juce::MathConstants<float>::twoPi * 5.0f / (float) sr);
    for (int ch = 0; ch < numCh; ++ch)
    {
        auto* d = buffer.getWritePointer (ch);
        for (int i = 0; i < total; ++i)
        {
            const float y = d[i] - dcX[(size_t) ch] + R * dcY[(size_t) ch];
            dcX[(size_t) ch] = d[i];
            dcY[(size_t) ch] = y;
            d[i] = y;
        }
    }

    // 3. Look-ahead true-peak limiter, ceiling -0.3 dBFS
    for (int i = 0; i < total; ++i)
        limiter.process (buffer.getWritePointer (0) + i, numCh > 1 ? buffer.getWritePointer (1) + i : nullptr, numCh, true);
}

void LoadoutProcessor::setQuality (int q)
{
    q = juce::jlimit (0, 2, q);
    if (q == getQuality()) return;
    apvts.state.setProperty ("quality", q, nullptr);
    if (preparedRate <= 0.0) return;   // applied at the next prepare
    // Rebuild the oversamplers with audio paused for a moment (message thread only)
    suspendProcessing (true);
    const auto channels = (juce::uint32) juce::jmax (1, getTotalNumOutputChannels());
    juce::dsp::ProcessSpec spec { preparedRate, (juce::uint32) subBlock, channels };
    for (int s = 0; s < numSlots; ++s) { slots[(size_t) s].prepare (spec, q); slots[(size_t) s].currentType = activeTypes[(size_t) s]; }
    morph = 0.0f; morphState = 2;   // fade back in
    suspendProcessing (false);
}

//==============================================================================
void LoadoutProcessor::Limiter::prepare (double sr)
{
    look = juce::jmax (8, (int) std::round (sr * 0.0015));
    delayLen = look - 1 + (histLen - 1 - (histLen / 2 - 1));   // look-ahead + the peak estimator's own delay
    for (auto& d : delay) d.assign ((size_t) delayLen, 0.0f);
    req.assign ((size_t) look, 1.0f);
    held.assign ((size_t) look, 1.0f);
    release = 1.0f - std::exp (-1.0f / (0.06f * (float) sr));

    // Windowed-sinc filters that estimate the waveform between samples (4x)
    const int mid = histLen / 2 - 1;   // estimate between taps mid and mid+1
    for (int k = 0; k < 3; ++k)
    {
        const double frac = (k + 1) * 0.25;
        double sum = 0.0;
        for (int t = 0; t < histLen; ++t)
        {
            const double x = (double) (t - mid) - frac;
            const double pi = juce::MathConstants<double>::pi;
            const double sinc = std::abs (x) < 1e-9 ? 1.0 : std::sin (pi * x) / (pi * x);
            const double u = x / (histLen / 2.0);
            const double w = std::abs (u) >= 1.0 ? 0.0 : 0.42 + 0.5 * std::cos (pi * u) + 0.08 * std::cos (2.0 * pi * u);
            phase[k][t] = (float) (sinc * w);
            sum += phase[k][t];
        }
        for (int t = 0; t < histLen; ++t) phase[k][t] = (float) (phase[k][t] / sum);
    }
    reset();
}

void LoadoutProcessor::Limiter::reset()
{
    for (auto& d : delay) std::fill (d.begin(), d.end(), 0.0f);
    std::fill (req.begin(), req.end(), 1.0f);
    std::fill (held.begin(), held.end(), 1.0f);
    for (auto& h : hist) std::fill (std::begin (h), std::end (h), 0.0f);
    delayPos = histPos = ringPos = 0;
    heldSum = (double) look;
    gain = 1.0f;
}

// One sample. Peaks (including ones between samples) are seen 'look' samples
// early; the gain eases down over that time so it is already low enough when
// the peak arrives, then recovers smoothly.
float LoadoutProcessor::Limiter::process (float* l, float* r, int numCh, bool active)
{
    constexpr float ceiling = 0.966f;   // -0.3 dBFS
    float* io[2] { l, r };
    const int mid = histLen / 2 - 1;

    float peak = 0.0f;
    for (int ch = 0; ch < numCh; ++ch)
    {
        hist[ch][histPos] = *io[ch];
        if (! active) continue;
        // hist in time order: oldest is at histPos + 1
        float ordered[histLen];
        for (int t = 0; t < histLen; ++t) ordered[t] = hist[ch][(histPos + 1 + t) % histLen];
        peak = juce::jmax (peak, std::abs (ordered[mid]));
        for (int k = 0; k < 3; ++k)
        {
            float acc = 0.0f;
            for (int t = 0; t < histLen; ++t) acc += ordered[t] * phase[k][t];
            peak = juce::jmax (peak, std::abs (acc));
        }
    }
    histPos = (histPos + 1) % histLen;

    // Required gain, held over the look-ahead, then averaged over it: the gain is
    // guaranteed low enough by the time the peak comes out of the delay
    constexpr float target = 0.955f;    // aim a little under the ceiling: headroom for peaks between the estimated points
    const float need = (active && peak > target) ? target / peak : 1.0f;
    req[(size_t) ringPos] = need;
    float mn = 1.0f;
    for (float v : req) mn = juce::jmin (mn, v);
    heldSum += (double) mn - (double) held[(size_t) ringPos];
    held[(size_t) ringPos] = mn;
    ringPos = (ringPos + 1) % look;
    if (ringPos == 0) { heldSum = 0.0; for (float v : held) heldSum += v; }   // no slow drift
    const float smooth = (float) (heldSum / (double) look);

    gain = smooth < gain ? smooth : gain + (smooth - gain) * release;
    if (! active) gain = 1.0f;

    // Delay the audio so it lines up with the gain
    for (int ch = 0; ch < numCh; ++ch)
    {
        auto& d = delay[(size_t) ch];
        const float out = d[(size_t) delayPos];
        d[(size_t) delayPos] = *io[ch];
        *io[ch] = active ? juce::jlimit (-ceiling, ceiling, out * gain) : out;
    }
    delayPos = (delayPos + 1) % delayLen;
    return gain;
}

//==============================================================================
juce::AudioProcessorEditor* LoadoutProcessor::createEditor()
{
    return new LoadoutEditor (*this);
}

void LoadoutProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName ("MORPH"), nullptr);
    juce::ValueTree morphTree ("MORPH");
    for (int p = 0; p < numPairs; ++p)
        for (int w = 0; w < 2; ++w)
        {
            if (! morphSaved[(size_t) p][(size_t) w].load()) continue;
            juce::ValueTree snap ("SNAP");
            snap.setProperty ("pair", p, nullptr);
            snap.setProperty ("which", w, nullptr);
            juce::String values;
            for (int j = 0; j < numControls; ++j) values << juce::String (morphSnap[(size_t) p][(size_t) w][(size_t) j].load(), 6) << " ";
            snap.setProperty ("values", values.trim(), nullptr);
            morphTree.appendChild (snap, nullptr);
        }
    state.appendChild (morphTree, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void LoadoutProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            const int before = getQuality();
            auto tree = juce::ValueTree::fromXml (*xml);
            for (auto& row : morphSaved) for (auto& b : row) b.store (false);
            if (auto morphTree = tree.getChildWithName ("MORPH"); morphTree.isValid())
            {
                for (auto snap : morphTree)
                {
                    const int pr = (int) snap.getProperty ("pair"), w = (int) snap.getProperty ("which");
                    if (pr < 0 || pr >= numPairs || w < 0 || w > 1) continue;
                    auto values = juce::StringArray::fromTokens (snap.getProperty ("values").toString(), " ", "");
                    for (int j = 0; j < numControls && j < values.size(); ++j)
                        morphSnap[(size_t) pr][(size_t) w][(size_t) j].store (juce::jlimit (0.0f, 1.0f, values[j].getFloatValue()));
                    morphSaved[(size_t) pr][(size_t) w].store (true);
                }
                tree.removeChild (morphTree, nullptr);
            }
            const int wanted = juce::jlimit (0, 2, (int) tree.getProperty ("quality", 1));
            tree.setProperty ("quality", before, nullptr);
            apvts.replaceState (tree);
            if (wanted != before)
            {
                if (juce::MessageManager::existsAndIsCurrentThread()) setQuality (wanted);
                else apvts.state.setProperty ("quality", wanted, nullptr);   // applied at the next prepare
            }
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new LoadoutProcessor();
}
