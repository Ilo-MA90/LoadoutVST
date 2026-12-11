# Loadout

A slightly abstract multi-effect plug-in. You equip gemstone **cores** into eight **slots**, and you can link neighbouring slots into **Fusions** that make the two cores interact. Audio flows left to right through each slot in turn. Builds **AU** (Logic), **VST3** (Ableton, Reaper, etc.) and a **Standalone** app with JUCE 9.

## Cores

Every slot has a bank of 16 controls; each stone decides what they mean. The first four (Main) show up front and in fusions; the rest are on the **More** tab.

Effect cores:

| Core | Stone | Main | More |
|---|---|---|---|
| Ember (tape & warmth) | Carnelian | Heat, Tone, Wow, Mix | Machine (Cassette / Reel / Worn), Wow Rate, Flutter, Flutter Rate, Dropouts, Hiss (only while playing), Bump |
| Chrono (echo machine) | Amber | Time (10 ms–10 s), Echoes (100% = infinite), Colour, Mix | Mode (Clean / Tape / Diffuse), Sync, Division, Ping-pong, Reverse, Warble, Width |
| Abyss (spaces) | Turquoise | Depth (0.3–60 s), Murk, Shimmer, Mix | Space (Room / Hall / Plate / Cavern), Pre-delay, Freeze, Modulation, Low Cut, High Cut |
| Veil (filters) | Rose quartz | Cutoff, Bite (self-oscillates at max), Drive, Mix | Type (LP / HP / BP / Notch / Vowel / Comb), Slope (12/24 dB), Dual, Spread, Dual Mode |
| Tide (movement) | Moonstone | Rate (to 2 kHz), Depth, Pan, Shape | Sync, Division, Harmonic, Offset, Mode (Pulse / Step Gate), Smooth, 16-step Pattern |

| Ruin (bit-crush) | Obsidian | Bits, Rate, Dirt, Mix | Mode (Linear / Mu-law), Jitter, Smooth |
| Fury (distortion) | Bloodstone | Drive, Tone, Type (Fold / Fuzz / Tube), Mix | Asymmetry, Gate, Low Cut, Output |
| Prism (pitch) | Opal | Pitch (±24 st), Detune, Voice 2 (harmony interval), Mix | Feedback (climbing shimmer), Grain, Voice 2 Level |
| Swarm (modulation) | Labradorite | Rate, Depth, Mode (Chorus / Flanger / Phaser), Mix | Feedback, Voices, Width |
| Shard (glitch) | Bismuth | Chance, Size (1/32 to 1 bar), Repeat, Mix | Reverse, Stop (tape stop), Pitch, Subdivide |
| Mist (granular) | Fluorite | Size, Density, Spray, Mix | Pitch, Pitch Spread, Freeze, Reverse, Width |
| Bell (tuned resonator) | Watermelon tourmaline | Note, Decay, Chord, Mix | Brightness, Spread, Drive |
| Ring (metal) | Pyrite | Freq, Mode (Ring / Shift Up / Shift Down), Spread, Mix | Shape, Fine, Drift |
| Anchor (compressor) | Onyx | Squash, Ratio, Speed, Mix | Auto Makeup, Knee, Detector HP, Output |

Modifiers (make no sound alone; link one to an effect core):

| Modifier | Stone | Controls |
|---|---|---|
| Flux | Amethyst | Target (any control; or press **Touch** and move one), Shape (Sine, Triangle, Rise, Fall, Square, Random, Drift, **Steps** with a drawable 16-step editor), Mode (LFO / Follower), Sync, Retrigger, Rate (0.02 Hz–5 kHz), Depth, Target 2 + Depth 2, Smooth |
| Aura | Aquamarine | Eight switchable powers: Split, Spread, Invert, Gate, Echo, Amplify, Mid/Side, Wet solo |
| Fate | Lapis lazuli | Rolls new settings for its partner: When (beat / bar / 4 bars / hit / Roll button), Amount, Scope (Main / All), Glide, Roll |
| Heart | Ruby | MIDI: notes set the partner's pitch-like control (Bell note, Veil cutoff, Ring freq, Prism pitch, Chrono time; or pick any). Glide, Velocity, Gate (sound only while a key is held) |
| Mirror | Hematite | Copies its partner and its live settings onto another slot (shown as a ghost stone). Copy to, Shift, Level |

