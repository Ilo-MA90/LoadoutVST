#pragma once
#include <juce_core/juce_core.h>
#include <juce_graphics/juce_graphics.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>
#include <utility>
#include <array>
#include <vector>

// Shared definitions for Loadout's cores: names, colours, knob labels,
// flavour text and the mapping from 0..1 knob values to real units.
namespace loadout
{
enum CoreType
{
    None = 0,
    // Effect cores (make sound)
    // (Code names stay as first written; the names players see are in coreInfo:
    //  Abyss=Gravity, Veil=Shroud, Tide=Wave, Fury=Spark, Shard=Fracture, Mist=Cloud,
    //  Ring=Metal, Anchor=Contain, Aura=Charm, Fate=Dice)
    Ember, Chrono, Abyss, Veil, Tide, Ruin, Fury, Prism, Swarm, Shard, Mist, Bell, Ring, Anchor, Possess,
    Frost, Transform, Growth, Recall, Lens, Teleport,
    // Modifiers (reshape their linked partner)
    Flux, Aura, Fate, Mirror, Morph, Sense,
    NumCoreTypes
};

constexpr int lastEffect = Teleport;

inline bool isModifier (int t) { return t >= Flux && t < NumCoreTypes; }
inline bool isEffect (int t)   { return t != None && ! isModifier (t); }

constexpr int numSlots = 8;
constexpr int numPairs = numSlots / 2;
constexpr int numControls = 16;   // every slot has a bank of 16; each core decides what they mean
constexpr int numMain = 4;        // up to 4 are "main" and shown up front
constexpr int numKnobs = 4;       // fusion knobs (Weave, Bond, Pulse, Quirk)

using Controls = std::array<float, numControls>;

// Slots sit in pairs: (0,1) (2,3) (4,5) (6,7). A pair can be linked.
inline int partnerOf (int slot) { return slot ^ 1; }
inline int pairOf (int slot)    { return slot / 2; }

struct CoreInfo
{
    const char* name;
    const char* family;
    juce::uint32 colour;
    const char* knobs[3];          // legacy labels; see coreControls()
    const char* description;
};

// One control in a core's bank
struct ControlDef
{
    enum Kind { Knob, Choice, Toggle, Pattern };   // Pattern: 16 on/off steps packed into one value
    const char* name;
    Kind kind;
    float def;                      // default (normalised 0..1)
    juce::StringArray options;      // for Choice
    bool main;                      // shown on the Main page and in fusions
};

inline const CoreInfo& coreInfo (int type)
{
    static const CoreInfo infos[] = {
        { "Empty",    "", 0xff3a3f66, { "-", "-", "-" }, "" },
        { "Ember",    "", 0xffe8553e, { "Heat", "Tone", "Mix" }, "" },
        { "Chrono",   "", 0xffe8b23a, { "Time", "Echoes", "Mix" }, "" },
        { "Gravity",  "", 0xff2fc7b8, { "Depth", "Murk", "Mix" }, "" },
        { "Shroud",   "", 0xfff08fb0, { "Cutoff", "Bite", "Mix" }, "" },
        { "Wave",     "", 0xffc9d4e6, { "Rate", "Depth", "Pan" }, "" },
        { "Ruin",     "", 0xff9a8fc8, { "-", "-", "-" }, "" },
        { "Spark",    "", 0xff4f9a6a, { "-", "-", "-" }, "" },
        { "Prism",    "", 0xffe8e2f8, { "-", "-", "-" }, "" },
        { "Swarm",    "", 0xff4fb0c8, { "-", "-", "-" }, "" },
        { "Fracture", "", 0xffd690e8, { "-", "-", "-" }, "" },
        { "Cloud",    "", 0xff9fd6a0, { "-", "-", "-" }, "" },
        { "Bell",     "", 0xffb0d050, { "-", "-", "-" }, "" },
        { "Metal",    "", 0xffc8b070, { "-", "-", "-" }, "" },
        { "Contain",  "", 0xff8c8c96, { "-", "-", "-" }, "" },
        { "Possess",  "", 0xffe02848, { "-", "-", "-" }, "" },
        { "Frost",    "", 0xffd8ecff, { "-", "-", "-" }, "" },
        { "Transform","", 0xffc8902e, { "-", "-", "-" }, "" },
        { "Growth",   "", 0xff1f9a6a, { "-", "-", "-" }, "" },
        { "Recall",   "", 0xff8a7a6a, { "-", "-", "-" }, "" },
        { "Lens",     "", 0xfff2d04a, { "-", "-", "-" }, "" },
        { "Teleport", "", 0xff5a4ab8, { "-", "-", "-" }, "" },
        { "Flux",     "", 0xffa86bf0, { "-", "-", "-" }, "" },
        { "Charm",    "", 0xff8ccfee, { "-", "-", "-" }, "" },
        { "Dice",     "", 0xff4a6ee0, { "-", "-", "-" }, "" },
        { "Mirror",   "", 0xffa0a8b8, { "-", "-", "-" }, "" },
        { "Morph",    "", 0xff3fa894, { "-", "-", "-" }, "" },
        { "Sense",    "", 0xffeadfd0, { "-", "-", "-" }, "" },
    };
    return infos[juce::jlimit (0, (int) NumCoreTypes - 1, type)];
}

inline juce::StringArray coreNames()
{
    juce::StringArray names;
    for (int t = 0; t < NumCoreTypes; ++t)
        names.add (coreInfo (t).name);
    return names;
}

inline juce::Colour coreColour (int type) { return juce::Colour (coreInfo (type).colour); }

inline float mapLog (float n, float lo, float hi) { return lo * std::pow (hi / lo, n); }

inline int choiceIndex (float v, int count) { return juce::jlimit (0, count - 1, (int) (v * (float) count)); }
inline float choiceValue (int index, int count) { return ((float) index + 0.5f) / (float) count; }


// ---- Fusions: rule-based. Each pairing rolls its own hidden quirks. -------
// The roll is fixed per pairing (a hash of the two stones), so a fusion you
// discover always sounds the same. Some pairings get two wild quirks, some one,
// some none at all.
enum Quirk { QNone = 0, QCrossfeed, QShadow, QSwap, QRatchet, QErode, QBloom, QInvert, QCatch, QUndertone, NumQuirks };

inline juce::uint32 fusionHash (int a, int b)
{
    if (a > b) std::swap (a, b);
    juce::uint32 h = (juce::uint32) (a * 73856093) ^ (juce::uint32) (b * 19349663) ^ 0x5bd1e995u;
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
    return h;
}

// The hidden roll, without any text (safe for the audio thread)
inline void fusionQuirks (int a, int b, int q[2], float w[2])
{
    q[0] = q[1] = QNone; w[0] = w[1] = 0.0f;
    if (! isEffect (a) || ! isEffect (b)) return;
    const auto h = fusionHash (a, b);
    const int count = (int) (h % 10) < 2 ? 0 : (int) (h % 10) < 7 ? 1 : 2;
    for (int i = 0; i < count; ++i)
    {
        q[i] = 1 + (int) ((h >> (4 + i * 8)) % (NumQuirks - 1));
        w[i] = 0.35f + 0.65f * (float) ((h >> (12 + i * 7)) & 0x7f) / 127.0f;
    }
    if (count == 2 && q[1] == q[0]) q[1] = 1 + (q[0] % (NumQuirks - 1));
}

// Fusions have no names: a linked pair is simply shown as both stones.
inline juce::String pairTitle (int a, int b)
{
    return juce::String (coreInfo (a).name) + " + " + coreInfo (b).name;
}

inline const char* fusionKnobName (int k) { static const char* n[] = { "Weave", "Bond", "Pulse", "Quirk" }; return n[k]; }

inline juce::String formatFusionKnob (int k, float n)
{
    if (k == 0) return n < 0.02f ? "Series" : (n > 0.98f ? "Parallel" : juce::String (juce::roundToInt (n * 100.0f)) + "%");
    return juce::String (juce::roundToInt (n * 100.0f)) + "%";
}

// ---- Flux (LFO modifier) ---------------------------------------------------
inline juce::StringArray fluxShapes() { return { "Sine", "Triangle", "Rise", "Fall", "Square", "Random", "Drift", "Steps" }; }
constexpr int fluxStepsShape = 7;
inline juce::StringArray fluxTargets()
{
    juce::StringArray t;
    for (int i = 0; i < numControls; ++i) t.add ("Control " + juce::String (i + 1));
    t.add ("All main");
    return t;
}
constexpr int fluxAllMain = numControls;

struct Division { const char* name; double beats; };
inline const Division* divisions()
{
    static const Division d[] = {
        { "8 bars", 32.0 }, { "4 bars", 16.0 }, { "2 bars", 8.0 }, { "1 bar", 4.0 }, { "1/2", 2.0 },
        { "1/4", 1.0 }, { "1/4 T", 2.0 / 3.0 }, { "1/8", 0.5 }, { "1/8 T", 1.0 / 3.0 }, { "1/16", 0.25 },
        { "1/16 T", 1.0 / 6.0 }, { "1/32", 0.125 }, { "1/64", 0.0625 } };
    return d;
}
constexpr int numDivisions = 13;
inline juce::StringArray divisionNames()
{
    juce::StringArray s;
    for (int i = 0; i < numDivisions; ++i) s.add (divisions()[i].name);
    return s;
}

// Chrono's note values (beats per echo)
inline const std::vector<Division>& chronoDivisions()
{
    static const std::vector<Division> d = {
        { "1/64", 0.0625 }, { "1/32", 0.125 }, { "1/16 T", 1.0 / 6.0 }, { "1/16", 0.25 }, { "1/16 D", 0.375 },
        { "1/8 T", 1.0 / 3.0 }, { "1/8", 0.5 }, { "1/8 D", 0.75 }, { "1/4 T", 2.0 / 3.0 }, { "1/4", 1.0 },
        { "1/4 D", 1.5 }, { "1/2", 2.0 }, { "1/2 D", 3.0 }, { "1 bar", 4.0 }, { "2 bars", 8.0 }, { "4 bars", 16.0 } };
    return d;
}
inline juce::StringArray chronoDivisionNames()
{
    juce::StringArray s;
    for (auto& d : chronoDivisions()) s.add (d.name);
    return s;
}

// ---- Knob mappings (normalised 0..1 -> real units) -------------------------
namespace map
{
    inline float emberHeatDb (float n)  { return n * 30.0f; }
    inline float emberToneHz (float n)  { return mapLog (n, 800.0f, 18000.0f); }
    inline float chronoTimeMs (float n) { return mapLog (n, 10.0f, 10000.0f); }
    inline float chronoFb (float n)     { return n * 0.92f; }
    inline float veilCutoffHz (float n) { return mapLog (n, 40.0f, 18000.0f); }
    inline float veilQ (float n)        { return mapLog (n, 0.5f, 10.0f); }
    inline float tideRateHz (float n)   { return mapLog (n, 0.05f, 2000.0f); }
    inline float fluxRateHz (float n)   { return mapLog (n, 0.02f, 5000.0f); }
    inline float auraXoverHz (float n)  { return mapLog (n, 60.0f, 8000.0f); }
    inline float auraThreshDb (float n) { return -60.0f + 60.0f * n; }
}

inline juce::String hz (float f)
{
    if (f < 1.0f) return juce::String (f, 2) + " Hz";
    if (f < 100.0f) return juce::String (f, 1) + " Hz";
    return f >= 1000.0f ? juce::String (f / 1000.0f, 1) + " kHz" : juce::String ((int) f) + " Hz";
}

inline juce::String pct (float n) { return juce::String (juce::roundToInt (n * 100.0f)) + "%"; }

inline juce::String formatKnob (int type, int knob, float n)
{
    switch (type)
    {
        case Ember:
            if (knob == 0)  return "+" + juce::String (map::emberHeatDb (n), 1) + " dB";
            if (knob == 1)  return hz (mapLog (n, 1500.0f, 20000.0f));
            if (knob == 5)  return hz (mapLog (n, 0.1f, 4.0f));
            if (knob == 7)  return hz (mapLog (n, 4.0f, 30.0f));
            if (knob == 10) return "+" + juce::String (n * 6.0f, 1) + " dB";
            break;
        case Chrono:
            if (knob == 0)
            {
                const float ms = map::chronoTimeMs (n);
                return ms >= 1000.0f ? juce::String (ms / 1000.0f, 2) + " s" : juce::String ((int) ms) + " ms";
            }
            if (knob == 1) return n >= 0.99f ? "Infinite" : pct (n);
            if (knob == 2)
            {
                if (std::abs (n - 0.5f) < 0.02f) return "Neutral";
                return n < 0.5f ? "Dark " + pct ((0.5f - n) * 2.0f) : "Thin " + pct ((n - 0.5f) * 2.0f);
            }
            break;
        case Abyss:
            if (knob == 0) { const float t = mapLog (n, 0.3f, 60.0f); return t >= 10.0f ? juce::String ((int) t) + " s" : juce::String (t, 1) + " s"; }
            if (knob == 5) return juce::String ((int) (n * 500.0f)) + " ms";
            if (knob == 8) return hz (mapLog (n, 20.0f, 1200.0f));
            if (knob == 9) return hz (mapLog (n, 1500.0f, 20000.0f));
            break;
        case Veil:
            if (knob == 0) return hz (map::veilCutoffHz (n));
            if (knob == 2) return "+" + juce::String (n * 24.0f, 1) + " dB";
            if (knob == 7) return (n >= 0.5f ? "+" : "") + juce::String (n * 4.0f - 2.0f, 1) + " oct";
            break;
        case Tide:
            if (knob == 0) return hz (map::tideRateHz (n));
            if (knob == 2) return n < 0.02f ? "Tremolo" : (n > 0.98f ? "Auto-pan" : pct (n));
            if (knob == 7) return juce::String ((int) (n * 180.0f)) + " deg";
            if (knob == 9) return juce::String ((int) (1.0f + n * 50.0f)) + " ms";
            break;
        case Ruin:
            if (knob == 0) return juce::String (1 + (int) (n * 15.0f)) + " bit";
            if (knob == 1) return hz (mapLog (n, 400.0f, 48000.0f));
            if (knob == 6) return hz (mapLog (n, 1000.0f, 20000.0f));
            break;
        case Fury:
            if (knob == 0) return "+" + juce::String (n * 40.0f, 1) + " dB";
            if (knob == 1) return hz (mapLog (n, 1000.0f, 20000.0f));
            if (knob == 6) return hz (mapLog (n, 20.0f, 800.0f));
            if (knob == 7) return juce::String (n * 18.0f - 12.0f, 1) + " dB";
            break;
        case Prism:
            if (knob == 0) { const int st = juce::roundToInt (n * 48.0f - 24.0f); return (st > 0 ? "+" : "") + juce::String (st) + " st"; }
            if (knob == 1) return juce::String ((int) (n * 50.0f)) + " ct";
            if (knob == 5) return juce::String ((int) mapLog (n, 20.0f, 150.0f)) + " ms";
            break;
        case Swarm:
            if (knob == 0) return hz (mapLog (n, 0.02f, 8.0f));
            if (knob == 4) { const int f = juce::roundToInt ((n - 0.5f) * 180.0f); return (f > 0 ? "+" : "") + juce::String (f) + "%"; }
            break;
        case Shard:
            if (knob == 6) { const int st = juce::roundToInt (n * 24.0f - 12.0f); return (st > 0 ? "+" : "") + juce::String (st) + " st"; }
            break;
        case Mist:
            if (knob == 0) return juce::String ((int) mapLog (n, 10.0f, 500.0f)) + " ms";
            if (knob == 1) return juce::String (mapLog (n, 1.0f, 80.0f), 1) + "/s";
            if (knob == 4) { const int st = juce::roundToInt (n * 48.0f - 24.0f); return (st > 0 ? "+" : "") + juce::String (st) + " st"; }
            if (knob == 5) return juce::String (n * 12.0f, 1) + " st";
            break;
        case Bell:
            if (knob == 0) return juce::MidiMessage::getMidiNoteName (24 + juce::roundToInt (n * 72.0f), true, true, 4);
            if (knob == 1) return juce::String (mapLog (n, 0.1f, 12.0f), 1) + " s";
            break;
        case Ring:
            if (knob == 0) return hz (mapLog (n, 1.0f, 5000.0f));
            if (knob == 5) return juce::String (juce::roundToInt ((n - 0.5f) * 100.0f)) + " Hz";
            break;
        case Anchor:
            if (knob == 0) return juce::String (-n * 50.0f, 1) + " dB";
            if (knob == 1) return juce::String (mapLog (n, 1.5f, 20.0f), 1) + ":1";
            if (knob == 2) return n < 0.33f ? "Fast" : n < 0.66f ? "Medium" : "Slow";
            if (knob == 6) return hz (mapLog (n, 20.0f, 500.0f));
            if (knob == 7) return juce::String (n * 24.0f - 12.0f, 1) + " dB";
            break;
        case Frost:
            if (knob == 0) return n < 0.01f ? "Off" : juce::String (mapLog (n, 0.05f, 6.0f), 2) + " s";
            if (knob == 4) { const int st = juce::roundToInt (n * 24.0f - 12.0f); return (st > 0 ? "+" : "") + juce::String (st) + " st"; }
            if (knob == 5) return juce::String ((n - 0.5f) * 12.0f, 1) + " dB/oct";
            if (knob == 8) return juce::String ((int) mapLog (n, 20.0f, 3000.0f)) + " ms";
            break;
        case Transform:
            if (knob == 0 || knob == 1) { const int p = juce::roundToInt ((n - 0.5f) * 200.0f); return p == 0 ? "0" : (p > 0 ? "+" : "") + juce::String (p) + "%"; }
            if (knob == 2) return juce::String ((int) mapLog (n, 5.0f, 80.0f)) + " ms";
            if (knob == 4) return hz (mapLog (n, 20.0f, 2000.0f));
            if (knob == 5) return juce::String (n * 24.0f - 12.0f, 1) + " dB";
            break;
        case Growth:
            if (knob == 4) return hz (mapLog (n, 60.0f, 800.0f));
            if (knob == 6) return hz (mapLog (n, 80.0f, 1000.0f));
            break;
        case Recall:
            if (knob == 0) { const float t = mapLog (n, 0.05f, 4.0f); return t < 1.0f ? juce::String ((int) (t * 1000.0f)) + " ms" : juce::String (t, 2) + " s"; }
            if (knob == 7) return "x" + juce::String (mapLog (n, 0.125f, 1.0f), 2);
            if (knob == 10) return juce::String ((int) mapLog (n, 2.0f, 200.0f)) + " ms";
            break;
        case Lens:
            if (knob == 0) { const float d = (n - 0.5f) * 12.0f; return std::abs (d) < 0.05f ? "Flat" : (d > 0 ? "Bright " : "Dark ") + juce::String (std::abs (d), 1) + " dB"; }
            if (knob == 1) return "+" + juce::String (n * 9.0f, 1) + " dB";
            if (knob == 4) return hz (mapLog (n, 200.0f, 4000.0f));
            if (knob == 5) return juce::String ((n - 0.5f) * 12.0f, 1) + " dB";
            if (knob == 6) return hz (mapLog (n, 2000.0f, 10000.0f));
            if (knob == 7) return juce::String (n * 24.0f - 12.0f, 1) + " dB";
            break;
        case Teleport:
            if (knob == 1) return juce::String (mapLog (n, 1.0f, 25.0f), 1) + " ms";
            if (knob == 11) return juce::String (mapLog (n, 0.2f, 3.0f), 1) + " s";
            break;
        case Possess:
            if (knob == 1) { const int st = juce::roundToInt (n * 24.0f - 12.0f); return st == 0 ? "Natural" : (st > 0 ? "+" : "") + juce::String (st) + " st"; }
            if (knob == 6) return juce::MidiMessage::getMidiNoteName (24 + juce::roundToInt (n * 72.0f), true, true, 4);
            if (knob == 8) return juce::String ((int) (n * n * 500.0f)) + " ms";
            if (knob == 11) return juce::String ((int) mapLog (n, 10.0f, 400.0f)) + " ms";
            if (knob == 13) return juce::String (n * 24.0f - 12.0f, 1) + " dB";
            break;
        default:
            break;
    }
    return pct (n);
}

// ---- Parameters for the simpler modifiers (Dice, Mirror) -------------------
struct ModParam { const char* id; ControlDef def; };

inline juce::StringArray mirrorDivisionNames() { return { "1/16", "1/8", "1/4", "1/2", "1 bar" }; }
inline double mirrorDivisionBeats (int i) { static const double b[] = { 0.25, 0.5, 1.0, 2.0, 4.0 }; return b[juce::jlimit (0, 4, i)]; }
constexpr float mirrorMaxSeconds = 2.0f;

inline const std::vector<ModParam>& modifierParams (int type)
{
    using K = ControlDef;
    static const std::vector<ModParam> none;
    static const std::vector<ModParam> fate = {
        { "fate_when",   { "When", K::Choice, choiceValue (1, 5), { "Every beat", "Every bar", "Every 4 bars", "Every hit", "Only on Roll" }, true } },
        { "fate_amount", { "Amount", K::Knob, 0.4f, {}, true } },
        { "fate_scope",  { "Scope", K::Choice, choiceValue (0, 2), { "Main", "All" }, true } },
        { "fate_glide",  { "Glide", K::Knob, 0.2f, {}, true } },
        { "fate_roll",   { "Roll", K::Toggle, 0.0f, {}, true } },
    };
    // Mirror: the linked stone's sound, heard backwards in overlapping pieces
    static const std::vector<ModParam> mirror = {
        { "mirror_length", { "Length", K::Knob, 0.55f, {}, true } },
        { "mirror_sync",   { "Sync", K::Toggle, 1.0f, {}, true } },
        { "mirror_div",    { "Division", K::Choice, choiceValue (2, 5), mirrorDivisionNames(), true } },
        { "mirror_mix",    { "Mix", K::Knob, 1.0f, {}, true } },
        { "mirror_only",   { "Effect Only", K::Toggle, 1.0f, {}, true } },
    };
    // Morph: two saved setups of the linked stone, and a knob to sweep between them.
    // Save A / Save B are buttons in the window, not parameters (ids containing "_save").
    static const std::vector<ModParam> morph = {
        { "morph_amount", { "Morph", K::Knob, 0.0f, {}, true } },
        { "morph_glide",  { "Glide", K::Knob, 0.1f, {}, true } },
        { "morph_saveA",  { "Save A", K::Toggle, 0.0f, {}, true } },
        { "morph_saveB",  { "Save B", K::Toggle, 0.0f, {}, true } },
    };
    static juce::StringArray senseTargets = [] { juce::StringArray t; for (int i = 0; i < numControls; ++i) t.add ("Control " + juce::String (i + 1)); t.add ("All main"); return t; }();
    static juce::StringArray senseTargets2 = [] { juce::StringArray t { "Off" }; for (int i = 0; i < numControls; ++i) t.add ("Control " + juce::String (i + 1)); return t; }();
    // Sense: another track (or this one) moves the linked stone's controls
    static const std::vector<ModParam> sense = {
        { "sense_source",  { "Listen To", K::Choice, choiceValue (0, 2), { "Side chain", "This track" }, true } },
        { "sense_target",  { "Target", K::Choice, choiceValue (0, numControls + 1), senseTargets, true } },
        { "sense_depth",   { "Depth", K::Knob, 0.8f, {}, true } },
        { "sense_band",    { "Band", K::Choice, choiceValue (0, 3), { "Full", "Lows", "Highs" }, true } },
        { "sense_attack",  { "Attack", K::Knob, 0.2f, {}, true } },
        { "sense_release", { "Release", K::Knob, 0.4f, {}, true } },
        { "sense_target2", { "Target 2", K::Choice, choiceValue (0, numControls + 1), senseTargets2, true } },
        { "sense_depth2",  { "Depth 2", K::Knob, 0.5f, {}, true } },
    };
    if (type == Fate) return fate;
    if (type == Mirror) return mirror;
    if (type == Morph) return morph;
    if (type == Sense) return sense;
    return none;
}

inline float mirrorLengthSeconds (float v) { return mapLog (v, 0.05f, mirrorMaxSeconds); }

inline juce::String formatModParam (const char* id, float v)
{
    const juce::String s (id);
    if (s == "fate_glide" || s == "morph_glide") return juce::String ((int) (v * v * 2000.0f)) + " ms";
    if (s == "morph_amount") return v < 0.005f ? "A" : v > 0.995f ? "B" : juce::String (juce::roundToInt ((1.0f - v) * 100.0f)) + " A / " + juce::String (juce::roundToInt (v * 100.0f)) + " B";
    if (s == "sense_depth" || s == "sense_depth2") { const int p = juce::roundToInt ((v - 0.5f) * 200.0f); return (p > 0 ? "+" : "") + juce::String (p) + "%"; }
    if (s == "sense_attack") return juce::String (mapLog (v, 0.5f, 100.0f), 1) + " ms";
    if (s == "sense_release") return juce::String ((int) mapLog (v, 10.0f, 2000.0f)) + " ms";
    if (s == "mirror_length") { const float t = mirrorLengthSeconds (v); return t < 1.0f ? juce::String ((int) (t * 1000.0f)) + " ms" : juce::String (t, 2) + " s"; }
    return pct (v);
}
// ---- Control banks ---------------------------------------------------------
inline const std::vector<ControlDef>& coreControls (int type)
{
    using K = ControlDef;
    static const std::vector<ControlDef> none;
    static const std::vector<ControlDef> banks[] = {
        {},
        // Ember: tape and warmth
        { { "Heat", K::Knob, 0.35f, {}, true }, { "Tone", K::Knob, 0.7f, {}, true }, { "Wow", K::Knob, 0.2f, {}, true },
          { "Mix", K::Knob, 1.0f, {}, true },
          { "Machine", K::Choice, choiceValue (0, 3), { "Cassette", "Reel", "Worn" }, false },
          { "Wow Rate", K::Knob, 0.4f, {}, false }, { "Flutter", K::Knob, 0.2f, {}, false },
          { "Flutter Rate", K::Knob, 0.5f, {}, false }, { "Dropouts", K::Knob, 0.0f, {}, false },
          { "Hiss", K::Knob, 0.15f, {}, false }, { "Bump", K::Knob, 0.4f, {}, false } },
        // Chrono: the echo machine
        { { "Time", K::Knob, 0.45f, {}, true }, { "Echoes", K::Knob, 0.4f, {}, true }, { "Colour", K::Knob, 0.5f, {}, true },
          { "Mix", K::Knob, 0.35f, {}, true },
          { "Mode", K::Choice, choiceValue (1, 3), { "Clean", "Tape", "Diffuse" }, false },
          { "Sync", K::Toggle, 0.0f, {}, false },
          { "Division", K::Choice, choiceValue (6, 16), chronoDivisionNames(), false },
          { "Ping-pong", K::Toggle, 0.0f, {}, false }, { "Reverse", K::Toggle, 0.0f, {}, false },
          { "Warble", K::Knob, 0.2f, {}, false }, { "Width", K::Knob, 0.0f, {}, false } },
        // Abyss: spaces
        { { "Depth", K::Knob, 0.4f, {}, true }, { "Murk", K::Knob, 0.4f, {}, true }, { "Shimmer", K::Knob, 0.0f, {}, true },
          { "Mix", K::Knob, 0.35f, {}, true },
          { "Space", K::Choice, choiceValue (1, 4), { "Room", "Hall", "Plate", "Cavern" }, false },
          { "Pre-delay", K::Knob, 0.04f, {}, false }, { "Freeze", K::Toggle, 0.0f, {}, false },
          { "Modulation", K::Knob, 0.3f, {}, false }, { "Low Cut", K::Knob, 0.15f, {}, false }, { "High Cut", K::Knob, 0.85f, {}, false } },
        // Veil: filters
        { { "Cutoff", K::Knob, 0.55f, {}, true }, { "Bite", K::Knob, 0.3f, {}, true }, { "Drive", K::Knob, 0.0f, {}, true },
          { "Mix", K::Knob, 1.0f, {}, true },
          { "Type", K::Choice, choiceValue (0, 6), { "Low-pass", "High-pass", "Band-pass", "Notch", "Vowel", "Comb" }, false },
          { "Slope", K::Choice, choiceValue (0, 2), { "12 dB", "24 dB" }, false },
          { "Dual", K::Toggle, 0.0f, {}, false }, { "Spread", K::Knob, 0.75f, {}, false },
          { "Dual Mode", K::Choice, choiceValue (0, 2), { "Series", "Parallel" }, false } },
        // Tide: movement
        { { "Rate", K::Knob, 0.4f, {}, true }, { "Depth", K::Knob, 0.5f, {}, true }, { "Pan", K::Knob, 0.0f, {}, true },
          { "Shape", K::Choice, choiceValue (0, 4), { "Sine", "Triangle", "Square", "Random" }, true },
          { "Sync", K::Toggle, 0.0f, {}, false },
          { "Division", K::Choice, choiceValue (9, numDivisions), divisionNames(), false },
          { "Harmonic", K::Toggle, 0.0f, {}, false }, { "Offset", K::Knob, 0.0f, {}, false },
          { "Mode", K::Choice, choiceValue (0, 2), { "Pulse", "Step Gate" }, false },
          { "Smooth", K::Knob, 0.1f, {}, false },
          { "Pattern", K::Pattern, (float) 0xBBBB / 65535.0f, {}, false } },
        // Ruin: bit-crush
        { { "Bits", K::Knob, 0.6f, {}, true }, { "Rate", K::Knob, 0.7f, {}, true }, { "Dirt", K::Knob, 0.2f, {}, true },
          { "Mix", K::Knob, 1.0f, {}, true },
          { "Mode", K::Choice, choiceValue (0, 2), { "Linear", "Mu-law" }, false },
          { "Jitter", K::Knob, 0.0f, {}, false }, { "Smooth", K::Knob, 0.8f, {}, false } },
        // Fury: harsh distortion
        { { "Drive", K::Knob, 0.4f, {}, true }, { "Tone", K::Knob, 0.6f, {}, true },
          { "Type", K::Choice, choiceValue (1, 3), { "Fold", "Fuzz", "Tube" }, true }, { "Mix", K::Knob, 1.0f, {}, true },
          { "Asymmetry", K::Knob, 0.2f, {}, false }, { "Gate", K::Knob, 0.0f, {}, false },
          { "Low Cut", K::Knob, 0.1f, {}, false }, { "Output", K::Knob, 0.7f, {}, false } },
        // Prism: pitch and harmony
        { { "Pitch", K::Knob, 0.75f, {}, true }, { "Detune", K::Knob, 0.1f, {}, true },
          { "Voice 2", K::Choice, choiceValue (0, 11), { "Off", "-12", "-7", "-5", "+3", "+4", "+5", "+7", "+12", "+19", "+24" }, true },
          { "Mix", K::Knob, 0.5f, {}, true },
          { "Feedback", K::Knob, 0.0f, {}, false }, { "Grain", K::Knob, 0.4f, {}, false }, { "Voice 2 Level", K::Knob, 0.7f, {}, false } },
        // Swarm: chorus / flanger / phaser
        { { "Rate", K::Knob, 0.3f, {}, true }, { "Depth", K::Knob, 0.5f, {}, true },
          { "Mode", K::Choice, choiceValue (0, 3), { "Chorus", "Flanger", "Phaser" }, true }, { "Mix", K::Knob, 0.5f, {}, true },
          { "Feedback", K::Knob, 0.5f, {}, false },
          { "Voices", K::Choice, choiceValue (2, 4), { "1", "2", "3", "4" }, false }, { "Width", K::Knob, 0.7f, {}, false } },
        // Shard: glitch
        { { "Chance", K::Knob, 0.4f, {}, true },
          { "Size", K::Choice, choiceValue (2, 6), { "1/32", "1/16", "1/8", "1/4", "1/2", "1 bar" }, true },
          { "Repeat", K::Knob, 0.6f, {}, true }, { "Mix", K::Knob, 1.0f, {}, true },
          { "Reverse", K::Knob, 0.4f, {}, false }, { "Stop", K::Knob, 0.2f, {}, false },
          { "Pitch", K::Knob, 0.5f, {}, false }, { "Subdivide", K::Knob, 0.5f, {}, false } },
        // Mist: granular
        { { "Size", K::Knob, 0.4f, {}, true }, { "Density", K::Knob, 0.5f, {}, true }, { "Spray", K::Knob, 0.4f, {}, true },
          { "Mix", K::Knob, 0.5f, {}, true },
          { "Pitch", K::Knob, 0.5f, {}, false }, { "Pitch Spread", K::Knob, 0.0f, {}, false },
          { "Freeze", K::Toggle, 0.0f, {}, false }, { "Reverse", K::Knob, 0.0f, {}, false }, { "Width", K::Knob, 0.7f, {}, false } },
        // Bell: tuned resonator
        { { "Note", K::Knob, 24.0f / 72.0f, {}, true }, { "Decay", K::Knob, 0.5f, {}, true },
          { "Chord", K::Choice, choiceValue (0, 8), { "Unison", "Octave", "Fifth", "Major", "Minor", "Sus4", "Cluster", "Harmonics" }, true },
          { "Mix", K::Knob, 0.5f, {}, true },
          { "Brightness", K::Knob, 0.6f, {}, false }, { "Spread", K::Knob, 0.2f, {}, false }, { "Drive", K::Knob, 0.3f, {}, false } },
        // Ring: ring mod / frequency shift
        { { "Freq", K::Knob, 0.5f, {}, true },
          { "Mode", K::Choice, choiceValue (0, 3), { "Ring", "Shift Up", "Shift Down" }, true },
          { "Spread", K::Knob, 0.0f, {}, true }, { "Mix", K::Knob, 0.5f, {}, true },
          { "Shape", K::Choice, choiceValue (0, 3), { "Sine", "Triangle", "Square" }, false },
          { "Fine", K::Knob, 0.5f, {}, false }, { "Drift", K::Knob, 0.0f, {}, false } },
        // Anchor: compressor
        { { "Squash", K::Knob, 0.4f, {}, true }, { "Ratio", K::Knob, 0.4f, {}, true }, { "Speed", K::Knob, 0.5f, {}, true },
          { "Mix", K::Knob, 1.0f, {}, true },
          { "Auto Makeup", K::Toggle, 1.0f, {}, false }, { "Knee", K::Knob, 0.5f, {}, false },
          { "Detector HP", K::Knob, 0.1f, {}, false }, { "Output", K::Knob, 0.5f, {}, false },
          { "Key", K::Choice, choiceValue (0, 2), { "Self", "Side chain" }, false } },
        // Possess: vocoder
        { { "Carrier", K::Choice, choiceValue (0, 4), { "Synth", "Side chain", "Drone", "Noise" }, true },
          { "Formant", K::Knob, 0.5f, {}, true }, { "Clarity", K::Knob, 0.5f, {}, true }, { "Mix", K::Knob, 1.0f, {}, true },
          { "Bands", K::Choice, choiceValue (2, 4), { "8", "12", "16", "24" }, false },
          { "Wave", K::Choice, choiceValue (0, 3), { "Saw", "Square", "Buzz" }, false },
          { "Note", K::Knob, 24.0f / 72.0f, {}, false },
          { "Chord", K::Choice, choiceValue (0, 6), { "Single", "Octave", "Fifth", "Major", "Minor", "Sus4" }, false },
          { "Glide", K::Knob, 0.0f, {}, false }, { "Breath", K::Knob, 0.1f, {}, false },
          { "Sibilance", K::Knob, 0.3f, {}, false }, { "Release", K::Knob, 0.4f, {}, false },
          { "Width", K::Knob, 0.3f, {}, false }, { "Output", K::Knob, 0.5f, {}, false },
          { "Voice", K::Choice, choiceValue (0, 2), { "This track", "Side chain" }, false } },
        // Frost: spectral freeze and blur
        { { "Blur", K::Knob, 0.4f, {}, true }, { "Freeze", K::Toggle, 0.0f, {}, true }, { "Smear", K::Knob, 0.2f, {}, true },
          { "Mix", K::Knob, 0.5f, {}, true },
          { "Shift", K::Knob, 0.5f, {}, false }, { "Tilt", K::Knob, 0.5f, {}, false }, { "Sparse", K::Knob, 0.0f, {}, false },
          { "Width", K::Knob, 0.5f, {}, false }, { "Freeze Fade", K::Knob, 0.3f, {}, false } },
        // Transform: transient shaper
        { { "Attack", K::Knob, 0.65f, {}, true }, { "Sustain", K::Knob, 0.5f, {}, true }, { "Speed", K::Knob, 0.5f, {}, true },
          { "Mix", K::Knob, 1.0f, {}, true },
          { "Focus", K::Knob, 0.1f, {}, false }, { "Output", K::Knob, 0.5f, {}, false }, { "Link", K::Toggle, 1.0f, {}, false } },
        // Growth: sub and octaves
        { { "Sub", K::Knob, 0.6f, {}, true }, { "Deep", K::Knob, 0.0f, {}, true }, { "Growl", K::Knob, 0.2f, {}, true },
          { "Mix", K::Knob, 1.0f, {}, true },
          { "Tone", K::Knob, 0.4f, {}, false }, { "Dry", K::Knob, 1.0f, {}, false }, { "Focus", K::Knob, 0.4f, {}, false },
          { "Up", K::Knob, 0.0f, {}, false }, { "Gate", K::Knob, 0.15f, {}, false } },
        // Recall: always-listening micro-looper
        { { "Length", K::Knob, 0.5f, {}, true },
          { "Speed", K::Choice, choiceValue (4, 6), { "-2x", "-1x", "-1/2x", "1/2x", "1x", "2x" }, true },
          { "Capture", K::Toggle, 0.0f, {}, true }, { "Mix", K::Knob, 0.5f, {}, true },
          { "Sync", K::Toggle, 1.0f, {}, false },
          { "Division", K::Choice, choiceValue (3, 6), { "1/16", "1/8", "1/4", "1/2", "1 bar", "2 bars" }, false },
          { "Stretch", K::Toggle, 0.0f, {}, false }, { "Clock", K::Knob, 1.0f, {}, false }, { "Envelope", K::Toggle, 0.0f, {}, false },
          { "Chop", K::Knob, 0.0f, {}, false }, { "Fade", K::Knob, 0.3f, {}, false }, { "Overdub", K::Knob, 0.0f, {}, false },
          { "Warble", K::Knob, 0.0f, {}, false }, { "Blur", K::Knob, 0.0f, {}, false } },
        // Lens: tilt EQ and exciter
        { { "Tilt", K::Knob, 0.5f, {}, true }, { "Air", K::Knob, 0.0f, {}, true }, { "Sparkle", K::Knob, 0.0f, {}, true },
          { "Mix", K::Knob, 1.0f, {}, true },
          { "Pivot", K::Knob, 0.5f, {}, false }, { "Low", K::Knob, 0.5f, {}, false }, { "Sparkle Freq", K::Knob, 0.5f, {}, false },
          { "Output", K::Knob, 0.5f, {}, false } },
        // Teleport: warped vinyl
        { { "Warp", K::Knob, 0.3f, {}, true }, { "Lag", K::Knob, 0.3f, {}, true }, { "Crackle", K::Knob, 0.2f, {}, true },
          { "Mix", K::Knob, 1.0f, {}, true },
          { "RPM", K::Choice, choiceValue (0, 3), { "33", "45", "78" }, false }, { "Drift", K::Knob, 0.3f, {}, false },
          { "Tone", K::Knob, 0.5f, {}, false }, { "Wear", K::Knob, 0.2f, {}, false }, { "Rumble", K::Knob, 0.1f, {}, false },
          { "Width", K::Knob, 0.3f, {}, false }, { "Brake", K::Toggle, 0.0f, {}, false }, { "Brake Time", K::Knob, 0.4f, {}, false } },
        {}, {}, {}, {}, {}, {},
    };
    if (type <= None || type >= NumCoreTypes) return none;
    return banks[type];
}

inline int numControlsFor (int type) { return (int) coreControls (type).size(); }


inline juce::String formatControl (int type, int idx, float v)
{
    const auto& bank = coreControls (type);
    if (idx < 0 || idx >= (int) bank.size()) return pct (v);
    const auto& c = bank[(size_t) idx];
    if (c.kind == ControlDef::Choice) return c.options[choiceIndex (v, c.options.size())];
    if (c.kind == ControlDef::Toggle) return v >= 0.5f ? "On" : "Off";
    if (c.kind == ControlDef::Pattern)
    {
        const int bits = juce::roundToInt (v * 65535.0f);
        juce::String p;
        for (int i = 0; i < 16; ++i) p << (((bits >> i) & 1) ? "x" : ".");
        return p;
    }
    return formatKnob (type, idx, v);
}
} // namespace loadout
