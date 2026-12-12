#include <cstring>
#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace loadout;

LoadoutProcessor::LoadoutProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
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
        layout.add (std::make_unique<juce::AudioParameterBool> (id ("aura_split"), pairName + " Aura Split", false));
        layout.add (std::make_unique<juce::AudioParameterFloat> (id ("aura_xover"), pairName + " Aura Crossover",
            juce::NormalisableRange<float> (0.0f, 1.0f), 0.45f,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return hz (map::auraXoverHz (v)); })));
        layout.add (std::make_unique<juce::AudioParameterChoice> (id ("aura_band"), pairName + " Aura Band", juce::StringArray { "Lows", "Highs" }, 1));
        layout.add (std::make_unique<juce::AudioParameterBool> (id ("aura_spread"), pairName + " Aura Spread", false));
        layout.add (std::make_unique<juce::AudioParameterFloat> (id ("aura_width"), pairName + " Aura Width",
            juce::NormalisableRange<float> (0.0f, 1.0f), 0.5f, pctText));
        layout.add (std::make_unique<juce::AudioParameterBool> (id ("aura_invert"), pairName + " Aura Invert", false));
        layout.add (std::make_unique<juce::AudioParameterFloat> (id ("aura_sens"), pairName + " Aura Sensitivity",
            juce::NormalisableRange<float> (0.0f, 1.0f), 0.7f, pctText));
        layout.add (std::make_unique<juce::AudioParameterBool> (id ("aura_gate"), pairName + " Aura Gate", false));
        layout.add (std::make_unique<juce::AudioParameterFloat> (id ("aura_thresh"), pairName + " Aura Threshold",
            juce::NormalisableRange<float> (0.0f, 1.0f), 0.6f,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
                { return juce::String (map::auraThreshDb (v), 0) + " dB"; })));
        layout.add (std::make_unique<juce::AudioParameterChoice> (id ("aura_gmode"), pairName + " Aura Gate Mode", juce::StringArray { "Hits", "Tails" }, 0));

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
        layout.add (std::make_unique<juce::AudioParameterBool> (id ("aura_echo"), pairName + " Aura Echo", false));
        layout.add (std::make_unique<juce::AudioParameterFloat> (id ("aura_etime"), pairName + " Aura Echo Time",
            juce::NormalisableRange<float> (0.0f, 1.0f), 0.4f,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String ((int) mapLog (v, 20.0f, 800.0f)) + " ms"; })));
        layout.add (std::make_unique<juce::AudioParameterBool> (id ("aura_amp"), pairName + " Aura Amplify", false));
        layout.add (std::make_unique<juce::AudioParameterFloat> (id ("aura_amount"), pairName + " Aura Amplify Amount",
            juce::NormalisableRange<float> (0.0f, 1.0f), 0.5f, pctText));
        layout.add (std::make_unique<juce::AudioParameterBool> (id ("aura_ms"), pairName + " Aura Mid/Side", false));
        layout.add (std::make_unique<juce::AudioParameterChoice> (id ("aura_msmode"), pairName + " Aura Mid/Side Mode", juce::StringArray { "Mid", "Side" }, 0));
        layout.add (std::make_unique<juce::AudioParameterBool> (id ("aura_solo"), pairName + " Aura Wet Solo", false));

        // Fate, Heart and Mirror
        for (int t : { (int) Fate, (int) Heart, (int) Mirror })
            for (auto& mp : modifierParams (t))
            {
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
void LoadoutProcessor::SlotDSP::prepare (const juce::dsp::ProcessSpec& spec)
{
    ember.prepare (spec.sampleRate);
    chrono.prepare (spec.sampleRate);
    abyss.prepare (spec.sampleRate);
    veil2.prepare (spec.sampleRate);
    tide.prepare (spec.sampleRate);
    ruin.prepare (spec.sampleRate); fury.prepare (spec.sampleRate); prism.prepare (spec.sampleRate);
    swarm.prepare (spec.sampleRate); shard.prepare (spec.sampleRate); mist.prepare (spec.sampleRate);
    bell.prepare (spec.sampleRate); ring.prepare (spec.sampleRate); anchor.prepare (spec.sampleRate);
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
    mist.reset(); bell.reset(); ring.reset(); anchor.reset();
    emberTone.reset();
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
    heartValue = -1.0f; heartGate = 0.0f;
}

void LoadoutProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    const auto channels = (juce::uint32) juce::jmax (1, getTotalNumOutputChannels());
    juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) subBlock, channels };

    for (auto& s : slots) { s.prepare (spec); s.currentType = None; }
    for (auto& p : pairs) p.prepare ((int) channels, subBlock, sampleRate);

    dryBuf.setSize ((int) channels, juce::jmax (subBlock, samplesPerBlock));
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
    return out == layouts.getMainInputChannelSet();
}

