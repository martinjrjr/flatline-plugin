// Leveler.h - FlatLine core. No JUCE dependency.
//
// 15 third-octave bands (20-500 Hz). Each band has a band-pass level detector
// and a bell filter in the audio path (series, zero latency). Levels are
// compared against a target line that tilts like SPAN's slope display:
//     target_dB(f) = ceiling - slope * log2(f / 1 kHz)
// Below the line (and above a floor) a band is lifted (upward compression),
// above it a band is pulled down (downward compression). Band gain timing is
// measured in cycles of the band's own frequency, so sub bands move slowly.
#pragma once
#include <atomic>
#include <cmath>
#include <vector>
#include "Dsp.h"

namespace fl
{
struct Params
{
    double ceilingDb  = -25.0;  // target line level, in tilted dB (sine peak)
    double rangeDb    = 24.0;   // upward compression stops this far below the line
    double slope      = 4.5;    // dB/oct
    double cutoffHz   = 250.0;  // processing fades out around here (1 octave wide)
    double upAmt      = 0.5;    // 0..1 scales the upward gain
    double downAmt    = 0.5;    // 0..1 scales the downward gain
    double ratio      = 3.0;
    double maxBoostDb = 9.0;
    double maxCutDb   = 12.0;
    double deadbandDb = 1.5;
    double speed      = 1.0;    // multiplies attack/release speed
    double gateDb     = -65.0;  // bands quieter than this are never boosted
    bool   follow     = true;   // lower edge of upward compression follows the played fundamental
    double trackMaxHz = 70.0;   // tracker low-pass ceiling
    double compAmt    = 1.0;    // 0..1 output level compensation
    double trimDb     = 0.0;
    double debugForceGainDb = -1000.0; // test hook: force all band gains
};

class Leveler
{
public:
    static constexpr int kBands = 15;
    static constexpr int kCtl = 32;
    static constexpr double kBellQ = 2.5, kDetQ = 3.0, kAnalyzeSeconds = 5.0;
    static constexpr double kCenters[kBands] = { 20, 25, 31.5, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500 };
    enum AnalyzeState { Idle = 0, Armed = 1, Running = 2, Done = 3 };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        pitch.prepare (sr);
        const double Anom = std::pow (10.0, 6.0 / 40.0);
        for (int i = 0; i < kBands; ++i)
        {
            const double fc = kCenters[i];
            for (auto& b : bp[i]) b.set (fc, kDetQ, sr);
            gTan[i] = std::tan (kPi * fc / sr);
            const double tau = std::max (0.020, 3.0 / fc);
            aCoef[i] = 1.0 - std::exp (-1.0 / ((tau / 3.0) * sr));
            rCoef[i] = 1.0 - std::exp (-1.0 / (tau * sr));
            // overlap normalisation: equal band gains must sum to that gain
            double sum = 0;
            for (int j = 0; j < kBands; ++j)
            {
                const double x = fc / kCenters[j], k = 1.0 / (kBellQ * Anom);
                const double num = std::pow (1 - x * x, 2) + std::pow (k * Anom * Anom * x, 2);
                const double den = std::pow (1 - x * x, 2) + std::pow (k * x, 2);
                sum += 10.0 * std::log10 (num / den) / 6.0;
            }
            kappa[i] = 1.0 / sum;
        }
        cE = 1.0 - std::exp (-1.0 / (1.5 * sr));
        cC = 1.0 - std::exp (-1.0 / (0.3 * sr));
        cCeil = 1.0 - std::exp (-(double) kCtl / (0.08 * sr));
        cWA = 1.0 - std::exp (-(double) kCtl / (0.06 * sr));
        cWR = 1.0 - std::exp (-(double) kCtl / (0.12 * sr));
        lastSpeed = -1;
        reset();
    }

