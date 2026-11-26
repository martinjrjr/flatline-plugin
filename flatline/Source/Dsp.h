// Dsp.h - small DSP building blocks used by FlatLine. No JUCE dependency.
#pragma once
#include <algorithm>
#include <cmath>

namespace fl
{
constexpr double kPi = 3.14159265358979323846;

inline double clamp01 (double x) { return x < 0.0 ? 0.0 : (x > 1.0 ? 1.0 : x); }
inline double smoothstep (double x) { x = clamp01 (x); return x * x * (3.0 - 2.0 * x); }

// 2nd-order Butterworth low-pass (TPT SVF), safe to modulate per sample.
struct LP2
{
    double ic1 = 0, ic2 = 0, a1 = 0, a2 = 0, a3 = 0;
    void setCutoff (double fc, double sr)
    {
        fc = std::min (std::max (fc, 4.0), sr * 0.45);
        const double g = std::tan (kPi * fc / sr), k = 1.4142135623730951;
        a1 = 1.0 / (1.0 + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    inline double process (double x)
    {
        const double v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0 * v1 - ic1; ic2 = 2.0 * v2 - ic2;
        return v2;
    }
    void reset() { ic1 = ic2 = 0; }
};

// Band-pass with unity gain at its centre frequency.
struct BP2
{
    double ic1 = 0, ic2 = 0, a1 = 0, a2 = 0, a3 = 0, k = 1;
    void set (double fc, double Q, double sr)
    {
        const double g = std::tan (kPi * fc / sr);
        k = 1.0 / Q;
        a1 = 1.0 / (1.0 + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    inline double process (double x)
    {
        const double v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0 * v1 - ic1; ic2 = 2.0 * v2 - ic2;
        return k * v1;
    }
    void reset() { ic1 = ic2 = 0; }
};

// Bell (peaking) filter: coefficients are shared between channels, state is per channel.
struct BellCoef { double a1 = 1, a2 = 0, a3 = 0, m1 = 0; };
struct BellState
{
    double ic1 = 0, ic2 = 0;
    inline double process (const BellCoef& c, double x)
    {
        const double v3 = x - ic2, v1 = c.a1 * ic1 + c.a2 * v3, v2 = ic2 + c.a2 * ic1 + c.a3 * v3;
        ic1 = 2.0 * v1 - ic1; ic2 = 2.0 * v2 - ic2;
        return x + c.m1 * v1;
    }
    void reset() { ic1 = ic2 = 0; }
};
inline void setBell (BellCoef& c, double g /* tan(pi fc/sr) */, double Q, double gainDb)
{
    const double A = std::pow (10.0, gainDb / 40.0), k = 1.0 / (Q * A);
    c.a1 = 1.0 / (1.0 + g * (g + k)); c.a2 = g * c.a1; c.a3 = g * c.a2;
    c.m1 = k * (A * A - 1.0);
}

// Fundamental tracker: low-pass to the fundamental, Schmitt-armed upward zero
// crossings, period measured between crossings. Zero look-ahead. Tested on
// synthetic bass in the SubFlip prototype. It locks one cycle after a note starts.
class PitchTracker
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        envDecay = std::exp (-1.0 / (0.08 * sr));
        hpCoef = std::exp (-2.0 * kPi * 12.0 / sr);
        reset();
    }
    void setParams (double maxCutoffHz, double gateDb)
    {
        trackHz = maxCutoffHz;
        gateLin = std::pow (10.0, gateDb / 20.0);
    }
    void reset()
    {
        for (auto& f : lp) f.reset();
        hpX1 = hpY1 = env = prevXf = 0; armed = false; loud = false;
        n = 0; lastCrossT = -1; fEst = 0; cycles = 0; cut = trackHz; since = 0;
        applyCut();
    }
    double hz() const { return fEst; }
    bool valid() const { return loud && cycles >= 1 && fEst >= 18.0 && fEst <= 700.0; }

    inline void process (double in)
    {
        const double hp = in - hpX1 + hpCoef * hpY1; hpX1 = in; hpY1 = hp;
        if (++since >= 16)
        {
            since = 0;
            const double t = fEst > 0.0 ? std::min (trackHz, 1.3 * fEst) : trackHz;
            cut += 0.25 * (t - cut); applyCut();
        }
        double xf = hp;
        for (auto& f : lp) xf = f.process (xf);

        env = std::max (std::fabs (xf), env * envDecay);
        loud = env > gateLin;
        if (loud)
        {
            const double th = 0.2 * env;
            if (! armed && xf < -th) armed = true;
            if (armed && prevXf < 0.0 && xf >= 0.0)
            {
                armed = false;
                const double tc = (double) (n - 1) + (-prevXf) / (xf - prevXf);
                if (lastCrossT >= 0.0)
                {
                    const double fNew = sr / (tc - lastCrossT);
                    if (fEst > 0.0 && fNew > 0.6 * fEst && fNew < 1.6 * fEst) fEst += 0.35 * (fNew - fEst);
                    else fEst = fNew;
                    ++cycles;
                }
                lastCrossT = tc;
            }
        }
        else armed = false;

        if (lastCrossT >= 0.0)
        {
            const double timeout = fEst > 0.0 ? 1.8 * sr / fEst : sr / 9.0;
            if ((double) n - lastCrossT > timeout) { fEst = 0; cycles = 0; lastCrossT = -1.0; armed = false; }
        }
        if (! loud && lastCrossT < 0.0) cycles = 0;
        prevXf = xf; ++n;
    }

private:
    void applyCut() { for (auto& f : lp) f.setCutoff (cut, sr); }
    LP2 lp[2];
    double sr = 48000, envDecay = 0, hpCoef = 0, hpX1 = 0, hpY1 = 0, env = 0, prevXf = 0;
    double trackHz = 70, gateLin = 0.0006, cut = 70, lastCrossT = -1, fEst = 0;
    long long n = 0; int cycles = 0, since = 0; bool armed = false, loud = false;
};
} // namespace fl
