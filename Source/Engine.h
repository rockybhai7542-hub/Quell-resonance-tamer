// Deburr DSP engine: STFT resonance suppressor. Plain C++17, no framework dependency.
// configure() and process() never allocate after construction, so both are safe on the audio thread.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace deburr {

enum class Shape { Bell, LowShelf, HighShelf, Tilt, LowCut, HighCut, BandShelf, BandReject };
enum class Quality { Eco, Normal, High };

struct Band { Shape shape = Shape::Bell; bool on = true; double freq = 1000, sens = 0, q = 1, balance = 0; double slope = 24; /* cuts only, dB per octave */ };

struct Params {
    bool hard = false, midSide = true, delta = false, bypass = false, autoGain = false, sidechain = false;
    double depth = 5, sharpness = 5, selectivity = 4, attack = 3, release = 4;
    double link = 100, balance = 0, mix = 100, trimDb = 0;
    Quality quality = Quality::Normal;
    bool offline = false;   // offline render
    bool renderHq = true;   // denser overlap while rendering, same latency
    int listen = -1;        // band solo, -1 = off
    std::array<Band, 6> bands {{
        { Shape::LowCut, true, 60, 0, 1, 0 },  { Shape::Bell, true, 250, 0, 1, 0 },
        { Shape::Bell, true, 1200, 0, 1, 0 },  { Shape::Bell, true, 3500, 4, 1, 0 },
        { Shape::Bell, true, 7500, 0, 1, 0 },  { Shape::HighCut, true, 18000, 0, 1, 0 } }};
};

// Order of the shape menu in the plugin.
inline Shape shapeFromChoice (int i)
{
    constexpr Shape shapes[] = { Shape::Bell, Shape::LowShelf, Shape::HighShelf, Shape::Tilt, Shape::BandShelf, Shape::BandReject };
    return shapes[std::clamp (i, 0, 5)];
}

// Weighting of one band in dB. It steers detection and never filters the audio.
inline double bandDb (const Band& b, double f)
{
    if (! b.on) return 0;
    const double x = std::log2 (f / b.freq);
    switch (b.shape)
    {
        case Shape::LowCut:    return x >= 0 ? 0 : std::max (-60.0, b.slope * x);
        case Shape::HighCut:   return x <= 0 ? 0 : std::max (-60.0, -b.slope * x);
        case Shape::LowShelf:  return b.sens / (1 + std::exp (4 * x * b.q));
        case Shape::HighShelf: return b.sens / (1 + std::exp (-4 * x * b.q));
        case Shape::Tilt:      return b.sens * std::tanh (x * b.q / 2);
        case Shape::BandShelf:  return b.sens / (1 + std::pow (x * b.q * 1.2, 8.0));
        case Shape::BandReject: return -48 * std::exp (-2 * (x * b.q) * (x * b.q));   // leaves this area alone
        case Shape::Bell:      break;
    }
    return b.sens * std::exp (-2 * (x * b.q) * (x * b.q));
}

class Engine {
public:
    static constexpr int maxN = 4096, maxH = maxN / 2 + 1, maxHop = maxN / 4;

    Engine()
    {
        for (auto* v : { &win, &kre, &kim }) v->assign (maxN, 0);
        cosT.assign (maxN / 2, 0); sinT.assign (maxN / 2, 0);
        for (int c = 0; c < 2; ++c)
        {
            for (auto* v : { &in[c], &key[c], &ola[c], &olaDry[c], &re[c], &im[c] }) v->assign (maxN, 0);
            for (auto* v : { &outQ[c], &dryQ[c] }) v->assign (maxHop, 0);
            for (auto* v : { &db[c], &red[c], &applied[c], &weight[c] }) v->assign (maxH, 0);
        }
        raw.assign (maxH, 0); tmp.assign (maxH, 0); listenMask.assign (maxH, 0); pre.assign (maxH + 1, 0);
        meterInput.assign (maxH, -200); meterRed.assign (maxH, 0);
    }

