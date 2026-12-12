# Loadout

A slightly abstract multi-effect plug-in. You equip gemstone **cores** into eight **slots**, and you can link neighbouring slots into **Fusions** that make the two cores interact. Audio flows left to right through each slot in turn. Builds **AU** (Logic), **VST3** (Ableton, Reaper, etc.) and a **Standalone** app with JUCE 9.

## Cores

Every slot has a bank of 16 controls; each stone decides what they mean. The first four (Main) show up front and in fusions; the rest are on the **More** tab.

Effect cores:

| Core | Stone | Main | More |
|---|---|---|---|
| Ember (tape & warmth) | Carnelian | Heat, Tone, Wow, Mix | Machine (Cassette / Reel / Worn), Wow Rate, Flutter, Flutter Rate, Dropouts, Hiss (only while playing), Bump |
| Chrono (echo machine) | Amber | Time (10 ms–10 s), Echoes (100% = infinite), Colour, Mix | Mode (Clean / Tape / Diffuse), Sync, Division, Ping-pong, Reverse, Warble, Width |
| Gravity (spaces) | Turquoise | Depth (0.3–60 s), Murk, Shimmer, Mix | Space (Room / Hall / Plate / Cavern), Pre-delay, Freeze, Modulation, Low Cut, High Cut |
| Shroud (filters) | Rose quartz | Cutoff, Bite (self-oscillates at max), Drive, Mix | Type (LP / HP / BP / Notch / Vowel / Comb), Slope (12/24 dB), Dual, Spread, Dual Mode |
| Wave (movement) | Moonstone | Rate (to 2 kHz), Depth, Pan, Shape | Sync, Division, Harmonic, Offset, Mode (Pulse / Step Gate), Smooth, 16-step Pattern |

| Ruin (bit-crush) | Obsidian | Bits, Rate, Dirt, Mix | Mode (Linear / Mu-law), Jitter, Smooth |
| Spark (distortion) | Bloodstone | Drive, Tone, Type (Fold / Fuzz / Tube), Mix | Asymmetry, Gate, Low Cut, Output |
| Prism (pitch) | Opal | Pitch (±24 st), Detune, Voice 2 (harmony interval), Mix | Feedback (climbing shimmer), Grain, Voice 2 Level |
| Swarm (modulation) | Labradorite | Rate, Depth, Mode (Chorus / Flanger / Phaser), Mix | Feedback, Voices, Width |
| Fracture (glitch) | Bismuth | Chance, Size (1/32 to 1 bar), Repeat, Mix | Reverse, Stop (tape stop), Pitch, Subdivide |
| Cloud (granular) | Fluorite | Size, Density, Spray, Mix | Pitch, Pitch Spread, Freeze, Reverse, Width |
| Bell (tuned resonator) | Watermelon tourmaline | Note, Decay, Chord, Mix | Brightness, Spread, Drive |
| Metal (ring mod / shift) | Pyrite | Freq, Mode (Ring / Shift Up / Shift Down), Spread, Mix | Shape, Fine, Drift |
| Contain (compressor) | Onyx | Squash, Ratio, Speed, Mix | Auto Makeup, Knee, Detector HP, Output, Key (Self / Side chain) |
| Possess (vocoder) | Ruby | Carrier (Synth / Side chain / Drone / Noise), Formant, Clarity, Mix | Bands (8–24), Wave, Note, Chord, Glide, Breath, Sibilance, Release, Width, Output, Voice (This track / Side chain) |
| Frost (spectral) | Clear quartz | Blur, Freeze, Smear, Mix | Shift, Tilt, Sparse, Width, Freeze Fade |
| Transform (transients) | Tiger's eye | Attack, Sustain, Speed, Mix | Focus, Output, Link |
| Growth (sub / octaves) | Malachite | Sub (-1 oct), Deep (-2 oct), Growl, Mix | Tone, Dry, Focus, Up (+1 oct), Gate |
| Recall (micro-looper) | Smoky quartz | Length, Speed (-2x to 2x), Capture, Mix | Sync, Division, Stretch (speed without pitch), Clock (longer, grainier loops), Envelope, Chop, Fade, Overdub, Warble, Blur |
| Lens (tilt EQ / exciter) | Citrine | Tilt, Air, Sparkle, Mix | Pivot, Low, Sparkle Freq, Output |
| Teleport (warped vinyl) | Tanzanite | Warp, Lag, Crackle, Mix | RPM (33 / 45 / 78), Drift, Tone, Wear, Rumble, Width, Brake, Brake Time |

