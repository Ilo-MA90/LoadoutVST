#pragma once
#include "Engines.h"

// Engines for the nine newer effect stones. Allocation-free once prepared.
namespace loadout::engine
{
// Ramped wet/dry helper used by every engine
struct MixRamp
{
    float last = 0.0f;
    inline float at (float target, int i, int n) const { return last + (target - last) * ((float) (i + 1) / (float) n); }
};

//==============================================================================
// RUIN: bit-crush and sample-rate reduction
struct RuinEngine
{
    double sr = 44100.0;
    float hold[2] {}, counter = 0.0f, smooth[2] {};
    Rng rng;
    MixRamp mix;

    void prepare (double s) { sr = s; reset(); }
    void reset() { hold[0] = hold[1] = smooth[0] = smooth[1] = 0.0f; counter = 0.0f; mix.last = 0.0f; }

    void process (juce::dsp::AudioBlock<float>& block, const Controls& c, const Context&)
    {
        const int numCh = juce::jmin (2, (int) block.getNumChannels()), n = (int) block.getNumSamples();
        const float levels = std::pow (2.0f, 1.0f + c[0] * 15.0f) * 0.5f;
        const float step = mapLog (c[1], 400.0f, 48000.0f) / (float) sr;
        const float dirt = juce::Decibels::decibelsToGain (c[2] * 18.0f);
        const bool mulaw = choiceIndex (c[4], 2) == 1;
        const float jitter = c[5];
        const float lp = 1.0f - std::exp (-twoPi * mapLog (c[6], 1000.0f, 20000.0f) / (float) sr);
        constexpr float mu = 255.0f;

        for (int i = 0; i < n; ++i)
        {
            counter += step * (1.0f + jitter * rng.nextBi() * 0.9f);
            const bool take = counter >= 1.0f;
            if (take) counter -= std::floor (counter);
            const float m = mix.at (c[3], i, n);
            for (int ch = 0; ch < numCh; ++ch)
            {
                const float x = block.getSample (ch, i);
                if (take)
                {
                    float v = juce::jlimit (-1.0f, 1.0f, x * dirt);
                    if (mulaw)
                    {
                        float e = std::copysign (std::log1p (mu * std::abs (v)) / std::log1p (mu), v);
                        e = std::round (e * levels) / levels;
                        v = std::copysign ((std::pow (1.0f + mu, std::abs (e)) - 1.0f) / mu, e);
                    }
                    else v = std::round (v * levels) / levels;
                    hold[ch] = v / std::sqrt (dirt);
                }
                smooth[ch] += (hold[ch] - smooth[ch]) * lp;
                block.setSample (ch, i, x + (smooth[ch] - x) * m);
            }
        }
        mix.last = c[3];
    }
};

//==============================================================================
// FURY: fold, fuzz and tube distortion
struct FuryEngine
{
    double sr = 44100.0;
    Biquad pre, post, dc;
    float gateEnv = 0.0f;
    MixRamp mix;

    void prepare (double s) { sr = s; reset(); }
    void reset() { pre.reset(); post.reset(); dc.reset(); gateEnv = 0.0f; mix.last = 0.0f; }