    static int fftSizeFor (Quality q) { return q == Quality::High ? 4096 : 2048; }
    int latency() const { return N; }
    int fftSize() const { return N; }

    void prepare (double sampleRate) { sr = sampleRate; N = 0; configure (p); }

    void configure (const Params& next)
    {
        p = next;
        const int newN = fftSizeFor (p.quality);
        const int newHop = ((p.offline && p.renderHq) || p.quality == Quality::High) ? newN / 8 : newN / 4;
        if (newN != N || newHop != hop) layout (newN, newHop);
        computeWeights();
    }

    // Processes in place. l/r are the main channels (r may be null), kl/kr the sidechain (may be null).
    void process (float* l, float* r, const float* kl, const float* kr, int numSamples)
    {
        const bool stereo = r != nullptr;
        const bool ms = stereo && p.midSide;
        const double trim = std::pow (10.0, p.trimDb / 20), mix = p.mix / 100;
        const int offset = N - hop;

        for (int n = 0; n < numSamples; ++n)
        {
            double a = l[n], b = stereo ? r[n] : 0.0;
            double ka = kl ? kl[n] : 0.0, kb = kr ? kr[n] : ka;
            if (ms)
            {
                const double m = (a + b) / 2, s = (a - b) / 2; a = m; b = s;
                const double km = (ka + kb) / 2, ks = (ka - kb) / 2; ka = km; kb = ks;
            }
            const int i = pos;
            in[0][offset + i] = a; key[0][offset + i] = ka;
            if (stereo) { in[1][offset + i] = b; key[1][offset + i] = kb; }

            double res[2] = { 0, 0 };
            for (int c = 0; c < (stereo ? 2 : 1); ++c)
            {
                const double wet = outQ[c][i], dry = dryQ[c][i];
                const double comp = p.autoGain ? gainComp : 1.0;
                if (p.bypass)           res[c] = dry;
                else if (p.listen >= 0) res[c] = wet;
                else if (p.delta)       res[c] = dry - wet;
                else                    res[c] = wet * trim * comp * mix + dry * (1 - mix);
            }
            l[n] = (float) (ms ? res[0] + res[1] : res[0]);
            if (stereo) r[n] = (float) (ms ? res[0] - res[1] : res[1]);

            if (++pos == hop) { pos = 0; frame (stereo ? 2 : 1); }
        }
    }

    // Latest frame, for the display. Read on the audio thread only.
    const std::vector<double>& inputSpectrumDb() const { return meterInput; }
    const std::vector<double>& reductionDb() const { return meterRed; }

private:
    void layout (int newN, int newHop)
    {
        N = newN; hop = newHop; pos = 0; gainComp = 1;
        constexpr double pi = 3.14159265358979323846;
        for (int i = 0; i < N; ++i) win[i] = std::sin (pi * (i + 0.5) / N);
        for (int i = 0; i < N / 2; ++i) { cosT[i] = std::cos (2 * pi * i / N); sinT[i] = std::sin (2 * pi * i / N); }
        norm = 2.0 * hop / N;
        for (int c = 0; c < 2; ++c)
            for (auto* v : { &in[c], &key[c], &ola[c], &olaDry[c], &outQ[c], &dryQ[c], &red[c] })
                std::fill (v->begin(), v->end(), 0.0);
    }

    void computeWeights()
    {
        const int H = N / 2 + 1;
        for (int i = 0; i < H; ++i)
        {
            const double f = std::max (10.0, i * sr / N);
            double a = 0, b = 0;
            for (const auto& band : p.bands)
            {
                const double d = bandDb (band, f);
                const bool cut = band.shape == Shape::LowCut || band.shape == Shape::HighCut;
                const double lean = cut ? 0 : band.balance / 100;
                a += d - (lean > 0 ? lean * 12 : 0);
                b += d + (lean < 0 ? lean * 12 : 0);
            }
            weight[0][i] = std::pow (2.0, a / 6); weight[1][i] = std::pow (2.0, b / 6);

            if (p.listen >= 0 && p.listen < 6)
            {
                const auto& lb = p.bands[(size_t) p.listen];
                const double x = std::log2 (f / lb.freq);
                const double oct = lb.shape == Shape::Bell ? 0.8 / lb.q : 1.2;
                listenMask[i] = lb.shape == Shape::LowCut  ? (x < 0 ? 1 : 0)
                              : lb.shape == Shape::HighCut ? (x > 0 ? 1 : 0)
                              : std::exp (-2 * (x / oct) * (x / oct));
            }
        }
    }

