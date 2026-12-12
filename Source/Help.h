#pragma once
#include "Cores.h"

// Plain, gentle help text for the bar at the bottom of the window.
// Instructional only: what something does and how to use it.
namespace loadout::help
{
inline juce::String control (int type, const juce::String& name)
{
    // Stone-specific wording first
    struct Entry { int type; const char* name; const char* text; };
    static const Entry specific[] = {
        { Ember, "Heat", "Heat: how hard the tape is driven. More heat gives more warmth, saturation and level." },
        { Ember, "Tone", "Tone: brightness. Turn left for darker, right for brighter." },
        { Ember, "Wow", "Wow: a slow pitch wobble, like a stretched tape." },
        { Ember, "Machine", "Machine: the kind of tape. Cassette, Reel or Worn." },
        { Ember, "Wow Rate", "Wow Rate: how fast the slow wobble moves." },
        { Ember, "Flutter", "Flutter: a fast, fine pitch shimmer." },
        { Ember, "Flutter Rate", "Flutter Rate: how fast the shimmer moves." },
        { Ember, "Dropouts", "Dropouts: random dips in level, like worn tape." },
        { Ember, "Hiss", "Hiss: tape noise under the sound. It only plays while you do." },
        { Ember, "Bump", "Bump: a low-end lift, like a tape machine's head bump." },

        { Chrono, "Time", "Time: the gap between echoes." },
        { Chrono, "Echoes", "Echoes: how many repeats. At 100% they repeat forever." },
        { Chrono, "Colour", "Colour: turn left to darken each repeat, right to thin it out." },
        { Chrono, "Mode", "Mode: Clean, Tape or Diffuse echoes." },
        { Chrono, "Ping-pong", "Ping-pong: echoes bounce between left and right." },
        { Chrono, "Reverse", "Reverse: echoes play backwards." },
        { Chrono, "Warble", "Warble: a wobble in the echoes." },
        { Chrono, "Width", "Width: makes the left and right echoes slightly different lengths." },

        { Abyss, "Depth", "Depth: the size of the space and how long it rings." },
        { Abyss, "Murk", "Murk: darkens the reverb." },
        { Abyss, "Shimmer", "Shimmer: adds a sparkling tail an octave up." },
        { Abyss, "Space", "Space: Room, Hall, Plate or Cavern." },
        { Abyss, "Pre-delay", "Pre-delay: a short gap before the reverb starts, to keep the original clear." },
        { Abyss, "Freeze", "Freeze: holds the reverb as it is and stops taking in new sound." },
        { Abyss, "Modulation", "Modulation: gentle movement in the reverb." },
        { Abyss, "Low Cut", "Low Cut: removes low end from the reverb." },
        { Abyss, "High Cut", "High Cut: removes high end from the reverb." },

        { Veil, "Cutoff", "Cutoff: the point where the filter starts to act." },
        { Veil, "Bite", "Bite: emphasis at the cutoff. At the top it can ring on its own." },
        { Veil, "Drive", "Drive: pushes the sound into the filter for more grit." },
        { Veil, "Type", "Type: low-pass, high-pass, band-pass, notch, vowel or comb." },
        { Veil, "Slope", "Slope: 12 dB is gentle, 24 dB is steep." },
        { Veil, "Dual", "Dual: adds a second filter." },
        { Veil, "Spread", "Spread: how far the second filter sits from the first." },
        { Veil, "Dual Mode", "Dual Mode: run the two filters one after the other, or side by side." },

        { Tide, "Rate", "Rate: how fast the pulsing is." },
        { Tide, "Depth", "Depth: how deep the pulsing goes." },
        { Tide, "Pan", "Pan: turn left for volume pulsing, right for movement from side to side." },
        { Tide, "Shape", "Shape: the shape of the pulse." },
        { Tide, "Harmonic", "Harmonic: lows and highs pulse in opposite directions." },
        { Tide, "Offset", "Offset: left and right pulse out of step." },
        { Tide, "Mode", "Mode: smooth pulsing, or a rhythmic step gate." },
        { Tide, "Smooth", "Smooth: softens the edges of the gate steps." },
        { Tide, "Pattern", "Pattern: click the steps to turn them on or off. Used in Step Gate mode." },

        { Ruin, "Bits", "Bits: lower for a rougher, grainier sound." },
        { Ruin, "Rate", "Rate: lower for a more lo-fi, aliased sound." },
        { Ruin, "Dirt", "Dirt: drives the sound harder into the crusher." },
        { Ruin, "Mode", "Mode: Linear or Mu-law crushing." },
        { Ruin, "Jitter", "Jitter: makes the rate unsteady." },
        { Ruin, "Smooth", "Smooth: softens the harsh top end." },

        { Fury, "Drive", "Drive: how much distortion." },
        { Fury, "Type", "Type: Fold, Fuzz or Tube distortion." },
        { Fury, "Asymmetry", "Asymmetry: uneven clipping for a richer tone." },
        { Fury, "Gate", "Gate: silences the noise between notes." },
        { Fury, "Low Cut", "Low Cut: removes bass before distorting, for a tighter sound." },

        { Prism, "Pitch", "Pitch: shifts the sound up or down in semitones." },
        { Prism, "Detune", "Detune: slightly different pitch on left and right, for width." },
        { Prism, "Voice 2", "Voice 2: adds a second voice at this interval." },
        { Prism, "Feedback", "Feedback: feeds the shifted sound back for rising or falling trails." },
        { Prism, "Grain", "Grain: smoothness of the pitch shift." },
        { Prism, "Voice 2 Level", "Voice 2 Level: how loud the second voice is." },

        { Swarm, "Rate", "Rate: how fast the movement is." },
        { Swarm, "Depth", "Depth: how strong the movement is." },
        { Swarm, "Mode", "Mode: Chorus, Flanger or Phaser." },
        { Swarm, "Feedback", "Feedback: makes the effect more intense and resonant. Centre is off." },
        { Swarm, "Voices", "Voices: how many chorus voices." },

        { Shard, "Chance", "Chance: how often a glitch happens." },
        { Shard, "Size", "Size: the length of each glitch, in note values." },
        { Shard, "Repeat", "Repeat: how likely a glitch is to stutter." },
        { Shard, "Reverse", "Reverse: how likely a glitch is to play backwards." },
        { Shard, "Stop", "Stop: how likely a glitch is to slow to a stop." },
        { Shard, "Pitch", "Pitch: the pitch of the stutters." },
        { Shard, "Subdivide", "Subdivide: how finely a stutter can repeat." },

        { Mist, "Size", "Size: the length of each grain." },
        { Mist, "Density", "Density: how many grains per second." },
        { Mist, "Spray", "Spray: how far back in time the grains are taken from." },
        { Mist, "Pitch", "Pitch: shifts the grains up or down in semitones." },
        { Mist, "Pitch Spread", "Pitch Spread: random pitch differences between grains." },
        { Mist, "Freeze", "Freeze: holds the current sound as a cloud." },
        { Mist, "Reverse", "Reverse: how many grains play backwards." },

        { Bell, "Note", "Note: the pitch it rings at." },
        { Bell, "Decay", "Decay: how long it rings." },
        { Bell, "Chord", "Chord: the notes it rings at together." },
        { Bell, "Brightness", "Brightness: how bright the ringing is." },
        { Bell, "Spread", "Spread: detunes left and right." },
        { Bell, "Drive", "Drive: how hard your sound sets it ringing." },

        { Ring, "Freq", "Freq: the frequency mixed with your sound." },
        { Ring, "Mode", "Mode: Ring, or shift every frequency up or down." },
        { Ring, "Spread", "Spread: a different frequency on left and right." },
        { Ring, "Shape", "Shape: the wave used in Ring mode." },
        { Ring, "Fine", "Fine: small adjustments to the frequency." },
        { Ring, "Drift", "Drift: the frequency wanders slowly on its own." },

        { Anchor, "Squash", "Squash: how much the loud parts are turned down." },
        { Anchor, "Ratio", "Ratio: how firmly the loud parts are held back." },
        { Anchor, "Speed", "Speed: how quickly it reacts." },
        { Anchor, "Auto Makeup", "Auto Makeup: brings the level back up after compressing." },
        { Anchor, "Knee", "Knee: a softer or harder start to the compression." },
        { Anchor, "Detector HP", "Detector HP: stops bass from triggering the compression." },
        { Anchor, "Key", "Key: Self listens to this track. Side chain listens to the track picked in the plug-in's Side Chain menu." },

        { Possess, "Carrier", "Carrier: the sound your track shapes. Synth plays from your MIDI keyboard, Side chain uses another track, Drone holds a chord, Noise whispers." },
        { Possess, "Formant", "Formant: moves the character of the voice higher or lower without changing the notes." },
        { Possess, "Clarity", "Clarity: higher for sharper, more understandable words. Lower for a softer, smoother sound." },
        { Possess, "Bands", "Bands: more bands give clearer words. Fewer give a rougher, more robotic sound." },
        { Possess, "Wave", "Wave: the tone of the synth and drone. Saw is bright, Square is hollow, Buzz is thin and nasal." },
        { Possess, "Note", "Note: the root note of the drone." },
        { Possess, "Chord", "Chord: the notes the drone holds together." },
        { Possess, "Glide", "Glide: how smoothly the synth slides between notes." },
        { Possess, "Breath", "Breath: adds air to the carrier, so consonants come through more clearly." },
        { Possess, "Sibilance", "Sibilance: lets your track's 's' and 't' sounds through untouched, for clarity." },
        { Possess, "Release", "Release: how quickly each word fades." },
        { Possess, "Voice", "Voice: which sound does the talking. This track, or the track picked in the plug-in's Side Chain menu." },
        { Possess, "Width", "Width: detunes left and right slightly, for a wider sound." },

        { Fate, "When", "When: how often new settings are rolled." },
        { Fate, "Amount", "Amount: how far the settings can stray." },
        { Fate, "Scope", "Scope: change only the main controls, or all of them." },
        { Fate, "Glide", "Glide: how smoothly it moves to new settings." },
        { Fate, "Roll", "Roll: press to roll new settings now." },

        { Frost, "Blur", "Blur: how long each frequency lingers. Higher smears the sound into a haze." },
        { Frost, "Freeze", "Freeze: holds the sound as it is right now, as an endless pad." },
        { Frost, "Smear", "Smear: scrambles the timing inside the sound, for a washed-out, glassy texture." },
        { Frost, "Shift", "Shift: moves every frequency up or down, in semitones." },
        { Frost, "Tilt", "Tilt: turn left for a darker frozen sound, right for a brighter one." },
        { Frost, "Sparse", "Sparse: keeps only the loudest frequencies, for a thinner, crystalline sound." },
        { Frost, "Width", "Width: makes the left and right sides less alike, for a wider sound." },
        { Frost, "Freeze Fade", "Freeze Fade: how slowly Freeze fades in and out." },

        { Transform, "Attack", "Attack: turn right for punchier hits, left to soften them." },
        { Transform, "Sustain", "Sustain: turn right to bring up the ring after each hit, left to tighten it." },
        { Transform, "Speed", "Speed: how long each hit counts as an attack. Short for clicks, long for thumps." },
        { Transform, "Focus", "Focus: stops low notes from triggering it, so it reacts to the hits you hear most." },
        { Transform, "Link", "Link: left and right react together, which keeps the stereo image steady." },

        { Growth, "Sub", "Sub: adds a note one octave below what you play." },
        { Growth, "Deep", "Deep: adds a note two octaves below." },
        { Growth, "Growl", "Growl: roughens the low notes, from warm to snarling." },
        { Growth, "Dry", "Dry: the level of your original sound." },
        { Growth, "Focus", "Focus: the highest notes it follows. Lower it if the sub sounds unsteady." },
        { Growth, "Up", "Up: adds a note one octave above, with a fuzzy edge." },
        { Growth, "Gate", "Gate: how loud you must play before it follows. Raise it to stop quiet notes wobbling." },

        { Recall, "Length", "Length: how long the loop is, when Sync is off." },
        { Recall, "Speed", "Speed: how fast and which way the loop plays. Below 1x is slower and lower." },
        { Recall, "Capture", "Capture: holds the last few moments as a loop. Turn it off to keep listening." },
        { Recall, "Sync", "Sync: sets the loop length by your project's tempo." },
        { Recall, "Division", "Division: the loop length when Sync is on." },
        { Recall, "Stretch", "Stretch: changes the loop's speed without changing its pitch." },
        { Recall, "Clock", "Clock: lower for longer, grainier, darker loops." },
        { Recall, "Envelope", "Envelope: the loop swells and fades with how you play." },
        { Recall, "Chop", "Chop: how often the loop jumps to a different slice." },
        { Recall, "Fade", "Fade: how smoothly the loop's ends join up." },
        { Recall, "Overdub", "Overdub: adds what you play now on top of a held loop." },
        { Recall, "Warble", "Warble: a gentle tape wobble on the loop." },
        { Recall, "Blur", "Blur: softens the loop into a wash." },

        { Lens, "Tilt", "Tilt: turn left for a darker sound, right for a brighter one." },
        { Lens, "Air", "Air: lifts the very top of the sound for openness." },
        { Lens, "Sparkle", "Sparkle: adds fresh upper harmonics, for presence and shine." },
        { Lens, "Pivot", "Pivot: the point Tilt rocks around." },
        { Lens, "Low", "Low: more or less bass." },
        { Lens, "Sparkle Freq", "Sparkle Freq: where the sparkle starts. Lower is fuller, higher is shimmery." },

        { Teleport, "Warp", "Warp: how much a warped record makes the pitch wobble." },
        { Teleport, "Lag", "Lag: how deep the wobble reaches. Mix it with your original sound for a chorus." },
        { Teleport, "Crackle", "Crackle: dust and pops on the record, only while you play." },
        { Teleport, "RPM", "RPM: how fast the record spins, and so how fast it wobbles." },
        { Teleport, "Drift", "Drift: slow, uneven pitch movement." },
        { Teleport, "Tone", "Tone: turn left for a darker, older sound. Turn right to thin out the lows." },
        { Teleport, "Wear", "Wear: a worn, softer, slightly saturated record." },
        { Teleport, "Rumble", "Rumble: the low hum of a turntable motor." },
        { Teleport, "Width", "Width: the left and right sides wobble out of step." },
        { Teleport, "Brake", "Brake: the record slows to a stop. Turn it off to jump back in." },
        { Teleport, "Brake Time", "Brake Time: how long the record takes to stop." },

        { Morph, "Morph", "Morph: sweeps the linked stone between your two saved setups, A and B." },
        { Morph, "Glide", "Glide: how smoothly it follows when you move Morph." },
        { Morph, "Save A", "Save A: stores the linked stone's current settings as A." },
        { Morph, "Save B", "Save B: stores the linked stone's current settings as B." },

        { Sense, "Listen To", "Listen To: Side chain hears the track picked in the plug-in's Side Chain menu. This track hears itself." },
        { Sense, "Target", "Target: the control on the linked stone that moves when the sound gets louder." },
        { Sense, "Depth", "Depth: how far it moves. Below zero moves it the other way." },
        { Sense, "Band", "Band: listen to everything, just the lows (kicks, bass) or just the highs (hats, voices)." },
        { Sense, "Attack", "Attack: how quickly it reacts." },
        { Sense, "Release", "Release: how quickly it settles back." },
        { Sense, "Target 2", "Target 2: a second control to move." },
        { Sense, "Depth 2", "Depth 2: how far the second control moves." },
        { Mirror, "Length", "Length: how long each backwards piece is, when Sync is off." },
        { Mirror, "Sync", "Sync: sets the length of each piece by your project's tempo." },
        { Mirror, "Division", "Division: the length of each backwards piece when Sync is on." },
        { Mirror, "Mix", "Mix: how much is heard backwards." },
        { Mirror, "Effect Only", "Effect Only: keeps your original sound forwards and reverses only what the linked stone adds." },


    };
    for (auto& e : specific)
        if (e.type == type && name == e.name) return e.text;

    // Shared wording
    if (name == "Mix")      return "Mix: the balance between your original sound and the effect.";
    if (name == "Tone")     return "Tone: brightness. Turn left for darker, right for brighter.";
    if (name == "Output")   return "Output: the level after the effect.";
    if (name == "Sync")     return "Sync: locks timing to your project's tempo.";
    if (name == "Division") return "Division: the note length used when Sync is on.";
    if (name == "Width")    return "Width: how wide the effect spreads across left and right.";
    if (name == "Shape")    return "Shape: the shape of the movement.";
    return name + ".";
}

inline juce::String fusionKnob (int k)
{
    static const char* t[] = {
        "Weave: turn left to run the two stones one after the other, right to run them side by side.",
        "Bond: feeds the pair back into itself. It always fades out after you stop playing.",
        "Pulse: your playing turns the first stone's main control up and the second's down.",
        "Quirk: how strongly this pairing's hidden behaviour acts.",
    };
    return t[juce::jlimit (0, 3, k)];
}
} // namespace loadout::help