    void process (juce::dsp::AudioBlock<float>& block, const Controls& c, const Context&)
    {
        const int numCh = juce::jmin (2, (int) block.getNumChannels()), n = (int) block.getNumSamples();
        const float drive = juce::Decibels::decibelsToGain (c[0] * 40.0f);
        const int type = choiceIndex (c[2], 3);
        const float asym = c[4] * 0.6f;
        const float gateThr = c[5] * c[5] * 0.1f;
        const float out = juce::Decibels::decibelsToGain (c[7] * 18.0f - 12.0f);
        pre.highpass (sr, mapLog (c[6], 20.0f, 800.0f));
        post.lowpass (sr, mapLog (c[1], 1000.0f, 20000.0f));
        dc.highpass (sr, 12.0f);
        const float gA = onePole (sr, 0.002), gR = onePole (sr, 0.08);

        for (int i = 0; i < n; ++i)
        {
            float level = 0.0f;
            for (int ch = 0; ch < numCh; ++ch) level = juce::jmax (level, std::abs (block.getSample (ch, i)));
            const float open = gateThr <= 0.0f || level > gateThr ? 1.0f : 0.0f;
            gateEnv += (open - gateEnv) * (open > gateEnv ? gA : gR);
            const float m = mix.at (c[3], i, n);

            for (int ch = 0; ch < numCh; ++ch)
            {
                const float x = block.getSample (ch, i);
                float v = pre.process (x, ch) * drive + asym * 0.3f;
                float y;
                if (type == 0)        // Fold: wraps loud peaks back on themselves
                {
                    const float t = 0.25f * v + 0.25f;
                    y = 4.0f * std::abs (t - std::round (t)) - 1.0f;
                }
                else if (type == 1)   // Fuzz: hard, buzzy
                    y = juce::jlimit (-1.0f, 1.0f, v) * 0.8f + std::tanh (v * 3.0f) * 0.2f;
                else                  // Tube: lopsided, rich
                    y = v >= 0.0f ? std::tanh (v) : std::tanh (v * (1.0f - asym)) * (1.0f + asym * 0.5f);

                y = dc.process (post.process (y, ch), ch) * 0.5f * out * gateEnv;
                block.setSample (ch, i, x + (y - x) * m);
            }
        }
        mix.last = c[3];
    }
};

//==============================================================================
// Shared granular pitch-shift reader: two crossfaded taps sweeping a window,
// with its own phase for each channel
struct Shifter
{
    std::vector<float> buf[2];
    int wpos = 0;
    double ph[2] {};

    void prepare (double sr) { for (auto& b : buf) b.assign ((size_t) (sr * 0.4) + 8, 0.0f); reset(); }
    void reset() { for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f); wpos = 0; ph[0] = ph[1] = 0.0; }
    void write (float l, float r) { buf[0][(size_t) wpos] = l; buf[1][(size_t) wpos] = r; }
    void advance() { wpos = (wpos + 1) % (int) buf[0].size(); }

    // ratio > 1 = higher pitch. window in samples.
    float read (int ch, float ratio, float window)
    {
        ph[ch] += (1.0 - ratio) / window;
        ph[ch] -= std::floor (ph[ch]);
        const float p1 = (float) ph[ch], p2 = std::fmod (p1 + 0.5f, 1.0f);
        const float w1 = std::pow (std::sin (juce::MathConstants<float>::pi * p1), 2.0f);
        const int len = (int) buf[ch].size();
        return w1 * hermite (buf[ch].data(), len, (float) wpos - (2.0f + p1 * window))
             + (1.0f - w1) * hermite (buf[ch].data(), len, (float) wpos - (2.0f + p2 * window));
    }
};

//==============================================================================
// PRISM: pitch shifter and harmoniser
struct PrismEngine
{
    double sr = 44100.0;
    Shifter a, b;
    float fbL = 0.0f, fbR = 0.0f;
    MixRamp mix;

    void prepare (double s) { sr = s; a.prepare (s); b.prepare (s); reset(); }
    void reset() { a.reset(); b.reset(); fbL = fbR = 0.0f; mix.last = 0.0f; }

    void process (juce::dsp::AudioBlock<float>& block, const Controls& c, const Context&)
    {
        static const float voice2[] = { 0, -12, -7, -5, 3, 4, 5, 7, 12, 19, 24 };
        const int numCh = juce::jmin (2, (int) block.getNumChannels()), n = (int) block.getNumSamples();
        const float semis = std::round (c[0] * 48.0f - 24.0f);
        const float detune = c[1] * 0.5f;                                // up to half a semitone
        const int v2 = choiceIndex (c[2], 11);
        const float fb = c[4] * 0.85f;
        const float window = mapLog (c[5], 20.0f, 150.0f) * 0.001f * (float) sr;
        const float v2Level = c[6];
        const float ratioL = std::pow (2.0f, (semis - detune) / 12.0f), ratioR = std::pow (2.0f, (semis + detune) / 12.0f);
        const float ratio2 = std::pow (2.0f, voice2[v2] / 12.0f);

        for (int i = 0; i < n; ++i)
        {
            const float xl = block.getSample (0, i), xr = numCh > 1 ? block.getSample (1, i) : xl;
            a.write (xl + std::tanh (fbL) * fb, xr + std::tanh (fbR) * fb);
            b.write (xl, xr);

            const float l = a.read (0, ratioL, window), r = a.read (1, ratioR, window);
            const float l2 = v2 > 0 ? b.read (0, ratio2, window) : 0.0f;
            const float r2 = v2 > 0 ? b.read (1, ratio2, window) : 0.0f;
            a.advance(); b.advance();

            fbL = l; fbR = r;
            const float wl = l + l2 * v2Level, wr = r + r2 * v2Level;
            const float m = mix.at (c[3], i, n);
            block.setSample (0, i, xl + (wl - xl) * m);
            if (numCh > 1) block.setSample (1, i, xr + (wr - xr) * m);
        }
        mix.last = c[3];
    }
};