//==============================================================================
void LoadoutProcessor::processSlot (SlotDSP& dsp, int type, juce::dsp::AudioBlock<float>& block, const Controls& c)
{
    // Empty slots and unlinked modifiers pass audio straight through
    if (! isEffect (type)) return;

    const engine::Context ctx { sr, bpm, dsp.fastGlide };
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
            case Heart: processHeart (p, fx, types[(size_t) fx], block, k[(size_t) fx]); break;
            default:    processSlot (slots[(size_t) fx], types[(size_t) fx], block, k[(size_t) fx]); break;   // Mirror: partner plays as normal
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

    float weave = fusionValues[(size_t) p][0]->load();
    const float bond  = fusionValues[(size_t) p][1]->load();
    const float pulse = fusionValues[(size_t) p][2]->load();
    const float quirkKnob = fusionValues[(size_t) p][3]->load();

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
        if (((int) std::floor (beat * 2.0)) & 1) weave = weave + ((1.0f - weave) - weave) * q[QRatchet];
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
            d[i] = d[i] * inKeep + std::tanh (y) * fbGain * fbSign;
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
        for (int i = 0; i < n; ++i) d[i] = d[i] + (in[i] - d[i]) * weave;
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

    const float g = glide < 0.01f ? 1.0f : 1.0f - std::exp (-dt / (glide * glide * 0.5f));
    auto mk = k;
    for (int j = 0; j < (int) bank.size(); ++j)
    {
        pd.fateOffset[(size_t) j] += (pd.fateTarget[(size_t) j] - pd.fateOffset[(size_t) j]) * g;
        mk[(size_t) j] = juce::jlimit (0.0f, 1.0f, k[(size_t) j] + pd.fateOffset[(size_t) j] * amount);
    }
    processSlot (slots[(size_t) fx], type, block, mk);
}

//==============================================================================
// Heart: MIDI notes set the partner's pitch-like control (or any you choose);
// optionally the partner only sounds while a note is held.
void LoadoutProcessor::processHeart (int p, int fx, int type, juce::dsp::AudioBlock<float>& block, const Controls& k)
{
    auto& pd = pairs[(size_t) p];
    const int target = (int) param (modId (p, "heart_target")) - 1;   // -1 = auto
    const float glide = param (modId (p, "heart_glide"));
    const float velAmt = param (modId (p, "heart_velocity"));
    const bool gate = param (modId (p, "heart_gate")) > 0.5f;
    const int n = (int) block.getNumSamples(), numCh = (int) block.getNumChannels();
    const float dt = (float) n / (float) sr;

    // Which control does a note drive, and how does a note map onto it?
    int idx = target;
    auto noteToValue = [type] (int note)
    {
        const float hz = 440.0f * std::pow (2.0f, ((float) note - 69.0f) / 12.0f);
        auto inv = [] (float v, float lo, float hi) { return juce::jlimit (0.0f, 1.0f, std::log (v / lo) / std::log (hi / lo)); };
        switch (type)
        {
            case Bell:   return juce::jlimit (0.0f, 1.0f, ((float) note - 24.0f) / 72.0f);
            case Veil:   return inv (hz * 2.0f, 40.0f, 18000.0f);
            case Ring:   return inv (hz, 1.0f, 5000.0f);
            case Prism:  return juce::jlimit (0.0f, 1.0f, ((float) (note - 60) + 24.0f) / 48.0f);
            case Chrono: return inv (1000.0f / hz, 10.0f, 10000.0f);   // echo time = one cycle: plucked tones
            default:     return juce::jlimit (0.0f, 1.0f, ((float) note - 36.0f) / 60.0f);
        }
    };
    if (idx < 0) idx = 0;

    if (heartNote >= 0)
    {
        const float target01 = noteToValue (heartNote);
        if (pd.heartValue < 0.0f) pd.heartValue = target01;
        const float g = glide < 0.01f ? 1.0f : 1.0f - std::exp (-dt / (glide * glide * 0.5f));
        pd.heartValue += (target01 - pd.heartValue) * g;
    }

    auto mk = k;
    if (pd.heartValue >= 0.0f && idx < numControls) mk[(size_t) idx] = pd.heartValue;

    // Velocity pushes the partner's last main control (usually Mix)
    const auto& bank = coreControls (type);
    int mixIdx = -1;
    for (int j = 0; j < (int) bank.size(); ++j) if (bank[(size_t) j].main) mixIdx = j;
    if (mixIdx >= 0 && mixIdx != idx && heartNote >= 0)
        mk[(size_t) mixIdx] = juce::jlimit (0.0f, 1.0f, k[(size_t) mixIdx] * (1.0f - velAmt + velAmt * heartVelocity * 1.2f));

    processSlot (slots[(size_t) fx], type, block, mk);

    if (gate)
    {
        const float target01 = heartHeld ? 1.0f : 0.0f;
        const float prev = pd.heartGate;
        pd.heartGate += (target01 - pd.heartGate) * (1.0f - std::exp (-dt / (heartHeld ? 0.005f : 0.12f)));
        for (int ch = 0; ch < numCh; ++ch)
        {
            auto* d = block.getChannelPointer ((size_t) ch);
            const auto* in = pd.pre.getReadPointer (ch);
            for (int i = 0; i < n; ++i)
            {
                const float g = prev + (pd.heartGate - prev) * ((float) (i + 1) / (float) n);
                d[i] = in[i] + (d[i] - in[i]) * g;
            }
        }
    }
}

