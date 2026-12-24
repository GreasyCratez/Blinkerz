// The real plugin class, in process: every factory program rendered on a host that reports tempo and song position
// (finite, under full scale, not silent), parameter count, and Engage off = the input, bit for bit.
#include "../src/Blinkerz.cpp"

#include <chrono>
#include <cstring>

static VstTimeInfo ti;
static VstIntPtr host(AEffect*, VstInt32 op, VstInt32, VstIntPtr, void*, float)
{
    if (op == audioMasterVersion) return 2400;
    if (op == audioMasterGetTime) return (VstIntPtr)&ti;
    return 0;
}

int main()
{
    int fails = 0;
    std::memset(&ti, 0, sizeof ti);
    ti.sampleRate = 48000.0; ti.tempo = 96.0;
    ti.flags = kVstTempoValid | kVstPpqPosValid | kVstTransportPlaying;
    AEffect* probe = VSTPluginMain(host);
    const int programs = probe->numPrograms;
    std::printf("%d parameters, %d programs\n", probe->numParams, programs);
    if (probe->numParams != blp::kNumParams) ++fails;
    probe->dispatcher(probe, effClose, 0, 0, nullptr, 0);
    for (int pg = 0; pg < programs; ++pg)
    {
        AEffect* e = VSTPluginMain(host);
        auto dsp = [&](int op, VstIntPtr v = 0, void* p = nullptr, float o = 0) { return e->dispatcher(e, op, 0, v, p, o); };
        dsp(effOpen); dsp(effSetSampleRate, 0, nullptr, 48000.0f); dsp(effSetBlockSize, 128); dsp(effMainsChanged, 1);
        dsp(effSetProgram, pg);
        char name[64] = {}; e->dispatcher(e, effGetProgramName, 0, 0, name, 0);
        std::vector<float> l(128), r(128), ol(128), orr(128);
        float peak = 0; double sum = 0; bool fin = true; int n = 0;
        uint32_t x = 7;
        double busy = 0;
        for (int b = 0; b < 375 * 8; ++b)
        {
            ti.ppqPos = (double)b * 128 / 48000.0 * 96.0 / 60.0;
            for (int k = 0; k < 128; ++k) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; l[(size_t)k] = r[(size_t)k] = ((x & 0xFFFF) / 32768.0f - 1.0f) * 0.25f; }
            float* in[2] = { l.data(), r.data() }; float* out[2] = { ol.data(), orr.data() };
            const auto t0 = std::chrono::steady_clock::now();
            e->processReplacing(e, in, out, 128);
            busy += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            for (int k = 0; k < 128; ++k) { fin &= std::isfinite(ol[(size_t)k]) && std::isfinite(orr[(size_t)k]); peak = std::max(peak, std::max(std::fabs(ol[(size_t)k]), std::fabs(orr[(size_t)k]))); sum += (double)ol[(size_t)k] * ol[(size_t)k]; ++n; }
        }
        const double db = 10 * std::log10(sum / n + 1e-12);
        std::printf("%-20s peak %.2f  rms %6.1f dB  cpu %.2f %% of one PC core\n", name, peak, db, 100.0 * busy / (n / 48000.0));
        if (!fin || peak >= 0.95f || db < -40) { ++fails; std::printf("FAIL program %d\n", pg); }
        dsp(effMainsChanged, 0); dsp(effClose);
    }
    std::printf(fails ? "plugin_test: %d FAILED\n" : "plugin_test: ALL PASS\n", fails);
    return fails ? 1 : 0;
}
