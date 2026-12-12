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
    double prevV[2] {}, prevF[2] {};
    int prevType = -1;
    float driveLast = -1.0f, outLast = -1.0f;   // Drive and Output ramp sample by sample (they move a lot of gain)

    void prepare (double s) { sr = s; reset(); }
    void reset() { pre.reset(); post.reset(); dc.reset(); gateEnv = 0.0f; mix.last = 0.0f; prevV[0] = prevV[1] = prevF[0] = prevF[1] = 0.0; prevType = -1; driveLast = outLast = -1.0f; }

    // The three shapes, and their antiderivatives. Antiderivative anti-aliasing (ADAA):
    // instead of shaping each sample, average the shape across the step between
    // samples. Hard edges then stop throwing harmonics above the audible range
    // back down as fizz. Works on top of oversampling.
    static double logCosh (double x) { const double a = std::abs (x); return a + std::log1p (std::exp (-2.0 * a)) - 0.69314718055994531; }
    static double shape (int type, double v, double asym)
    {
        if (type == 0) { const double t = 0.25 * v + 0.25; return 4.0 * std::abs (t - std::round (t)) - 1.0; }
        if (type == 1) return juce::jlimit (-1.0, 1.0, v) * 0.8 + std::tanh (v * 3.0) * 0.2;
        const double k = 1.0 - asym, m = 1.0 + asym * 0.5;
        return v >= 0.0 ? std::tanh (v) : std::tanh (v * k) * m;
    }
    static double antiderivative (int type, double v, double asym)
    {
        if (type == 0) { const double t = 0.25 * v + 0.25; const double u = t - std::round (t); return 4.0 * (2.0 * u * std::abs (u) - u); }
        if (type == 1)
        {
            const double clip = std::abs (v) <= 1.0 ? 0.5 * v * v : std::abs (v) - 0.5;
            return 0.8 * clip + 0.2 * logCosh (3.0 * v) / 3.0;
        }
        const double k = 1.0 - asym, m = 1.0 + asym * 0.5;
        return v >= 0.0 ? logCosh (v) : m * logCosh (k * v) / k;
    }

    void process (juce::dsp::AudioBlock<float>& block, const Controls& c, const Context&)
    {
        const int numCh = juce::jmin (2, (int) block.getNumChannels()), n = (int) block.getNumSamples();
        const float driveTarget = juce::Decibels::decibelsToGain (c[0] * 40.0f);
        if (driveLast < 0.0f) driveLast = driveTarget;
        const int type = choiceIndex (c[2], 3);
        const float asym = c[4] * 0.6f;
        const float gateThr = c[5] * c[5] * 0.1f;
        const float outTarget = juce::Decibels::decibelsToGain (c[7] * 18.0f - 12.0f);
        if (outLast < 0.0f) outLast = outTarget;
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
            const float t = (float) (i + 1) / (float) n;
            const float drive = driveLast + (driveTarget - driveLast) * t;
            const float out = outLast + (outTarget - outLast) * t;

            for (int ch = 0; ch < numCh; ++ch)
            {
                const float x = block.getSample (ch, i);
                // Fold wraps loud peaks back on themselves; Fuzz is hard and buzzy; Tube is lopsided and rich
                const double v = (double) (pre.process (x, ch) * drive + asym * 0.3f);
                const double F = antiderivative (type, v, asym);
                const double dv = v - prevV[ch];
                float y = std::abs (dv) > 1e-5 && prevType == type
                              ? (float) ((F - prevF[ch]) / dv)
                              : (float) shape (type, 0.5 * (v + prevV[ch]), asym);
                prevV[ch] = v; prevF[ch] = F;

                y = dc.process (post.process (y, ch), ch) * 0.5f * out * gateEnv;
                block.setSample (ch, i, x + (y - x) * m);
            }
        }
        mix.last = c[3];
        prevType = type;
        driveLast = driveTarget; outLast = outTarget;
    }
};