//==============================================================================
// SWARM: chorus, flanger and phaser
struct SwarmEngine
{
    double sr = 44100.0;
    std::vector<float> line[2];
    int wpos = 0;
    double ph = 0.0;
    float fb[2] {}, ap[2][6] {};
    MixRamp mix;

    void prepare (double s) { sr = s; for (auto& l : line) l.assign ((size_t) (sr * 0.06) + 8, 0.0f); reset(); }
    void reset()
    {
        for (auto& l : line) std::fill (l.begin(), l.end(), 0.0f);
        wpos = 0; ph = 0.0; fb[0] = fb[1] = 0.0f;
        for (auto& ch : ap) for (auto& v : ch) v = 0.0f;
        mix.last = 0.0f;
    }

    void process (juce::dsp::AudioBlock<float>& block, const Controls& c, const Context&)
    {
        const int numCh = juce::jmin (2, (int) block.getNumChannels()), n = (int) block.getNumSamples();
        const float rate = mapLog (c[0], 0.02f, 8.0f), depth = c[1];
        const int mode = choiceIndex (c[2], 3);
        const float feedback = (c[4] - 0.5f) * 1.8f;
        const int voices = 1 + choiceIndex (c[5], 4);
        const float width = c[6] * 0.25f;
        const int len = (int) line[0].size();

        for (int i = 0; i < n; ++i)
        {
            ph += rate / sr; ph -= std::floor (ph);
            const float m = mix.at (c[3], i, n);
            for (int ch = 0; ch < numCh; ++ch)
            {
                const float x = block.getSample (ch, i);
                const double chPh = ph + (ch == 1 ? width : 0.0);
                float y = 0.0f;

                if (mode == 2)   // Phaser: six swept allpasses
                {
                    const float lfo = 0.5f + 0.5f * std::sin ((float) chPh * twoPi);
                    const float f = mapLog (lfo * depth + (1.0f - depth) * 0.3f, 200.0f, 6000.0f);
                    const float t = std::tan (juce::MathConstants<float>::pi * f / (float) sr);
                    const float a = (t - 1.0f) / (t + 1.0f);
                    float v = x + std::tanh (fb[ch]) * feedback * 0.9f;
                    for (int k = 0; k < 6; ++k)
                    {
                        const float o = a * v + ap[ch][k];
                        ap[ch][k] = v - a * o;
                        v = o;
                    }
                    fb[ch] = v;
                    y = 0.5f * (x + v);
                }
                else
                {
                    auto& l = line[ch];
                    const bool flanger = mode == 1;
                    l[(size_t) wpos] = x + (flanger ? std::tanh (fb[ch]) * feedback * 0.95f : 0.0f);
                    const int nv = flanger ? 1 : voices;
                    for (int v = 0; v < nv; ++v)
                    {
                        const float vp = (float) chPh + (float) v / (float) nv;
                        const float lfo = std::sin (vp * twoPi);
                        const float ms = flanger ? 0.6f + (1.0f + lfo) * 2.5f * depth : 12.0f + (float) v * 3.0f + lfo * 7.0f * depth;
                        y += hermite (l.data(), len, (float) wpos - ms * 0.001f * (float) sr);
                    }
                    y /= (float) nv;
                    if (flanger) { fb[ch] = y; y = 0.5f * (x + y); }
                }
                block.setSample (ch, i, x + (y - x) * m);
            }
            wpos = (wpos + 1) % len;
        }
        mix.last = c[3];
    }
};

