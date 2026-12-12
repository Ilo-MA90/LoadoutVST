#pragma once
#include "Engines2.h"

// The third set of effect stones: Frost, Transform, Growth, Recall, Lens, Teleport.
namespace loadout::engine
{
//==============================================================================
// FROST: spectral freeze, blur and smear (phase vocoder, 75% overlap)
struct FrostEngine
{
    double sr = 44100.0;
    int order = 11, N = 2048, H = 512;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> window, frame, newMag, newFreq;
    struct Chan
    {
        std::vector<float> in, out;
        std::vector<float> mag, blurMag, frozenMag, lastPhase, synthPhase, freq, frozenFreq;
        int pos = 0;
    };
    Chan ch[2];
    int hopCount = 0;
    bool wasFrozen = false;
    float freezeMix = 0.0f;
    Rng rng;
    MixRamp mix;

    void prepare (double s)
    {
        sr = s;
        order = s <= 50000.0 ? 11 : s <= 100000.0 ? 12 : 13;   // about the same time resolution at any rate
        N = 1 << order; H = N / 4;
        fft = std::make_unique<juce::dsp::FFT> (order);
        window.resize ((size_t) N);
        for (int i = 0; i < N; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos (twoPi * (float) i / (float) N);
        frame.assign ((size_t) N * 2, 0.0f);
        const size_t bins = (size_t) N / 2 + 1;
        newMag.assign (bins, 0.0f); newFreq.assign (bins, 0.0f);
        for (auto& c : ch)
        {
            c.in.assign ((size_t) N, 0.0f); c.out.assign ((size_t) N, 0.0f);
            for (auto* v : { &c.mag, &c.blurMag, &c.frozenMag, &c.lastPhase, &c.synthPhase, &c.freq, &c.frozenFreq }) v->assign (bins, 0.0f);
        }
        reset();
    }
    void reset()
    {
        for (auto& c : ch)
        {
            std::fill (c.in.begin(), c.in.end(), 0.0f); std::fill (c.out.begin(), c.out.end(), 0.0f);
            for (auto* v : { &c.mag, &c.blurMag, &c.frozenMag, &c.lastPhase, &c.synthPhase, &c.freq, &c.frozenFreq }) std::fill (v->begin(), v->end(), 0.0f);
            c.pos = 0;
        }
        hopCount = 0; wasFrozen = false; freezeMix = 0.0f; mix.last = 0.0f;
    }

    void spectralFrame (int c, const Controls& k)
    {
        auto& C = ch[c];
        const float blurT = k[0] < 0.01f ? 0.0f : mapLog (k[0], 0.05f, 6.0f);
        const float smear = k[2];
        const float shift = std::pow (2.0f, (float) juce::roundToInt (k[4] * 24.0f - 12.0f) / 12.0f);
        const float tiltDbOct = (k[5] - 0.5f) * 12.0f;
        const float sparse = k[6];
        const float width = k[7];
        const bool freeze = k[1] >= 0.5f;
        const int bins = N / 2 + 1;
        const float expected = twoPi * (float) H / (float) N;   // phase advance per hop, per bin index

        // Analysis
        for (int i = 0; i < N; ++i) frame[(size_t) i] = C.in[(size_t) ((C.pos + i) % N)] * window[(size_t) i];
        std::fill (frame.begin() + N, frame.end(), 0.0f);
        fft->performRealOnlyForwardTransform (frame.data(), true);

        float peak = 0.0f;
        for (int b = 0; b < bins; ++b)
        {
            const float re = frame[(size_t) (2 * b)], im = frame[(size_t) (2 * b + 1)];
            const float m = std::sqrt (re * re + im * im), ph = std::atan2 (im, re);
            float d = ph - C.lastPhase[(size_t) b] - expected * (float) b;
            d -= twoPi * std::round (d / twoPi);
            C.lastPhase[(size_t) b] = ph;
            C.freq[(size_t) b] = expected * (float) b + d;              // true phase advance per hop
            C.mag[(size_t) b] = m;
            const float a = blurT > 0.0f ? std::exp (-(float) H / (blurT * (float) sr)) : 0.0f;
            C.blurMag[(size_t) b] = C.blurMag[(size_t) b] * a + m * (1.0f - a);
            peak = juce::jmax (peak, C.blurMag[(size_t) b]);
        }
        if (freeze && ! wasFrozen)
            for (int b = 0; b < bins; ++b) { C.frozenMag[(size_t) b] = C.blurMag[(size_t) b]; C.frozenFreq[(size_t) b] = C.freq[(size_t) b]; }

        const bool plain = ! freeze && freezeMix <= 0.0f && smear < 0.001f && std::abs (shift - 1.0f) < 1e-4f;
        const float thr = sparse > 0.001f ? peak * std::pow (10.0f, -60.0f * (1.0f - sparse) / 20.0f) : 0.0f;
        const float pivot = (float) N * 600.0f / (float) sr;

        // Synthesis: build the new spectrum in frame[]
        std::fill (newMag.begin(), newMag.end(), 0.0f);
        std::fill (newFreq.begin(), newFreq.end(), 0.0f);
        for (int b = 0; b < bins; ++b)
        {
            float m = C.blurMag[(size_t) b] * (1.0f - freezeMix) + C.frozenMag[(size_t) b] * freezeMix;
            float f = C.freq[(size_t) b] * (1.0f - freezeMix) + C.frozenFreq[(size_t) b] * freezeMix;
            if (m < thr) m *= juce::jlimit (0.0f, 1.0f, (m / juce::jmax (thr, 1e-12f)) * (m / juce::jmax (thr, 1e-12f)));
            if (std::abs (tiltDbOct) > 0.01f && b > 0)
                m *= std::pow (10.0f, tiltDbOct * std::log2 ((float) b / pivot) / 20.0f);
            const int t = juce::roundToInt ((float) b * shift);
            if (t >= 0 && t < bins) { newMag[(size_t) t] += m; newFreq[(size_t) t] = f * shift; }
        }
        for (int b = 0; b < bins; ++b)
        {
            float ph;
            if (plain) ph = C.lastPhase[(size_t) b];
            else
            {
                C.synthPhase[(size_t) b] += newFreq[(size_t) b];
                if (smear > 0.0f) C.synthPhase[(size_t) b] += smear * 3.14159f * rng.nextBi() * (c == 1 ? (0.5f + width) : 1.0f);
                C.synthPhase[(size_t) b] -= twoPi * std::floor (C.synthPhase[(size_t) b] / twoPi);
                ph = C.synthPhase[(size_t) b];
            }
            if (plain) C.synthPhase[(size_t) b] = ph;
            frame[(size_t) (2 * b)] = newMag[(size_t) b] * std::cos (ph);
            frame[(size_t) (2 * b + 1)] = newMag[(size_t) b] * std::sin (ph);
        }
        fft->performRealOnlyInverseTransform (frame.data());
        const float norm = 1.0f / 1.5f;   // Hann analysis x Hann synthesis at 75% overlap sums to 1.5
        for (int i = 0; i < N; ++i)
            C.out[(size_t) ((C.pos + i) % N)] += frame[(size_t) i] * window[(size_t) i] * norm;
    }

    void process (juce::dsp::AudioBlock<float>& block, const Controls& c, const Context&)
    {
        const int numCh = juce::jmin (2, (int) block.getNumChannels()), n = (int) block.getNumSamples();
        const bool freeze = c[1] >= 0.5f;
        const float fadeStep = (float) H / (mapLog (c[8], 0.02f, 3.0f) * (float) sr);
        for (int i = 0; i < n; ++i)
        {
            const float m = mix.at (c[3], i, n);
            for (int k = 0; k < numCh; ++k)
            {
                auto& C = ch[k];
                const float x = block.getSample (k, i);
                C.in[(size_t) C.pos] = x;
                const float y = C.out[(size_t) C.pos];
                C.out[(size_t) C.pos] = 0.0f;
                block.setSample (k, i, x + (y - x) * m);
            }
            for (int k = 0; k < numCh; ++k) ch[k].pos = (ch[k].pos + 1) % N;
            if (++hopCount >= H)
            {
                hopCount = 0;
                for (int k = 0; k < numCh; ++k) spectralFrame (k, c);
                wasFrozen = freeze;
                freezeMix = juce::jlimit (0.0f, 1.0f, freezeMix + (freeze ? fadeStep : -fadeStep));
            }
        }
        mix.last = c[3];
    }
};

//==============================================================================
// TRANSFORM: transient shaper. Compares fast and slow envelopes to find the
// start of each hit (attack) and the ring after it (sustain), then turns each up or down.
struct TransformEngine
{
    double sr = 44100.0;
    float fastA[2] {}, slowA[2] {}, fastR[2] {}, slowR[2] {}, gainDb[2] {};
    Biquad focus;
    MixRamp mix;

