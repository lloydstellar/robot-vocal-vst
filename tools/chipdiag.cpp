// Temporary: the SPELLER voice stage by stage (Flite's kal at the analysis
// pitch, resampled, encoded, spoken), as numbers to compare between machines.
#include "dsp/Lpc.h"
#include "voice/chip/Chip.h"
#include "voice/native/NativeVoices.h"

#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

using namespace rv;

namespace
{
    double rms (const std::vector<float>& x, std::size_t from, std::size_t to)
    {
        double s = 0.0;
        for (auto i = from; i < to && i < x.size(); ++i)
            s += static_cast<double> (x[i]) * x[i];
        return to > from ? std::sqrt (s / static_cast<double> (to - from)) : 0.0;
    }
}

int main()
{
    constexpr int rate = 48'000;
    const auto flite = std::make_shared<const FliteEngine>();
    TimedPhones phones;
    std::int64_t t = 0;
    int syllable = 0;
    for (auto ph : { Ph::HH, Ph::AH, Ph::L, Ph::OW, Ph::R, Ph::OW, Ph::B, Ph::AA, Ph::T })
    {
        TimedPhone p;
        p.ph = ph;
        p.start = t;
        p.end = t + rate * 12 / 100;
        p.stressed = true;
        p.pitchHz = 100.0;
        p.syllable = p.word = syllable;
        p.lineStart = t == 0;
        p.vowel = ph == Ph::AH || ph == Ph::OW || ph == Ph::AA;
        if (p.vowel)
            ++syllable;
        phones.push_back (p);
        t += rate * 12 / 100;
    }
    const auto speech = flite->render (phones, "flite/kal", rate, 1);
    std::printf ("speech %zu samples origin %lld\n", speech.samples.size(), static_cast<long long> (speech.origin));
    for (std::size_t from = 0; from < speech.samples.size(); from += 4800)
        std::printf ("speech rms %zu %.6f\n", from, rms (speech.samples, from, from + 4800));
    const auto low = resampler::convert (speech.samples, rate, chip::rate);
    std::printf ("low %zu rms %.6f\n", low.size(), rms (low, 0, low.size()));
    const auto spans = SpellEngine::spans (phones, speech.origin, rate, static_cast<int> (speech.samples.size()));
    const auto frames = chip::encode (low, static_cast<double> (chip::rate) / rate, spans, chip::Tables::tms5100());
    for (std::size_t i = 0; i < frames.size(); ++i)
    {
        std::printf ("frame %zu at %.0f voiced %d energy %d k", i, spans[i].at, frames[i].voiced ? 1 : 0, frames[i].energy);
        for (auto k : frames[i].k)
            std::printf (" %d", k);
        std::printf ("\n");
    }
    const auto out = chip::speak (frames, static_cast<int> (speech.samples.size()), rate, chip::Tables::tms5100(), 1);
    for (std::size_t from = 0; from < out.size(); from += 4800)
        std::printf ("out rms %zu %.6f\n", from, rms (out, from, from + 4800));
    return 0;
}
