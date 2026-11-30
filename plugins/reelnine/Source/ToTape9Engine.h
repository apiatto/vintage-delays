// Reel Nine DSP: a port of Airwindows ToTape9 and ToTape9Mono by Chris Johnson.
//
// Original code: https://github.com/airwindows/airwindows (plugins/MacSignedAU/ToTape9 and ToTape9Mono)
// Copyright (c) 2025 Airwindows. Released under the MIT license; the full notice is in
// plugins/reelnine/LICENSE-airwindows.txt and must stay with any copy of this file.
//
// The arithmetic is kept in the same order as the original, so that with the same random seeds the
// output matches it sample for sample (tools/compare.cpp checks this). Changes from the original:
//   * the per-channel state lives in one struct, so the stereo and mono plugins share the code;
//   * ToTape9Mono applied the input gain a second time before the saturation stage. That is off by
//     default here (Settings::monoDoubleInputGain restores it);
//   * latencySamples() reports the one-sample delay of the final clipper, which the original did
//     not report to the host.
// Kept as in the original, although it is probably not what was meant: the ClipOnly3 shift loops
// copy from the top down, so every slot of intermediate[] and slew[] ends up holding the newest
// value. The clipper therefore always delays by exactly one sample (not "one 44.1 kHz sample")
// and its slew and averaging see only the latest sample.
// No JUCE in here: only the C++ standard library.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>