//==============================================================================
// SHARD: glitch. On each slice (locked to tempo), maybe stutter, reverse or
// tape-stop the last slice. Short fades at every edge so nothing clicks.
struct ShardEngine
{
    double sr = 44100.0;
    std::vector<float> buf[2];
    int wpos = 0;
    double sliceCounter = 0.0, lastSlice = -1.0;
    int action = 0;                       // 0 none, 1 repeat, 2 reverse, 3 stop
    float start = 0.0f, readPos = 0.0f, rate = 1.0f, loopLen = 1.0f, fade = 0.0f, remaining = 0.0f;
    Rng rng;
    MixRamp mix;

    void prepare (double s) { sr = s; for (auto& b : buf) b.assign ((size_t) (sr * 4.5) + 8, 0.0f); reset(); }
    void reset()
    {
        for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f);
        wpos = 0; sliceCounter = 0.0; lastSlice = -1.0; action = 0; fade = 0.0f; remaining = 0.0f; mix.last = 0.0f;
    }

    void process (juce::dsp::AudioBlock<float>& block, const Controls& c, const Context& ctx, double ppq, bool playing)
    {
        static const double sizes[] = { 0.125, 0.25, 0.5, 1.0, 2.0, 4.0 };
        const int numCh = juce::jmin (2, (int) block.getNumChannels()), n = (int) block.getNumSamples();
        const double beats = sizes[choiceIndex (c[1], 6)];
        const float sliceLen = juce::jlimit (64.0f, (float) buf[0].size() * 0.45f, (float) (beats * 60.0 / juce::jmax (20.0, ctx.bpm) * sr));
        const float wRepeat = c[2], wReverse = c[4], wStop = c[5];
        const float pitch = std::pow (2.0f, (std::round (c[6] * 24.0f - 12.0f)) / 12.0f);
        const int len = (int) buf[0].size();
        const float fadeStep = 1.0f / (0.004f * (float) sr);

        for (int i = 0; i < n; ++i)
        {
            const float xl = block.getSample (0, i), xr = numCh > 1 ? block.getSample (1, i) : xl;
            buf[0][(size_t) wpos] = xl; buf[1][(size_t) wpos] = xr;

            // Which slice are we in?
            double slice;
            if (playing) slice = std::floor ((ppq + (double) i / sr * (ctx.bpm / 60.0)) / beats);
            else { sliceCounter += 1.0; slice = std::floor (sliceCounter / sliceLen); }

            if (slice != lastSlice)
            {
                lastSlice = slice;
                action = 0;
                if (rng.next01() < c[0])
                {
                    const float total = wRepeat + wReverse + wStop + 1.0e-6f;
                    const float r = rng.next01() * total;
                    action = r < wRepeat ? 1 : r < wRepeat + wReverse ? 2 : 3;
                    start = (float) wpos - sliceLen;
                    readPos = 0.0f;
                    rate = 1.0f;
                    loopLen = sliceLen;
                    if (action == 1)
                    {
                        const int div = 1 << (int) (rng.next01() * (1.0f + c[7] * 3.0f));   // 1, 2, 4 or 8 repeats
                        loopLen = juce::jmax (64.0f, sliceLen / (float) div);
                        rate = pitch;
                    }
                    remaining = sliceLen;
                }
            }

            float target = action != 0 && remaining > 64.0f ? 1.0f : 0.0f;
            fade += juce::jlimit (-fadeStep, fadeStep, target - fade);

            float wl = xl, wr = xr;
            if (action != 0)
            {
                float pos;
                if (action == 1)      { pos = start + std::fmod (readPos, loopLen); readPos += rate; }
                else if (action == 2) { pos = start + sliceLen - readPos; readPos += 1.0f; }
                else                  { pos = start + readPos; rate = juce::jmax (0.0f, rate - 1.0f / sliceLen); readPos += rate; }
                wl = hermite (buf[0].data(), len, pos);
                wr = hermite (buf[1].data(), len, pos);
                remaining -= 1.0f;
                if (remaining <= 0.0f) action = 0;
            }

            const float m = mix.at (c[3], i, n);
            const float ol = xl + (wl - xl) * fade, or_ = xr + (wr - xr) * fade;
            block.setSample (0, i, xl + (ol - xl) * m);
            if (numCh > 1) block.setSample (1, i, xr + (or_ - xr) * m);
            wpos = (wpos + 1) % len;
        }
        mix.last = c[3];
    }
};

