// Checks the Reel Nine DSP port against the original Airwindows code, sample for sample.
//
//   reelnine_compare          runs every case and prints the largest difference per case
//
// Each case picks a sample rate, random parameter values and random block sizes, feeds the same
// test signal (sweeps, noise, loud bursts that hit the clipper, and digital silence for the denormal
// path) to the original and to the port with the same random seeds, and requires identical output.
// The mono port is checked with doubleInputGain on (the original behaviour); a second check makes
// sure that with the fix on, the default Input setting still gives identical output.

#include "../Source/ToTape9Engine.h"
#include "../tests/airwindows_totape9_original.h"

#include <cstdio>
#include <memory>
#include <random>
#include <vector>

namespace
{
std::vector<float> makeSignal (double sr, int n, uint32_t seed)
{
    std::mt19937 gen (seed);
    std::normal_distribution<float> noise (0.0f, 0.2f);
    std::vector<float> x ((size_t) n);
    double phase = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double t = (double) i / n;
        const double f = 30.0 * std::pow (600.0, t); // 30 Hz .. 18 kHz
        phase += 2.0 * 3.14159265358979 * f / sr;
        float v = (float) (0.5 * std::sin (phase));
        if (i % 20000 > 15000) v += noise (gen);                        // noise bursts
        if (i % 33000 > 30000) v *= 4.0f;                               // drive into the clipper
        if (i % 50000 > 46000) v = 0.0f;                                // digital silence
        x[(size_t) i] = v;
    }
    return x;
}

reelnine::Params toParams (const double* P)
{
    reelnine::Params p;
    p.input = P[0]; p.tilt = P[1]; p.shape = P[2]; p.flutter = P[3]; p.flutterSpeed = P[4];
    p.bias = P[5]; p.headBump = P[6]; p.headFreq = P[7]; p.output = P[8];
    return p;
}

void randomParams (std::mt19937& gen, double* P, int caseIndex)
{
    std::uniform_real_distribution<double> u (0.0, 1.0);
    for (int i = 0; i < 9; ++i) P[i] = u (gen);
    P[7] = 25.0 * std::pow (8.0, u (gen));
    if (caseIndex == 0) { for (int i = 0; i < 9; ++i) P[i] = 0.5; P[7] = 50.0; } // defaults
    if (caseIndex == 1) { P[3] = 1.0; P[4] = 1.0; }                              // max flutter
    if (caseIndex == 2) { P[5] = 0.0; }                                           // under-bias
    if (caseIndex == 3) { P[5] = 0.5; P[3] = 0.0; }                               // no bias, no flutter
}
} // namespace

int main()
{
    const double rates[] = { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 };
    std::mt19937 gen (1234);
    int failures = 0, cases = 0;

    for (double sr : rates)
    {
        const int n = (int) (sr * 1.5);
        for (int k = 0; k < 6; ++k, ++cases)
        {
            double P[9];
            randomParams (gen, P, k);
            const auto params = toParams (P);
            const auto inL = makeSignal (sr, n, 10u + (uint32_t) k);
            const auto inR = makeSignal (sr, n, 99u + (uint32_t) k);

            // Stereo
            auto orig = std::make_unique<OrigStereo>();
            orig->sr = sr;
            for (int i = 0; i < 9; ++i) orig->P[i] = P[i];
            std::srand ((unsigned) (k + 1));
            orig->Reset (0, 0);
            reelnine::StereoEngine port;
            port.sampleRate = sr;
            port.reset (orig->fpdL, orig->fpdR);

            std::vector<float> oL ((size_t) n), oR ((size_t) n), pL ((size_t) n), pR ((size_t) n);
            std::uniform_int_distribution<int> blockDist (1, 2048);
            for (int pos = 0; pos < n;)
            {
                const int b = std::min (blockDist (gen), n - pos);
                AudioBufferList in { { { (void*) (inL.data() + pos) }, { (void*) (inR.data() + pos) } } };
                AudioBufferList out { { { oL.data() + pos }, { oR.data() + pos } } };
                int flags = 0;
                orig->ProcessBufferLists (flags, in, out, (UInt32) b);
                port.process (inL.data() + pos, inR.data() + pos, pL.data() + pos, pR.data() + pos, b, params);
                pos += b;
            }
            double maxDiff = 0.0;
            for (int i = 0; i < n; ++i)
                maxDiff = std::max ({ maxDiff, (double) std::fabs (oL[(size_t) i] - pL[(size_t) i]),
                                      (double) std::fabs (oR[(size_t) i] - pR[(size_t) i]) });

            // Mono, original behaviour
            auto origM = std::make_unique<OrigMono>();
            origM->sr = sr;
            for (int i = 0; i < 9; ++i) origM->P[i] = P[i];
            std::srand ((unsigned) (k + 7));
            origM->Reset();
            reelnine::MonoEngine portM;
            portM.sampleRate = sr;
            portM.doubleInputGain = true;
            portM.reset (origM->fpdL);
            std::vector<float> mo ((size_t) n), mp ((size_t) n);
            for (int pos = 0; pos < n;)
            {
                const int b = std::min (blockDist (gen), n - pos);
                bool silence = false;
                origM->Process (inL.data() + pos, mo.data() + pos, (UInt32) b, 1, silence);
                portM.process (inL.data() + pos, mp.data() + pos, b, params);
                pos += b;
            }
            double maxDiffM = 0.0;
            for (int i = 0; i < n; ++i)
                maxDiffM = std::max (maxDiffM, (double) std::fabs (mo[(size_t) i] - mp[(size_t) i]));

            const bool ok = maxDiff == 0.0 && maxDiffM == 0.0;
            failures += ok ? 0 : 1;
            std::printf ("%-4s %6.0f Hz  case %d  stereo max diff %.3g  mono max diff %.3g\n",
                         ok ? "ok" : "FAIL", sr, k, maxDiff, maxDiffM);
        }
    }

    // With the mono fix on, Input at 0.5 (gain 1) must still match the original exactly.
    {
        double P[9] = { 0.5, 0.3, 0.7, 0.6, 0.4, 0.8, 0.6, 80.0, 0.5 };
        const int n = 96000;
        const auto in = makeSignal (48000.0, n, 5);
        auto origM = std::make_unique<OrigMono>();
        origM->sr = 48000.0;
        for (int i = 0; i < 9; ++i) origM->P[i] = P[i];
        std::srand (3);
        origM->Reset();
        reelnine::MonoEngine portM;
        portM.sampleRate = 48000.0;
        portM.reset (origM->fpdL);
        std::vector<float> mo ((size_t) n), mp ((size_t) n);
        bool silence = false;
        origM->Process (in.data(), mo.data(), (UInt32) n, 1, silence);
        portM.process (in.data(), mp.data(), n, toParams (P));
        double d = 0.0;
        for (int i = 0; i < n; ++i) d = std::max (d, (double) std::fabs (mo[(size_t) i] - mp[(size_t) i]));
        ++cases;
        failures += d == 0.0 ? 0 : 1;
        std::printf ("%-4s mono fix at unity input gain, max diff %.3g\n", d == 0.0 ? "ok" : "FAIL", d);
    }

    std::printf ("%d of %d cases identical to the original\n", cases - failures, cases);
    return failures == 0 ? 0 : 1;
}