namespace reelnine
{

// Parameter values exactly as the original plugin sees them: A..G and I are 0..1, H is 25..200 Hz.
struct Params
{
    double input = 0.5;         // A  Input
    double tilt = 0.5;          // B  Tilt (Dubly encode/decode balance)
    double shape = 0.5;         // C  Shape (Dubly crossover)
    double flutter = 0.5;       // D  Flutter depth
    double flutterSpeed = 0.5;  // E  FlutSpd
    double bias = 0.5;          // F  Bias (0.5 = neutral)
    double headBump = 0.5;      // G  HeadBmp
    double headFreq = 50.0;     // H  HeadFrq, Hz
    double output = 0.5;        // I  Output
};

namespace detail
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kPhi = 1.618033988749894848204586;

// Coefficients computed once per block, as in the original.
struct BlockCoeffs
{
    double overallscale = 1.0;
    int spacing = 1, slewsing = 2;
    double inputGain = 1.0, dublyAmount = 0.0, outlyAmount = 0.0, iirEncFreq = 0.0, iirDecFreq = 0.0;
    double flutDepth = 0.0, flutFrequency = 0.0;
    double bias = 0.0, underBias = 0.0;
    double threshold[9] {}; // threshold1..threshold9
    double headBumpDrive = 0.0, headBumpMix = 0.0;
    double hdbA[5] {}, hdbB[5] {}; // a0, a1, a2, b1, b2
    double outputGain = 1.0;
};

inline BlockCoeffs makeCoeffs (const Params& p, double sampleRate)
{
    BlockCoeffs c;
    double overallscale = 1.0;
    overallscale /= 44100.0;
    overallscale *= sampleRate;
    c.overallscale = overallscale;

    c.spacing = (int) std::floor (overallscale);
    if (c.spacing < 1) c.spacing = 1;
    if (c.spacing > 16) c.spacing = 16;
    c.slewsing = (int) std::floor (overallscale * 2.0);
    if (c.slewsing < 2) c.slewsing = 2;
    if (c.slewsing > 32) c.slewsing = 32;

    c.inputGain = std::pow (p.input * 2.0, 2.0);
    c.dublyAmount = p.tilt * 2.0;
    c.outlyAmount = (1.0 - p.tilt) * -2.0;
    if (c.outlyAmount < -1.0) c.outlyAmount = -1.0;
    c.iirEncFreq = (1.0 - p.shape) / overallscale;
    c.iirDecFreq = p.shape / overallscale;

    c.flutDepth = std::pow (p.flutter, 6) * overallscale * 50;
    if (c.flutDepth > 498.0) c.flutDepth = 498.0;
    c.flutFrequency = (0.02 * std::pow (p.flutterSpeed, 3)) / overallscale;
    c.bias = (p.bias * 2.0) - 1.0;
    c.underBias = (std::pow (c.bias, 4) * 0.25) / overallscale;
    double overBias = std::pow (1.0 - c.bias, 3) / overallscale;
    if (c.bias > 0.0) c.underBias = 0.0;
    if (c.bias < 0.0) overBias = 1.0 / overallscale;
    for (int i = 8; i >= 0; --i) // threshold9 first, each one golden-ratio wider
    {
        c.threshold[i] = overBias;
        overBias *= kPhi;
    }

    c.headBumpDrive = (p.headBump * 0.1) / overallscale;
    c.headBumpMix = p.headBump * 0.5;

    const double freqA = p.headFreq / sampleRate;
    const double freqB = freqA * 0.9375;
    const double reso = 0.618033988749894848204586;
    double K = std::tan (kPi * freqA);
    double norm = 1.0 / (1.0 + K / reso + K * K);
    c.hdbA[0] = K / reso * norm;
    c.hdbA[1] = 0.0;
    c.hdbA[2] = -c.hdbA[0];
    c.hdbA[3] = 2.0 * (K * K - 1.0) * norm;
    c.hdbA[4] = (1.0 - K / reso + K * K) * norm;
    K = std::tan (kPi * freqB);
    norm = 1.0 / (1.0 + K / reso + K * K);
    c.hdbB[0] = K / reso * norm;
    c.hdbB[1] = 0.0;
    c.hdbB[2] = -c.hdbB[0];
    c.hdbB[3] = 2.0 * (K * K - 1.0) * norm;
    c.hdbB[4] = (1.0 - K / reso + K * K) * norm;

    c.outputGain = p.output * 2.0;
    return c;
}

// Running average of the last N values, cascaded like the original avg32/16/8/4/2 stages.
inline double cascadeAverage (double x, int slewsing, int avgPos,
                              double* a32, double* a16, double* a8, double* a4, double* a2)
{
    if (slewsing > 31) { a32[avgPos] = x; x = 0.0; for (int i = 0; i < 32; i++) x += a32[i]; x /= 32.0; }
    if (slewsing > 15) { a16[avgPos % 16] = x; x = 0.0; for (int i = 0; i < 16; i++) x += a16[i]; x /= 16.0; }
    if (slewsing > 7)  { a8[avgPos % 8] = x;   x = 0.0; for (int i = 0; i < 8; i++)  x += a8[i];  x /= 8.0; }
    if (slewsing > 3)  { a4[avgPos % 4] = x;   x = 0.0; for (int i = 0; i < 4; i++)  x += a4[i];  x /= 4.0; }
    if (slewsing > 1)  { a2[avgPos % 2] = x;   x = 0.0; for (int i = 0; i < 2; i++)  x += a2[i];  x /= 2.0; }
    return x;
}

inline double dublyStage (double x, double& iir, double& avg, double& comp, double freq,
                          double highGain, double avgGain, double amount)
{
    iir = (iir * (1.0 - freq)) + (x * freq);
    double highPart = ((x - iir) * highGain);
    highPart += avg;
    avg = (x - iir) * avgGain;
    if (highPart > 1.0) highPart = 1.0;
    if (highPart < -1.0) highPart = -1.0;
    double dubly = std::fabs (highPart);
    if (dubly > 0.0)
    {
        const double adjust = std::log (1.0 + (255.0 * dubly)) / 2.40823996531;
        if (adjust > 0.0) dubly /= adjust;
        comp = (comp * (1.0 - freq)) + (dubly * freq);
        x += ((highPart * comp) * amount);
    }
    return x;
}

inline void xorshift (uint32_t& f) { f ^= f << 13; f ^= f >> 17; f ^= f << 5; }

// Everything one channel of the original keeps between samples.
struct Channel
{
    double iirEnc, iirDec, compEnc, compDec, avgEnc, avgDec;
    double d[1002];
    double sweep, nextmax;
    int gcount;
    double gslewPrev[9]; // prevSamp1..9 for this channel
    double hysteresis;
    double headBump;
    double hdbAs1, hdbAs2, hdbBs1, hdbBs2;
    double avg32[33], avg16[17], avg8[9], avg4[5], avg2[3];
    double post32[33], post16[17], post8[9], post4[5], post2[3];
    int avgPos;
    double lastDark;
    double lastSample;
    double intermediate[18];
    double slew[34];
    bool wasPosClip, wasNegClip;
    uint32_t fpd;