//==============================================================================
// MIST: granular clouds
struct MistEngine
{
    struct Grain { bool on = false; float pos = 0, step = 1, len = 1, age = 0, panL = 1, panR = 1; };
    double sr = 44100.0;
    std::vector<float> buf[2];
    int wpos = 0;
    std::array<Grain, 40> grains;
    float countdown = 0.0f;
    Rng rng;
    MixRamp mix;

    void prepare (double s) { sr = s; for (auto& b : buf) b.assign ((size_t) (sr * 2.5) + 8, 0.0f); reset(); }
    void reset() { for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f); wpos = 0; for (auto& g : grains) g.on = false; countdown = 0.0f; mix.last = 0.0f; }

    void process (juce::dsp::AudioBlock<float>& block, const Controls& c, const Context&)
    {
        const int numCh = juce::jmin (2, (int) block.getNumChannels()), n = (int) block.getNumSamples();
        const float size = mapLog (c[0], 10.0f, 500.0f) * 0.001f * (float) sr;
        const float density = mapLog (c[1], 1.0f, 80.0f);
        const float spray = c[2] * (float) sr;
        const float pitch = std::round (c[4] * 48.0f - 24.0f);
        const float spread = c[5] * 12.0f;
        const bool freeze = on (c[6]);
        const float reverseChance = c[7], width = c[8];
        const int len = (int) buf[0].size();
        const float norm = 1.0f / std::sqrt (juce::jmax (1.0f, density * size / (float) sr));

        for (int i = 0; i < n; ++i)
        {
            const float xl = block.getSample (0, i), xr = numCh > 1 ? block.getSample (1, i) : xl;
            if (! freeze) { buf[0][(size_t) wpos] = xl; buf[1][(size_t) wpos] = xr; wpos = (wpos + 1) % len; }

            if ((countdown -= 1.0f) <= 0.0f)
            {
                countdown = (float) sr / density * (0.5f + rng.next01());
                for (auto& g : grains)
                    if (! g.on)
                    {
                        const float st = pitch + spread * rng.nextBi();
                        const float ratio = std::pow (2.0f, st / 12.0f);
                        const bool rev = rng.next01() < reverseChance;
                        g.on = true; g.len = size; g.age = 0.0f;
                        g.step = rev ? -ratio : ratio;
                        // Start far enough back that a forward grain never overtakes the write head
                        g.pos = (float) wpos - 8.0f - size * juce::jmax (1.0f, ratio) - rng.next01() * spray;
                        const float pan = rng.nextBi() * width;
                        g.panL = std::sqrt (0.5f * (1.0f - pan)); g.panR = std::sqrt (0.5f * (1.0f + pan));
                        break;
                    }
            }

            float wl = 0.0f, wr = 0.0f;
            for (auto& g : grains)
            {
                if (! g.on) continue;
                const float env = std::sin (juce::MathConstants<float>::pi * g.age / g.len);
                const float e2 = env * env;
                wl += hermite (buf[0].data(), len, g.pos) * e2 * g.panL * 1.414f;
                wr += hermite (buf[1].data(), len, g.pos) * e2 * g.panR * 1.414f;
                g.pos += g.step; g.age += 1.0f;
                if (g.age >= g.len) g.on = false;
            }
            wl *= norm; wr *= norm;

            const float m = mix.at (c[3], i, n);
            block.setSample (0, i, xl + (wl - xl) * m);
            if (numCh > 1) block.setSample (1, i, xr + (wr - xr) * m);
        }
        mix.last = c[3];
    }
};

//==============================================================================
// BELL: four tuned resonators per side, forming a chord
struct BellEngine
{
    double sr = 44100.0;
    std::array<std::vector<float>, 8> lines;
    std::array<int, 8> pos {};
    std::array<float, 8> damp {};
    MixRamp mix;

    void prepare (double s) { sr = s; for (auto& l : lines) l.assign ((size_t) (sr / 30.0) + 8, 0.0f); reset(); }
    void reset() { for (auto& l : lines) std::fill (l.begin(), l.end(), 0.0f); pos.fill (0); damp.fill (0.0f); mix.last = 0.0f; }