    void reset()
    {
        for (int i = 0; i < kBands; ++i)
        {
            for (auto& b : bp[i]) b.reset();
            ms[i] = 0; gain[i] = 0; wUp[i] = p.follow ? 0.0 : 1.0; lvl[i] = -200;
            bellC[i] = BellCoef();
            for (auto& s : bellS) s[i].reset();
        }
        for (auto& l : compLp) l.reset();
        pitch.reset();
        eIn = eOut = 0; compG = 1.0; compTargetDb = 0; ctl = 0; ceilSm = p.ceilingDb;
    }

    void setParams (const Params& np)
    {
        p = np;
        pitch.setParams (p.trackMaxHz, p.gateDb);
        trimGain = std::pow (10.0, p.trimDb / 20.0);
        if (std::fabs (p.speed - lastSpeed) > 1e-9)
        {
            lastSpeed = p.speed;
            for (int i = 0; i < kBands; ++i)
            {
                const double fc = kCenters[i];
                gAtk[i] = 1.0 - std::exp (-(double) kCtl / ((std::max (0.010, 6.0 / fc) / p.speed) * sr));
                gRel[i] = 1.0 - std::exp (-(double) kCtl / ((std::max (0.040, 20.0 / fc) / p.speed) * sr));
            }
        }
        for (auto& l : compLp) l.setCutoff (p.cutoffHz, sr);
    }

    void startAnalyze() { hist.assign (kHistBins, 0); aCount = 0; aElapsed = 0; aState = Armed; }
    void cancelAnalyze() { aState = Idle; }
    int analyzeState() const { return aState.load(); }
    double analyzeResult() const { return aResult.load(); }
    double detectedHz() const { return pitch.hz(); }
    double bandGainDb (int i) const { return gain[i]; }
    double bandLevelDb (int i) const { return lvl[i]; }
    double compensationDb() const { return compTargetDb; }

    // in place; numCh is 1 or 2
    void process (float* const* ch, int numCh, int n)
    {
        for (int s = 0; s < n; ++s)
        {
            double l = ch[0][s], r = numCh > 1 ? ch[1][s] : l;
            const double mono = numCh > 1 ? 0.5 * (l + r) : l;
            pitch.process (mono);
            for (int i = 0; i < kBands; ++i)
            {
                const double y = bp[i][1].process (bp[i][0].process (mono)), yy = y * y;
                ms[i] += (yy > ms[i] ? aCoef[i] : rCoef[i]) * (yy - ms[i]);
            }
            if (++ctl >= kCtl) { ctl = 0; control(); }

            for (int i = 0; i < kBands; ++i)
            {
                l = bellS[0][i].process (bellC[i], l);
                if (numCh > 1) r = bellS[1][i].process (bellC[i], r);
            }
            const double outMono = numCh > 1 ? 0.5 * (l + r) : l;
            const double li = compLp[0].process (compLp[1].process (mono));
            const double lo = compLp[2].process (compLp[3].process (outMono));
            eIn += cE * (li * li - eIn);
            eOut += cE * (lo * lo - eOut);
            compG += cC * (std::pow (10.0, compTargetDb / 20.0) - compG);
            const double g = compG * trimGain;
            ch[0][s] = (float) (l * g);
            if (numCh > 1) ch[1][s] = (float) (r * g);
        }
    }

private:
    static constexpr int kHistBins = 520; // 0.25 dB bins from -100 dB

