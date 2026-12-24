// blinkz_engine.h - Blinkerz's DSP (no plugin framework).
//
//   in -> DRIVE (cubic clipper, antiderivative anti-aliased) -+-> 8 parallel fixed filters, each x its pattern envelope
//                                                             |   x its fader, summed (odd / even spread L / R)
//                                                             +-> dry ----------------> MIX -> OUTPUT -> LEVEL
//                                                                                        -> ENGAGE crossfade
//   The step sequencer runs free (RATE) or on the song position (SYNC): a trigger starts each set filter's envelope.
//   ENVELOPE morphs attack / decay in fractions of a step: choppy -> tremolo -> crossfade -> reversed swells.
//   The sweep LFO moves all eight centres together. BENT bends are inert while Bend is off.
//
// SPDX-License-Identifier: MIT
#pragma once

#include "blinkz_params.h"
#include "blinkz_patterns.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace blz
{
constexpr int kBands = 8;
constexpr int kCtrl = 16;   // samples per control tick

static const float kFreqs[2][kBands] = {
    { 110.0f, 160.0f, 240.0f, 350.0f, 525.0f, 775.0f, 1200.0f, 1800.0f },     // Bass (band 1 is a shelving low-pass)
    { 200.0f, 300.0f, 450.0f, 675.0f, 1000.0f, 1500.0f, 2200.0f, 3400.0f } }; // Mids

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// The knobs, as plain parameter values, plus what the host says about time.
struct Settings
{
    bool governor = true;              // hold the engaged sound at or below the input (off only for filter measurements)
    float v[blp::kNumParams];
    bool playing = false, ppqValid = false, tempoValid = false;
    double ppq = 0.0, bpm = 120.0;
    Settings() { for (int i = 0; i < blp::kNumParams; ++i) v[i] = blp::kDefs[i].def; }
};

// ENVELOPE law (our reading of the manual's description): attack and decay as fractions of one step.
inline void envelopeTimes(float env01, float& attack, float& decay, float& swell)
{
    static const float e[6] = { 0.0f, 0.2f, 0.5f, 0.6f, 0.8f, 1.0f };
    static const float a[6] = { 0.04f, 0.05f, 0.70f, 1.15f, 2.1f, 3.2f };
    static const float d[6] = { 0.40f, 1.20f, 0.90f, 2.20f, 0.22f, 0.16f };
    const float x = clampf(env01, 0.0f, 1.0f);
    int i = 0;
    while (i < 4 && x > e[i + 1]) ++i;
    const float t = (x - e[i]) / (e[i + 1] - e[i]);
    attack = a[i] * std::pow(a[i + 1] / a[i], t);
    decay = d[i] * std::pow(d[i + 1] / d[i], t);
    swell = clampf((x - 0.6f) / 0.2f, 0.0f, 1.0f);
}

inline float freeStepsPerSec(float rate01) { return 0.75f * std::pow(40.0f, clampf(rate01, 0.0f, 1.0f)); }
inline float sweepHz(float r01) { return 0.08f * std::pow(250.0f, clampf(r01, 0.0f, 1.0f)); }
inline float resonQ(float r01) { return 2.0f * std::pow(6.0f, clampf(r01, 0.0f, 1.0f)); }
inline float outputGain(float o01)
{
    if (o01 <= 0.5f) return 4.0f * o01 * o01;
    return std::pow(10.0f, (o01 - 0.5f) * 24.0f / 20.0f);   // up to +12 dB
}

struct Svf
{
    float s1 = 0.0f, s2 = 0.0f;
    void clear() { s1 = s2 = 0.0f; }
    inline void tick(float x, float a1, float a2, float a3, float& bp, float& lp)
    {
        const float v3 = x - s2;
        bp = a1 * s1 + a2 * v3;
        lp = s2 + a2 * s1 + a3 * v3;
        s1 = 2.0f * bp - s1;
        s2 = 2.0f * lp - s2;
    }
};

struct Envelope
{
    float v = 0.0f, from = 0.0f, u = 1.0f, out = 0.0f;
    bool attacking = false;
    void clear() { v = from = out = 0.0f; u = 1.0f; attacking = false; }
    void trigger() { from = v; u = 0.0f; attacking = true; }
    inline float tick(float du, float dk, float swell, float smooth)
    {
        if (attacking)
        {
            u += du;
            if (u >= 1.0f) { u = 1.0f; attacking = false; }
            const float s = u * u * (3.0f - 2.0f * u), c = u * u * u;
            v = from + (1.0f - from) * (s + swell * (c - s));
        }
        else v *= dk;
        if (v < 1.0e-6f) v = 0.0f;
        out += smooth * (v - out);
        if (out < 1.0e-6f) out = 0.0f;
        return out;
    }
    inline float hold(float smooth)      // pattern 1: the band simply stands open
    {
        attacking = false;
        v += 0.25f * smooth * (1.0f - v);
        out += smooth * (v - out);
        return out;
    }
};

// cubic soft clipper x - x^3/3 and its antiderivative (first-order ADAA)
inline float clipF(float x) { return x >= 1.0f ? 2.0f / 3.0f : (x <= -1.0f ? -2.0f / 3.0f : x - x * x * x / 3.0f); }
inline double clipInt(double x)
{
    const double a = std::fabs(x);
    return a < 1.0 ? x * x * (0.5 - x * x / 12.0) : (2.0 / 3.0) * a - 0.25;
}
struct Adaa
{
    double x1 = 0.0, f1 = 0.0;
    void clear() { x1 = f1 = 0.0; }
    inline float tick(float in)
    {
        const double x = (double)clampf(in, -40.0f, 40.0f), f = clipInt(x), dx = x - x1;
        const float y = std::fabs(dx) > 1.0e-5 ? (float)((f - f1) / dx) : clipF((float)(0.5 * (x + x1)));
        x1 = x; f1 = f;
        return y;
    }
};

class Engine
{
public:
    void prepare(double sampleRate)
    {
        fs_ = (float)(sampleRate > 1000.0 ? sampleRate : 48000.0);
        gainCoef_ = 1.0f - std::exp(-1.0f / (0.006f * fs_));
        envSmooth_ = 1.0f - std::exp(-1.0f / (0.0012f * fs_));
        freqCoef_ = 1.0f - std::exp(-(float)kCtrl / (0.025f * fs_));
        engageStep_ = 1.0f / (0.012f * fs_);
        govAtt_ = 1.0f - std::exp(-1.0f / (0.030f * fs_));
        govRelIn_ = 1.0f - std::exp(-1.0f / (4.0f * fs_));
        govRelMix_ = 1.0f - std::exp(-1.0f / (1.2f * fs_));
        govSmooth_ = 1.0f - std::exp(-1.0f / (0.020f * fs_));
        dcCoef_ = 1.0f - std::exp(-6.2831853f * 8.0f / fs_);
        reset();
    }

    void reset()
    {
        for (auto& c : svf_) for (auto& f : c) f.clear();
        for (auto& e : env_) e.clear();
        for (auto& a : adaa_) a.clear();
        dc_[0] = dc_[1] = 0.0f;
        eIn_ = eMix_ = 0.0f; gov_ = govT_ = 1.0f; govCtrl_ = 0;
        pos_ = 0.0; lastStep_ = INT64_MIN; lfoPhase_ = 0.0f; ctrl_ = 0; fresh_ = true; wasPlaying_ = false;
        rng_ = 0x2545F491u; addrOffset_ = 0; addrPat_ = 0; supply_ = 1.0f; supplyTarget_ = 1.0f; ratchetAt_ = -1.0; lastWet_ = 0.0f;
        std::memset(mask_, 0, sizeof mask_);
    }

    void set(const Settings& s) { s_ = s; }

    // for tests
    float centre(int band) const { return std::exp(logF_[band]); }
    float envelope(int band) const { return env_[band].out; }
    int64_t step() const { return lastStep_; }
    float stepSeconds() const { return stepLen_ / fs_; }

    void process(const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        using namespace blp;
        const float engTarget = s_.v[kEngage] >= 0.5f ? 1.0f : 0.0f;
        const bool synced = s_.v[kSync] >= 0.5f;
        const bool bend = s_.v[kBend] >= 0.5f;

        // --- the clock ---
        const bool started = s_.playing && !wasPlaying_;
        wasPlaying_ = s_.playing;
        double inc;
        if (synced && s_.tempoValid)
        {
            const double q = (double)kDivQuarters[std::clamp((int)std::lround(s_.v[kDivision]), 0, 5)];
            const double bpm = s_.bpm > 20.0 && s_.bpm < 1000.0 ? s_.bpm : 120.0;
            inc = bpm / 60.0 / q / (double)fs_;
            if (s_.playing && s_.ppqValid) pos_ = s_.ppq / q;      // locked to the song position
            else if (started) pos_ = 0.0;
        }
        else
        {
            inc = (double)freeStepsPerSec(s_.v[kRate] * 0.1f) / (double)fs_;
            if (started) { pos_ = 0.0; lastStep_ = INT64_MIN; }    // the pattern restarts with the transport
        }
        stepLen_ = (float)(1.0 / inc);

        // --- per block targets ---
        float att, dec, swell;
        envelopeTimes(s_.v[kEnvelope] * 0.1f, att, dec, swell);
        const float attSamples = std::max(att * stepLen_, 0.003f * fs_);
        float decSamples = std::max(dec * stepLen_, 0.014f * fs_);
        float attDu = 1.0f / attSamples;
        const float drive = s_.v[kDrive] * 0.1f;
        const float preT = 0.6f * std::pow(10.0f, drive * 30.0f / 20.0f);
        const float postT = std::pow(0.6f / preT, 0.9f) / 0.6f;
        const float mix = clampf(s_.v[kMix] * 0.1f, 0.0f, 1.0f);
        const float dryT = mix >= 1.0f ? 0.0f : std::cos(mix * 1.5707963f);
        const float wetT = mix <= 0.0f ? 0.0f : std::sin(mix * 1.5707963f);
        const float outT = outputGain(s_.v[kOutput] * 0.1f) * std::pow(10.0f, s_.v[kLevel] / 20.0f);
        const float spread = s_.v[kSpread] * 0.01f * 0.85f;
        float faderT[kBands];
        for (int b = 0; b < kBands; ++b)
        {
            const float f = clampf(s_.v[kF1 + b] * 0.1f, 0.0f, 1.0f);
            faderT[b] = f * f * ((b & 1) ? -1.0f : 1.0f);          // alternate polarity: neighbours add instead of notching
        }
        const int pattern = std::clamp((int)std::lround(s_.v[kPattern]) - 1, 0, blpat::kPatterns - 1);
        const int set = s_.v[kFreq] >= 0.5f ? 1 : 0;
        const bool steady = pattern == 0;

        float bStumble = 0, bRot = 0, bAddr = 0, bStarve = 0, bSqueal = 0, bCross = 0, capMul = 1.0f;
        if (bend)
        {
            bStumble = s_.v[kBStumble] * 0.01f; bRot = s_.v[kBRot] * 0.01f; bAddr = s_.v[kBAddr] * 0.01f;
            bStarve = s_.v[kBStarve] * 0.01f; bSqueal = s_.v[kBSquealz] * 0.01f; bCross = s_.v[kBCross] * 0.01f;
            const int c = (int)std::lround(s_.v[kBCaps]);
            capMul = c == 1 ? 0.5f : (c == 2 ? 2.0f : 1.0f);
            decSamples *= 1.0f - 0.7f * bStarve;
            attDu /= 1.0f + 2.0f * bStarve;
        }
        const float dk = std::exp(-4.6f / decSamples);
        const float q = resonQ(s_.v[kReson] * 0.01f) * (1.0f + 7.0f * bSqueal);
        const float k = 1.0f / q;
        const float comp = std::pow(q / 4.0f, 0.3f) / (1.0f + 1.5f * bSqueal);
        const float swing = s_.v[kSwing] * 0.01f * 0.34f;

        if (fresh_)   // first block: no glides from nothing
        {
            fresh_ = false;
            pre_ = preT; post_ = postT; dry_ = dryT; wet_ = wetT; out_ = outT; spread_ = spread; engage_ = engTarget;
            for (int b = 0; b < kBands; ++b)
            {
                fader_[b] = faderT[b];
                logF_[b] = std::log(kFreqs[set][b] * capMul);
                if (steady) { env_[b].v = env_[b].out = 1.0f; }
            }
            ctrl_ = 0;
        }

        for (int i = 0; i < n; ++i)
        {
            const float xl = inL[i], xr = inR[i];

            // --- sequencer ---
            {
                int64_t k0 = (int64_t)std::floor(pos_);
                const double frac = pos_ - (double)k0;
                if ((k0 & 1) && frac < (double)swing) --k0;          // swing: every second step comes late
                if (k0 != lastStep_)
                {
                    lastStep_ = k0;
                    trigger(k0, pattern, set, bStumble, bRot, bAddr, bStarve);
                }
                if (ratchetAt_ >= 0.0 && pos_ >= ratchetAt_)
                {
                    ratchetAt_ = -1.0;
                    for (int b = 0; b < kBands; ++b) if (mask_[b]) env_[b].trigger();
                }
                pos_ += inc;
            }

            // --- control tick: filter coefficients ---
            if (ctrl_ <= 0)
            {
                ctrl_ = kCtrl;
                float mul = 1.0f;
                if (s_.v[kLfo] >= 0.5f)
                {
                    lfoPhase_ += sweepHz(s_.v[kSweepRate] * 0.1f) * (float)kCtrl / fs_;
                    lfoPhase_ -= std::floor(lfoPhase_);
                    mul = std::exp(0.6931472f * s_.v[kSweep] * 0.01f * std::sin(6.2831853f * lfoPhase_));
                }
                lfoMul_ += freqCoef_ * (mul - lfoMul_);
                if (bend && bStarve > 0.0f)
                {
                    if (rnd() < 0.02f) supplyTarget_ = 1.0f - bStarve * rnd() * 0.95f;
                    supply_ += 0.12f * (supplyTarget_ - supply_);
                }
                else supply_ = 1.0f;
                for (int b = 0; b < kBands; ++b)
                {
                    logF_[b] += freqCoef_ * (std::log(kFreqs[set][b] * capMul) - logF_[b]);
                    float f = std::exp(logF_[b]) * lfoMul_;
                    if (bend && bCross > 0.0f) f *= std::exp(bCross * 2.2f * clampf(lastWet_, -0.7f, 0.7f) * ((b & 1) ? -1.0f : 1.0f));
                    f = clampf(f, 20.0f, 0.42f * fs_);
                    const float g = std::tan(3.14159265f * f / fs_);
                    const float kk = (set == 0 && b == 0) ? 1.1f : k;    // band 1 of the bass set is a gentle low-pass
                    const float a1 = 1.0f / (1.0f + g * (g + kk));
                    a1_[b] = a1; a2_[b] = g * a1; a3_[b] = g * g * a1;
                }
            }
            --ctrl_;

            // --- gains ---
            pre_ += gainCoef_ * (preT - pre_);
            post_ += gainCoef_ * (postT - post_);
            dry_ += gainCoef_ * (dryT - dry_);
            wet_ += gainCoef_ * (wetT - wet_);
            out_ += gainCoef_ * (outT - out_);
            spread_ += gainCoef_ * (spread - spread_);

            // --- drive ---
            float d[2];
            d[0] = adaa_[0].tick(xl * pre_) * post_;
            d[1] = adaa_[1].tick(xr * pre_) * post_;
            for (int c = 0; c < 2; ++c) { dc_[c] += dcCoef_ * (d[c] - dc_[c]); d[c] -= dc_[c]; }

            // --- filters x envelopes x faders ---
            float wl = 0.0f, wr = 0.0f, seed = 0.0f;
            if (bend && bSqueal > 0.0f) seed = (rnd() - 0.5f) * 0.0006f * bSqueal;
            for (int b = 0; b < kBands; ++b)
            {
                const float e = steady ? env_[b].hold(envSmooth_) : env_[b].tick(attDu, dk, swell, envSmooth_);
                fader_[b] += gainCoef_ * (faderT[b] - fader_[b]);
                const bool shelf = set == 0 && b == 0;
                const float norm = shelf ? 0.75f : (1.0f / q) * comp;
                const float gain = e * fader_[b] * norm * supply_;
                const float pan = (b & 1) ? spread_ : -spread_;
                float bp, lp;
                svf_[0][b].tick(d[0] + seed, a1_[b], a2_[b], a3_[b], bp, lp);
                wl += (shelf ? lp : bp) * gain * (1.0f - pan);
                svf_[1][b].tick(d[1] + seed, a1_[b], a2_[b], a3_[b], bp, lp);
                wr += (shelf ? lp : bp) * gain * (1.0f + pan);
            }
            wl *= kMakeup; wr *= kMakeup;
            lastWet_ = 0.5f * (wl + wr);

            // --- level: filtering and resonance never make it louder than what came in (Output and Level still can) ---
            const float ml = d[0] * dry_ + wl * wet_, mr = d[1] * dry_ + wr * wet_;
            // measured on the mono sum, so SPREAD cannot change the gain (mono-safe)
            const float xm = 0.5f * (xl + xr), mm = 0.5f * (ml + mr), pi = xm * xm, pm = mm * mm;
            eIn_ += (pi > eIn_ ? govAtt_ : govRelIn_) * (pi - eIn_);
            eMix_ += (pm > eMix_ ? govAtt_ : govRelMix_) * (pm - eMix_);
            if (--govCtrl_ < 0)
            {
                govCtrl_ = kCtrl - 1;
                govT_ = s_.governor ? std::min(1.0f, std::sqrt((eIn_ + 1.0e-9f) / (eMix_ + 1.0e-9f))) : 1.0f;
            }
            gov_ += govSmooth_ * (govT_ - gov_);
            const float l = limit(ml * gov_ * out_);
            const float r = limit(mr * gov_ * out_);

            // --- footswitch: a short crossfade, and the input itself when it is off ---
            if (engage_ != engTarget)
                engage_ = engTarget > engage_ ? std::min(1.0f, engage_ + engageStep_) : std::max(0.0f, engage_ - engageStep_);
            if (engage_ <= 0.0f) { outL[i] = xl; outR[i] = xr; }
            else if (engage_ >= 1.0f) { outL[i] = l; outR[i] = r; }
            else { outL[i] = xl + engage_ * (l - xl); outR[i] = xr + engage_ * (r - xr); }
        }

        // keep state finite whatever came in
        if (!std::isfinite(lastWet_) || !std::isfinite(dc_[0]) || !std::isfinite(dc_[1])) reset();
    }

private:
    static constexpr float kMakeup = 7.0f;

    static inline float limit(float x)
    {
        const float a = std::fabs(x);
        if (a <= 0.72f) return x;
        const float o = a - 0.72f, y = 0.72f + 0.17f * o / (0.17f + o);
        return x < 0.0f ? -y : y;
    }

    float rnd()
    {
        rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
        return (float)(rng_ & 0xFFFFFF) * (1.0f / 16777216.0f);
    }

    void trigger(int64_t step, int pattern, int set, float stumble, float rot, float addr, float starve)
    {
        ratchetAt_ = -1.0;
        int64_t read = step;
        int pat = pattern;
        if (addr > 0.0f)
        {
            if ((step & 3) == 0)
            {
                addrOffset_ = rnd() < addr ? (int)(rnd() * 13.0f) : 0;
                addrPat_ = rnd() < addr * 0.6f ? 1 + (int)(rnd() * 11.0f) : 0;
            }
            read += addrOffset_;
            if (addrPat_ > 0) pat = addrPat_;
        }
        if (stumble > 0.0f)
        {
            if (rnd() < stumble * 0.45f) read -= 1 + (int)(rnd() * 3.0f);       // trips and repeats an earlier step
            if (rnd() < stumble * 0.45f) ratchetAt_ = pos_ + 0.25 + 0.5 * (double)rnd();   // and fires again off the grid
        }
        const blpat::Pattern& p = (set ? blpat::kMids : blpat::kBass)[pat];
        const int len = (int)std::strlen(p.row[0]);
        const int64_t m = ((read % len) + len) % len;
        for (int b = 0; b < kBands; ++b)
        {
            bool on = p.row[b][m] == 'x';
            if (rot > 0.0f && rnd() < rot * 0.22f) on = !on;
            if (starve > 0.0f && on && rnd() < starve * 0.3f) on = false;
            mask_[b] = on;
            if (on && pat != 0) env_[b].trigger();
        }
    }

    float fs_ = 48000.0f;
    Settings s_;
    Svf svf_[2][kBands];
    Envelope env_[kBands];
    Adaa adaa_[2];
    float eIn_ = 0.0f, eMix_ = 0.0f, gov_ = 1.0f, govT_ = 1.0f, govAtt_ = 0.0f, govRelIn_ = 0.0f, govRelMix_ = 0.0f, govSmooth_ = 0.0f;
    int govCtrl_ = 0;
    float a1_[kBands] = {}, a2_[kBands] = {}, a3_[kBands] = {}, logF_[kBands] = {}, fader_[kBands] = {};
    bool mask_[kBands] = {};
    float dc_[2] = { 0.0f, 0.0f };
    double pos_ = 0.0, ratchetAt_ = -1.0;
    int64_t lastStep_ = INT64_MIN;
    float stepLen_ = 6000.0f, lfoPhase_ = 0.0f, lfoMul_ = 1.0f;
    float gainCoef_ = 0.01f, envSmooth_ = 0.02f, freqCoef_ = 0.01f, engageStep_ = 0.002f, dcCoef_ = 0.001f;
    float pre_ = 0.6f, post_ = 1.6f, dry_ = 0.0f, wet_ = 1.0f, out_ = 1.0f, spread_ = 0.0f, engage_ = 1.0f;
    float supply_ = 1.0f, supplyTarget_ = 1.0f, lastWet_ = 0.0f;
    uint32_t rng_ = 1;
    int ctrl_ = 0, addrOffset_ = 0, addrPat_ = 0;
    bool fresh_ = true, wasPlaying_ = false;
};
}