    void fft (std::vector<double>& xr, std::vector<double>& xi, bool inverse)
    {
        for (int i = 1, j = 0; i < N; ++i)
        {
            int bit = N >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) { std::swap (xr[i], xr[j]); std::swap (xi[i], xi[j]); }
        }
        for (int len = 2; len <= N; len <<= 1)
        {
            const int step = N / len, half = len >> 1;
            for (int i = 0; i < N; i += len)
                for (int k = 0; k < half; ++k)
                {
                    const double c = cosT[k * step], s = inverse ? sinT[k * step] : -sinT[k * step];
                    const int a = i + k, b = a + half;
                    const double tr = xr[b] * c - xi[b] * s, ti = xr[b] * s + xi[b] * c;
                    xr[b] = xr[a] - tr; xi[b] = xi[a] - ti; xr[a] += tr; xi[a] += ti;
                }
        }
        if (inverse) for (int i = 0; i < N; ++i) { xr[i] /= N; xi[i] /= N; }
    }

    // Average of src over +-oct/2 octaves around each bin.
    void smooth (const std::vector<double>& src, std::vector<double>& dst, double oct, int minBins)
    {
        const int H = N / 2 + 1;
        const double ratio = std::pow (2.0, oct / 2);
        pre[0] = 0;
        for (int i = 0; i < H; ++i) pre[i + 1] = pre[i] + src[i];
        for (int i = 0; i < H; ++i)
        {
            const int lo = std::max (0, std::min (i - minBins, (int) std::floor (i / ratio)));
            const int hi = std::min (H - 1, std::max (i + minBins, (int) std::ceil (i * ratio)));
            dst[i] = (pre[hi + 1] - pre[lo]) / (hi - lo + 1);
        }
    }

    void analyse (int channels)
    {
        const int H = N / 2 + 1;
        const double sharp = p.sharpness / 10, selec = p.selectivity / 10, ref = N / 4.0;
        const double hopSec = hop / sr;

        for (int c = 0; c < channels; ++c)
        {
            smooth (db[c], tmp, 1.6 - 1.3 * sharp, 4 + (int) std::floor ((1 - sharp) * 4 + 0.5));
            const double threshold = selec * 14 + (p.hard ? 0 : 2);
            const double bal = channels == 2 ? p.balance / 100 : 0.0;
            const double chBal = c == 0 ? 1 - std::max (0.0, bal) : 1 + std::min (0.0, bal);

            for (int i = 0; i < H; ++i)
            {
                const double level = 20 * std::log10 (std::pow (10.0, db[c][i] / 20) / ref + 1e-12);
                const double peak = db[c][i] - tmp[i];
                double ex = peak - threshold;
                if (p.hard) // hard mode also follows level
                    ex = ex * 1.3 + std::max (0.0, level + 45) * 0.25 * std::clamp (peak / 6, 0.0, 1.0);
                const double gate = std::clamp ((level + 84) / 18, 0.0, 1.0);
                raw[i] = std::max (0.0, ex) * (p.depth / 8) * weight[c][i] * chBal * gate;
            }
            smooth (raw, tmp, 0.03 + (1 - sharp) * 0.3, 1);
            const double ceiling = p.hard ? 48.0 : 24.0;
            for (int i = 0; i < H; ++i)
            {
                const double target = std::min (ceiling, tmp[i] * (1.4 + (1 - sharp)));
                const double f = std::max (50.0, i * sr / N);
                const double scale = std::pow (1000 / f, 0.4); // faster at high frequencies
                const double ta = 0.0004 * std::pow (2.0, p.attack * 0.9) * scale;
                const double tr = 0.006 * std::pow (2.0, p.release * 0.75) * scale;
                const double cur = red[c][i];
                red[c][i] = target + (cur - target) * std::exp (-hopSec / (target > cur ? ta : tr));
            }
        }

        const double link = channels == 2 ? p.link / 100 : 0.0;
        for (int i = 0; i < H; ++i)
        {
            const double m = channels == 2 ? std::max (red[0][i], red[1][i]) : red[0][i];
            for (int c = 0; c < channels; ++c) applied[c][i] = red[c][i] + (m - red[c][i]) * link;
        }
    }

    void frame (int channels)
    {
        const int H = N / 2 + 1;
        for (int c = 0; c < channels; ++c)
        {
            for (int i = 0; i < N; ++i) { re[c][i] = in[c][i] * win[i]; im[c][i] = 0; }
            fft (re[c], im[c], false);
            const std::vector<double>* sr_ = &re[c];
            const std::vector<double>* si_ = &im[c];
            if (p.sidechain)
            {
                for (int i = 0; i < N; ++i) { kre[i] = key[c][i] * win[i]; kim[i] = 0; }
                fft (kre, kim, false);
                sr_ = &kre; si_ = &kim;
            }
            for (int i = 0; i < H; ++i)
                db[c][i] = 10 * std::log10 ((*sr_)[i] * (*sr_)[i] + (*si_)[i] * (*si_)[i] + 1e-12);
        }
        analyse (channels);

        std::fill (meterInput.begin(), meterInput.end(), -200.0);
        std::fill (meterRed.begin(), meterRed.end(), 0.0);
        double eIn = 0, eOut = 0;
        for (int c = 0; c < channels; ++c)
        {
            for (int i = 0; i < N; ++i) olaDry[c][i] += in[c][i] * win[i] * win[i] * norm;
            for (int i = 0; i < H; ++i)
            {
                const double g = std::pow (10.0, -applied[c][i] / 20);
                const double pw = re[c][i] * re[c][i] + im[c][i] * im[c][i];
                eIn += pw; eOut += pw * g * g;
                meterInput[i] = std::max (meterInput[i], 20 * std::log10 (std::sqrt (pw) / (N / 4.0) + 1e-9));
                meterRed[i] = std::max (meterRed[i], applied[c][i]);
                const double h = p.listen >= 0 ? (1 - g) * listenMask[i] : g;
                re[c][i] *= h; im[c][i] *= h;
                if (i > 0 && i < N / 2) { re[c][N - i] *= h; im[c][N - i] *= h; }
            }
            fft (re[c], im[c], true);
            for (int i = 0; i < N; ++i) ola[c][i] += re[c][i] * win[i] * norm;
        }
        if (eIn > 1e-6) gainComp += (std::min (4.0, std::sqrt (eIn / (eOut + 1e-12))) - gainComp) * 0.05;

        for (int c = 0; c < channels; ++c)
        {
            std::copy (ola[c].begin(), ola[c].begin() + hop, outQ[c].begin());
            std::copy (olaDry[c].begin(), olaDry[c].begin() + hop, dryQ[c].begin());
            for (auto* b : { &ola[c], &olaDry[c] })
            {
                std::copy (b->begin() + hop, b->begin() + N, b->begin());
                std::fill (b->begin() + (N - hop), b->begin() + N, 0.0);
            }
            std::copy (in[c].begin() + hop, in[c].begin() + N, in[c].begin());
            std::copy (key[c].begin() + hop, key[c].begin() + N, key[c].begin());
        }
    }

    Params p;
    double sr = 48000, norm = 0.5, gainComp = 1;
    int N = 0, hop = 0, pos = 0;
    std::vector<double> win, cosT, sinT, kre, kim, raw, tmp, listenMask, pre, meterInput, meterRed;
    std::vector<double> in[2], key[2], ola[2], olaDry[2], outQ[2], dryQ[2], re[2], im[2], db[2], red[2], applied[2], weight[2];
};

} // namespace deburr