    void control()
    {
        ceilSm += cCeil * (p.ceilingDb - ceilSm);

        // upward-compression weights: follow the fundamental
        const bool v = pitch.valid();
        const double edge = v ? pitch.hz() * std::pow (2.0, -0.25) : 0.0;

        double maxD = -1e9; bool anySig = false;
        for (int i = 0; i < kBands; ++i)
        {
            const double fc = kCenters[i], oct = std::log2 (fc / 1000.0);
            const double e = 10.0 * std::log10 (2.0 * ms[i] + 1e-20); // sine-peak dB
            lvl[i] = e;
            const double D = e + p.slope * oct;
            const double target = ceilSm - p.slope * oct;
            const double diff = e - target;

            double wT = 1.0;
            if (p.follow) wT = v ? smoothstep ((std::log2 (fc / edge) + 1.0 / 6.0) / (1.0 / 3.0)) : 0.0;
            wUp[i] += (wT > wUp[i] ? cWA : cWR) * (wT - wUp[i]);
            const double wc = 1.0 - smoothstep ((std::log2 (fc / p.cutoffHz) + 0.5) / 1.0);

            if (e > p.gateDb && fc <= p.cutoffHz && fc >= 24.0) { anySig = true; maxD = std::max (maxD, D); }

            double tg = 0.0;
            const double rr = 1.0 - 1.0 / std::max (p.ratio, 1.0);
            if (diff < -p.deadbandDb)
            {
                const double d = -diff - p.deadbandDb;
                double up = d * rr;
                up *= 1.0 - clamp01 ((-diff - p.rangeDb) / 6.0);   // stop below the floor
                up *= clamp01 ((e - p.gateDb) / 6.0);               // and below the gate
                up *= p.upAmt * wUp[i] * wc;
                tg = std::min (up, p.maxBoostDb);
            }
            else if (diff > p.deadbandDb)
            {
                tg = -std::min ((diff - p.deadbandDb) * rr * p.downAmt * wc, p.maxCutDb);
            }
            if (p.debugForceGainDb > -999.0) tg = p.debugForceGainDb;
            gain[i] += (tg < gain[i] ? gAtk[i] : gRel[i]) * (tg - gain[i]);
            setBell (bellC[i], gTan[i], kBellQ, kappa[i] * gain[i]);
        }

        // output compensation (slow, measured on the processed low band)
        const double gateMs = 0.5 * std::pow (10.0, p.gateDb / 10.0);
        if (eIn > gateMs)
        {
            double c = 10.0 * std::log10 ((eIn + 1e-18) / (eOut + 1e-18));
            compTargetDb = std::min (std::max (c, -12.0), 12.0) * p.compAmt;
        }
                if (p.compAmt <= 0.0) compTargetDb = 0.0;

        // 5 s analyze: percentile of the tilted band-maximum while signal is present
        const int st = aState.load();
        if (st == Armed && anySig) { aState = Running; aElapsed = 0; aCount = 0; hist.assign (kHistBins, 0); }
        if (aState.load() == Running)
        {
            aElapsed += kCtl;
            if (anySig)
            {
                const int bin = std::min (std::max ((int) ((maxD + 100.0) * 4.0), 0), kHistBins - 1);
                ++hist[(size_t) bin]; ++aCount;
            }
            if (aElapsed >= kAnalyzeSeconds * sr)
            {
                if (aCount > 150)
                {
                    long long acc = 0; const long long need = (long long) (0.98 * (double) aCount);
                    int b = 0;
                    for (; b < kHistBins; ++b) { acc += hist[(size_t) b]; if (acc >= need) break; }
                    aResult = (double) b / 4.0 - 100.0;
                    aState = Done;
                }
                else { aElapsed = 0; aCount = 0; hist.assign (kHistBins, 0); aState = Armed; }
            }
        }
    }

    Params p;
    double sr = 48000;
    PitchTracker pitch;
    BP2 bp[kBands][2];
    BellCoef bellC[kBands];
    BellState bellS[2][kBands];
    LP2 compLp[4];
    double gTan[kBands] {}, aCoef[kBands] {}, rCoef[kBands] {}, kappa[kBands] {};
    double gAtk[kBands] {}, gRel[kBands] {}, ms[kBands] {}, gain[kBands] {}, wUp[kBands] {}, lvl[kBands] {};
    double lastSpeed = -1, trimGain = 1.0, ceilSm = -25.0;
    double cE = 0, cC = 0, cCeil = 0, cWA = 0, cWR = 0;
    double eIn = 0, eOut = 0, compG = 1.0, compTargetDb = 0.0;
    int ctl = 0;
    std::atomic<int> aState { Idle };
    std::atomic<double> aResult { 0.0 };
    std::vector<int> hist;
    long long aCount = 0, aElapsed = 0;
};
} // namespace fl