    // Meter taps for the editor (not part of the original).
    bool clipped;

    void reset (uint32_t seed)
    {
        iirEnc = iirDec = 0.0;
        compEnc = compDec = 1.0;
        avgEnc = avgDec = 0.0;
        std::fill (std::begin (d), std::end (d), 0.0);
        sweep = kPi;
        nextmax = 0.5;
        gcount = 0;
        std::fill (std::begin (gslewPrev), std::end (gslewPrev), 0.0);
        hysteresis = 0.0;
        headBump = 0.0;
        hdbAs1 = hdbAs2 = hdbBs1 = hdbBs2 = 0.0;
        for (auto* a : { avg32, post32 }) std::fill (a, a + 33, 0.0);
        for (auto* a : { avg16, post16 }) std::fill (a, a + 17, 0.0);
        for (auto* a : { avg8, post8 }) std::fill (a, a + 9, 0.0);
        for (auto* a : { avg4, post4 }) std::fill (a, a + 5, 0.0);
        for (auto* a : { avg2, post2 }) std::fill (a, a + 3, 0.0);
        avgPos = 0;
        lastDark = 0.0;
        lastSample = 0.0;
        wasPosClip = wasNegClip = false;
        std::fill (std::begin (intermediate), std::end (intermediate), 0.0);
        std::fill (std::begin (slew), std::end (slew), 0.0);
        fpd = seed < 16386 ? 16386 + seed : seed;
        clipped = false;
    }