//==============================================================================
// Shared granular pitch-shift reader: two crossfaded taps sweeping a window,
// with its own phase for each channel
struct Shifter
{
    // Two overlapping read taps sweep through a delay line at the new speed.
    // Each time a tap restarts (silently, at the bottom of its fade) it searches
    // a few milliseconds around its new position for the spot whose recent
    // waveform best matches what the other tap is playing, so the two line up
    // as they cross-fade. This removes most of the warble and phasing of a plain
    // two-tap shifter (the same idea as SOLA / WSOLA time stretching).
    std::vector<float> buf[2];
    int wpos = 0;
    double ph[2] {};
    float prevP[2][2] {};
    float offset[2][2] {};
    int search = 256;                 // +/- samples searched (about 5 ms)
    double sr = 44100.0;

    void prepare (double s)
    {
        sr = s;
        search = juce::jmax (32, (int) (s * 0.005));
        for (auto& b : buf) b.assign ((size_t) (s * 0.4) + (size_t) search * 2 + 64, 0.0f);
        reset();
    }
    void reset()
    {
        for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f);
        wpos = 0; ph[0] = ph[1] = 0.0; writeFade = 0.0f;
        for (int c = 0; c < 2; ++c) { prevP[c][0] = 0.0f; prevP[c][1] = 0.5f; offset[c][0] = offset[c][1] = 0.0f; }
    }
    float writeFade = 0.0f;
    void write (float l, float r)
    {
        writeFade = juce::jmin (1.0f, writeFade + 1.0f / (0.01f * (float) sr));
        const float g = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * writeFade);
        buf[0][(size_t) wpos] = l * g; buf[1][(size_t) wpos] = r * g;
    }
    void advance() { wpos = (wpos + 1) % (int) buf[0].size(); }

    float at (int ch, float delay) const { return hermite (buf[ch].data(), (int) buf[ch].size(), (float) wpos - delay); }

    float bestOffset (int ch, float baseDelay, float otherDelay) const
    {
        // Compare the last few milliseconds before each read point (every 2nd sample)
        const int len = (int) buf[ch].size();
        const int span = juce::jmax (32, (int) (sr * 0.004));
        auto sample = [&] (float d) { int i = (int) std::floor ((float) wpos - d); i %= len; if (i < 0) i += len; return buf[ch][(size_t) i]; };
        const int stride = juce::jmax (2, (int) std::round (sr / 24000.0));   // same cost at any sample rate
        float best = 0.0f, bestScore = -1e30f;
        for (int off = -search; off <= search; off += stride)
        {
            float xy = 0.0f, yy = 1e-9f;
            for (int k = 0; k < span; k += stride)
            {
                const float x = sample (otherDelay + (float) k);
                const float y = sample (baseDelay + (float) (off + k));
                xy += x * y; yy += y * y;
            }
            const float score = xy / std::sqrt (yy);
            if (score > bestScore) { bestScore = score; best = (float) off; }
        }
        return best;
    }

    // ratio > 1 = higher pitch. window in samples.
    float read (int ch, float ratio, float window)
    {
        ph[ch] += (1.0 - ratio) / window;
        ph[ch] -= std::floor (ph[ch]);
        const float p[2] { (float) ph[ch], (float) std::fmod (ph[ch] + 0.5, 1.0) };
        const float base = 4.0f + (float) search;
        float d[2];
        for (int t = 0; t < 2; ++t) d[t] = base + p[t] * window + offset[ch][t];
        for (int t = 0; t < 2; ++t)
        {
            if (std::abs (p[t] - prevP[ch][t]) > 0.5f)   // this tap just restarted, at zero volume
            {
                offset[ch][t] = bestOffset (ch, base + p[t] * window, d[1 - t]);
                d[t] = base + p[t] * window + offset[ch][t];
            }
            prevP[ch][t] = p[t];
        }
        const float w = std::pow (std::sin (juce::MathConstants<float>::pi * p[0]), 2.0f);
        return w * at (ch, d[0]) + (1.0f - w) * at (ch, d[1]);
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
    int lastMode = -1;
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
        if (mode != lastMode) { if ((mode == 2) != (lastMode == 2)) fb[0] = fb[1] = 0.0f; lastMode = mode; }   // feedback paths differ between phaser and delays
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
                    line[ch][(size_t) wpos] = x;   // keep recording, so switching to Chorus or Flanger plays fresh audio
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
    // Every stutter is played by short "grains" that fade in and out with smooth
    // (raised-cosine) curves. A repeat is a chain of grains, each starting as the
    // previous one fades out, so the loop point is a crossfade, never a jump.
    // When a stutter ends, its last grain fades out while the live sound fades back in.
    struct Grain
    {
        bool on = false;
        double pos = 0.0;          // read position in the buffer
        float rate = 1.0f;         // samples read per output sample (negative = backwards)
        float decel = 0.0f;        // tape stop: how fast the rate falls
        int age = 0, life = 0, fadeIn = 1, fadeOut = 1;
    };
    static constexpr int maxGrains = 6;

    double sr = 44100.0;
    std::vector<float> buf[2];
    int wpos = 0;
    double sliceCounter = 0.0, lastSlice = -1.0;
    std::array<Grain, maxGrains> grains;
    // the current stutter
    int action = 0;                // 0 none, 1 repeat, 2 reverse, 3 stop
    int eventLeft = 0, untilNextGrain = 0, repeatPeriod = 0;
    double repeatStart = 0.0;
    float repeatRate = 1.0f;
    int fadeLen = 192;
    float writeFade = 0.0f;   // after a reset the recording fades in, so a repeat never plays "silence, then a jump"
    Rng rng;
    MixRamp mix;

    void prepare (double s)
    {
        sr = s;
        for (auto& b : buf) b.assign ((size_t) (sr * 4.5) + 8, 0.0f);
        reset();
    }
    void reset()
    {
        for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f);
        wpos = 0; sliceCounter = 0.0; lastSlice = -1.0;
        for (auto& g : grains) g = Grain{};
        action = 0; eventLeft = untilNextGrain = repeatPeriod = 0;
        writeFade = 0.0f;
        mix.last = 0.0f;
    }

    static float curve (float x) { x = juce::jlimit (0.0f, 1.0f, x); return 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * x); }

    void startGrain (double pos, float rate, float decel, int life, int fIn, int fOut)
    {
        // Use a free slot; if none, the oldest
        int slot = 0, oldest = -1;
        for (int k = 0; k < maxGrains; ++k)
        {
            if (! grains[(size_t) k].on) { slot = k; oldest = -2; break; }
            if (grains[(size_t) k].age > oldest) { oldest = grains[(size_t) k].age; slot = k; }
        }
        auto& g = grains[(size_t) slot];
        g.on = true; g.pos = pos; g.rate = rate; g.decel = decel; g.age = 0;
        g.life = juce::jmax (2, life); g.fadeIn = juce::jmax (1, fIn); g.fadeOut = juce::jmax (1, fOut);
    }

    // End whatever is playing: every grain fades out from where it is now
    void releaseAll()
    {
        for (auto& g : grains)
            if (g.on)
            {
                const int left = g.life - g.age;
                if (left > fadeLen) { g.life = g.age + fadeLen; g.fadeOut = fadeLen; }
            }
        action = 0;
    }

    void process (juce::dsp::AudioBlock<float>& block, const Controls& c, const Context& ctx, double ppq, bool playing)
    {
        static const double sizes[] = { 0.125, 0.25, 0.5, 1.0, 2.0, 4.0 };
        const int numCh = juce::jmin (2, (int) block.getNumChannels()), n = (int) block.getNumSamples();
        const double beats = sizes[choiceIndex (c[1], 6)];
        const int len = (int) buf[0].size();
        const float sliceLen = juce::jlimit (64.0f, (float) len * 0.45f, (float) (beats * 60.0 / juce::jmax (20.0, ctx.bpm) * sr));
        const float wRepeat = c[2], wReverse = c[4], wStop = c[5];
        const float pitch = std::pow (2.0f, (std::round (c[6] * 24.0f - 12.0f)) / 12.0f);
        fadeLen = juce::jmax (16, (int) (sr * 0.005));   // 5 ms curves

        for (int i = 0; i < n; ++i)
        {
            const float xl = block.getSample (0, i), xr = numCh > 1 ? block.getSample (1, i) : xl;
            writeFade = juce::jmin (1.0f, writeFade + 1.0f / (0.01f * (float) sr));
            const float wf = curve (writeFade);
            buf[0][(size_t) wpos] = xl * wf; buf[1][(size_t) wpos] = xr * wf;

            // Which slice are we in?
            double slice;
            if (playing) slice = std::floor ((ppq + (double) i / sr * (ctx.bpm / 60.0)) / beats);
            else { sliceCounter += 1.0; slice = std::floor (sliceCounter / sliceLen); }

            if (slice != lastSlice)
            {
                lastSlice = slice;
                if (action != 0) releaseAll();   // the previous stutter fades out as this slice begins
                if (rng.next01() < c[0])
                {
                    const float total = wRepeat + wReverse + wStop + 1.0e-6f;
                    const float r = rng.next01() * total;
                    action = r < wRepeat ? 1 : r < wRepeat + wReverse ? 2 : 3;
                    eventLeft = (int) sliceLen;
                    const double sliceStart = (double) wpos - (double) sliceLen;   // the slice that just played
                    if (action == 1)
                    {
                        const int div = 1 << (int) (rng.next01() * (1.0f + c[7] * 3.0f));   // 1, 2, 4 or 8 repeats
                        const float loopLen = juce::jmax (64.0f, sliceLen / (float) div);
                        repeatRate = pitch;
                        repeatPeriod = juce::jmax (32, (int) (loopLen / repeatRate));
                        repeatStart = sliceStart;
                        untilNextGrain = 0;
                    }
                    else if (action == 2)
                    {
                        // Backwards from the end of the slice; the start matches the live sound, so it fades in cleanly
                        startGrain ((double) wpos - 1.0, -1.0f, 0.0f, (int) sliceLen + fadeLen, fadeLen, fadeLen);
                    }
                    else
                    {
                        // Tape stop: slows to a halt across the slice, fading out as it stops
                        startGrain ((double) wpos - 2.0, 1.0f, 1.0f / sliceLen, (int) sliceLen, fadeLen, juce::jmax (fadeLen, (int) (sliceLen * 0.35f)));
                    }
                }
                else action = 0;
            }

            // Repeats: a new grain every period, each overlapping the last by one fade
            if (action == 1)
            {
                if (untilNextGrain <= 0)
                {
                    const int f = juce::jmin (fadeLen, repeatPeriod / 3);
                    startGrain (repeatStart, repeatRate, 0.0f, repeatPeriod + f, f, f);
                    untilNextGrain = repeatPeriod;
                }
                --untilNextGrain;
            }
            if (action != 0 && --eventLeft <= 0) releaseAll();

            // Mix the grains
            float wl = 0.0f, wr = 0.0f, wsum = 0.0f;
            for (auto& g : grains)
            {
                if (! g.on) continue;
                const float e = curve ((float) g.age / (float) g.fadeIn) * curve ((float) (g.life - g.age) / (float) g.fadeOut);
                double p = std::fmod (g.pos, (double) len); if (p < 0.0) p += len;
                wl += hermite (buf[0].data(), len, (float) p) * e;
                wr += hermite (buf[1].data(), len, (float) p) * e;
                wsum += e;
                g.pos += g.rate;
                if (g.decel > 0.0f) g.rate = juce::jmax (0.0f, g.rate - g.decel);
                if (++g.age >= g.life) g.on = false;
            }
            // The live sound fills whatever the grains leave
            const float dryGain = 1.0f - juce::jmin (1.0f, wsum);
            const float ol = wl + xl * dryGain, or_ = wr + xr * dryGain;

            const float m = mix.at (c[3], i, n);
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
    bool wasFrozen = false;
    int seamFade = 0;
    Rng rng;
    MixRamp mix;

    void prepare (double s) { sr = s; for (auto& b : buf) b.assign ((size_t) (sr * 4.5) + 8, 0.0f); reset(); }
    void reset() { for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f); wpos = 0; for (auto& g : grains) g.on = false; countdown = 0.0f; wasFrozen = false; seamFade = -1; mix.last = 0.0f; }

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
        const int seamLen = juce::jmax (16, (int) (sr * 0.006));
        if (wasFrozen && ! freeze)
        {
            // Unfreezing: new sound is about to be written right after the frozen sound.
            // Fade the frozen end out, and the new start in, so grains never cross a hard seam.
            for (int j = 0; j < seamLen; ++j)
            {
                int k = wpos - 1 - j; if (k < 0) k += len;
                const float g = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * (float) j / (float) seamLen);
                buf[0][(size_t) k] *= g; buf[1][(size_t) k] *= g;
            }
            seamFade = seamLen;
        }
        wasFrozen = freeze;
        if (seamFade < 0) seamFade = seamLen;   // first audio after a reset fades in too

        for (int i = 0; i < n; ++i)
        {
            const float xl = block.getSample (0, i), xr = numCh > 1 ? block.getSample (1, i) : xl;
            if (! freeze)
            {
                float g = 1.0f;
                if (seamFade > 0) { g = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * (float) (seamLen - seamFade) / (float) seamLen); --seamFade; }
                buf[0][(size_t) wpos] = xl * g; buf[1][(size_t) wpos] = xr * g; wpos = (wpos + 1) % len;
            }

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
                        // The whole grain must stay inside safely recorded audio: never overtaking the
                        // write head, and never reaching back into audio that gets overwritten while it plays
                        const float travel = size * ratio;                           // how far the grain moves
                        const float newest = (float) wpos - 8.0f - (rev ? 0.0f : juce::jmax (0.0f, travel - size));
                        const float oldestAllowed = (float) wpos - (float) len + size + 64.0f + (rev ? travel : 0.0f);
                        const float room = juce::jmax (0.0f, newest - (rev ? 0.0f : size) - oldestAllowed);
                        g.pos = newest - (rev ? 0.0f : size) - juce::jmin (room, rng.next01() * spray);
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

    void process (juce::dsp::AudioBlock<float>& block, const Controls& c, const Context& ctx)
    {
        const int numCh = juce::jmin (2, (int) block.getNumChannels()), n = (int) block.getNumSamples();
        // Key: listen to this track, or to the side chain track picked in the host
        const bool keyed = choiceIndex (c[8], 2) == 1;
        const float* key[2] { ctx.side[0], ctx.side[1] != nullptr ? ctx.side[1] : ctx.side[0] };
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
            if (keyed)
            {
                // No side chain connected means nothing to listen to: no squash
                for (int ch = 0; ch < 2; ++ch)
                    level = juce::jmax (level, std::abs (det.process (key[ch] != nullptr ? key[ch][i] : 0.0f, ch)));
            }
            else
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

//==============================================================================
// POSSESS: vocoder. Your track (the modulator) shapes a carrier:
// a synth played from MIDI, a side chain track, a held drone, or noise.
struct PossessEngine
{
    static constexpr int maxBands = 24, maxVoices = 8;
    double sr = 44100.0;

    struct Band
    {
        Biquad mod1, mod2, car1, car2;   // two stages each for clean, steep bands
        float modEnv = 0.0f, carEnv[2] { 0.0f, 0.0f };
    };
    std::array<Band, maxBands> bands;
    int builtBands = -1;
    float builtFormant = -99.0f, builtClarity = -1.0f;

    struct Voice { float freq = 0.0f, target = 0.0f, amp = 0.0f, ampTarget = 0.0f; float phase[2] { 0.0f, 0.37f }; };
    std::array<Voice, maxVoices> voices;
    Biquad sibHp;
    Rng rng;
    MixRamp mix;
    float carrierAmp = 0.0f;

    void prepare (double s) { sr = s; reset(); }
    void reset()
    {
        for (auto& b : bands) { b.mod1.reset(); b.mod2.reset(); b.car1.reset(); b.car2.reset(); b.modEnv = 0.0f; b.carEnv[0] = b.carEnv[1] = 0.0f; }
        for (auto& v : voices) { v = Voice{}; }
        sibHp.reset();
        builtBands = -1;
        mix.last = 0.0f;
        carrierAmp = 0.0f;
    }

    static float polyBlep (float t, float dt)
    {
        if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
        if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
        return 0.0f;
    }

    float osc (Voice& v, int ch, float f, int wave)
    {
        const float dt = juce::jlimit (0.0f, 0.45f, f / (float) sr);
        float& ph = v.phase[ch];
        float y;
        if (wave == 0)      y = 2.0f * ph - 1.0f - polyBlep (ph, dt);                     // saw
        else
        {
            const float width = wave == 1 ? 0.5f : 0.12f;                                // square, buzz
            y = (ph < width ? 1.0f : -1.0f) + polyBlep (ph, dt);
            float t2 = ph - width; if (t2 < 0.0f) t2 += 1.0f;
            y -= polyBlep (t2, dt);
        }
        ph += dt; if (ph >= 1.0f) ph -= 1.0f;
        return y;
    }

    void build (int numBands, float formantSt, float clarity)
    {
        builtBands = numBands; builtFormant = formantSt; builtClarity = clarity;
        const float lo = 120.0f, hi = juce::jmin (7500.0f, (float) sr * 0.4f);
        const float r = std::pow (hi / lo, 1.0f / (float) (numBands - 1));
        const float q = (1.0f / (std::sqrt (r) - 1.0f / std::sqrt (r))) * (0.7f + clarity * 1.3f);
        const float shift = std::pow (2.0f, formantSt / 12.0f);
        for (int i = 0; i < numBands; ++i)
        {
            const float f = lo * std::pow (r, (float) i);
            const float fc = juce::jlimit (40.0f, (float) sr * 0.45f, f * shift);
            auto& b = bands[(size_t) i];
            b.mod1.bandpass (sr, f, q);  b.mod2.bandpass (sr, f, q);
            b.car1.bandpass (sr, fc, q); b.car2.bandpass (sr, fc, q);
        }
    }

    void process (juce::dsp::AudioBlock<float>& block, const Controls& c, const Context& ctx)
    {
        const int numCh = juce::jmin (2, (int) block.getNumChannels()), n = (int) block.getNumSamples();
        const int carrier = choiceIndex (c[0], 4);
        static const int bandCounts[4] = { 8, 12, 16, 24 };
        const int numBands = bandCounts[choiceIndex (c[4], 4)];
        const float formant = (float) juce::roundToInt (c[1] * 24.0f - 12.0f);
        if (numBands != builtBands || formant != builtFormant || std::abs (c[2] - builtClarity) > 0.01f)
            build (numBands, formant, c[2]);

        const int wave = choiceIndex (c[5], 3);
        const bool voiceFromSide = choiceIndex (c[14], 2) == 1;   // e.g. Logic's instrument-slot setup
        const float attack = onePole (sr, mapLog (c[2], 0.008f, 0.0015f));
        const float release = onePole (sr, mapLog (c[11], 0.01f, 0.4f));
        const float carFollow = onePole (sr, 0.004f);
        const float carLevelC = onePole (sr, 0.03f);
        const float breath = c[9] * c[9];
        const float sib = c[10];
        const float width = c[12] * 0.25f;                 // detune in semitones, left vs right
        const float out = juce::Decibels::decibelsToGain (c[13] * 24.0f - 12.0f);
        const float glideC = c[8] < 0.01f ? 1.0f : onePole (sr, c[8] * c[8] * 0.5f);
        const float ampC = onePole (sr, 0.006f), ampRel = onePole (sr, 0.08f);
        sibHp.highpass (sr, 5000.0f);

        // Which notes the synth or drone plays
        int notes[maxVoices]; int count = 0;
        if (carrier == 0 && ctx.notes != nullptr)
        {
            for (int i = 0; i < ctx.notes->count; ++i) if (count < maxVoices) notes[count++] = ctx.notes->note[i];
            std::sort (notes, notes + count);
        }
        else if (carrier == 2)
        {
            static const int chords[6][4] = { { 0, -1, -1, -1 }, { 0, 12, -1, -1 }, { 0, 7, 12, -1 }, { 0, 4, 7, 12 }, { 0, 3, 7, 12 }, { 0, 5, 7, 12 } };
            const int root = 24 + juce::roundToInt (c[6] * 72.0f);
            for (int k : chords[choiceIndex (c[7], 6)]) if (k >= 0) notes[count++] = root + k;
        }
        for (int v = 0; v < maxVoices; ++v)
        {
            auto& vo = voices[(size_t) v];
            if (v < count)
            {
                vo.target = 440.0f * std::pow (2.0f, ((float) notes[v] - 69.0f) / 12.0f);
                if (vo.amp < 0.001f || vo.freq <= 0.0f) vo.freq = vo.target;   // a fresh voice starts on its note
                vo.ampTarget = 1.0f;
            }
            else vo.ampTarget = 0.0f;
        }
        const float voiceNorm = 1.0f / std::sqrt ((float) juce::jmax (1, count));

        for (int i = 0; i < n; ++i)
        {
            // ---- carrier ----
            float car[2] { 0.0f, 0.0f };
            if (carrier == 0 || carrier == 2)
            {
                for (auto& vo : voices)
                {
                    vo.amp += (vo.ampTarget - vo.amp) * (vo.ampTarget > vo.amp ? ampC : ampRel);
                    if (vo.amp < 0.0005f && vo.ampTarget == 0.0f) continue;
                    vo.freq += (vo.target - vo.freq) * glideC;
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        const float f = vo.freq * std::pow (2.0f, (ch == 0 ? -width : width) / 12.0f);
                        car[ch] += osc (vo, ch, f, wave) * vo.amp * voiceNorm;
                    }
                }
            }
            else if (carrier == 1)
            {
                const float* l = ctx.side[0];
                const float* r = ctx.side[1] != nullptr ? ctx.side[1] : ctx.side[0];
                car[0] = l != nullptr ? l[i] : 0.0f;
                car[1] = r != nullptr ? r[i] : 0.0f;
            }
            else
            {
                car[0] = rng.nextBi(); car[1] = rng.nextBi();
            }
            // Breath rides on the carrier: no carrier (no notes, silent side chain) means no breath either
            carrierAmp += (juce::jmax (std::abs (car[0]), std::abs (car[1])) - carrierAmp) * carLevelC;
            if (breath > 0.0f && carrier != 3)
            {
                const float amt = breath * juce::jmin (1.0f, carrierAmp * 2.0f);
                car[0] += rng.nextBi() * amt; car[1] += rng.nextBi() * amt;
            }

            // ---- modulator: your track ----
            float m = 0.0f;
            if (voiceFromSide)
                m = ctx.side[0] != nullptr ? (ctx.side[1] != nullptr ? 0.5f * (ctx.side[0][i] + ctx.side[1][i]) : ctx.side[0][i]) : 0.0f;
            else
            {
                for (int ch = 0; ch < numCh; ++ch) m += block.getSample (ch, i);
                m /= (float) numCh;
            }

            float wet[2] { 0.0f, 0.0f };
            for (int b = 0; b < numBands; ++b)
            {
                auto& bd = bands[(size_t) b];
                const float mb = std::abs (bd.mod2.process (bd.mod1.process (m, 0), 0));
                bd.modEnv += (mb - bd.modEnv) * (mb > bd.modEnv ? attack : release);
                for (int ch = 0; ch < 2; ++ch)
                {
                    const float cb = bd.car2.process (bd.car1.process (car[ch], ch), ch);
                    bd.carEnv[ch] += (std::abs (cb) - bd.carEnv[ch]) * carFollow;
                    // The band takes your track's loudness, whatever the carrier's level
                    const float g = juce::jmin (12.0f, bd.modEnv / (bd.carEnv[ch] + 0.0005f));
                    wet[ch] += cb * g;
                }
            }
            const float s = sibHp.process (m, 0) * sib * 1.5f;
            const float mx = mix.at (c[3], i, n);
            for (int ch = 0; ch < numCh; ++ch)
            {
                const float y = (wet[numCh == 1 ? 0 : ch] * 1.4f + s) * out;   // clean: the safety limiter catches any overs
                const float x = block.getSample (ch, i);
                block.setSample (ch, i, x + (y - x) * mx);
            }
        }
        mix.last = c[3];
    }
};
} // namespace loadout::engine
