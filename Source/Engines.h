#pragma once
#include <juce_dsp/juce_dsp.h>
#include <cmath>
#include "Cores.h"

// Audio engines for the larger cores. Everything here is allocation-free once
// prepared, so it is safe on the audio thread.
namespace loadout::engine
{
// Notes currently held on the MIDI input (oldest first)
struct NoteList
{
    static constexpr int maxNotes = 16;
    int count = 0;
    int note[maxNotes] {};
    float velocity[maxNotes] {};
};

struct Context
{
    double sr = 44100.0;
    double bpm = 120.0;
    bool fastGlide = false;   // Flux is driving this core: let time-like controls move quickly
    const float* side[2] { nullptr, nullptr };   // side chain audio for this piece (null when there is none)
    const NoteList* notes = nullptr;
};

constexpr float twoPi = juce::MathConstants<float>::twoPi;

//==============================================================================
// Biquad (RBJ cookbook), two channels, no allocation
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    float z1[2] {}, z2[2] {};

    void reset() { z1[0] = z1[1] = z2[0] = z2[1] = 0.0f; }

    inline float process (float x, int ch)
    {
        const float y = b0 * x + z1[ch];
        z1[ch] = b1 * x - a1 * y + z2[ch];
        z2[ch] = b2 * x - a2 * y;
        return y;
    }

    void set (float nb0, float nb1, float nb2, float na0, float na1, float na2)
    {
        b0 = nb0 / na0; b1 = nb1 / na0; b2 = nb2 / na0; a1 = na1 / na0; a2 = na2 / na0;
    }

    static void prep (double sr, float& f, float& q, float& cs, float& alpha)
    {
        f = juce::jlimit (10.0f, (float) (sr * 0.45), f);
        q = juce::jmax (0.1f, q);
        const float w0 = twoPi * f / (float) sr;
        cs = std::cos (w0);
        alpha = std::sin (w0) / (2.0f * q);
    }

    void lowpass (double sr, float f, float q = 0.7071f)  { float cs, al; prep (sr, f, q, cs, al); set ((1 - cs) / 2, 1 - cs, (1 - cs) / 2, 1 + al, -2 * cs, 1 - al); }
    void highpass (double sr, float f, float q = 0.7071f) { float cs, al; prep (sr, f, q, cs, al); set ((1 + cs) / 2, -(1 + cs), (1 + cs) / 2, 1 + al, -2 * cs, 1 - al); }
    void bandpass (double sr, float f, float q)           { float cs, al; prep (sr, f, q, cs, al); set (al, 0, -al, 1 + al, -2 * cs, 1 - al); }
    void notch (double sr, float f, float q)              { float cs, al; prep (sr, f, q, cs, al); set (1, -2 * cs, 1, 1 + al, -2 * cs, 1 - al); }
    void lowShelf (double sr, float f, float db, float q = 0.7071f)
    {
        float cs, al; prep (sr, f, q, cs, al);
        const float A = std::pow (10.0f, db / 40.0f), sA = 2.0f * std::sqrt (A) * al;
        set (A * ((A + 1) - (A - 1) * cs + sA), 2 * A * ((A - 1) - (A + 1) * cs), A * ((A + 1) - (A - 1) * cs - sA),
             (A + 1) + (A - 1) * cs + sA, -2 * ((A - 1) + (A + 1) * cs), (A + 1) + (A - 1) * cs - sA);
    }
    void highShelf (double sr, float f, float db, float q = 0.7071f)
    {
        float cs, al; prep (sr, f, q, cs, al);
        const float A = std::pow (10.0f, db / 40.0f), sA = 2.0f * std::sqrt (A) * al;
        set (A * ((A + 1) + (A - 1) * cs + sA), -2 * A * ((A - 1) + (A + 1) * cs), A * ((A + 1) + (A - 1) * cs - sA),
             (A + 1) - (A - 1) * cs + sA, 2 * ((A - 1) - (A + 1) * cs), (A + 1) - (A - 1) * cs - sA);
    }
    void peak (double sr, float f, float q, float db)
    {
        float cs, al; prep (sr, f, q, cs, al);
        const float A = std::pow (10.0f, db / 40.0f);
        set (1 + al * A, -2 * cs, 1 - al * A, 1 + al / A, -2 * cs, 1 - al / A);
    }
};

// Schroeder allpass for diffusion
struct Allpass
{
    std::vector<float> buf;
    int idx = 0;
    void prepare (int len) { buf.assign ((size_t) juce::jmax (1, len), 0.0f); idx = 0; }
    void reset() { std::fill (buf.begin(), buf.end(), 0.0f); idx = 0; }
    inline float process (float x, float g)
    {
        const float v = buf[(size_t) idx];
        const float y = v - g * x;
        buf[(size_t) idx] = x + g * y;
        if (++idx >= (int) buf.size()) idx = 0;
        return y;
    }
};

// Smooth 4-point read from a circular buffer at a fractional position
inline float hermite (const float* b, int len, float pos)
{
    while (pos < 0.0f) pos += (float) len;
    const int i1 = (int) pos % len;
    const float t = pos - std::floor (pos);
    const float y0 = b[(i1 - 1 + len) % len], y1 = b[i1], y2 = b[(i1 + 1) % len], y3 = b[(i1 + 2) % len];
    const float c1 = 0.5f * (y2 - y0);
    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * t + c2) * t + c1) * t + y1;
}

struct Rng
{
    juce::uint32 s = 0x9e3779b9u;
    inline float next01() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float) (s & 0xffffff) / 16777216.0f; }
    inline float nextBi() { return next01() * 2.0f - 1.0f; }
};

