// Framework-free checks. Build: g++ -std=c++17 -O2 Tests/engine_test.cpp -o engine_test
#include "../Source/Engine.h"
#include <cstdio>
#include <cstdint>
using namespace deburr;
constexpr int sr = 48000, L = sr * 2;
static std::vector<float> signal (double noise, double tone)
{
    std::vector<float> x (L); std::int64_t seed = 1;
    for (int i = 0; i < L; ++i)
    {
        seed = (seed * 16807) % 2147483647;
        x[i] = (float) (noise * (seed / 2147483647.0 * 2 - 1) + tone * std::sin (2 * 3.14159265358979323846 * 3000 * i / sr));
    }
    return x;
}
static std::vector<float> run (const std::vector<float>& x, Params p, int* lat = nullptr)
{
    Engine e; e.configure (p); e.prepare (sr);
    auto y = x;
    for (int i = 0; i < L; i += 128) e.process (y.data() + i, nullptr, nullptr, nullptr, std::min (128, L - i));
    if (lat) *lat = e.latency();
    return y;
}
static double rmsDb (const std::vector<float>& y, const std::vector<float>& x)
{
    double a = 0, b = 0; for (int i = sr; i < L; ++i) { a += y[i] * y[i]; b += x[i] * x[i]; }
    return 10 * std::log10 (a / b);
}
int main()
{
    int fails = 0;
    const auto x = signal (0.05, 0.25), noise = signal (0.1, 0);
    for (auto q : { Quality::Eco, Quality::Normal, Quality::High })
    {
        Params p; p.depth = 0; p.quality = q; int n = 0; auto y = run (x, p, &n);
        double err = 0; for (int i = 2 * n; i < L; ++i) err = std::max (err, (double) std::abs (y[i] - x[i - n]));
        std::printf ("identity error %g (latency %d)\n", err, n); fails += err > 1e-6;
    }
    for (bool hard : { false, true })
    {
        Params p; p.hard = hard;
        const double t = rmsDb (run (x, p), x), nz = rmsDb (run (noise, p), noise);
        std::printf ("%s: resonant %.1f dB, noise only %.1f dB\n", hard ? "hard" : "soft", t, nz);
        fails += ! (t < -6 && nz > -1.5);
    }
    // curve shapes and cut slopes
    {
        Band b; b.freq = 1000; b.sens = 6;
        b.shape = Shape::BandShelf;  fails += std::abs (bandDb (b, 1000) - 6) > 0.01 || std::abs (bandDb (b, 8000)) > 0.1;
        b.shape = Shape::BandReject; fails += bandDb (b, 1000) > -40 || std::abs (bandDb (b, 16000)) > 0.1;
        b.shape = Shape::LowCut;
        for (double s : { 6.0, 12.0, 24.0, 48.0 }) { b.slope = s; fails += std::abs (bandDb (b, 500) + s) > 0.01; }
    }
    std::printf (fails ? "FAILED\n" : "all passed\n");
    return fails;
}
