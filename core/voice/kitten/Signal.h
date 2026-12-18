#pragma once

#include <vector>

/*
 * The few filters the toy voice's encoder needs, made the way SciPy makes them
 * (butter, sosfiltfilt, resample_poly), because the voice was tuned by ear on a
 * prototype that used SciPy.
 */
namespace rv::kitten::signal
{
    /** One second-order section: (b0 + b1 z^-1 + b2 z^-2) / (1 + a1 z^-1 + a2 z^-2). */
    struct Section
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    };

    enum class Band { lowPass, highPass, bandPass };

    /** A Butterworth filter of even [order] at [rate] Hz (a band-pass has twice that); [high] only for a band-pass. */
    std::vector<Section> butter (int order, Band band, double low, double high, double rate);

    /** Filters [x] forwards and backwards, with SciPy's odd extension at both ends and its steady start. */
    std::vector<double> filtfilt (const std::vector<Section>& filter, const std::vector<double>& x);

    /** [x] at a third of its rate, through SciPy's Kaiser-windowed low-pass of 61 taps. */
    std::vector<double> third (const std::vector<double>& x);

    /** The median as NumPy takes it: the mean of the middle two of an even count, 0 for none. */
    double median (std::vector<double> v);

    /** NumPy's interp: [x] on the line through the points ([xs], [ys]), [xs] rising. */
    double interp (double x, const std::vector<double>& xs, const std::vector<double>& ys);
}
