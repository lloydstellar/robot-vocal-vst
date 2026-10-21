#pragma once

#include <array>
#include <cmath>
#include <numbers>
#include <utility>
#include <vector>

/** Measurements on rendered speech at 48 kHz, for the voice tests. Windows are given by their centre sample. */
namespace analysis
{
    constexpr int rate = 48'000;
    constexpr double pi = std::numbers::pi;

    inline double rms (const std::vector<float>& x, int centre, int n = 1920)
    {
        double sum = 0.0;
        for (int i = centre - n / 2; i < centre + n / 2; ++i)
            sum += static_cast<double> (x[static_cast<std::size_t> (i)]) * x[static_cast<std::size_t> (i)];
        return std::sqrt (sum / n);
    }

    inline double db (double r) { return 20 * std::log10 (r); }

    /** Spectral centroid of a 40 ms window, in Hz. */
    inline double centroid (const std::vector<float>& x, int centre)
    {
        const int n = 1920;
        double num = 0.0, den = 0.0;
        for (int k = 1; k < 400; ++k)
        {
            const double f = k * 20.0;
            double re = 0.0, im = 0.0;
            for (int i = 0; i < n; ++i)
            {
                const double v = x[static_cast<std::size_t> (centre - n / 2 + i)] * (0.5 - 0.5 * std::cos (2 * pi * i / n));
                re += v * std::cos (2 * pi * f * i / rate);
                im -= v * std::sin (2 * pi * f * i / rate);
            }
            const double m = std::hypot (re, im);
            num += f * m;
            den += m;
        }
        return num / den;
    }

    /** F1 and F2 of a 40 ms window: LPC of order 12 after down-sampling to 8 kHz, peaks of its envelope. */
    inline std::pair<double, double> formants (const std::vector<float>& x, int centre)
    {
        const int down = 6;
        const int n = 320;
        std::vector<double> y (n);
        for (int j = 0; j < n; ++j)
        {
            double s = 0.0;
            for (int k = 0; k < down; ++k)
                s += x[static_cast<std::size_t> (centre - n * down / 2 + j * down + k)];
            y[static_cast<std::size_t> (j)] = s / down;
        }
        for (int i = n - 1; i >= 1; --i)
            y[static_cast<std::size_t> (i)] -= 0.9 * y[static_cast<std::size_t> (i - 1)];
        for (int i = 0; i < n; ++i)
            y[static_cast<std::size_t> (i)] *= 0.54 - 0.46 * std::cos (2 * pi * i / (n - 1));
        constexpr int order = 12;
        std::array<double, order + 1> r {}, a {};
        for (int lag = 0; lag <= order; ++lag)
            for (int i = 0; i + lag < n; ++i)
                r[static_cast<std::size_t> (lag)] += y[static_cast<std::size_t> (i)] * y[static_cast<std::size_t> (i + lag)];
        a[0] = 1.0;
        double err = r[0];
        for (int i = 1; i <= order; ++i)
        {
            double acc = r[static_cast<std::size_t> (i)];
            for (int j = 1; j < i; ++j)
                acc += a[static_cast<std::size_t> (j)] * r[static_cast<std::size_t> (i - j)];
            const double k = -acc / err;
            const auto prev = a;
            for (int j = 1; j < i; ++j)
                a[static_cast<std::size_t> (j)] = prev[static_cast<std::size_t> (j)] + k * prev[static_cast<std::size_t> (i - j)];
            a[static_cast<std::size_t> (i)] = k;
            err *= 1 - k * k;
        }
        const double fs = rate / static_cast<double> (down);
        std::vector<std::pair<double, double>> env;
        for (int step = 0; step <= 390; ++step)
        {
            const double f = 100.0 + step * 10.0;
            double re = 0.0, im = 0.0;
            for (int j = 0; j <= order; ++j)
            {
                re += a[static_cast<std::size_t> (j)] * std::cos (2 * pi * f * j / fs);
                im -= a[static_cast<std::size_t> (j)] * std::sin (2 * pi * f * j / fs);
            }
            env.emplace_back (f, 1.0 / std::hypot (re, im));
        }
        std::vector<double> peaks;
        for (std::size_t i = 1; i + 1 < env.size(); ++i)
            if (env[i].second > env[i - 1].second && env[i].second >= env[i + 1].second)
                peaks.push_back (env[i].first);
        return { peaks.size() > 0 ? peaks[0] : 0.0, peaks.size() > 1 ? peaks[1] : 0.0 };
    }

    /** The pitch of a 60 ms window, in Hz, between 50 and 600 Hz: the strongest normalised autocorrelation peak. */
    inline double pitch (const std::vector<float>& x, int centre)
    {
        const int n = 2880;
        const int from = centre - n / 2;
        const int half = n / 2;
        int best = 0;
        double bestR = -1.0;
        std::vector<double> r (rate / 50 + 2, 0.0);
        for (int lag = rate / 600; lag <= rate / 50; ++lag)
        {
            double xy = 0.0, xx = 0.0, yy = 0.0;
            for (int i = 0; i < half; ++i)
            {
                const double a = x[static_cast<std::size_t> (from + i)];
                const double b = x[static_cast<std::size_t> (from + i + lag)];
                xy += a * b;
                xx += a * a;
                yy += b * b;
            }
            r[static_cast<std::size_t> (lag)] = xy / std::sqrt (xx * yy + 1e-30);
        }
        for (int lag = rate / 600 + 1; lag < rate / 50; ++lag)
        {
            /* the first peak that comes close to the best avoids picking a multiple of the period */
            const auto l = static_cast<std::size_t> (lag);
            if (r[l] > r[l - 1] && r[l] >= r[l + 1] && r[l] > bestR + 0.02)
            {
                best = lag;
                bestR = r[l];
            }
        }
        const auto b0 = static_cast<std::size_t> (best);
        const double a = r[b0 - 1], b = r[b0], c = r[b0 + 1];
        const double shift = 0.5 * (a - c) / (a - 2 * b + c);
        return rate / (best + shift);
    }
}