inline float onePole (double sr, float seconds) { return 1.0f - std::exp (-1.0f / (float) (seconds * sr)); }
inline bool on (float v) { return v >= 0.5f; }

//==============================================================================
// EMBER: tape and warmth. Saturation that gets louder as it's pushed (like tape),
// wow and flutter, dropouts, hiss that only plays while you do, and tape tone.
struct EmberEngine
{
    double sr = 44100.0;
    juce::AudioBuffer<float> line;      // short modulated delay for wow/flutter
    int wpos = 0;
    Biquad bump, tone;
    double wowPh = 0.0, flutPh = 0.0, flutPh2 = 0.0;
    float drift = 0.0f, driftTarget = 0.0f, baseDelay = 0.0f;
    int driftCount = 0, dropHold = 0;
    float dropEnv = 1.0f, dropTarget = 1.0f, env = 0.0f, lastMix = 0.0f;
    float hiss[2] {};
    double satPrevU[2] {}, satPrevF[2] {};   // tape saturation, smoothed between samples (ADAA)
    Rng rng;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        line.setSize (2, (int) (sr * 0.03) + 8);
        reset();
    }

    void reset()
    {
        satPrevU[0] = satPrevU[1] = satPrevF[0] = satPrevF[1] = 0.0;
        line.clear(); wpos = 0;
        bump.reset(); tone.reset();
        wowPh = flutPh = flutPh2 = 0.0;
        drift = driftTarget = baseDelay = 0.0f;
        driftCount = dropHold = 0;
        dropEnv = dropTarget = 1.0f;
        env = lastMix = 0.0f;
        hiss[0] = hiss[1] = 0.0f;
    }

    struct Machine { float toneMax, bumpHz, wow, flutter, drops, hiss, bias; };

    void process (juce::dsp::AudioBlock<float>& block, const Controls& c, const Context&)
    {
        static const Machine machines[] = {
            { 12000.0f, 80.0f, 1.0f,  1.0f, 1.0f, 1.0f, 0.15f },   // Cassette
            { 20000.0f, 60.0f, 0.35f, 0.4f, 0.3f, 0.4f, 0.05f },   // Reel
            {  7000.0f, 95.0f, 1.6f,  1.5f, 2.2f, 1.7f, 0.25f },   // Worn
        };
        const auto& m = machines[choiceIndex (c[4], 3)];

        const int numCh = juce::jmin (2, (int) block.getNumChannels());
        const int n = (int) block.getNumSamples();
        const int len = line.getNumSamples();

        // Heat: tape saturation. Small signals get louder, peaks compress softly.
        const float heatDb = map::emberHeatDb (c[0]);
        const float drive = juce::Decibels::decibelsToGain (heatDb);
        // Like pushed tape: a typical level (-15 dBFS) comes out up to +6 dB louder
        // and denser as Heat rises, while peaks round off rather than clip.
        constexpr float ref = 0.18f;
        const float makeup = ref * juce::Decibels::decibelsToGain (heatDb * 0.2f) / std::tanh (ref * drive);
        const float bias = m.bias;
        const float biasOffset = std::tanh (bias);

        tone.lowpass (sr, mapLog (c[1], 1500.0f, m.toneMax), 0.6f);
        bump.peak (sr, m.bumpHz, 0.9f, c[10] * 6.0f);

        const float wowMs   = c[2] * 4.0f * m.wow;
        const float wowRate = mapLog (c[5], 0.1f, 4.0f);
        const float flutMs  = c[6] * 0.4f * m.flutter;
        const float flutRate = mapLog (c[7], 4.0f, 30.0f);
        const float dropRate = c[8] * c[8] * 4.0f * m.drops;
        const float hissLevel = c[9] * c[9] * 0.03f * m.hiss;
        const float mix = c[3];

        const float envA = onePole (sr, 0.005), envR = onePole (sr, 0.3), dropS = onePole (sr, 0.008);
        const float baseTarget = (wowMs + flutMs) * 0.001f * (float) sr + 1.0f;

        for (int i = 0; i < n; ++i)
        {
            float level = 0.0f;
            for (int ch = 0; ch < numCh; ++ch) level = juce::jmax (level, std::abs (block.getSample (ch, i)));
            env += (level - env) * (level > env ? envA : envR);

            // Wow (slow, drifting) and flutter (fast shimmer)
            wowPh += wowRate / sr;  wowPh -= std::floor (wowPh);
            flutPh += flutRate / sr; flutPh -= std::floor (flutPh);
            flutPh2 += flutRate * 1.73 / sr; flutPh2 -= std::floor (flutPh2);
            if (--driftCount <= 0) { driftTarget = rng.nextBi(); driftCount = (int) (sr * 0.05); }
            drift += (driftTarget - drift) * 0.0005f;
            const float wow = std::sin ((float) wowPh * twoPi) * 0.7f + drift * 0.3f;
            const float flut = std::sin ((float) flutPh * twoPi) * 0.6f + std::sin ((float) flutPh2 * twoPi) * 0.4f;

            baseDelay += (baseTarget - baseDelay) * 0.0005f;
            const float delay = juce::jlimit (1.0f, (float) len - 4.0f,
                                              baseDelay + (wowMs * wow + flutMs * flut) * 0.001f * (float) sr);

            // Dropouts: brief random dips, like worn or creased tape
            if (dropHold > 0) { if (--dropHold == 0) dropTarget = 1.0f; }
            else if (dropRate > 0.0f && rng.next01() < dropRate / (float) sr)
            {
                dropTarget = 0.15f + 0.5f * rng.next01();
                dropHold = (int) ((0.03f + 0.17f * rng.next01()) * (float) sr);
            }
            dropEnv += (dropTarget - dropEnv) * dropS;

            const float hissGate = juce::jlimit (0.0f, 1.0f, env * 8.0f);
            const float mixNow = lastMix + (mix - lastMix) * ((float) (i + 1) / (float) n);

            for (int ch = 0; ch < numCh; ++ch)
            {
                const float x = block.getSample (ch, i);
                // tanh averaged across each step (antiderivative anti-aliasing): smoother, less fizz
                const double u = (double) (x * drive + bias);
                const double a = std::abs (u);
                const double F = a + std::log1p (std::exp (-2.0 * a)) - 0.69314718055994531;   // log cosh
                const double du = u - satPrevU[ch];
                const double t = std::abs (du) > 1e-5 ? (F - satPrevF[ch]) / du : std::tanh (0.5 * (u + satPrevU[ch]));
                satPrevU[ch] = u; satPrevF[ch] = F;
                const float sat = ((float) t - biasOffset) * makeup;

                auto* buf = line.getWritePointer (ch);
                buf[wpos] = sat;
                float y = baseTarget > 1.05f ? hermite (buf, len, (float) wpos - delay) : sat;

                y = bump.process (y, ch);
                y = tone.process (y, ch);
                y *= dropEnv;

                hiss[ch] += (rng.nextBi() - hiss[ch]) * 0.35f;
                y += hiss[ch] * hissLevel * hissGate;

                block.setSample (ch, i, x + (y - x) * mixNow);
            }
            wpos = (wpos + 1) % len;
        }
        lastMix = mix;
    }
};