//==============================================================================
// Mirror: a linked Mirror copies its partner (core and live settings) onto
// another slot, with an optional shift of its first control and a level.
void LoadoutProcessor::applyMirrors (std::array<int, numSlots>& types, std::array<Controls, numSlots>& k,
                                     const std::array<bool, numPairs>& linked) const
{
    for (int p = 0; p < numPairs; ++p)
    {
        if (! linked[(size_t) p]) continue;
        const int a = p * 2, b = a + 1;
        const int mod = types[(size_t) a] == Mirror ? a : types[(size_t) b] == Mirror ? b : -1;
        if (mod < 0) continue;
        const int src = partnerOf (mod);
        if (! isEffect (types[(size_t) src])) continue;
        const int dst = juce::jlimit (0, numSlots - 1, (int) param (modId (p, "mirror_target")));
        if (pairOf (dst) == p) continue;                       // can't copy onto its own pair
        types[(size_t) dst] = types[(size_t) src];
        k[(size_t) dst] = k[(size_t) src];
        k[(size_t) dst][0] = juce::jlimit (0.0f, 1.0f, k[(size_t) src][0] + (param (modId (p, "mirror_shift")) - 0.5f));
        // Level scales the copy's last main control (its Mix, for most cores)
        const auto& bank = coreControls (types[(size_t) src]);
        for (int j = (int) bank.size() - 1; j >= 0; --j)
            if (bank[(size_t) j].main) { k[(size_t) dst][(size_t) j] *= param (modId (p, "mirror_level")); break; }
    }
}

void LoadoutProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    for (auto ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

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

    // Heart listens to incoming notes (latest note wins)
    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        if (msg.isNoteOn()) { heartNote = msg.getNoteNumber(); heartVelocity = msg.getFloatVelocity(); heartHeld = true; }
        else if (msg.isNoteOff() && msg.getNoteNumber() == heartNote) heartHeld = false;
        else if (msg.isAllNotesOff() || msg.isAllSoundOff()) heartHeld = false;
    }
    // MIDI is only read (for Heart), never removed, so anything after Loadout still receives it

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
        // Effective layout = parameters plus any Mirror copies
        std::array<int, numSlots> wantTypes {};
        std::array<bool, numPairs> wantLinked {};
        std::array<Controls, numSlots> k {};
        for (int s = 0; s < numSlots; ++s)
        {
            wantTypes[(size_t) s] = getSlotType (s);
            for (int j = 0; j < numControls; ++j)
                k[(size_t) s][(size_t) j] = knobValues[(size_t) s][(size_t) j]->load();
        }
        for (int p = 0; p < numPairs; ++p) wantLinked[(size_t) p] = isLinked (p);
        applyMirrors (wantTypes, k, wantLinked);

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

    // 3. Peak limiter with a hard ceiling at -0.3 dBFS
    constexpr float ceiling = 0.966f;
    const float release = 1.0f - std::exp (-1.0f / (0.08f * (float) sr));
    for (int i = 0; i < total; ++i)
    {
        float peak = 0.0f;
        for (int ch = 0; ch < numCh; ++ch)
            peak = juce::jmax (peak, std::abs (buffer.getSample (ch, i)));

        const float target = peak > ceiling ? ceiling / peak : 1.0f;
        if (target < limGain) limGain = target;
        else limGain += (target - limGain) * release;

        for (int ch = 0; ch < numCh; ++ch)
        {
            const float v = buffer.getSample (ch, i) * limGain;
            buffer.setSample (ch, i, juce::jlimit (-ceiling, ceiling, v));
        }
    }
}

//==============================================================================
juce::AudioProcessorEditor* LoadoutProcessor::createEditor()
{
    return new LoadoutEditor (*this);
}

void LoadoutProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void LoadoutProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new LoadoutProcessor();
}
