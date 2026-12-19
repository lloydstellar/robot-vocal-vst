#include "voice/kitten/Signal.h"

#include <algorithm>
#include <cmath>
#include <complex>

namespace rv::kitten::signal
{
    namespace
    {
        using Complex = std::complex<double>;
        constexpr double pi = 3.14159265358979323846;

        /** The modified Bessel function I0, for the Kaiser window. */
        double besselI0 (double x)
        {
            double sum = 1.0, term = 1.0;
            for (int k = 1; k < 200; ++k)
            {
                term *= (x / (2.0 * k)) * (x / (2.0 * k));
                sum += term;
                if (term < sum * 1e-17)
                    break;
            }
            return sum;
        }

        double sinc (double x) { return x == 0.0 ? 1.0 : std::sin (pi * x) / (pi * x); }
    }

    std::vector<Section> butter (int order, Band band, double low, double high, double rate)
    {
        /* SciPy: analog prototype, prewarped band edges at fs = 2, the band transform, then the bilinear transform */
        std::vector<Complex> poles;
        for (int m = -order + 1; m < order; m += 2)
            poles.push_back (-std::exp (Complex (0.0, pi * m / (2.0 * order))));
        const auto warp = [rate] (double hz) { return 4.0 * std::tan (pi * (2.0 * hz / rate) / 2.0); };
        double gain = 1.0;
        std::vector<Complex> analog;
        int zerosAtOne = 0, zerosAtMinusOne = 0;
        if (band == Band::lowPass)
        {
            const double w = warp (low);
            for (const auto& p : poles)
                analog.push_back (p * w);
            gain = std::pow (w, order);
            zerosAtMinusOne = order;
        }
        else if (band == Band::highPass)
        {
            const double w = warp (low);
            Complex product = 1.0;
            for (const auto& p : poles)
            {
                analog.push_back (w / p);
                product *= -p;
            }
            gain = (1.0 / product).real();
            zerosAtOne = order;
        }
        else
        {
            const double w1 = warp (low), w2 = warp (high);
            const double w0 = std::sqrt (w1 * w2), bw = w2 - w1;
            for (const auto& p : poles)
            {
                const auto q = p * bw / 2.0;
                const auto root = std::sqrt (q * q - w0 * w0);
                analog.push_back (q + root);
                analog.push_back (q - root);
            }
            gain = std::pow (bw, order);
            zerosAtOne = order;
            zerosAtMinusOne = order;
        }

        /* bilinear: z = (4 + s) / (4 - s); the analog zeros at 0 land on 1 */
        Complex numerator = 1.0, denominator = 1.0;
        for (int i = 0; i < zerosAtOne && band != Band::lowPass; ++i)
            numerator *= 4.0;
        std::vector<Complex> digital;
        for (const auto& p : analog)
        {
            denominator *= 4.0 - p;
            digital.push_back ((4.0 + p) / (4.0 - p));
        }
        gain *= (numerator / denominator).real();

        /* one section per pair of conjugate poles, each with two of the zeros */
        std::vector<Section> sections;
        std::vector<double> zeros;
        zeros.insert (zeros.end(), static_cast<std::size_t> (zerosAtOne), 1.0);
        zeros.insert (zeros.end(), static_cast<std::size_t> (zerosAtMinusOne), -1.0);
        std::sort (zeros.begin(), zeros.end());
        std::size_t z = 0;
        for (const auto& p : digital)
        {
            if (p.imag() <= 0.0)
                continue;
            Section s;
            /* a band-pass section gets one zero at 1 and one at -1, the others two alike */
            const double za = zeros[z], zb = band == Band::bandPass ? zeros[zeros.size() - 1 - z] : zeros[z + 1];
            z += band == Band::bandPass ? 1 : 2;
            s.b0 = 1.0;
            s.b1 = -(za + zb);
            s.b2 = za * zb;
            s.a1 = -2.0 * p.real();
            s.a2 = std::norm (p);
            sections.push_back (s);
        }
        if (! sections.empty())
        {
            sections.front().b0 *= gain;
            sections.front().b1 *= gain;
            sections.front().b2 *= gain;
        }
        return sections;
    }

