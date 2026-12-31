// TapTestSignal.cpp - development only. Known, quiet signals:
//   SINE     L 997 Hz, R 1499 Hz, -30 dBFS
//   NOISE    independent xorshift white noise per channel, peak -30 dBFS
//   IMPULSE  one-sample clicks of -20 dBFS: L every 22050 frames, R 1000 frames later
//   COUNT    L = (n mod 65536) steps of 2^-23, R = its negative: shows any lost or repeated frame
#include "mpc_plugin.h"

class TapTestSignal : public mpc::Plugin
{
public:
    enum { kUnused, kSignal };
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Tap Test Signal"; i.vendor = "Shostak"; i.uniqueId = MPC_FOURCC('S', 'n', 'T', 'S'); i.version = 100;
        return i;
    }
    TapTestSignal() : mpc::Plugin(makeInfo())
    {
        addParam(mpc::floatParam("unused", "Unused", 0, 1, 0));   // the host writes to parameter 0 on every prepare
        addParam(mpc::choiceParam("signal", "Signal", {"OFF", "SINE", "NOISE", "IMPULSE", "COUNT"}, 0));
    }
    void process(mpc::ProcessContext& ctx) override
    {
        const int sig = getInt(kSignal);
        float* L = ctx.outputs[0]; float* R = ctx.outputs[1];
        const double w = 6.283185307179586 / ctx.sampleRate;
        for (int i = 0; i < ctx.numFrames; ++i, ++n_)
        {
            float l = 0, r = 0;
            switch (sig)
            {
                case 1: l = 0.0316228f * (float)std::sin(pl_); r = 0.0316228f * (float)std::sin(pr_);
                        pl_ = std::fmod(pl_ + 997.0 * w, 6.283185307179586); pr_ = std::fmod(pr_ + 1499.0 * w, 6.283185307179586); break;
                case 2: l = noise(a_); r = noise(b_); break;
                case 3: { const uint64_t p = n_ % 22050; l = p == 0 ? 0.1f : 0.0f; r = p == 1000 ? 0.1f : 0.0f; break; }
                case 4: l = (float)(n_ & 65535) / 8388608.0f; r = -l; break;
                default: l = ctx.inputs[0][i]; r = ctx.inputs[1][i]; break;
            }
            L[i] = l; R[i] = r;
        }
    }
private:
    static float noise(uint32_t& s) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return 0.0316228f * (float)((int32_t)s / 2147483648.0); }
    uint64_t n_ = 0; double pl_ = 0, pr_ = 0; uint32_t a_ = 0x12345678u, b_ = 0x9abcdef1u;
};
MPC_PLUGIN_ENTRY(TapTestSignal)