//==============================================================================
// CHRONO: the echo machine. Clean, Tape or Diffuse; free time up to 10 s or
// tempo sync; echo colour; ping-pong; reverse; warble; infinite hold at 100%.
struct ChronoEngine
{
    double sr = 44100.0;
    juce::AudioBuffer<float> buf;
    int wpos = 0;
    float dL = 0.0f, dR = 0.0f, writeFade = 0.0f, lastMix = 0.0f;
    // Clean and Diffuse change delay time by crossfading to a new tap (no chirp)
    float oldL = 0.0f, oldR = 0.0f, tapFade = 1.0f;
    float velL = 0.0f, velR = 0.0f;   // tape slide speed, eased so the pitch bend starts and stops smoothly
    float colNow = -1.0f;              // Colour glides: its filters sit inside the echo loop
    // Switches that change what is written into the echo memory fade instead of jumping
    float pingAmt = -1.0f, revAmt = -1.0f;
    int modeNow = -1, modePrev = 0;
    float modeFade = 1.0f;
    Biquad colLP, colHP;
    std::array<std::array<Allpass, 3>, 2> diff;
    double wowPh = 0.0, flutPh = 0.0;
    float revPos = 0.0f;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        buf.setSize (2, (int) (sr * 10.5) + 8);
        const float ms[] = { 7.3f, 11.1f, 17.9f };
        for (int ch = 0; ch < 2; ++ch)
            for (int k = 0; k < 3; ++k)
                diff[(size_t) ch][(size_t) k].prepare ((int) (ms[k] * (ch ? 1.07f : 1.0f) * 0.001 * sr));
        reset();
    }

    void reset()
    {
        buf.clear(); wpos = 0;
        dL = dR = 0.0f; writeFade = 0.0f; lastMix = 0.0f;
        oldL = oldR = 0.0f; tapFade = 1.0f; velL = velR = 0.0f; colNow = -1.0f;
        pingAmt = revAmt = -1.0f; modeNow = -1; modePrev = 0; modeFade = 1.0f;
        colLP.reset(); colHP.reset();
        for (auto& ch : diff) for (auto& a : ch) a.reset();
        wowPh = flutPh = 0.0;
        revPos = 0.0f;
    }

    // The feedback colour for one mode
    float shapeFeedback (int mode, float x, int ch)
    {
        if (mode == 1) return std::tanh (x * 1.1f) / 1.1f;
        if (mode == 2)
        {
            for (auto& a : diff[(size_t) ch]) x = a.process (x, 0.6f);
            return std::tanh (x);
        }
        // Clean: transparent, with a soft ceiling so infinite hold can't grow
        if (std::abs (x) > 0.9f) x = std::copysign (0.9f + 0.1f * std::tanh ((std::abs (x) - 0.9f) * 10.0f), x);
        return x;
    }

    void process (juce::dsp::AudioBlock<float>& block, const Controls& c, const Context& ctx)
    {
        const int numCh = juce::jmin (2, (int) block.getNumChannels());
        const int n = (int) block.getNumSamples();
        const int len = buf.getNumSamples();
        auto* bl = buf.getWritePointer (0);
        auto* br = buf.getWritePointer (1);

        const int mode = choiceIndex (c[4], 3);                 // 0 Clean, 1 Tape, 2 Diffuse
        const bool sync = on (c[5]), ping = on (c[7]), reverse = on (c[8]);

        double seconds = map::chronoTimeMs (c[0]) * 0.001;
        if (sync)
            seconds = chronoDivisions()[(size_t) choiceIndex (c[6], (int) chronoDivisions().size())].beats * 60.0 / juce::jmax (20.0, ctx.bpm);

        const float maxD = (float) len - 8.0f;
        const float targetL = juce::jlimit (4.0f, maxD, (float) (seconds * sr));
        const float targetR = juce::jlimit (4.0f, maxD, targetL * (1.0f + c[10] * 0.15f));
        if (dL <= 0.0f) { dL = oldL = targetL; dR = oldR = targetR; }
        if (modeNow < 0) { modeNow = modePrev = mode; }
        if (mode != modeNow && modeFade >= 1.0f) { modePrev = modeNow; modeNow = mode; modeFade = 0.0f; }
        if (pingAmt < 0.0f) pingAmt = ping ? 1.0f : 0.0f;
        if (revAmt < 0.0f) revAmt = reverse ? 1.0f : 0.0f;

        // Tape slides to a new time (the pitch bends, like a real tape echo, at most an octave);
        // Clean and Diffuse crossfade to it; Flux (fast) follows closely.
        const bool tapeSlide = modeNow == 1 || ctx.fastGlide;
        const float glide = ctx.fastGlide ? 0.05f : 0.0008f;
        const float maxSlew = ctx.fastGlide ? 8.0f : 1.0f;
        const float tapStep = 1.0f / (0.03f * (float) sr);
        const float switchStep = 1.0f / (0.02f * (float) sr);
        const float fb = c[1] >= 0.99f ? 1.0f : c[1] * 0.98f;

        // Echo colour: below the middle darkens each repeat, above thins it
        if (colNow < 0.0f) colNow = c[2];
        colNow += (c[2] - colNow) * (1.0f - std::exp (-(float) n / (0.04f * (float) sr)));
        const float col = colNow;
        colLP.lowpass (sr, col < 0.5f ? mapLog (col * 2.0f, 700.0f, 20000.0f) : 20000.0f);
        colHP.highpass (sr, col > 0.5f ? mapLog ((col - 0.5f) * 2.0f, 20.0f, 2500.0f) : 20.0f);

        const float warbleMs = c[9] * (modeNow == 1 ? 3.0f : 1.5f);
        const float mix = c[3];
        const float fadeStep = 1.0f / (0.01f * (float) sr);

        for (int i = 0; i < n; ++i)
        {
            if (tapeSlide)
            {
                const float ease = ctx.fastGlide ? 0.2f : 0.003f;
                velL += (juce::jlimit (-maxSlew, maxSlew, (targetL - dL) * glide) - velL) * ease;
                velR += (juce::jlimit (-maxSlew, maxSlew, (targetR - dR) * glide) - velR) * ease;
                dL += velL; dR += velR;
                oldL = dL; oldR = dR; tapFade = 1.0f;
            }
            else
            {
                if (tapFade >= 1.0f && (std::abs (targetL - dL) > 0.5f || std::abs (targetR - dR) > 0.5f))
                {
                    oldL = dL; oldR = dR; dL = targetL; dR = targetR; tapFade = 0.0f;
                }
                tapFade = juce::jmin (1.0f, tapFade + tapStep);
            }
            pingAmt += juce::jlimit (-switchStep, switchStep, (ping ? 1.0f : 0.0f) - pingAmt);
            revAmt  += juce::jlimit (-switchStep, switchStep, (reverse ? 1.0f : 0.0f) - revAmt);
            modeFade = juce::jmin (1.0f, modeFade + switchStep);

            wowPh += 0.55 / sr; wowPh -= std::floor (wowPh);
            flutPh += 9.0 / sr; flutPh -= std::floor (flutPh);
            const float wob = (std::sin ((float) wowPh * twoPi) * 0.8f + std::sin ((float) flutPh * twoPi) * 0.12f) * warbleMs * 0.001f * (float) sr;

            float rl = 0.0f, rr = 0.0f;
            if (revAmt < 1.0f)
            {
                const float tf = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * tapFade);
                float fl1 = hermite (bl, len, (float) wpos - (dL + wob)), fr1 = hermite (br, len, (float) wpos - (dR + wob));
                if (tf < 1.0f)
                {
                    const float fl0 = hermite (bl, len, (float) wpos - (oldL + wob)), fr0 = hermite (br, len, (float) wpos - (oldR + wob));
                    fl1 = fl0 + (fl1 - fl0) * tf; fr1 = fr0 + (fr1 - fr0) * tf;
                }
                rl = fl1 * (1.0f - revAmt); rr = fr1 * (1.0f - revAmt);
            }
            if (revAmt > 0.0f)
            {
                // Two overlapping backwards readers with complementary windows
                const float D = juce::jlimit (8.0f, (float) len * 0.45f, dL);   // backwards reading covers twice the time
                revPos += 1.0f; if (revPos >= D) revPos -= D;
                const float p2 = std::fmod (revPos + D * 0.5f, D);
                const float w1 = std::pow (std::sin (juce::MathConstants<float>::pi * revPos / D), 2.0f);
                const float w2 = 1.0f - w1;
                const float o1 = 2.0f * revPos + 1.0f + wob, o2 = 2.0f * p2 + 1.0f + wob;
                rl += revAmt * (w1 * hermite (bl, len, (float) wpos - o1) + w2 * hermite (bl, len, (float) wpos - o2));
                rr += revAmt * (w1 * hermite (br, len, (float) wpos - o1) + w2 * hermite (br, len, (float) wpos - o2));
            }

            // Feedback path (crossfading between modes when the Mode changes)
            const float cl = colHP.process (colLP.process (rl * fb, 0), 0);
            const float cr = colHP.process (colLP.process (rr * fb, 1), 1);
            float fl = shapeFeedback (modeNow, cl, 0), fr = shapeFeedback (modeNow, cr, 1);
            if (modeFade < 1.0f)
            {
                const float mf = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * modeFade);
                fl = shapeFeedback (modePrev, cl, 0) + (fl - shapeFeedback (modePrev, cl, 0)) * mf;
                fr = shapeFeedback (modePrev, cr, 1) + (fr - shapeFeedback (modePrev, cr, 1)) * mf;
            }

            writeFade = juce::jmin (1.0f, writeFade + fadeStep);
            const float xl = block.getSample (0, i);
            const float xr = numCh > 1 ? block.getSample (1, i) : xl;

            // Normal and ping-pong routing, blended while switching
            const float nl = xl * writeFade + fl, nr = xr * writeFade + fr;
            const float pl = 0.5f * (xl + xr) * writeFade + fr, pr = fl;
            bl[wpos] = nl + (pl - nl) * pingAmt;
            br[wpos] = nr + (pr - nr) * pingAmt;
            wpos = (wpos + 1) % len;

            const float m = lastMix + (mix - lastMix) * ((float) (i + 1) / (float) n);
            block.setSample (0, i, xl + (rl - xl) * m);
            if (numCh > 1) block.setSample (1, i, xr + (rr - xr) * m);
        }
        lastMix = mix;
    }
};

