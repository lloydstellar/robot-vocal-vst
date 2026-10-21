// Temporary: renders the speech chip twenty times with junk in freed memory in
// between and reports where its frames differ from the first round.
#include "dsp/Lpc.h"
#include "voice/chip/Chip.h"
#include "voice/retro/Retro.h"

#include <cstdio>
#include <memory>
#include <vector>

using namespace rv;

namespace
{
    void dirtyTheHeap (int round)
    {
        std::vector<std::vector<double>> blocks;
        for (int size = 16; size < 400'000; size = size * 3 / 2 + round)
            blocks.emplace_back (static_cast<std::size_t> (size), round % 2 == 0 ? 1.0e30 : -0.37 * round);
    }
}

int main()
{
    constexpr int rate = 48'000;
    const auto retro = std::make_shared<const RetroEngine>();
    TimedPhones phones;
    std::int64_t t = 0;
    for (auto ph : { Ph::AA, Ph::EH, Ph::IY, Ph::UW })
    {
        TimedPhone p;
        p.ph = ph;
        p.start = t;
        p.end = t + rate * 3 / 10;
        p.stressed = true;
        p.pitchHz = 100.0;
        p.syllable = p.word = static_cast<int> (t / (rate * 4 / 10));
        p.lineStart = t == 0;
        p.vowel = true;
        phones.push_back (p);
        t += rate * 4 / 10;
    }
    std::vector<chip::Frame> first;
    int differing = 0;
    for (int round = 0; round < 20; ++round)
    {
        dirtyTheHeap (round);
        const auto speech = retro->render (phones, "retro/desktop", rate, 1);
        const auto low = resampler::convert (speech.samples, rate, chip::rate);
        const auto spans = SpellEngine::spans (phones, speech.origin, rate, static_cast<int> (speech.samples.size()));
        const auto frames = chip::encode (low, static_cast<double> (chip::rate) / rate, spans, chip::Tables::tms5100());
        if (round == 0)
        {
            first = frames;
            continue;
        }
        for (std::size_t i = 0; i < frames.size(); ++i)
        {
            const auto& a = first[i];
            const auto& b = frames[i];
            if (a.energy == b.energy && a.k == b.k)
                continue;
            ++differing;
            if (differing > 12)
                break;
            std::printf ("round %d frame %zu/%zu at %.0f voiced %d silent %d: energy %d/%d k", round, i, frames.size(), spans[i].at, spans[i].voiced ? 1 : 0,
                spans[i].silent ? 1 : 0, a.energy, b.energy);
            for (std::size_t j = 0; j < 10; ++j)
                std::printf (" %d/%d", a.k[j], b.k[j]);
            std::printf ("\n");
        }
    }
    std::printf ("%s: %d differing frames\n", differing == 0 ? "STABLE" : "UNSTABLE", differing);
    return 0;
}