    // One sample through the whole tape chain.
    // partner: the other channel of a stereo pair (its flutter phase steers this one), or nullptr for
    // the mono rule. doubleInputGain reproduces the ToTape9Mono gain bug.
    double process (double x, const BlockCoeffs& c, const Channel* partner, bool doubleInputGain)
    {
        const double overallscale = c.overallscale;
        if (std::fabs (x) < 1.18e-23) x = fpd * 1.18e-17;
        if (c.inputGain != 1.0) x *= c.inputGain;

        // Dubly encode
        x = dublyStage (x, iirEnc, avgEnc, compEnc, c.iirEncFreq, 2.848, 1.152, c.dublyAmount);

        // Flutter
        if (c.flutDepth > 0.0)
        {
            if (gcount < 0 || gcount > 999) gcount = 999;
            d[gcount] = x;
            int count = gcount;
            const double offset = c.flutDepth + (c.flutDepth * std::sin (sweep));
            sweep += nextmax * c.flutFrequency;
            if (sweep > (kPi * 2.0))
            {
                sweep -= kPi * 2.0;
                const double flutA = 0.24 + (fpd / (double) UINT32_MAX * 0.74);
                if (partner != nullptr)
                {
                    xorshift (fpd);
                    const double flutB = 0.24 + (fpd / (double) UINT32_MAX * 0.74);
                    const double target = std::sin (partner->sweep + partner->nextmax);
                    nextmax = (std::fabs (flutA - target) < std::fabs (flutB - target)) ? flutA : flutB;
                }
                else
                {
                    nextmax = flutA;
                }
            }
            count += (int) std::floor (offset);
            x = (d[count - ((count > 999) ? 1000 : 0)] * (1 - (offset - std::floor (offset))));
            x += (d[count + 1 - ((count + 1 > 999) ? 1000 : 0)] * (offset - std::floor (offset)));
            gcount--;
        }

        // Bias
        if (std::fabs (c.bias) > 0.001)
        {
            for (int s = 0; s < 9; ++s)
            {
                double& prev = gslewPrev[s];
                const double threshold = c.threshold[s];
                if (c.underBias > 0.0)
                {
                    const double stuck = std::fabs (x - (prev / 0.975)) / c.underBias;
                    if (stuck < 1.0) x = (x * stuck) + ((prev / 0.975) * (1.0 - stuck));
                }
                if ((x - prev) > threshold) x = prev + threshold;
                if (-(x - prev) > threshold) x = prev - threshold;
                prev = x * 0.975;
            }
        }

        // Tiny hysteresis
        const double applyHysteresis = (1.0 - std::fabs (x)) * (1.0 - std::fabs (x)) * 0.012;
        hysteresis = std::fmax (std::fmin (hysteresis + ((x * std::fabs (x))), 0.011449), -0.011449) * 0.999;
        x += (hysteresis * applyHysteresis);

        if (doubleInputGain) x *= c.inputGain;

        // TapeHack2: slew-dependent averaging around the saturator
        if (avgPos > 31) avgPos = 0;
        double dark = cascadeAverage (x, c.slewsing, avgPos, avg32, avg16, avg8, avg4, avg2);
        double avgSlew = std::fmin (std::fabs (lastDark - x) * 0.12 * overallscale, 1.0);
        avgSlew = 1.0 - (1.0 - avgSlew * 1.0 - avgSlew); // sic: equals 2 * avgSlew, kept as in the original
        x = (x * (1.0 - avgSlew)) + (dark * avgSlew);
        lastDark = dark;

        // TapeHack: truncated sine series
        x = std::fmax (std::fmin (x, 2.305929007734908), -2.305929007734908);
        const double addtwo = x * x;
        double empower = x * addtwo;
        x -= (empower / 6.0);
        empower *= addtwo;
        x += (empower / 69.0);
        empower *= addtwo;
        x -= (empower / 2530.08);
        empower *= addtwo;
        x += (empower / 224985.6);
        empower *= addtwo;
        x -= (empower / 9979200.0f);

        if (avgPos > 31) avgPos = 0;
        dark = cascadeAverage (x, c.slewsing, avgPos, post32, post16, post8, post4, post2);
        avgPos++;
        x = (x * (1.0 - avgSlew)) + (dark * avgSlew);

        // Head bump
        double headBumpSample = 0.0;
        if (c.headBumpMix > 0.0)
        {
            headBump += (x * c.headBumpDrive);
            headBump -= (headBump * headBump * headBump * (0.0618 / std::sqrt (overallscale)));
            const double biq = (headBump * c.hdbA[0]) + hdbAs1;
            hdbAs1 = (headBump * c.hdbA[1]) - (biq * c.hdbA[3]) + hdbAs2;
            hdbAs2 = (headBump * c.hdbA[2]) - (biq * c.hdbA[4]);
            headBumpSample = (biq * c.hdbB[0]) + hdbBs1;
            hdbBs1 = (biq * c.hdbB[1]) - (headBumpSample * c.hdbB[3]) + hdbBs2;
            hdbBs2 = (biq * c.hdbB[2]) - (headBumpSample * c.hdbB[4]);
        }
        x += (headBumpSample * c.headBumpMix);

        // Dubly decode
        x = dublyStage (x, iirDec, avgDec, compDec, c.iirDecFreq, 2.628, 1.372, c.outlyAmount);

        if (c.outputGain != 1.0) x *= c.outputGain;

        // ClipOnly3
        const int spacing = c.spacing;
        const double noise = 1.0 - ((double (fpd) / UINT32_MAX) * 0.076);
        if (wasPosClip == true)
        {
            if (x < lastSample) lastSample = (0.9085097 * noise) + (x * (1.0 - noise));
            else lastSample = 0.94;
        }
        wasPosClip = false;
        if (x > 0.9085097) { wasPosClip = true; x = (0.9085097 * noise) + (lastSample * (1.0 - noise)); }
        if (wasNegClip == true)
        {
            if (x > lastSample) lastSample = (-0.9085097 * noise) + (x * (1.0 - noise));
            else lastSample = -0.94;
        }
        wasNegClip = false;
        if (x < -0.9085097) { wasNegClip = true; x = (-0.9085097 * noise) + (lastSample * (1.0 - noise)); }
        slew[spacing * 2] = std::fabs (lastSample - x);
        for (int i = spacing * 2; i > 0; i--) slew[i - 1] = slew[i];
        intermediate[spacing] = x;
        x = lastSample;
        for (int i = spacing; i > 0; i--) intermediate[i - 1] = intermediate[i];
        lastSample = intermediate[0];
        if (wasPosClip || wasNegClip)
        {
            for (int i = spacing; i > 0; i--) lastSample += intermediate[i];
            lastSample /= spacing;
        }
        double finalSlew = 0.0;
        for (int i = spacing * 2; i >= 0; i--) if (finalSlew < slew[i]) finalSlew = slew[i];
        const double postclip = 0.94 / (1.0 + (finalSlew * 1.3986013));
        if (x > postclip) x = postclip;
        if (x < -postclip) x = -postclip;
        clipped = clipped || wasPosClip || wasNegClip;

        // 32 bit floating point dither
        int expon;
        std::frexp ((float) x, &expon);
        xorshift (fpd);
        x += ((double (fpd) - uint32_t (0x7fffffff)) * 5.5e-36l * std::pow (2, expon + 62));
        return x;
    }
};
} // namespace detail