//==============================================================================
// ABYSS: an 8-line feedback delay network. Room, Hall, Plate or Cavern; decays
// from a fraction of a second to over a minute; pre-delay, freeze, shimmer
// (an octave up, fed back into the tail), modulation, and low/high cut.
struct AbyssEngine
{
    static constexpr int N = 8;
    double sr = 44100.0;
    std::array<std::vector<float>, N> lines;
    std::array<int, N> pos {}, lens {};
    std::array<float, N> damp {};
    std::array<float, N> gNow {}, gTarget {};
    std::array<float, N> lenNow {};               // line lengths glide when Space changes (no jumps in the tail)    // feedback per line, eased so Freeze never jumps
    float dampNow = 0.5f;
    bool easePrimed = false;
    std::array<std::array<Allpass, 4>, 2> inDiff;
    std::vector<float> pre[2];
    int prePos = 0;
    std::vector<float> shimBuf;
    int shimPos = 0;
    float shimPh = 0.0f, shimOut = 0.0f;
    Biquad lowCut, highCut;
    double modPh = 0.0;
    float lastMix = 0.0f, inGain = 1.0f;
    int spaceShown = -1;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (auto& l : lines) l.assign ((size_t) (sr * 0.35) + 16, 0.0f);
        for (auto& p : pre) p.assign ((size_t) (sr * 0.55) + 4, 0.0f);
        shimBuf.assign ((size_t) (sr * 0.2), 0.0f);
        const float ms[] = { 4.7f, 3.6f, 12.7f, 9.3f };
        for (int ch = 0; ch < 2; ++ch)
            for (int k = 0; k < 4; ++k)
                inDiff[(size_t) ch][(size_t) k].prepare ((int) (ms[k] * (ch ? 1.11f : 1.0f) * 0.001 * sr));
        reset();
    }

    void reset()
    {
        for (auto& l : lines) std::fill (l.begin(), l.end(), 0.0f);
        for (auto& p : pre) std::fill (p.begin(), p.end(), 0.0f);
        std::fill (shimBuf.begin(), shimBuf.end(), 0.0f);
        for (auto& ch : inDiff) for (auto& a : ch) a.reset();
        pos.fill (0); damp.fill (0.0f);
        prePos = shimPos = 0; shimPh = shimOut = 0.0f;
        lowCut.reset(); highCut.reset();
        easePrimed = false;
        lenNow.fill (0.0f);
        modPh = 0.0; lastMix = 0.0f; inGain = 1.0f; spaceShown = -1;
    }

    void process (juce::dsp::AudioBlock<float>& block, const Controls& c, const Context&)
    {
        // Space: delay scale, input diffusion, brightness
        struct Space { float scale, diffusion, bright; };
        static const Space spaces[] = { { 0.32f, 0.55f, 1.0f }, { 1.0f, 0.65f, 0.9f }, { 0.55f, 0.75f, 1.2f }, { 1.75f, 0.7f, 0.6f } };
        const int space = choiceIndex (c[4], 4);
        const auto& sp = spaces[space];
        static const float baseMs[N] = { 29.7f, 37.1f, 41.1f, 43.7f, 53.3f, 61.7f, 67.9f, 73.1f };
        for (int k = 0; k < N; ++k)
            lens[(size_t) k] = juce::jmin ((int) lines[(size_t) k].size() - 8, (int) (baseMs[k] * sp.scale * 0.001 * sr * 1.6));

        const bool freeze = on (c[6]);
        const float t60 = mapLog (c[0], 0.3f, 60.0f);
        const float dampHz = mapLog (1.0f - c[1], 900.0f, 18000.0f) * sp.bright;
        const float dampTarget = freeze ? 1.0f : 1.0f - std::exp (-twoPi * juce::jmin (dampHz, (float) sr * 0.45f) / (float) sr);
        const float shimmer = c[2];
        const float mix = c[3];
        const int preSamples = juce::jlimit (0, (int) pre[0].size() - 2, (int) (c[5] * 0.5f * (float) sr));
        const float modDepth = c[7] * 0.0025f * (float) sr;
        lowCut.highpass (sr, mapLog (c[8], 20.0f, 1200.0f));
        highCut.lowpass (sr, mapLog (c[9], 1500.0f, 20000.0f));

        for (int k = 0; k < N; ++k)
            gTarget[(size_t) k] = freeze ? 1.0f : std::pow (10.0f, -3.0f * (float) lens[(size_t) k] / (t60 * (float) sr));
        const float ease = onePole (sr, 0.04f);   // Freeze and decay changes ease in over ~40 ms
        if (! easePrimed) { gNow = gTarget; dampNow = dampTarget; easePrimed = true; }

        const int numCh = juce::jmin (2, (int) block.getNumChannels());
        const int n = (int) block.getNumSamples();
        const int shimLen = (int) shimBuf.size();
        const float shimWin = (float) shimLen * 0.5f;

        for (int i = 0; i < n; ++i)
        {
            const float xl = block.getSample (0, i);
            const float xr = numCh > 1 ? block.getSample (1, i) : xl;

            // Freeze: stop feeding new sound in, keep what's there forever
            inGain += ((freeze ? 0.0f : 1.0f) - inGain) * 0.002f;

            // Pre-delay
            pre[0][(size_t) prePos] = xl; pre[1][(size_t) prePos] = xr;
            int rp = prePos - preSamples; if (rp < 0) rp += (int) pre[0].size();
            float il = pre[0][(size_t) rp] * inGain, ir = pre[1][(size_t) rp] * inGain;
            prePos = (prePos + 1) % (int) pre[0].size();

            // Shimmer: feed an octave-up copy of the tail back in
            il += shimOut * shimmer * 0.6f;
            ir += shimOut * shimmer * 0.6f;

            for (auto& a : inDiff[0]) il = a.process (il, sp.diffusion);
            for (auto& a : inDiff[1]) ir = a.process (ir, sp.diffusion);

            for (int k = 0; k < N; ++k) gNow[(size_t) k] += (gTarget[(size_t) k] - gNow[(size_t) k]) * ease;
            dampNow += (dampTarget - dampNow) * ease;
            // Read lines (gently modulated) and damp
            modPh += 0.37 / sr; modPh -= std::floor (modPh);
            std::array<float, N> y {};
            for (int k = 0; k < N; ++k)
            {
                auto& line = lines[(size_t) k];
                if (lenNow[(size_t) k] <= 0.0f) lenNow[(size_t) k] = (float) lens[(size_t) k];
                lenNow[(size_t) k] += juce::jlimit (-0.25f, 0.25f, ((float) lens[(size_t) k] - lenNow[(size_t) k]) * 0.001f);
                const float L = lenNow[(size_t) k];
                const float m = modDepth * std::sin ((float) (modPh + k * 0.125) * twoPi);
                y[(size_t) k] = hermite (line.data(), (int) line.size(), (float) pos[(size_t) k] - L - m);
                damp[(size_t) k] += (y[(size_t) k] - damp[(size_t) k]) * dampNow;
                y[(size_t) k] = damp[(size_t) k];
            }

            // Hadamard mix (orthonormal: energy-preserving, so Freeze holds steady)
            std::array<float, N> h = y;
            for (int step = 1; step < N; step <<= 1)
                for (int a = 0; a < N; a += step << 1)
                    for (int b = a; b < a + step; ++b)
                    {
                        const float u = h[(size_t) b], v = h[(size_t) (b + step)];
                        h[(size_t) b] = u + v; h[(size_t) (b + step)] = u - v;
                    }
            const float norm = 1.0f / std::sqrt ((float) N);

            for (int k = 0; k < N; ++k)
            {
                auto& line = lines[(size_t) k];
                const float in = (k % 2 == 0 ? il : ir) * 0.5f;
                float v = h[(size_t) k] * norm * gNow[(size_t) k] + in;
                if (std::abs (v) > 1.5f) v = std::copysign (1.5f, v);   // never let the tank blow up
                line[(size_t) pos[(size_t) k]] = v;
                pos[(size_t) k] = (pos[(size_t) k] + 1) % (int) line.size();
            }

            float wl = (y[0] + y[2] + y[4] + y[6]) * 0.5f;
            float wr = (y[1] + y[3] + y[5] + y[7]) * 0.5f;

            // Octave-up pitch shifter on the tail (two crossfaded taps reading twice as fast)
            shimBuf[(size_t) shimPos] = 0.5f * (wl + wr);
            shimPh += 1.0f; if (shimPh >= shimWin) shimPh -= shimWin;
            const float ph2 = std::fmod (shimPh + shimWin * 0.5f, shimWin);
            const float w1 = std::pow (std::sin (juce::MathConstants<float>::pi * shimPh / shimWin), 2.0f);
            // Read offset shrinks by one sample per sample: the read head moves at twice speed = octave up
            const float r1 = hermite (shimBuf.data(), shimLen, (float) shimPos - (shimWin - shimPh));
            const float r2 = hermite (shimBuf.data(), shimLen, (float) shimPos - (shimWin - ph2));
            shimOut = shimmer > 0.001f ? (w1 * r1 + (1.0f - w1) * r2) : 0.0f;
            shimPos = (shimPos + 1) % shimLen;

            wl = highCut.process (lowCut.process (wl, 0), 0);
            wr = highCut.process (lowCut.process (wr, 1), 1);

            const float m = lastMix + (mix - lastMix) * ((float) (i + 1) / (float) n);
            block.setSample (0, i, xl + (wl - xl) * m);
            if (numCh > 1) block.setSample (1, i, xr + (wr - xr) * m);
        }
        lastMix = mix;
    }
};