    void process (juce::dsp::AudioBlock<float>& block, const Controls& c, const Context&)
    {
        static const float chords[8][4] = { { 0, 0, 0, 0 }, { 0, 12, 0, 12 }, { 0, 7, 12, 19 }, { 0, 4, 7, 12 },
                                            { 0, 3, 7, 12 }, { 0, 5, 7, 12 }, { 0, 1, 2, 3 }, { 0, 12, 19, 24 } };
        const int numCh = juce::jmin (2, (int) block.getNumChannels()), n = (int) block.getNumSamples();
        const float note = 24.0f + c[0] * 72.0f;
        const float decay = mapLog (c[1], 0.1f, 12.0f);
        const auto& chord = chords[choiceIndex (c[2], 8)];
        const float bright = 0.15f + c[4] * 0.85f;
        const float spread = c[5] * 0.15f;
        const float drive = 0.3f + c[6] * 2.0f;
        const int len = (int) lines[0].size();

        std::array<float, 8> delay {}, g {};
        for (int k = 0; k < 8; ++k)
        {
            const int ch = k / 4;
            const float st = note + chord[k % 4] + (ch == 0 ? -spread : spread);
            const float f = 440.0f * std::pow (2.0f, (st - 69.0f) / 12.0f);
            delay[(size_t) k] = juce::jlimit (2.0f, (float) len - 4.0f, (float) sr / f);
            g[(size_t) k] = std::pow (10.0f, -3.0f * delay[(size_t) k] / (decay * (float) sr));
        }

        for (int i = 0; i < n; ++i)
        {
            const float xl = block.getSample (0, i), xr = numCh > 1 ? block.getSample (1, i) : xl;
            float wl = 0.0f, wr = 0.0f;
            for (int k = 0; k < 8; ++k)
            {
                auto& l = lines[(size_t) k];
                const float in = (k < 4 ? xl : xr) * drive * 0.25f;
                const float d = hermite (l.data(), len, (float) pos[(size_t) k] - delay[(size_t) k]);
                damp[(size_t) k] += (d - damp[(size_t) k]) * bright;
                l[(size_t) pos[(size_t) k]] = std::tanh (in + damp[(size_t) k] * g[(size_t) k]);
                pos[(size_t) k] = (pos[(size_t) k] + 1) % len;
                (k < 4 ? wl : wr) += d * 0.35f;
            }
            const float m = mix.at (c[3], i, n);
            block.setSample (0, i, xl + (wl - xl) * m);
            if (numCh > 1) block.setSample (1, i, xr + (wr - xr) * m);
        }
        mix.last = c[3];
    }
};

//==============================================================================
// RING: ring modulator and frequency shifter (Hilbert pair of allpass chains)
struct RingEngine
{
    double sr = 44100.0;
    double ph[2] {};
    float drift = 0.0f, driftT = 0.0f;
    int driftCount = 0;
    // Hilbert transformer state: two chains of 4 second-order allpasses per channel
    float x1[2][2][4] {}, x2[2][2][4] {}, y1[2][2][4] {}, y2[2][2][4] {}, delayI[2] {};
    Rng rng;
    MixRamp mix;

    void prepare (double s) { sr = s; reset(); }
    void reset()
    {
        ph[0] = ph[1] = 0.0; drift = driftT = 0.0f; driftCount = 0; mix.last = 0.0f;
        for (auto* a : { &x1, &x2, &y1, &y2 }) for (auto& c : *a) for (auto& b : c) for (auto& v : b) v = 0.0f;
        delayI[0] = delayI[1] = 0.0f;
    }

    inline float chain (int ch, int which, float x)
    {
        static const float coef[2][4] = { { 0.6923878f, 0.9360654322959f, 0.9882295226860f, 0.9987488452737f },
                                          { 0.4021921162426f, 0.8561710882420f, 0.9722909545651f, 0.9952884791278f } };
        for (int k = 0; k < 4; ++k)
        {
            const float a = coef[which][k] * coef[which][k];
            const float y = a * (x + y2[ch][which][k]) - x2[ch][which][k];
            x2[ch][which][k] = x1[ch][which][k]; x1[ch][which][k] = x;
            y2[ch][which][k] = y1[ch][which][k]; y1[ch][which][k] = y;
            x = y;
        }
        return x;
    }