    void prepare (double s) { sr = s; reset(); }
    void reset() { for (int i = 0; i < 2; ++i) fastA[i] = slowA[i] = fastR[i] = slowR[i] = gainDb[i] = 0.0f; focus.reset(); mix.last = 0.0f; }

    void process (juce::dsp::AudioBlock<float>& block, const Controls& c, const Context&)
    {
        const int numCh = juce::jmin (2, (int) block.getNumChannels()), n = (int) block.getNumSamples();
        const float attack = (c[0] - 0.5f) * 2.0f, sustain = (c[1] - 0.5f) * 2.0f;
        const float window = mapLog (c[2], 0.005f, 0.08f);
        const bool link = c[6] >= 0.5f;
        const float out = juce::Decibels::decibelsToGain (c[5] * 24.0f - 12.0f);
        focus.highpass (sr, mapLog (c[4], 20.0f, 2000.0f));
        const float cFast = onePole (sr, 0.0005f), cSlowA = onePole (sr, window);
        const float cRelFast = onePole (sr, window * 0.6f), cRelSlow = onePole (sr, window * 8.0f);
        const float cGain = onePole (sr, 0.0005f);

        for (int i = 0; i < n; ++i)
        {
            float det[2];
            for (int k = 0; k < numCh; ++k) det[k] = std::abs (focus.process (block.getSample (k, i), k)) + 1e-9f;
            if (link && numCh == 2) det[0] = det[1] = juce::jmax (det[0], det[1]);
            const float m = mix.at (c[3], i, n);
            for (int k = 0; k < numCh; ++k)
            {
                const float d = det[k];
                // Attack: a fast and a slow follower that both rise; the gap is the hit
                fastA[k] += (d - fastA[k]) * (d > fastA[k] ? cFast : cRelFast);
                slowA[k] += (d - slowA[k]) * (d > slowA[k] ? cSlowA : cRelFast);
                // Sustain: two followers that fall at different speeds; the gap is the ring
                fastR[k] += (d - fastR[k]) * (d > fastR[k] ? cFast : cRelFast);
                slowR[k] += (d - slowR[k]) * (d > slowR[k] ? cFast : cRelSlow);
                const float hitDb = juce::jlimit (0.0f, 24.0f, juce::Decibels::gainToDecibels (fastA[k] / (slowA[k] + 1e-9f)));
                const float ringDb = juce::jlimit (0.0f, 24.0f, juce::Decibels::gainToDecibels (slowR[k] / (fastR[k] + 1e-9f)));
                const float target = juce::jlimit (-18.0f, 18.0f, attack * hitDb * 1.2f + sustain * ringDb * 1.2f);
                gainDb[k] += (target - gainDb[k]) * cGain;
                const float x = block.getSample (k, i);
                const float y = x * juce::Decibels::decibelsToGain (gainDb[k]) * out;
                block.setSample (k, i, x + (y - x) * m);
            }
        }
        mix.last = c[3];
    }
};

//==============================================================================
// GROWTH: octave divider. Tracks the low part of the sound, flips at each
// crossing, and uses that to fold it an octave or two down. Up adds an octave above.
struct GrowthEngine
{
    double sr = 44100.0;
    Biquad track, track2, subLp, subLp2, upHp, dc;
    float ff1 = 1.0f, ff2 = 1.0f, ffSmooth1 = 1.0f, ffSmooth2 = 1.0f, last = 0.0f, env = 0.0f;
    bool armed = true;
    double growlPrev = 0.0, growlPrevF = 0.0;
    MixRamp mix;

