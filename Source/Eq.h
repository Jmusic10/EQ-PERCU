// Motor DSP de EQ Perc: C++ puro (sin JUCE) para poder probarlo por separado.
#pragma once
#include <algorithm>
#include <cmath>
#include <complex>

namespace eq {
constexpr int kBands = 24;
constexpr double kPi = 3.14159265358979323846;
enum Type { Bell, LowShelf, HighShelf, LowCut, HighCut, Notch, BandPass, Tilt, AllPass, FlatTilt };
enum Place { Stereo, Left, Right, Mid, Side };

struct Settings {
    bool on = false;
    int type = Bell, slope = 1, place = Stereo;
    double freq = 1000, gain = 0, q = 0.707;
    bool dyn = false;
    double thresh = -24, attack = 10, release = 120, range = -6, ratio = 4;
};

// SVF TPT (topología de A. Simper). first = sección de un polo (6 dB/oct)
struct Coef { double g = 0.1, k = 1, m0 = 1, m1 = 0, m2 = 0; bool first = false; };
struct Design { int n = 0; Coef c[8]; };

inline Design design(int type, double freq, double gainDb, double q, int slope, double fs) {
    static const int orders[8] = {1, 2, 3, 4, 6, 8, 12, 16};
    Design d;
    const double g = std::tan(kPi * std::clamp(freq, 10.0, fs * 0.49) / fs);
    const double A = std::pow(10.0, gainDb / 40.0), k = 1.0 / q;
    if (type == LowCut || type == HighCut) {
        const bool hp = type == LowCut;
        const int order = orders[std::clamp(slope, 0, 7)];
        for (int i = 0; i < order / 2; ++i) {
            double sq = 1.0 / (2.0 * std::sin((2 * i + 1) * kPi / (2.0 * order)));
            if (i == 0) sq *= q / 0.7071;            // Q controla la resonancia
            const double sk = 1.0 / sq;
            d.c[d.n++] = {g, sk, hp ? 1.0 : 0.0, hp ? -sk : 0.0, hp ? -1.0 : 1.0, false};
        }
        if (order % 2) d.c[d.n++] = {g, 1, hp ? 1.0 : 0.0, 0, hp ? -1.0 : 1.0, true};
        return d;
    }
    if (type == FlatTilt) {            // 8 shelves suaves repartidos: pendiente casi constante
        const double a = std::pow(10.0, gainDb / 320.0), sk = 2.0;
        for (int i = 0; i < 8; ++i) {
            const double gi = std::tan(kPi * std::min(30.0 * std::pow(600.0, i / 7.0), fs * 0.45) / fs);
            Coef c{gi * std::sqrt(a), sk, a * a, sk * (1 - a) * a, 1 - a * a, false};
            c.m0 /= a; c.m1 /= a; c.m2 /= a;
            d.c[d.n++] = c;
        }
        return d;
    }
    Coef c{g, k, 1, 0, 0, false};
    switch (type) {
        case Bell:      c.k = k / A; c.m1 = c.k * (A * A - 1); break;
        case LowShelf:  c.g = g / std::sqrt(A); c.m1 = k * (A - 1); c.m2 = A * A - 1; break;
        case HighShelf:
        case Tilt:      c.g = g * std::sqrt(A); c.m0 = A * A; c.m1 = k * (1 - A) * A; c.m2 = 1 - A * A;
                        if (type == Tilt) { c.m0 /= A; c.m1 /= A; c.m2 /= A; }
                        break;
        case Notch:     c.m1 = -k; break;
        case BandPass:  c.m0 = 0; c.m1 = k; break;
        case AllPass:   c.m1 = -2 * k; break;
        default: break;
    }
    d.c[d.n++] = c;
    return d;
}

// Respuesta exacta del filtro digital (la misma que procesa el audio)
inline std::complex<double> response(const Design& d, double f, double fs) {
    std::complex<double> h{1.0, 0.0};
    const double w = std::tan(kPi * std::min(f, fs * 0.4999) / fs);
    for (int i = 0; i < d.n; ++i) {
        const auto& c = d.c[i];
        const std::complex<double> s{0.0, w / c.g};
        h *= c.first ? c.m0 + c.m2 / (1.0 + s) : c.m0 + (c.m1 * s + c.m2) / (s * s + c.k * s + 1.0);
    }
    return h;
}

struct Filter {
    double z[8][2][2] = {};
    void reset() { *this = Filter(); }
    double process(const Design& d, double x, int ch) {
        for (int i = 0; i < d.n; ++i) {
            const auto& c = d.c[i];
            double& s1 = z[i][ch][0]; double& s2 = z[i][ch][1];
            if (c.first) {
                const double v = (x - s1) * c.g / (1 + c.g), lp = v + s1;
                s1 = lp + v;
                x = c.m0 * x + c.m2 * lp;
            } else {
                const double a1 = 1 / (1 + c.g * (c.g + c.k)), a2 = c.g * a1, a3 = c.g * a2;
                const double v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
                s1 = 2 * v1 - s1; s2 = 2 * v2 - s2;
                x = c.m0 * x + c.m1 * v1 + c.m2 * v2;
            }
        }
        return x;
    }
};

class Band {
public:
    Settings target;
    double dynDb = 0;

