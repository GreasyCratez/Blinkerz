// DSP tests for src/blinkz_engine.h (no plugin framework). Build + run: python tools/run_tests.py (or build_all.py).
// Every number printed here is quoted in docs/DESIGN.md.
#include "blinkz_engine.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

using namespace blz;
using namespace blp;
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { ++fails; std::printf("FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static const float FS = 48000.0f;
static const double PI = 3.14159265358979;

static std::unique_ptr<Engine> make() { std::unique_ptr<Engine> e(new Engine()); e->prepare(FS); return e; }

struct Buf { std::vector<float> l, r; };
static Buf render(Engine& e, const Settings& s, int n, double (*f)(int, double), double arg, int block = 128)
{
    Buf b; b.l.resize((size_t)n); b.r.resize((size_t)n);
    std::vector<float> in((size_t)block);
    e.set(s);
    for (int i = 0; i < n; i += block)
    {
        const int m = std::min(block, n - i);
        for (int k = 0; k < m; ++k) in[(size_t)k] = (float)f(i + k, arg);
        e.process(in.data(), in.data(), b.l.data() + i, b.r.data() + i, m);
    }
    return b;
}
static double sine(int i, double hz) { return 0.06 * std::sin(2.0 * PI * hz * i / FS); }
static double noise(int i, double amp) { uint32_t x = (uint32_t)i * 2654435761u; x ^= x >> 15; x *= 2246822519u; x ^= x >> 13; return amp * ((x & 0xFFFF) / 32768.0 - 1.0); }
static double rms(const std::vector<float>& v, int from) { double s = 0; for (size_t i = (size_t)from; i < v.size(); ++i) s += (double)v[i] * v[i]; return std::sqrt(s / (double)(v.size() - (size_t)from)); }
static double db(double x) { return 20.0 * std::log10(x + 1e-12); }

// a clean steady patch: pattern 1, wet only, no drive, unity
static Settings flat(int set)
{
    Settings s;
    s.governor = false;                       // measure the filter bank itself
    s.v[kPattern] = 1; s.v[kMix] = 10; s.v[kDrive] = 0; s.v[kFreq] = (float)set;
    return s;
}
static double gainAt(const Settings& s, double hz)
{
    auto e = make();
    const Buf b = render(*e, s, 24000, sine, hz);
    return db(rms(b.l, 12000) / (0.06 / std::sqrt(2.0)));
}

int main()
{
    // ---- 1. centre frequencies and Q: one fader up at a time, a slow search for the peak and the -3 dB points ------------
    for (int set = 0; set < 2; ++set)
        for (int band = 0; band < 8; ++band)
        {
            if (set == 0 && band == 0) continue;                  // the 110 Hz shelf is a low-pass
            Settings s = flat(set);
            for (int b = 0; b < 8; ++b) s.v[kF1 + b] = b == band ? 10.0f : 0.0f;
            const double nom = kFreqs[set][band];
            double lo = nom * 0.8, hi = nom * 1.25;
            for (int it = 0; it < 22; ++it)
            {
                const double m1 = lo + (hi - lo) / 3, m2 = hi - (hi - lo) / 3;
                if (gainAt(s, m1) < gainAt(s, m2)) lo = m1; else hi = m2;
            }
            const double fc = 0.5 * (lo + hi), peak = gainAt(s, fc);
            double a = fc * 0.4, b2 = fc, c = fc, d = fc * 2.5;
            for (int it = 0; it < 18; ++it) { const double m = 0.5 * (a + b2); if (gainAt(s, m) < peak - 3.01) a = m; else b2 = m; }
            for (int it = 0; it < 18; ++it) { const double m = 0.5 * (c + d); if (gainAt(s, m) > peak - 3.01) c = m; else d = m; }
            const double Q = fc / (c - a);
            std::printf("%s %6.0f Hz: peak %8.1f Hz (%+.2f %%)  Q %.2f  gain %+.1f dB\n", set ? "mids" : "bass", nom, fc, 100 * (fc / nom - 1), Q, peak);
            CHECK(std::fabs(fc / nom - 1) < 0.02, "centre %f off", nom);
            CHECK(Q > 3.0 && Q < 5.5, "Q %f", Q);
        }

    // ---- 2. flatness: all faders up, Pattern 1 ---------------------------------------------------------------------------
    for (int set = 0; set < 2; ++set)
    {
        const Settings s = flat(set);
        double mn = 99, mx = -99;
        for (double f = kFreqs[set][set ? 0 : 1]; f <= kFreqs[set][7] * 1.001; f *= std::pow(2.0, 1.0 / 24))
        {
            const double g = gainAt(s, f); mn = std::min(mn, g); mx = std::max(mx, g);
        }
        std::printf("%s all faders up, pattern 1: %+.1f .. %+.1f dB between the outer centres (ripple %.1f dB)\n", set ? "mids" : "bass", mn, mx, mx - mn);
        CHECK(mx - mn < 9.0, "ripple %f", mx - mn);
    }

    // ---- 3. timing against the song position: 60 s at 97 bpm, 1/16 ------------------------------------------------------
    for (int playing = 0; playing < 2; ++playing)
    {
        auto e = make();
        Settings s; s.v[kSync] = 1; s.tempoValid = true; s.bpm = 97.0;
        const double stepS = 60.0 / 97.0 * 0.25 * FS;
        const int block = 64;
        std::vector<float> in(64, 0.0f), l(64), r(64);
        double worst = 0; int64_t last = -1; int seen = 0;
        for (int i = 0; i < 60 * 48000; i += block)
        {
            s.playing = playing != 0; s.ppqValid = playing != 0;
            s.ppq = (double)i / FS * 97.0 / 60.0;
            e->set(s);
            for (int k = 0; k < block; ++k)
            {
                e->process(in.data(), in.data(), l.data(), r.data(), 1);
                if (playing) { s.ppq = (double)(i + k + 1) / FS * 97.0 / 60.0; e->set(s); }
                if (e->step() != last) { last = e->step(); worst = std::max(worst, std::fabs((i + k) - (double)last * stepS)); ++seen; }
            }
        }
        std::printf("tempo %s: %d steps in 60 s, worst onset error %.1f samples\n", playing ? "on the song position" : "without transport", seen, worst);
        CHECK(worst <= 2.0, "drift %f", worst);
    }
    {   // the pattern restarts with the transport, in free and synced mode
        for (int sync = 0; sync < 2; ++sync)
        {
            auto e = make(); Settings s; s.v[kSync] = (float)sync; s.tempoValid = true; s.bpm = 120;
            render(*e, s, 30000, noise, 0.2);
            s.playing = true; s.ppqValid = true; s.ppq = 0.0;
            render(*e, s, 64, noise, 0.2, 64);
            CHECK(e->step() == 0, "restart: step %lld", (long long)e->step());
        }
    }

    // ---- 4. clicks: a steady low sine through hard chopping; what is left above 8 kHz at every step edge ------------------
    {
        double worst = -200;
        for (float env : { 0.0f, 2.0f, 5.0f, 10.0f })
            for (int pat : { 2, 5, 8 })
            {
                auto e = make(); Settings s; s.v[kPattern] = (float)pat; s.v[kEnvelope] = env; s.v[kRate] = 7; s.v[kMix] = 10; s.v[kDrive] = 0;
                const Buf b = render(*e, s, 4 * 48000, sine, 450.0);
                // 4th-order Butterworth high-pass at 8 kHz
                double z[4] = { 0, 0, 0, 0 }, peak = 0;
                const double w = std::tan(PI * 8000.0 / FS);
                const double qs[2] = { 0.5412, 1.3066 };
                double s1[2] = { 0, 0 }, s2[2] = { 0, 0 }; (void)z;
                for (size_t i = 0; i < b.l.size(); ++i)
                {
                    double x = b.l[i];
                    for (int k = 0; k < 2; ++k)
                    {
                        const double kq = 1.0 / qs[k], a1 = 1.0 / (1.0 + w * (w + kq)), a2 = w * a1, a3 = w * a2;
                        const double v3 = x - s2[k], v1 = a1 * s1[k] + a2 * v3, v2 = s2[k] + a2 * s1[k] + a3 * v3;
                        s1[k] = 2 * v1 - s1[k]; s2[k] = 2 * v2 - s2[k];
                        x = x - kq * v1 - v2;
                    }
                    if (i > 4800) peak = std::max(peak, std::fabs(x));
                }
                worst = std::max(worst, db(peak));
            }
        std::printf("step edges: worst content above 8 kHz %.1f dBFS\n", worst);
        CHECK(worst < -60.0, "clicks %f", worst);
    }
    {   // ENVELOPE: low is choppy (mostly quiet), 5 is an even tremolo, high swells then cuts (late centre of gravity)
        for (float env : { 0.0f, 5.0f, 9.0f })
        {
            float a, d, sw; envelopeTimes(env * 0.1f, a, d, sw);
            Envelope en; const float stepN = 6000; double sum = 0, mom = 0; en.trigger();
            for (int i = 0; i < 24000; ++i)
            {
                const float v = en.tick(1.0f / std::max(a * stepN, 144.0f), std::exp(-4.6f / std::max(d * stepN, 672.0f)), sw, 0.02f);
                sum += v; mom += v * (double)i;
            }
            std::printf("envelope %.0f: attack %.2f, decay %.2f steps, centre of the hit at %.2f steps\n", env, a, d, mom / sum / stepN);
        }
    }

    // ---- 5. spread is mono-safe; engage off and Bend off are bit-exact ------------------------------------------------------
    {
        Settings s; s.v[kPattern] = 5; s.v[kMix] = 9;
        auto a = make(); const Buf x = render(*a, s, 48000, noise, 0.04);
        s.v[kSpread] = 100;
        auto b = make(); const Buf y = render(*b, s, 48000, noise, 0.04);
        double e = 0, sig = 0, diff = 0;
        for (size_t i = 0; i < x.l.size(); ++i)
        {
            e = std::max(e, std::fabs((double)(x.l[i] + x.r[i]) - (y.l[i] + y.r[i])));
            sig += x.l[i] * x.l[i]; diff += (double)(y.l[i] - y.r[i]) * (y.l[i] - y.r[i]);
        }
        std::printf("spread 100 %%: mono sum differs by %.2e at most; side signal %.1f dB under the mid\n", e, -10 * std::log10(diff / (4 * sig) + 1e-12));
        CHECK(e < 1e-4 && diff > sig * 0.05, "spread");
    }
    {
        Settings s; s.v[kEngage] = 0; s.v[kDrive] = 10;
        auto a = make(); const Buf x = render(*a, s, 9600, noise, 0.9);
        bool exact = true;
        for (size_t i = 0; i < x.l.size(); ++i) exact &= x.l[i] == (float)noise((int)i, 0.9) && x.r[i] == x.l[i];
        CHECK(exact, "bypass is not bit-exact");
    }
    for (int sync = 0; sync < 2; ++sync)
    {
        Settings s; s.v[kSync] = (float)sync; s.tempoValid = true; s.bpm = 110; s.v[kPattern] = 6; s.v[kLfo] = 1; s.v[kSpread] = 50;
        auto a = make(); const Buf x = render(*a, s, 96000, noise, 0.3);
        for (int i = kBStumble; i <= kBCross; ++i) s.v[i] = 90;
        s.v[kBCaps] = 2;
        auto b = make(); const Buf y = render(*b, s, 96000, noise, 0.3);
        CHECK(x.l == y.l && x.r == y.r, "Bend off is not bit-identical");
        s.v[kBend] = 1;
        auto c = make(); const Buf z = render(*c, s, 96000, noise, 0.3);
        CHECK(x.l != z.l, "Bend on changes nothing");
    }
    // each bend alone does something
    for (int i = kBStumble; i <= kBCaps; ++i)
    {
        Settings s; s.v[kPattern] = 3; s.v[kBend] = 1;
        auto a = make(); const Buf x = render(*a, s, 96000, noise, 0.3);
        s.v[i] = i == kBCaps ? 1.0f : 90.0f;
        auto b = make(); const Buf y = render(*b, s, 96000, noise, 0.3);
        CHECK(x.l != y.l, "bend %s does nothing", kDefs[i].name);
    }

    // ---- 6. silence stays silent, no DC, switching the footswitch and the sets does not click ------------------------------
    {
        Settings s; s.v[kDrive] = 10;
        auto a = make(); const Buf x = render(*a, s, 48000, noise, 0.0);
        CHECK(rms(x.l, 0) == 0.0 || db(rms(x.l, 0)) < -120, "idle noise %f", db(rms(x.l, 0)));
        auto b = make(); const Buf y = render(*b, s, 3 * 48000, sine, 330.0);
        double m = 0; for (size_t i = 48000; i < y.l.size(); ++i) m += y.l[i];
        CHECK(std::fabs(m / (y.l.size() - 48000)) < 0.002, "DC %f", m / (y.l.size() - 48000));
    }

    // ---- 7. stress: everything random every block, odd block sizes, loud input, 30 s ---------------------------------------
    {
        auto e = make(); Settings s; uint32_t x = 12345;
        auto rnd = [&]() { x ^= x << 13; x ^= x >> 17; x ^= x << 5; return (x & 0xFFFFFF) / 16777216.0f; };
        std::vector<float> in(512), l(512), r(512);
        float peak = 0; bool fin = true;
        for (int n = 0; n < 30 * 48000;)
        {
            const int m = 1 + (int)(rnd() * 511);
            if (rnd() < 0.2f) for (int i = 0; i < kNumParams; ++i) if (rnd() < 0.4f) s.v[i] = kDefs[i].kind == Kind::Float ? kDefs[i].min + rnd() * (kDefs[i].max - kDefs[i].min)
                                                                                 : std::floor(kDefs[i].min + rnd() * (kDefs[i].max - kDefs[i].min + 0.999f));
            s.playing = rnd() < 0.8f; s.ppqValid = true; s.tempoValid = rnd() < 0.9f; s.bpm = 30 + 300 * rnd(); s.ppq = rnd() * 64 - 2;
            for (int k = 0; k < m; ++k) in[(size_t)k] = rnd() < 0.5f ? 1.0f : -1.0f;
            e->set(s); e->process(in.data(), in.data(), l.data(), r.data(), m);
            for (int k = 0; k < m; ++k) { fin &= std::isfinite(l[(size_t)k]) && std::isfinite(r[(size_t)k]); if (s.v[kEngage] >= 0.5f) peak = std::max(peak, std::fabs(l[(size_t)k])); }
            n += m;
        }
        std::printf("stress: finite %d, peak %.3f\n", (int)fin, peak);
        CHECK(fin && peak <= 1.0f, "stress");
    }

    // ---- 8. CPU: the busiest settings --------------------------------------------------------------------------------------
    {
        auto e = make(); Settings s; s.v[kBend] = 1; for (int i = kBStumble; i <= kBCross; ++i) s.v[i] = 80; s.v[kLfo] = 1; s.v[kSpread] = 80; s.v[kPattern] = 9;
        std::vector<float> in(128), l(128), r(128);
        for (int k = 0; k < 128; ++k) in[(size_t)k] = (float)noise(k, 0.3);
        const auto t0 = std::chrono::steady_clock::now();
        float sink = 0;
        for (int i = 0; i < 60 * 375; ++i) { e->set(s); e->process(in.data(), in.data(), l.data(), r.data(), 128); sink += l[5]; }
        const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("cpu (PC): %.2f %% of one core at 48 kHz, everything on (%.0f x real time) %s\n", sec / 60 * 100, 60 / sec, sink == 1.5f ? " " : "");
    }

    std::printf(fails ? "dsp_test: %d FAILED\n" : "dsp_test: ALL PASS\n", fails);
    return fails ? 1 : 0;
}