//==============================================================================
// VEIL: filters. Low-pass, high-pass, band-pass, notch, vowel and comb; 12 or
// 24 dB; drive; a second filter (dual) in series or parallel; resonance that can
// self-oscillate, kept bounded inside the filter.
struct VeilEngine
{
    double sr = 44100.0;
    struct SVF
    {
        float ic1[2] {}, ic2[2] {};
        void reset() { ic1[0] = ic1[1] = ic2[0] = ic2[1] = 0.0f; }
        // Returns low, band, high via references. Saturating states keep self-oscillation bounded.
        inline void tick (float x, int ch, float g, float k, float& lp, float& bp, float& hp)
        {
            const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
            const float v3 = x - ic2[ch];
            const float v1 = a1 * ic1[ch] + a2 * v3;
            const float v2 = ic2[ch] + a2 * ic1[ch] + a3 * v3;
            ic1[ch] = 2.0f * std::tanh (0.5f * (2.0f * v1 - ic1[ch]));
            ic2[ch] = 2.0f * v2 - ic2[ch];
            lp = v2; bp = v1; hp = x - k * v1 - v2;
        }
    };
    std::array<SVF, 4> svf;                       // [stage] for filter A (0,1) and B (2,3)
    std::array<Biquad, 6> formant;                // vowel: 3 formants for A and B
    std::vector<float> comb[2];
    int combPos = 0;
    float combLp[2] {}, lastMix = 0.0f, vowelMakeup = 1.4f;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (auto& cb : comb) cb.assign ((size_t) (sr / 20.0) + 8, 0.0f);
        reset();
    }

    void reset()
    {
        for (auto& f : svf) f.reset();
        for (auto& f : formant) f.reset();
        for (auto& cb : comb) std::fill (cb.begin(), cb.end(), 0.0f);
        combPos = 0; combLp[0] = combLp[1] = 0.0f; lastMix = 0.0f;
    }

    // Vowel formants (Hz): a, e, i, o, u
    static void vowelAt (float morph, float& f1, float& f2, float& f3)
    {
        static const float F[5][3] = { { 800, 1150, 2900 }, { 400, 1700, 2600 }, { 300, 2200, 3000 }, { 450, 800, 2830 }, { 325, 700, 2530 } };
        const float p = juce::jlimit (0.0f, 3.999f, morph * 4.0f);
        const int a = (int) p; const float t = p - (float) a;
        f1 = F[a][0] + (F[a + 1][0] - F[a][0]) * t;
        f2 = F[a][1] + (F[a + 1][1] - F[a][1]) * t;
        f3 = F[a][2] + (F[a + 1][2] - F[a][2]) * t;
    }

    float runFilter (int which, int type, bool steep, float cutoff, float bite, float x, int ch)
    {
        if (type == 4)   // Vowel
        {
            float y = 0.0f;
            const float gains[] = { 1.0f, 0.7f, 0.4f };
            for (int k = 0; k < 3; ++k) y += formant[(size_t) (which * 3 + k)].process (x, ch) * gains[k];
            return y * vowelMakeup;
        }
        const float g = std::tan (juce::MathConstants<float>::pi * juce::jlimit (20.0f, (float) sr * 0.45f, cutoff) / (float) sr);
        const float k = juce::jmax (0.02f, 2.0f - 2.0f * bite);   // near 0 = self-oscillation
        float lp, bp, hp;
        auto pick = [type] (float l, float b, float h, float) { return type == 0 ? l : type == 1 ? h : type == 2 ? b : l + h; };
        svf[(size_t) (which * 2)].tick (x, ch, g, k, lp, bp, hp);
        float y = pick (lp, bp, hp, x);
        if (steep)
        {
            svf[(size_t) (which * 2 + 1)].tick (y, ch, g, juce::jmax (k, 1.0f), lp, bp, hp);
            y = pick (lp, bp, hp, y);
        }
        return y;
    }

    void process (juce::dsp::AudioBlock<float>& block, const Controls& c, const Context&)
    {
        const int type = choiceIndex (c[4], 6);           // LP HP BP Notch Vowel Comb
        const bool steep = choiceIndex (c[5], 2) == 1;
        const bool dual = on (c[6]);
        const bool parallel = choiceIndex (c[8], 2) == 1;
        const float cutoff = map::veilCutoffHz (c[0]);
        const float cutoffB = juce::jlimit (20.0f, (float) sr * 0.45f, cutoff * std::pow (2.0f, c[7] * 4.0f - 2.0f));
        const float bite = c[1];
        const float driveDb = c[2] * 24.0f;
        const float drive = juce::Decibels::decibelsToGain (driveDb);
        const float mix = c[3];

        if (type == 4)
        {
            float f1, f2, f3;
            vowelAt (c[0], f1, f2, f3);
            const float q = 2.0f + bite * 14.0f;
            vowelMakeup = 1.0f + q * 0.4f;   // narrow formants pass less energy; compensate
            formant[0].bandpass (sr, f1, q); formant[1].bandpass (sr, f2, q); formant[2].bandpass (sr, f3, q);
            vowelAt (c[7], f1, f2, f3);
            formant[3].bandpass (sr, f1, q); formant[4].bandpass (sr, f2, q); formant[5].bandpass (sr, f3, q);
        }

        const int numCh = juce::jmin (2, (int) block.getNumChannels());
        const int n = (int) block.getNumSamples();
        const int combLen = (int) comb[0].size();
        const float combDelay = juce::jlimit (2.0f, (float) combLen - 4.0f, (float) sr / juce::jmax (20.0f, cutoff));
        const float combFb = bite * 0.97f;

        for (int i = 0; i < n; ++i)
        {
            const float m = lastMix + (mix - lastMix) * ((float) (i + 1) / (float) n);
            for (int ch = 0; ch < numCh; ++ch)
            {
                const float x = block.getSample (ch, i);
                const float in = c[2] > 0.001f ? std::tanh (x * drive) / std::sqrt (drive) : x;   // drive: up to +12 dB, rounded off
                float y;

                if (type == 5)   // Comb: tuned metallic resonance
                {
                    auto& cb = comb[ch];
                    const float d = hermite (cb.data(), combLen, (float) combPos - combDelay);
                    combLp[ch] += (d - combLp[ch]) * 0.6f;
                    cb[(size_t) combPos] = std::tanh (in + combLp[ch] * combFb);
                    y = d;
                }
                else
                {
                    y = runFilter (0, type, steep, cutoff, bite, in, ch);
                    if (dual)
                    {
                        const float yb = runFilter (1, type, steep, cutoffB, bite, parallel ? in : y, ch);
                        y = parallel ? 0.5f * (y + yb) : yb;
                    }
                }
                block.setSample (ch, i, x + (y - x) * m);
            }
            if (type == 5) combPos = (combPos + 1) % combLen;
        }
        lastMix = mix;
    }
};