    void prepare (double s) { sr = s; reset(); }
    void reset()
    {
        track.reset(); track2.reset(); subLp.reset(); subLp2.reset(); upHp.reset(); dc.reset();
        ff1 = ff2 = ffSmooth1 = ffSmooth2 = 1.0f; last = env = 0.0f; armed = true; growlPrev = growlPrevF = 0.0; mix.last = 0.0f;
    }

    void process (juce::dsp::AudioBlock<float>& block, const Controls& c, const Context&)
    {
        const int numCh = juce::jmin (2, (int) block.getNumChannels()), n = (int) block.getNumSamples();
        const float subLevel = c[0] * 1.4f, deepLevel = c[1] * 1.4f, growl = c[2], dry = c[5], up = c[7];
        const float gateLevel = c[8] * c[8] * 0.05f;
        const float focusHz = mapLog (c[6], 80.0f, 1000.0f);
        track.lowpass (sr, focusHz, 0.6f); track2.lowpass (sr, focusHz, 0.6f);
        const float toneHz = mapLog (c[4], 60.0f, 800.0f);
        subLp.lowpass (sr, toneHz, 0.7f); subLp2.lowpass (sr, toneHz, 0.7f);
        upHp.highpass (sr, 60.0f); dc.highpass (sr, 15.0f);
        const float envC = onePole (sr, 0.01f), envR = onePole (sr, 0.15f);
        const float flipSmooth = onePole (sr, 0.0004f);   // softens the square edges a touch
        const float drive = 1.0f + growl * 12.0f;

        for (int i = 0; i < n; ++i)
        {
            float mono = 0.0f;
            for (int k = 0; k < numCh; ++k) mono += block.getSample (k, i);
            mono /= (float) numCh;
            const float t = track2.process (track.process (mono, 0), 0);
            const float a = std::abs (t);
            env += (a - env) * (a > env ? envC : envR);

            // Zero crossings with hysteresis, and only when there is enough signal
            const float hyst = 0.08f * env + 1e-5f;
            if (env > gateLevel)
            {
                if (armed && t > hyst) { armed = false; ff1 = -ff1; if (ff1 > 0.0f) ff2 = -ff2; }
                else if (! armed && t < -hyst) armed = true;
            }
            ffSmooth1 += (ff1 - ffSmooth1) * flipSmooth;
            ffSmooth2 += (ff1 * ff2 - ffSmooth2) * flipSmooth;

            // Fold the tracked signal down: multiplying by the half-rate flip gives the octave below
            float sub = t * ffSmooth1 * subLevel + t * ffSmooth2 * deepLevel;
            if (growl > 0.0f)
            {
                // ADAA soft clip, then level-matched
                const double u = (double) (sub * drive);
                const double F = std::abs (u) + std::log1p (std::exp (-2.0 * std::abs (u))) - 0.69314718055994531;
                const double du = u - growlPrev;
                const double y = std::abs (du) > 1e-5 ? (F - growlPrevF) / du : std::tanh (0.5 * (u + growlPrev));
                growlPrev = u; growlPrevF = F;
                sub = sub * (1.0f - growl) + (float) y * growl * 0.6f;
            }
            sub = subLp2.process (subLp.process (sub, 0), 0);
            const float upper = up > 0.0f ? upHp.process (std::abs (t) - env * 0.6366f, 0) * up * 1.5f : 0.0f;
            const float wet = dc.process (sub + upper, 0);
            const float m = mix.at (c[3], i, n);
            for (int k = 0; k < numCh; ++k)
            {
                const float x = block.getSample (k, i);
                block.setSample (k, i, x * dry + wet * m);
            }
        }
        mix.last = c[3];
    }
};

//==============================================================================
// RECALL: an always-listening micro-looper. It keeps recording the last few
// seconds; Capture holds a loop. Speed, reverse, Stretch (speed without pitch),
// Clock (longer, grainier loops), Envelope (loops follow your playing), Chop,
// Overdub, Warble and Blur.
struct RecallEngine
{
    static constexpr float maxSeconds = 4.0f;
    double sr = 44100.0;
    juce::AudioBuffer<float> buf;
    int size = 0;
    double writePos = 0.0;          // in buffer samples (moves at the Clock rate)
    double loopStart = 0.0, play = 0.0, loopLen = 1.0;
    bool captured = false, lastCapture = false, chopPending = false;
    double chopTarget = 0.0;
    float declick = 1.0f;
    int chopTimer = 0;
    float inEnv = 0.0f, envRef = 0.0f;
    double clockAcc = 0.0;
    Biquad pre, post;
    double warblePh = 0.0;
    float drift = 0.0f, driftTarget = 0.0f;
    // stretch grains
    double grainPos[2] {}, grainStart[2] {};
    int grainAge[2] {}, grainLen = 2048;
    Allpass diff[4];
    Rng rng;
    MixRamp mix;
    float writeHold[2] {};
    float writeFade = 0.0f;