// Latency of the final clipper, in samples: always one (see the note at the top).
inline int latencySamples (double /*sampleRate*/) { return 1; }

inline uint32_t randomSeed()
{
    static std::mt19937 gen { std::random_device {}() };
    return std::uniform_int_distribution<uint32_t> (16386, UINT32_MAX) (gen);
}

// ToTape9: stereo, with the two flutter generators steering each other.
class StereoEngine
{
public:
    void prepare (double sr) { sampleRate = sr; reset(); }
    void reset() { reset (randomSeed(), randomSeed()); }
    void reset (uint32_t seedL, uint32_t seedR) { l.reset (seedL); r.reset (seedR); }

    void process (const float* inL, const float* inR, float* outL, float* outR, int n, const Params& p)
    {
        const auto c = detail::makeCoeffs (p, sampleRate);
        for (int i = 0; i < n; ++i)
        {
            const double xl = inL[i], xr = inR[i];
            outL[i] = (float) l.process (xl, c, &r, false);
            outR[i] = (float) r.process (xr, c, &l, false);
        }
    }

    bool takeClipFlag() { const bool f = l.clipped || r.clipped; l.clipped = r.clipped = false; return f; }

    detail::Channel l, r;
    double sampleRate = 44100.0;
};

// ToTape9Mono: one independent tape track per channel.
class MonoEngine
{
public:
    void prepare (double sr) { sampleRate = sr; reset(); }
    void reset() { reset (randomSeed()); }
    void reset (uint32_t seed) { ch.reset (seed); }

    void process (const float* in, float* out, int n, const Params& p)
    {
        const auto c = detail::makeCoeffs (p, sampleRate);
        for (int i = 0; i < n; ++i)
            out[i] = (float) ch.process (in[i], c, nullptr, doubleInputGain);
    }

    bool takeClipFlag() { const bool f = ch.clipped; ch.clipped = false; return f; }

    bool doubleInputGain = false; // true = original ToTape9Mono behaviour
    detail::Channel ch;
    double sampleRate = 44100.0;
};

} // namespace reelnine