    void process (juce::dsp::AudioBlock<float>& block, const Controls& c, const Context&)
    {
        const int numCh = juce::jmin (2, (int) block.getNumChannels()), n = (int) block.getNumSamples();
        const int mode = choiceIndex (c[1], 3);
        const int shape = choiceIndex (c[4], 3);
        const float base = mapLog (c[0], 1.0f, 5000.0f) + (c[5] - 0.5f) * 100.0f;
        const float spread = c[2];

        for (int i = 0; i < n; ++i)
        {
            if (--driftCount <= 0) { driftT = rng.nextBi(); driftCount = (int) (sr * 0.2); }
            drift += (driftT - drift) * 0.0002f;
            const float m = mix.at (c[3], i, n);

            for (int ch = 0; ch < numCh; ++ch)
            {
                const float f = juce::jmax (0.0f, base * (1.0f + drift * c[6] * 0.3f) * (ch == 1 ? 1.0f + spread * 0.12f : 1.0f));
                ph[ch] += f / sr; ph[ch] -= std::floor (ph[ch]);
                const float p = (float) ph[ch];
                const float x = block.getSample (ch, i);
                float y;
                if (mode == 0)
                {
                    float car = shape == 0 ? std::sin (p * twoPi) : shape == 1 ? 1.0f - 4.0f * std::abs (p - 0.5f) : (p < 0.5f ? 1.0f : -1.0f);
                    y = x * car;
                }
                else
                {
                    const float iSig = delayI[ch];
                    delayI[ch] = chain (ch, 0, x);
                    const float qSig = chain (ch, 1, x);
                    const float cs = std::cos (p * twoPi), sn = std::sin (p * twoPi);
                    y = mode == 1 ? iSig * cs - qSig * sn : iSig * cs + qSig * sn;
                }
                block.setSample (ch, i, x + (y - x) * m);
            }
        }
        mix.last = c[3];
    }
};

//==============================================================================
// ANCHOR: compressor
struct AnchorEngine
{
    double sr = 44100.0;
    float env = 0.0f, gainDb = 0.0f;
    Biquad det;
    MixRamp mix;

    void prepare (double s) { sr = s; reset(); }
    void reset() { env = 0.0f; gainDb = 0.0f; det.reset(); mix.last = 0.0f; }

    void process (juce::dsp::AudioBlock<float>& block, const Controls& c, const Context&)
    {
        const int numCh = juce::jmin (2, (int) block.getNumChannels()), n = (int) block.getNumSamples();
        const float thr = -c[0] * 50.0f;
        const float ratio = mapLog (c[1], 1.5f, 20.0f);
        const float attack = mapLog (c[2], 0.0005f, 0.03f), release = mapLog (c[2], 0.03f, 0.8f);
        const bool autoMakeup = on (c[4]);
        const float knee = c[5] * 12.0f;
        const float out = juce::Decibels::decibelsToGain (c[7] * 24.0f - 12.0f);
        det.highpass (sr, mapLog (c[6], 20.0f, 500.0f));
        const float aC = onePole (sr, attack), rC = onePole (sr, release);
        const float makeup = autoMakeup ? juce::Decibels::decibelsToGain (-thr * (1.0f - 1.0f / ratio) * 0.5f) : 1.0f;

        for (int i = 0; i < n; ++i)
        {
            float level = 0.0f;
            for (int ch = 0; ch < numCh; ++ch) level = juce::jmax (level, std::abs (det.process (block.getSample (ch, i), ch)));
            const float lDb = juce::Decibels::gainToDecibels (level, -100.0f);
            const float over = lDb - thr;
            float red = 0.0f;
            if (over > knee * 0.5f) red = over * (1.0f - 1.0f / ratio);
            else if (over > -knee * 0.5f && knee > 0.0f) { const float t = over + knee * 0.5f; red = (1.0f - 1.0f / ratio) * t * t / (2.0f * knee); }
            gainDb += (-red - gainDb) * (-red < gainDb ? aC : rC);
            const float g = juce::Decibels::decibelsToGain (gainDb) * makeup * out;
            const float m = mix.at (c[3], i, n);
            for (int ch = 0; ch < numCh; ++ch)
            {
                const float x = block.getSample (ch, i);
                block.setSample (ch, i, x + (x * g - x) * m);
            }
        }
        mix.last = c[3];
    }
};
} // namespace loadout::engine