    void prepare (double s)
    {
        sr = s;
        size = (int) (s * (maxSeconds + 0.25f)) + 8;
        buf.setSize (2, size);
        grainLen = (int) (s * 0.06);
        const int lens[4] = { 142, 107, 379, 277 };
        for (int k = 0; k < 4; ++k) diff[k].prepare ((int) (lens[k] * s / 44100.0));
        reset();
    }
    void reset()
    {
        buf.clear(); writePos = 0.0; loopStart = 0.0; play = 0.0; loopLen = 1.0;
        captured = lastCapture = chopPending = false; declick = 1.0f; chopTimer = 0;
        inEnv = envRef = 0.0f; clockAcc = 0.0; pre.reset(); post.reset(); warblePh = 0.0; drift = driftTarget = 0.0f;
        grainPos[0] = grainPos[1] = grainStart[0] = grainStart[1] = 0.0; grainAge[0] = 0; grainAge[1] = grainLen / 2;
        for (auto& d : diff) d.reset();
        writeHold[0] = writeHold[1] = 0.0f;
        writeFade = 0.0f;
        mix.last = 0.0f;
    }

    float read (int ch, double pos) const
    {
        double p = std::fmod (pos, (double) size); if (p < 0.0) p += size;
        return hermite (buf.getReadPointer (ch), size, (float) p);
    }