Modifiers (make no sound alone; link one to an effect core):

| Modifier | Stone | Controls |
|---|---|---|
| Flux | Amethyst | Target (any control; or press **Touch** and move one), Shape (Sine, Triangle, Rise, Fall, Square, Random, Drift, **Steps** with a drawable 16-step editor), Mode (LFO / Follower), Sync, Retrigger, Rate (0.02 Hz–5 kHz), Depth, Target 2 + Depth 2, Smooth |
| Charm | Aquamarine | Eight switchable powers: Split, Spread, Invert, Gate, Echo, Amplify, Mid/Side, Wet solo |
| Dice | Lapis lazuli | Rolls new settings for its partner: When (beat / bar / 4 bars / hit / Roll button), Amount, Scope (Main / All), Glide, Roll |
| Mirror | Hematite | Plays its partner's sound backwards in overlapping pieces: Length, Sync, Division (1/16 to 1 bar), Mix, Effect Only (keep your dry sound forwards, reverse only the effect) |
| Morph | Alexandrite | Save two setups of the partner (Save A, Save B), then sweep between them with Morph; Glide smooths it. Saved with the project |
| Sense | Pearl | Another track (side chain) or this one moves up to two of the partner's controls: Listen To, Target, Depth, Band (Full / Lows / Highs), Attack, Release, Target 2, Depth 2 |

**Side chain in Logic:** to key Contain from another track, or to use another track as Possess's carrier, pick that track in the **Side Chain** menu at the top of Loadout's plug-in window. With nothing picked, those options stay quiet.

**Playing Possess from a keyboard in Logic:** Logic sends notes to effects like this one through an instrument track. Create a Software Instrument track, click its Instrument slot and choose **AU MIDI-controlled Effects > BdV > Loadout**. In Loadout's **Side Chain** menu, pick the track you want to "possess" (for example your vocal). Put Possess in a slot, set **Carrier** to Synth and **Voice** to Side chain, then play. In Ableton, route a MIDI track's output to the Loadout track and use the device's side chain input.

## Fusions

Slots sit in pairs: **1–2, 3–4, 5–6, 7–8**. Click the chain between a pair to **link** it (click again to unlink).

- **Two effect cores** form a **Fusion**. Its tab shows both cores' main knobs and four Fusion knobs:
  - **Weave**: series (A into B) to parallel.
  - **Bond**: feeds the pair's output back into itself. It always dies away after you stop playing.
  - **Pulse**: your playing pushes A's first knob up and B's down.
  - **Quirk**: how strongly this pairing's hidden quirks act.
- **An effect core plus a modifier**: the modifier's panel, with the core on its own tab.
- **Two modifiers** do nothing.

**Rule-based quirks.** Every pairing of effect stones rolls its own hidden quirks from a fixed hash of the two stones, so a fusion you discover always behaves the same. About 20% of pairings get none (they "do very little"), 50% get one and 30% get two. The quirks are: Crossfeed (A's loudness turns B's dial), Shadow (B hears A late), Swap (left and right trade places), Ratchet (series/parallel flicker in eighth notes), Erode (the loop crumbles), Bloom (the loop breathes), Invert (the loop returns upside down), Catch (the loop occasionally holds a moment) and Undertone (a voice an octave down). Fusions have no names: a linked pair is shown simply as both stones, e.g. *Bell + Fracture*.

## Controls

- **Equip:** drag a stone from the Inventory onto a slot. Dropping onto a filled slot asks before replacing it.
- **Quality (HQ button):** Ember, Shroud and Spark run oversampled for clean distortion: Eco (1x), 2x (default) or 4x. Spark and Ember also use antiderivative anti-aliasing. Measured on a hard-driven 5 kHz tone, aliasing sits 45 dB (Spark), 62 dB (Ember) and 59 dB (Shroud) below the sound at 4x. Saved with the project.
- **Help:** hover over anything and the bar at the bottom explains what it does.
- **Move or swap:** drag a core from one slot to another. Its knob settings go with it.
- **Remove:** double-click or right-click a slot.
- Every slot's core and knobs are host-automatable parameters, so they save with your project.
- **Look:** the switch in the top-right corner flips between Modern (grey) and Classic (blue). The choice saves with the project.

