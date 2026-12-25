#include "../Source/Eq.h"
#include <cstdio>
#include <cstdlib>
using namespace eq;
int main() {
    const double fs = 48000; int fails = 0, cases = 0; double worst = 0;
    for (int type = 0; type <= FlatTilt; ++type)
    for (int slope = 0; slope < 8; ++slope)
    for (double f : {100.0, 700.0, 1000.0, 3000.0}) {
        Band b; b.prepare(fs);
        b.target.on = true; b.target.type = type; b.target.slope = slope;
        b.target.freq = 1000; b.target.gain = 9; b.target.q = 1.2;
        double peak = 0;
        for (int i = 0; i < 96000; ++i) {
            double x = std::sin(2 * kPi * f * i / fs), l = x, r = x;
            b.process(l, r);
            if (i > 72000) peak = std::max(peak, std::abs(l));
        }
        const double want = std::abs(response(design(type, 1000, 9, 1.2, slope, fs), f, fs));
        const double err = std::abs(peak - want) / std::max(want, 0.01);
        worst = std::max(worst, err); ++cases; if (err > 0.02) ++fails;
    }
    // Automatización aleatoria: no debe haber NaN ni explosiones
    Band b[kBands]; for (auto& x : b) x.prepare(fs);
    std::srand(1); auto rnd = [] { return std::rand() / double(RAND_MAX); };
    double maxOut = 0; bool finite = true;
    for (int i = 0; i < 960000; ++i) {
        if (i % 512 == 0) { auto& t = b[std::rand() % kBands].target;
            t.on = rnd() > 0.3; t.type = std::rand() % 10; t.slope = std::rand() % 8; t.place = std::rand() % 5;
            t.freq = 20 * std::pow(1000.0, rnd()); t.gain = rnd() * 24 - 12; t.q = 0.3 + rnd() * 5; t.dyn = rnd() > 0.5; }
        double l = 0.02 * (rnd() - 0.5), r = 0.02 * (rnd() - 0.5);
        for (auto& x : b) x.process(l, r);
        finite = finite && std::isfinite(l) && std::isfinite(r); maxOut = std::max(maxOut, std::abs(l));
    }
    std::printf("casos=%d fallos=%d errorMax=%.4f finito=%d picoEstres=%.3f\n", cases, fails, worst, finite, maxOut);
}