    void process (juce::dsp::AudioBlock<float>& block, const Controls& c, const Context& ctx)
    {
        const int numCh = juce::jmin (2, (int) block.getNumChannels()), n = (int) block.getNumSamples();
        static const float speeds[6] = { -2.0f, -1.0f, -0.5f, 0.5f, 1.0f, 2.0f };
        static const double divBeats[6] = { 0.25, 0.5, 1.0, 2.0, 4.0, 8.0 };
        const float clock = mapLog (c[7], 0.125f, 1.0f);
        float seconds = c[4] >= 0.5f ? (float) (divBeats[choiceIndex (c[5], 6)] * 60.0 / ctx.bpm) : mapLog (c[0], 0.05f, maxSeconds);
        // The buffer holds maxSeconds at full Clock; lower Clock stretches the same memory over a longer time
        const double maxLen = (double) size - 16.0;
        const double wantLen = juce::jlimit (64.0, maxLen, (double) seconds * sr * clock);
        const float speed = speeds[choiceIndex (c[1], 6)];
        const bool capture = c[2] >= 0.5f;
        const bool stretch = c[6] >= 0.5f;
        const bool envMode = c[8] >= 0.5f;
        const float chop = c[9];
        const double fadeLen = juce::jmax (8.0, (double) mapLog (c[10], 0.002f, 0.2f) * sr * clock);
        const float overdub = c[11];
        const float warble = c[12];
        const float blur = c[13];
        pre.lowpass (sr, juce::jmin (20000.0f, 0.45f * (float) sr * clock), 0.7f);
        post.lowpass (sr, juce::jmin (20000.0f, 0.45f * (float) sr * clock), 0.7f);
        const float envA = onePole (sr, 0.005f), envR = onePole (sr, 0.25f);
        const int chopEvery = juce::jmax (64, (int) (wantLen / clock / 8.0));
        const float declickStep = 1.0f / (float) juce::jmax (16, (int) (sr * 0.003));

        // Capture: hold the most recent loop
        if (capture && ! lastCapture)
        {
            // Hold the latest loop, carrying on from exactly where playback is (no jump)
            const double current = loopStart + play;
            captured = true; loopLen = wantLen; loopStart = writePos - loopLen;
            play = std::fmod (current - loopStart, loopLen); if (play < 0.0) play += loopLen;
        }
        if (! capture && lastCapture) captured = false;
        lastCapture = capture;
        if (! captured) loopLen = wantLen;

        for (int i = 0; i < n; ++i)
        {
            float in[2];
            for (int k = 0; k < 2; ++k) in[k] = block.getSample (juce::jmin (k, numCh - 1), i);
            const float lvl = juce::jmax (std::abs (in[0]), std::abs (in[1]));
            inEnv += (lvl - inEnv) * (lvl > inEnv ? envA : envR);

            // Record (always listening), at the Clock rate
            clockAcc += clock;
            writeFade = juce::jmin (1.0f, writeFade + 1.0f / (0.01f * (float) sr));
            const float wfg = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * writeFade);
            float filtered[2] { pre.process (in[0], 0) * wfg, pre.process (in[1], 1) * wfg };
            while (clockAcc >= 1.0)
            {
                clockAcc -= 1.0;
                const int w = (int) std::fmod (writePos, (double) size);
                if (! captured)
                    for (int k = 0; k < 2; ++k) buf.setSample (k, w, filtered[k]);
                writePos += 1.0;
                if (writePos >= 1e12) writePos = std::fmod (writePos, (double) size);
            }

            // Playback position
            warblePh += 0.7 / sr;
            if (warblePh >= 1.0) { warblePh -= 1.0; driftTarget = rng.nextBi(); }
            drift += (driftTarget - drift) * 0.00005f;
            const float wob = 1.0f + warble * 0.02f * (std::sin ((float) (twoPi * warblePh)) + 0.5f * drift);
            const double step = (double) speed * clock * wob;

            // Chop: now and then jump to another slice (with a tiny fade so it doesn't click)
            if (chop > 0.0f && ++chopTimer >= chopEvery)
            {
                chopTimer = 0;
                if (rng.next01() < chop) { chopPending = true; chopTarget = std::floor (rng.next01() * 8.0) / 8.0 * loopLen; }
            }
            if (chopPending)
            {
                declick -= declickStep;
                if (declick <= 0.0f) { declick = 0.0f; play = chopTarget; chopPending = false; }
            }
            else declick = juce::jmin (1.0f, declick + declickStep);

            play += step;
            bool wrapped = false;
            if (play >= loopLen) { play -= loopLen; wrapped = true; }
            if (play < 0.0)      { play += loopLen; wrapped = true; }
            if (wrapped && ! captured) loopStart = writePos - loopLen;   // rolling: each pass plays the latest audio

            // Fades at the loop edges
            const float edge = (float) juce::jmin (1.0, juce::jmin (play, loopLen - play) / fadeLen);

            float wet[2];
            if (! stretch)
            {
                for (int k = 0; k < 2; ++k) wet[k] = read (k, loopStart + play);
            }
            else
            {
                // Speed without pitch: overlapping grains play at normal pitch from the moving position
                wet[0] = wet[1] = 0.0f;
                for (int g = 0; g < 2; ++g)
                {
                    if (grainAge[g] >= grainLen)
                    {
                        // New grain: start where its waveform best matches what the other grain is playing,
                        // so the two line up as they cross-fade (keeps the pitch steady)
                        grainAge[g] = 0; grainPos[g] = 0.0;
                        const double want = loopStart + play;
                        const double other = grainStart[1 - g] + grainPos[1 - g];
                        const int searchSpan = (int) (sr * 0.008), span = (int) (sr * 0.005);
                        const int stride = juce::jmax (2, (int) std::round (sr / 24000.0));
                        const double dir = speed < 0.0f ? -1.0 : 1.0;
                        double best = want, bestScore = -1e30;
                        for (int off = -searchSpan; off <= searchSpan; off += stride)
                        {
                            double xy = 0.0, yy = 1e-12;
                            for (int j = 0; j < span; j += stride)
                            {
                                const float a = read (0, other + dir * j * clock), b = read (0, want + off + dir * j * clock);
                                xy += a * b; yy += b * b;
                            }
                            const double score = xy / std::sqrt (yy);
                            if (score > bestScore) { bestScore = score; best = want + off; }
                        }
                        grainStart[g] = best;
                    }
                    const float w = 0.5f - 0.5f * std::cos (twoPi * (float) grainAge[g] / (float) grainLen);
                    for (int k = 0; k < 2; ++k) wet[k] += read (k, grainStart[g] + grainPos[g]) * w;
                    grainPos[g] += clock * (speed < 0.0f ? -1.0 : 1.0);
                    ++grainAge[g];
                }
            }

            // Overdub: add what you play now into the held loop
            if (captured && overdub > 0.0f)
            {
                const int w = (int) std::fmod (std::fmod (loopStart + play, (double) size) + size, (double) size);
                for (int k = 0; k < 2; ++k)
                    buf.setSample (k, w, buf.getSample (k, w) * (1.0f - overdub * 0.3f) + filtered[k] * overdub);
            }

            float g = edge * declick;
            if (envMode) g *= juce::jlimit (0.0f, 1.0f, inEnv * 6.0f);
            for (int k = 0; k < 2; ++k)
            {
                float y = post.process (wet[k] * g, k);
                if (blur > 0.0f)
                {
                    float d = y;
                    for (int a = k * 2; a < k * 2 + 2; ++a) d = diff[a].process (d, 0.6f);
                    y = y + (d - y) * blur;
                }
                wet[k] = y;
            }
            const float m = mix.at (c[3], i, n);
            for (int k = 0; k < numCh; ++k)
            {
                const float x = block.getSample (k, i);
                block.setSample (k, i, x + (wet[numCh == 1 ? 0 : k] - x) * m);
            }
        }
        mix.last = c[3];
    }
};

//==============================================================================
// LENS: tilt EQ (dark <-> bright around a pivot), air shelf, low shelf, and a
// gentle exciter that adds new upper harmonics (oversampled with the others).
struct LensEngine
{
    double sr = 44100.0;
    Biquad tiltLo, tiltHi, air, low, exHp, exHp2;
    double prevU[2] {}, prevF[2] {};
    MixRamp mix;

