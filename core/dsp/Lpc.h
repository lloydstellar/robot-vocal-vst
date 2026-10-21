#pragma once

#include <vector>

namespace rv
{
    /** Linear prediction: the all-pole filter that describes a short stretch of speech. */
    namespace lpc
    {
        /** Prediction filter a[0..order] (a[0] = 1), reflection coefficients k[1..order], and the remaining error energy. */
        struct Result
        {
            std::vector<double> a;
            std::vector<double> k;
            double error = 0.0;
        };

        /** Autocorrelation method with the Levinson-Durbin recursion; the result is always a stable filter. */
        Result analyze (const std::vector<double>& frame, int order);

        /** The same from an autocorrelation [r] (lags 0 to [order]) worked out elsewhere. */
        Result fromCorrelation (std::vector<double> r, int order);
    }

    /**
     * Sample-rate conversion with a windowed sinc (16 zero crossings, Blackman
     * window). Going down, the cutoff follows the target rate, so nothing folds
     * back. The kernel is tabulated once and read with linear interpolation.
     */
    namespace resampler
    {
        std::vector<float> convert (const std::vector<float>& input, int from, int to);
    }
}