    std::vector<double> filtfilt (const std::vector<Section>& filter, const std::vector<double>& x)
    {
        const auto n = x.size();
        const auto edge = static_cast<std::size_t> (3 * (2 * filter.size() + 1));
        if (filter.empty() || n <= edge)
            return x;

        /* odd extension: 2 x[0] - x[edge..1] in front, 2 x[n-1] - x[n-2..n-1-edge] behind */
        std::vector<double> ext;
        ext.reserve (n + 2 * edge);
        for (std::size_t i = edge; i >= 1; --i)
            ext.push_back (2.0 * x.front() - x[i]);
        ext.insert (ext.end(), x.begin(), x.end());
        for (std::size_t i = 2; i <= edge + 1; ++i)
            ext.push_back (2.0 * x.back() - x[n - i]);

        /* the state each section would be in after a long run of a constant (scipy.signal.sosfilt_zi) */
        std::vector<std::pair<double, double>> zi;
        double scale = 1.0;
        for (const auto& s : filter)
        {
            const double c0 = s.b1 - s.a1 * s.b0, c1 = s.b2 - s.a2 * s.b0;
            const double z0 = (c0 + c1) / (1.0 + s.a1 + s.a2);
            zi.emplace_back (scale * z0, scale * (c1 - s.a2 * z0));
            scale *= (s.b0 + s.b1 + s.b2) / (1.0 + s.a1 + s.a2);
        }
        const auto run = [&] (std::vector<double>& v) {
            const double first = v.front();
            for (std::size_t k = 0; k < filter.size(); ++k)
            {
                const auto& s = filter[k];
                double z0 = zi[k].first * first, z1 = zi[k].second * first;
                for (auto& value : v)
                {
                    const double in = value, out = s.b0 * in + z0;
                    z0 = s.b1 * in - s.a1 * out + z1;
                    z1 = s.b2 * in - s.a2 * out;
                    value = out;
                }
            }
        };
        run (ext);
        std::reverse (ext.begin(), ext.end());
        run (ext);
        std::reverse (ext.begin(), ext.end());
        return { ext.begin() + static_cast<std::ptrdiff_t> (edge), ext.begin() + static_cast<std::ptrdiff_t> (edge + n) };
    }

    std::vector<double> third (const std::vector<double>& x)
    {
        /* scipy.signal.firwin (61, 1 / 3, window = ('kaiser', 5.0)), scaled to unity at 0 Hz */
        constexpr int taps = 61, half = 30;
        static const auto h = [] {
            std::vector<double> c (taps);
            double sum = 0.0;
            for (int i = 0; i < taps; ++i)
            {
                const double m = i - half, r = m / half;
                c[static_cast<std::size_t> (i)] = sinc (m / 3.0) / 3.0 * besselI0 (5.0 * std::sqrt (std::max (0.0, 1.0 - r * r))) / besselI0 (5.0);
                sum += c[static_cast<std::size_t> (i)];
            }
            for (auto& v : c)
                v /= sum;
            return c;
        }();
        const auto n = static_cast<std::ptrdiff_t> (x.size());
        std::vector<double> y (static_cast<std::size_t> ((n + 2) / 3));
        for (std::ptrdiff_t j = 0; j < static_cast<std::ptrdiff_t> (y.size()); ++j)
        {
            double sum = 0.0;
            for (std::ptrdiff_t i = 0; i < taps; ++i)
            {
                const auto at = 3 * j + half - i;
                if (at >= 0 && at < n)
                    sum += h[static_cast<std::size_t> (i)] * x[static_cast<std::size_t> (at)];
            }
            y[static_cast<std::size_t> (j)] = sum;
        }
        return y;
    }

    double median (std::vector<double> v)
    {
        if (v.empty())
            return 0.0;
        std::sort (v.begin(), v.end());
        const auto mid = v.size() / 2;
        return v.size() % 2 == 1 ? v[mid] : (v[mid - 1] + v[mid]) / 2.0;
    }

    double interp (double x, const std::vector<double>& xs, const std::vector<double>& ys)
    {
        if (xs.empty())
            return 0.0;
        if (x < xs.front())
            return ys.front();
        if (x >= xs.back())
            return ys.back();
        const auto j = static_cast<std::size_t> (std::upper_bound (xs.begin(), xs.end(), x) - xs.begin()) - 1;
        return ys[j] + (ys[j + 1] - ys[j]) * (x - xs[j]) / (xs[j + 1] - xs[j]);
    }
}