    void prepare (double s) { sr = s; reset(); }
    void reset() { tiltLo.reset(); tiltHi.reset(); air.reset(); low.reset(); exHp.reset(); exHp2.reset(); prevU[0] = prevU[1] = prevF[0] = prevF[1] = 0.0; mix.last = 0.0f; }

    void process (juce::dsp::AudioBlock<float>& block, const Controls& c, const Context&)
    {
        const int numCh = juce::jmin (2, (int) block.getNumChannels()), n = (int) block.getNumSamples();
        const float tilt = (c[0] - 0.5f) * 12.0f;
        const float pivot = mapLog (c[4], 200.0f, 4000.0f);
        tiltLo.lowShelf (sr, pivot, -tilt * 0.5f, 0.5f);
        tiltHi.highShelf (sr, pivot, tilt * 0.5f, 0.5f);
        air.highShelf (sr, juce::jmin (12000.0f, (float) sr * 0.4f), c[1] * 9.0f, 0.6f);
        low.lowShelf (sr, 120.0f, (c[5] - 0.5f) * 12.0f, 0.6f);
        const float exFreq = mapLog (c[6], 2000.0f, 10000.0f);
        exHp.highpass (sr, exFreq, 0.7f); exHp2.highpass (sr, exFreq, 0.7f);
        const float sparkle = c[2];
        const float out = juce::Decibels::decibelsToGain (c[7] * 24.0f - 12.0f);

        for (int i = 0; i < n; ++i)
        {
            const float m = mix.at (c[3], i, n);
            for (int k = 0; k < numCh; ++k)
            {
                const float x = block.getSample (k, i);
                float y = low.process (air.process (tiltHi.process (tiltLo.process (x, k), k), k), k);
                if (sparkle > 0.0f)
                {
                    // Exciter: drive only the top band, keep the new harmonics (ADAA tanh)
                    const float h = exHp.process (x, k);
                    const double u = (double) h * 6.0;
                    const double F = std::abs (u) + std::log1p (std::exp (-2.0 * std::abs (u))) - 0.69314718055994531;
                    const double du = u - prevU[k];
                    const double sat = std::abs (du) > 1e-5 ? (F - prevF[k]) / du : std::tanh (0.5 * (u + prevU[k]));
                    prevU[k] = u; prevF[k] = F;
                    const float harmonics = exHp2.process ((float) sat / 6.0f - h * 0.9f, k);
                    y += harmonics * sparkle * 4.0f;
                }
                y *= out;
                block.setSample (k, i, x + (y - x) * m);
            }
        }
        mix.last = c[3];
    }
};

//==============================================================================
// TELEPORT: a warped record. Wobble at the platter speed, slow drift, lag
// (the depth of the wobble's delay), crackle and pops, rumble, wear, and a
// brake that slows the record to a stop.
struct TeleportEngine
{
    double sr = 44100.0;
    juce::AudioBuffer<float> line;
    int len = 0, wpos = 0;
    double ph = 0.0;
    float drift = 0.0f, driftTarget = 0.0f, env = 0.0f;
    float lagSmooth = 0.0f, toneNow = -1.0f, writeFade = 0.0f;
    // brake
    double brakeRead = 0.0;
    float brakeSpeed = 1.0f, brakeMix = 0.0f;
    bool braking = false;
    // crackle
    float crackle[2] {}, crackleDecay = 0.0f, rumbleLp[2] {};
    Biquad toneLp, toneHp, wearLp;
    Rng rng;
    MixRamp mix;