## Safety

These are always on and can't be bypassed. None of them ever changes a parameter, so they can't fight with automation.

- **Click-free changes:** knobs glide for a few milliseconds instead of jumping; switches and modes crossfade; stutters, loops, reverses and grains are built from overlapping, smoothly faded pieces; every stone that records audio fades its recording in; Freeze, Capture, Brake, Ratchet and Catch ease in and out. Checked with an automated click detector across every stone, modifier, fusion, and stone swap.
- **Limiter:** a hidden look-ahead true-peak limiter at the very end (ceiling -0.3 dBTP, peaks between samples included). Its fixed 1.5 ms look-ahead is reported to the host, so Logic and Ableton keep every track lined up. With nothing equipped, the output is the input exactly, just shifted by that reported delay.
- **Runaway guard:** if a pair shoots to near full volume on its own (far louder than its input) for more than about 150 ms, it quietly ducks what that pair adds. Long tails and quiet infinite holds are left alone.
- **Bond decay:** after the input goes quiet, a pair's Bond loop listens to itself and eases back until it's fading. A core's own tails (such as Chrono echoes) are not affected.
- **Smooth swaps:** changing a core or linking/unlinking fades out for 8 ms, switches, then fades back in over 15 ms. Cleared delays ease their echoes in.
- **Flux de-click:** a sub-millisecond slew on every Flux shape.
- **DC filter and corrupted-audio reset:** a 5 Hz DC blocker, and if an invalid sample ever appears the output is silenced, everything resets and fades back in.
- **Panic button:** in the title bar. Fades out, clears every tail, echo and feedback loop, and fades back in.

## Build on GitHub (no Xcode needed)

Push this folder to a GitHub repository. The workflow in `.github/workflows/build.yml` builds Loadout on a GitHub Mac, runs Apple's AU validator, and attaches **Loadout-mac** (AU, VST3 and Standalone zips) to the run under the **Actions** tab.

After downloading, unzip into `~/Library/Audio/Plug-Ins/Components` (AU) and `~/Library/Audio/Plug-Ins/VST3` (VST3), then clear the download quarantine so macOS lets them load:

```bash
xattr -cr ~/Library/Audio/Plug-Ins/Components/Loadout.component ~/Library/Audio/Plug-Ins/VST3/Loadout.vst3
```

## Build on macOS

You need Xcode (App Store) and CMake (`brew install cmake`).

```bash
cd Loadout
cmake -B build -G Xcode
cmake --build build --config Release
```

The first configure downloads JUCE, which takes a minute or two. The build copies the plug-ins to:

- `~/Library/Audio/Plug-Ins/Components/Loadout.component` (AU)
- `~/Library/Audio/Plug-Ins/VST3/Loadout.vst3` (VST3)

**Logic:** if Loadout doesn't appear, open Logic Pro > Settings > Plug-in Manager, select it and choose **Reset & Rescan Selection**. To validate from Terminal: `auval -v aufx Ldot BdVs`

**Ableton:** Settings > Plug-ins > turn on **Use VST3 Plug-in System Folders**, then **Rescan**.

## Project layout

- `Source/Cores.h`: core names, colours, knob labels, flavour text and knob ranges. Add new cores here first. (Some code names differ from the names players see; the mapping is at the top of the file.)
- `Source/PluginProcessor.*`: parameters and DSP. Each core's processing lives in `processSlot()`; fusions in `processPair()`.
- `Source/PluginEditor.*`: the UI (Equip panel, Inventory, Core panel, description box) and the Modern and Classic looks.
- `Source/Gems.h`: procedural gemstone renderer (carnelian, amber, turquoise, amethyst, moonstone) and the stone panel texture.
- `Resources/fonts/`: Silkscreen and VT323 pixel fonts (SIL Open Font License, see the OFL files). Free to embed in commercial plug-ins.

## Before you ship it

- Replace `COMPANY_NAME`, `BUNDLE_ID` and `PLUGIN_MANUFACTURER_CODE` in `CMakeLists.txt` with your own.
- To share it with other Macs, code-sign and notarise the bundles with an Apple Developer ID.