//==============================================================================
// TIDE: movement. Tremolo that morphs into auto-pan; shapes; tempo sync;
// harmonic mode (lows and highs pulse in opposition); stereo offset; audio-rate
// speeds; and a 16-step gate.
struct TideEngine
{
    double sr = 44100.0;
    double ph = 0.0;
    float randNow = 0.0f, gateEnv[2] { 1.0f, 1.0f };
    float lfoSmooth[2] {};
    bool lfoPrimed = false;
    Rng rng;
    Biquad xoLow, xoHigh;

    void prepare (double sampleRate) { sr = sampleRate; reset(); }
    void reset() { ph = 0.0; randNow = 0.0f; gateEnv[0] = gateEnv[1] = 1.0f; lfoSmooth[0] = lfoSmooth[1] = 0.0f; lfoPrimed = false; xoLow.reset(); xoHigh.reset(); }

    float shapeAt (int shape, double p, bool wrapped)
    {
        const float x = (float) (p - std::floor (p));
        if (wrapped) randNow = rng.nextBi();
        switch (shape)
        {
            case 0:  return std::sin (x * twoPi);
            case 1:  return 1.0f - 4.0f * std::abs (x - 0.5f);
            case 2:  return x < 0.5f ? 1.0f : -1.0f;
            default: return randNow;
        }
    }