    void prepare(double sampleRate) { fs = sampleRate; wet = 0; counter = 0; filter.reset(); det.reset(); env = 0; dynDb = 0; }

    void process(double& l, double& r) {
        const bool same = cur.type == target.type && cur.slope == target.slope && cur.place == target.place;
        if (wet <= 0) {
            if (!target.on) return;
            cur = target; filter.reset(); det.reset(); env = 0; counter = 0;
        }
        const bool want = target.on && (wet <= 0 || same);   // fundido al cambiar de tipo
        if (counter-- <= 0) { control(); counter = 15; }
        const double step = 1.0 / (0.008 * fs);
        wet = std::clamp(wet + (want ? step : -step), 0.0, 1.0);

        const double m = 0.5 * (l + r), s = 0.5 * (l - r);
        if (cur.dyn) detect(cur.place == Left ? l : cur.place == Right ? r : cur.place == Side ? s : m);
        auto run = [&](double x, int ch) { return x + wet * (filter.process(d, x, ch) - x); };
        switch (cur.place) {
            case Left:  l = run(l, 0); break;
            case Right: r = run(r, 1); break;
            case Mid:   { const double y = run(m, 0); l = y + s; r = y - s; } break;
            case Side:  { const double y = run(s, 0); l = m + y; r = m - y; } break;
            default:    l = run(l, 0); r = run(r, 1); break;
        }
    }

private:
    Settings cur;
    Design d, detD;
    Filter filter, det;
    double fs = 48000, wet = 0, env = 0;
    int counter = 0;

    void detect(double x) {
        const double in = std::abs(det.process(detD, x, 0));
        const double ms = in > env ? cur.attack : cur.release;
        env = in + std::exp(-1.0 / (0.001 * ms * fs)) * (env - in);
    }
    void control() {
        const double a = 1 - std::exp(-16.0 / (0.02 * fs));
        cur.freq *= std::pow(target.freq / cur.freq, a);
        cur.gain += a * (target.gain - cur.gain);
        cur.q += a * (target.q - cur.q);
        cur.dyn = target.dyn && (cur.type == Bell || cur.type == LowShelf || cur.type == HighShelf);
        cur.thresh = target.thresh; cur.attack = target.attack; cur.release = target.release;
        cur.range = target.range; cur.ratio = target.ratio;
        dynDb = 0;
        if (cur.dyn) {
            const int dt = cur.type == LowShelf ? HighCut : cur.type == HighShelf ? LowCut : BandPass;
            detD = design(dt, cur.freq, 0, std::max(cur.q, 0.7), 1, fs);
            const double over = 20 * std::log10(env + 1e-9) - cur.thresh;
            if (over > 0)
                dynDb = std::copysign(std::min(std::abs(cur.range), over * (1 - 1 / cur.ratio)), cur.range);
        }
        d = design(cur.type, cur.freq, cur.gain + dynDb, cur.q, cur.slope, fs);
    }
};
} // namespace eq