**Heart and MIDI in Logic:** Loadout is a MIDI-controlled effect, so in Logic it appears under **Audio FX > MIDI-controlled Effects > YourName > Loadout**. To play Heart, open Loadout's plug-in header and choose a MIDI track as the **Side Chain / MIDI input**. In Ableton, route a MIDI track's output to the Loadout track.

## Fusions

Slots sit in pairs: **1–2, 3–4, 5–6, 7–8**. Click the chain between a pair to **link** it (click again to unlink).

- **Two effect cores** form a **Fusion**. Its tab shows both cores' main knobs and four Fusion knobs:
  - **Weave**: series (A into B) to parallel.
  - **Bond**: feeds the pair's output back into itself. It always dies away after you stop playing.
  - **Pulse**: your playing pushes A's first knob up and B's down.
  - **Quirk**: how strongly this pairing's hidden quirks act.
- **An effect core plus a modifier**: the modifier's panel, with the core on its own tab.
- **Two modifiers** do nothing.

**Rule-based quirks.** Every pairing of effect stones rolls its own hidden quirks from a fixed hash of the two stones, so a fusion you discover always behaves the same. About 20% of pairings get none (they "do very little"), 50% get one and 30% get two. The quirks are: Crossfeed (A's loudness turns B's dial), Shadow (B hears A late), Swap (left and right trade places), Ratchet (series/parallel flicker in eighth notes), Erode (the loop crumbles), Bloom (the loop breathes), Invert (the loop returns upside down), Catch (the loop occasionally holds a moment) and Undertone (a voice an octave down). Names are built from the two stones, e.g. Bell + Shard = *Ringing Fragments*.

## Controls

- **Equip:** drag a core from the Inventory onto a slot, or select a slot and click a core.
- **Move or swap:** drag a core from one slot to another. Its knob settings go with it.
- **Remove:** double-click or right-click a slot.
- Every slot's core and knobs are host-automatable parameters, so they save with your project.
- **Look:** the switch in the top-right corner flips between Modern (grey) and Classic (blue). The choice saves with the project.

## Safety

These are always on and can't be bypassed. None of them ever changes a parameter, so they can't fight with automation.

- **Limiter:** a hidden peak limiter at the very end, with a hard ceiling at -0.3 dBFS.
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

**Logic:** if Loadout doesn't appear, open Logic Pro > Settings > Plug-in Manager, select it and choose **Reset & Rescan Selection**. To validate from Terminal: `auval -v aufx Ldot Ynme`

**Ableton:** Settings > Plug-ins > turn on **Use VST3 Plug-in System Folders**, then **Rescan**.

## Project layout

- `Source/Cores.h`: core names, colours, knob labels, flavour text and knob ranges. Add new cores and fusion names here first.
- `Source/PluginProcessor.*`: parameters and DSP. Each core's processing lives in `processSlot()`; fusions in `processPair()`.
- `Source/PluginEditor.*`: the UI (Equip panel, Inventory, Core panel, description box) and the Modern and Classic looks.
- `Source/Gems.h`: procedural gemstone renderer (carnelian, amber, turquoise, amethyst, moonstone) and the stone panel texture.
- `Resources/fonts/`: Silkscreen and VT323 pixel fonts (SIL Open Font License, see the OFL files). Free to embed in commercial plug-ins.

## Before you ship it

- Replace `COMPANY_NAME`, `BUNDLE_ID` and `PLUGIN_MANUFACTURER_CODE` in `CMakeLists.txt` with your own.
- To share it with other Macs, code-sign and notarise the bundles with an Apple Developer ID.