    void process (juce::dsp::AudioBlock<float>& block, const Controls& c, const Context& ctx, double ppq, bool playing)
    {
        const int numCh = juce::jmin (2, (int) block.getNumChannels());
        const int n = (int) block.getNumSamples();
        const float depth = c[1], pan = c[2];
        const int shape = choiceIndex (c[3], 4);
        const bool sync = on (c[4]), harmonic = on (c[6]);
        const float offset = c[7] * 0.5f;                     // up to half a cycle between left and right
        const bool gateMode = choiceIndex (c[8], 2) == 1;
        const float smoothS = 0.001f + c[9] * 0.05f;
        const int pattern = juce::roundToInt (c[10] * 65535.0f);

        const double beats = divisions()[(size_t) choiceIndex (c[5], numDivisions)].beats;
        const double rate = sync ? (ctx.bpm / 60.0) / beats : (double) map::tideRateHz (c[0]);

        if (harmonic) { xoLow.lowpass (ctx.sr, 800.0f); xoHigh.highpass (ctx.sr, 800.0f); }
        const float gateCoef = onePole (sr, smoothS);
        // Square and Random change level in a single step, which clicks. Round the edges
        // a touch: about 1.5 ms, less at fast rates so the shape keeps its bite.
        const bool hardEdges = shape == 2 || shape == 3;
        const float edgeCoef = onePole (sr, (float) juce::jmin (0.0015, 0.06 / juce::jmax (0.01, rate)));

        for (int i = 0; i < n; ++i)
        {
            double p;
            bool wrapped = false;
            if (gateMode || sync)
            {
                // Lock to the song when it's playing
                const double stepBeats = gateMode ? beats : beats;
                if (playing)
                {
                    const double q = ppq + (double) i / sr * (ctx.bpm / 60.0);
                    p = q / stepBeats;
                }
                else { ph += rate / sr; p = ph; }
            }
            else { ph += rate / sr; p = ph; }
            const double prevFrac = ph - std::floor (ph);
            (void) prevFrac;
            wrapped = (p - std::floor (p)) < (rate / sr) * 1.01;

            if (gateMode)
            {
                const int step = ((int) std::floor (p)) & 15;
                const float target = ((pattern >> step) & 1) ? 1.0f : 1.0f - depth;
                for (int ch = 0; ch < numCh; ++ch)
                {
                    gateEnv[ch] += (target - gateEnv[ch]) * gateCoef;
                    block.setSample (ch, i, block.getSample (ch, i) * gateEnv[ch]);
                }
                continue;
            }

            float lfoL = shapeAt (shape, p, wrapped);
            float lfoR = offset > 0.001f ? shapeAt (shape == 3 ? 0 : shape, p + offset, false) : lfoL;
            if (! lfoPrimed) { lfoSmooth[0] = lfoL; lfoSmooth[1] = lfoR; lfoPrimed = true; }
            if (hardEdges)
            {
                lfoSmooth[0] += (lfoL - lfoSmooth[0]) * edgeCoef; lfoSmooth[1] += (lfoR - lfoSmooth[1]) * edgeCoef;
                lfoL = lfoSmooth[0]; lfoR = lfoSmooth[1];
            }
            else { lfoSmooth[0] = lfoL; lfoSmooth[1] = lfoR; }

            for (int ch = 0; ch < numCh; ++ch)
            {
                const float lfo = ch == 0 ? lfoL : lfoR;
                const float x = block.getSample (ch, i);
                if (harmonic)
                {
                    // Lows and highs swell in opposite directions
                    const float lo = xoLow.process (x, ch), hi = xoHigh.process (x, ch);
                    const float gl = 1.0f - depth * (0.5f - 0.5f * lfo), gh = 1.0f - depth * (0.5f + 0.5f * lfo);
                    block.setSample (ch, i, lo * gl + hi * gh);
                    continue;
                }
                const float trem = 1.0f - depth * (0.5f - 0.5f * lfo);
                const float pp = lfo * depth;
                const float pg = ch == 0 ? 1.0f - juce::jmax (0.0f, pp) : 1.0f - juce::jmax (0.0f, -pp);
                block.setSample (ch, i, x * (trem + (pg - trem) * pan));
            }
        }
        ph -= std::floor (ph);
    }
};
} // namespace loadout::engine