    void prepare (double s)
    {
        sr = s;
        len = (int) (s * 3.2) + 8;
        line.setSize (2, len);
        reset();
    }
    void reset()
    {
        line.clear(); wpos = 0; ph = 0.0; drift = driftTarget = env = 0.0f; lagSmooth = 0.0f; toneNow = -1.0f; writeFade = 0.0f;
        brakeRead = 0.0; brakeSpeed = 1.0f; brakeMix = 0.0f; braking = false;
        crackle[0] = crackle[1] = 0.0f; crackleDecay = 0.0f; rumbleLp[0] = rumbleLp[1] = 0.0f;
        toneLp.reset(); toneHp.reset(); wearLp.reset(); mix.last = 0.0f;
    }

    void process (juce::dsp::AudioBlock<float>& block, const Controls& c, const Context&)
    {
        const int numCh = juce::jmin (2, (int) block.getNumChannels()), n = (int) block.getNumSamples();
        static const float rpmHz[3] = { 33.333f / 60.0f, 45.0f / 60.0f, 78.0f / 60.0f };
        const float rate = rpmHz[choiceIndex (c[4], 3)];
        const float warp = c[0];
        const float lagMs = mapLog (c[1], 1.0f, 25.0f);
        const float crack = c[2] * c[2];
        const float driftAmt = c[5];
        if (toneNow < 0.0f) toneNow = c[6];
        toneNow += (c[6] - toneNow) * (1.0f - std::exp (-(float) n / (0.04f * (float) sr)));
        const float tone = toneNow;
        const float wear = c[7];
        const float rumble = c[8] * c[8];
        const float width = c[9];
        const bool brake = c[10] >= 0.5f;
        const float brakeTime = mapLog (c[11], 0.2f, 3.0f);
        toneLp.lowpass (sr, juce::jmin (0.42f * (float) sr, mapLog (juce::jmin (1.0f, tone * 2.0f), 2500.0f, 20000.0f)), 0.6f);
        toneHp.highpass (sr, mapLog (juce::jmax (0.0f, tone * 2.0f - 1.0f), 10.0f, 400.0f), 0.6f);
        wearLp.lowpass (sr, mapLog (1.0f - wear, 4000.0f, 20000.0f), 0.7f);
        const float envA = onePole (sr, 0.01f), envR = onePole (sr, 0.3f);
        const float lagC = onePole (sr, 0.05f);
        const float brakeDecel = 1.0f / (brakeTime * (float) sr);

        if (brake && ! braking) { braking = true; brakeSpeed = 1.0f; brakeRead = (double) wpos - (double) lagMs * 0.001 * sr; }
        if (! brake && braking) braking = false;

        for (int i = 0; i < n; ++i)
        {
            float lvl = 0.0f;
            for (int k = 0; k < numCh; ++k) lvl = juce::jmax (lvl, std::abs (block.getSample (k, i)));
            env += (lvl - env) * (lvl > env ? envA : envR);
            const float playing = juce::jlimit (0.0f, 1.0f, env * 10.0f);

            writeFade = juce::jmin (1.0f, writeFade + 1.0f / (0.01f * (float) sr));
            const float wfg = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * writeFade);
            for (int k = 0; k < 2; ++k) line.setSample (k, wpos, block.getSample (juce::jmin (k, numCh - 1), i) * wfg);

            // The warp: a lopsided wobble once per turn of the platter, plus slow drift
            ph += rate / sr; if (ph >= 1.0) { ph -= 1.0; driftTarget = rng.nextBi(); }
            drift += (driftTarget - drift) * (float) (2.0 / sr);
            lagSmooth += (lagMs - lagSmooth) * lagC;
            const float base = lagSmooth * 0.001f * (float) sr;

            float y[2];
            for (int k = 0; k < 2; ++k)
            {
                const float p = (float) (twoPi * (ph + (k == 1 ? width * 0.25 : 0.0)));
                const float wob = std::sin (p) + 0.35f * std::sin (2.0f * p + 0.7f);
                const float mod = (warp * 0.85f * wob + driftAmt * 0.6f * drift) * 0.5f + 0.5f;   // 0..1
                const float d = 2.0f + base * (0.15f + 0.85f * juce::jlimit (0.0f, 1.0f, mod));
                y[k] = hermite (line.getReadPointer (k), len, (float) wpos - d);
            }

            // Brake: the record slows to a stop, then jumps back to live when released
            if (braking)
            {
                brakeSpeed = juce::jmax (0.0f, brakeSpeed - brakeDecel);
                brakeRead += brakeSpeed;
                const double back = (double) wpos - brakeRead;
                if (back > (double) len - 8.0) brakeRead = (double) wpos - (double) len + 8.0;
            }
            brakeMix += ((braking ? 1.0f : 0.0f) - brakeMix) * (braking ? 0.01f : 0.004f);
            if (brakeMix > 0.0001f)
                for (int k = 0; k < 2; ++k)
                {
                    double p = std::fmod (brakeRead, (double) len); if (p < 0.0) p += len;
                    const float b = hermite (line.getReadPointer (k), len, (float) p);
                    y[k] = y[k] + (b * juce::jmin (1.0f, brakeSpeed * 4.0f) - y[k]) * brakeMix;
                }

            // Surface noise, only while the record is playing something
            if (crack > 0.0f && rng.next01() < crack * 25.0f / (float) sr)
            {
                const float amp = (rng.next01() < 0.08f ? 0.25f : 0.05f) * (0.3f + rng.next01());
                crackle[0] += amp * (rng.next01() < 0.5f ? 1.0f : -1.0f);
                crackle[1] += amp * (rng.next01() < 0.5f ? 1.0f : -1.0f) * (0.6f + 0.4f * rng.next01());
            }
            const float rumbleNoise = rng.nextBi();
            for (int k = 0; k < 2; ++k)
            {
                rumbleLp[k] += (rumbleNoise - rumbleLp[k]) * (float) (twoPi * 25.0 / sr);
                float v = wearLp.process (y[k], k);
                if (wear > 0.0f) v += (std::tanh (v * (1.0f + wear * 2.0f)) / (1.0f + wear * 2.0f) - v) * wear;   // worn grooves round off the peaks
                v = toneHp.process (toneLp.process (v, k), k);
                v += (crackle[k] + rumbleLp[k] * rumble * 0.6f) * playing;
                crackle[k] *= 0.82f;
                y[k] = v;
            }
            if (++wpos >= len) { wpos = 0; brakeRead -= len; }

            const float m = mix.at (c[3], i, n);
            for (int k = 0; k < numCh; ++k)
            {
                const float x = block.getSample (k, i);
                block.setSample (k, i, x + (y[numCh == 1 ? 0 : k] - x) * m);
            }
        }
        mix.last = c[3];
    }
};
} // namespace loadout::engine
