#include "text/Syllabifier.h"

#include "text/TextUtil.h"

#include <set>

namespace rv::syllabifier
{
    namespace
    {
        const std::set<std::vector<Ph>>& onsets()
        {
            static const auto table = [] {
                std::set<std::vector<Ph>> out;
                for (const char* onset : { "P R", "P L", "B R", "B L", "T R", "D R", "K R", "K L", "G R", "G L", "F R", "F L", "TH R", "SH R",
                         "T W", "D W", "K W", "G W", "S W", "TH W",
                         "P Y", "B Y", "K Y", "G Y", "F Y", "V Y", "M Y", "HH Y",
                         "S P", "S T", "S K", "S M", "S N", "S L", "S F",
                         "S P R", "S P L", "S T R", "S K R", "S K W", "S K L", "S P Y", "S K Y" })
                {
                    std::vector<Ph> cluster;
                    for (const auto& name : splitWords (onset))
                        cluster.push_back (*phonemeFromName (name));
                    out.insert (cluster);
                }
                return out;
            }();
            return table;
        }

        bool sonorant (Ph ph)
        {
            const auto m = manner (ph);
            return m == Manner::nasal || m == Manner::liquid || m == Manner::glide;
        }
    }

    bool isOnset (const std::vector<Ph>& cluster)
    {
        if (cluster.empty())
            return true;
        if (cluster.size() == 1)
            return cluster[0] != Ph::NG;
        return onsets().contains (cluster);
    }

    std::vector<SyllablePhones> split (const Phones& phones)
    {
        if (phones.empty())
            return {};
        std::vector<int> vowels;
        for (int i = 0; i < static_cast<int> (phones.size()); ++i)
            if (isVowel (phones[static_cast<std::size_t> (i)].ph))
                vowels.push_back (i);
        if (vowels.empty())
        {
            /* "hmm", "shh": one syllable around its most sonorous sound */
            int core = 0;
            for (int i = 0; i < static_cast<int> (phones.size()); ++i)
                if (sonorant (phones[static_cast<std::size_t> (i)].ph))
                {
                    core = i;
                    break;
                }
            return { { phones, core } };
        }
        std::vector<int> starts (vowels.size(), 0);
        for (std::size_t v = 1; v < vowels.size(); ++v)
        {
            const int clusterStart = vowels[v - 1] + 1;
            std::vector<Ph> cluster;
            for (int i = clusterStart; i < vowels[v]; ++i)
                cluster.push_back (phones[static_cast<std::size_t> (i)].ph);
            std::size_t coda = 0;
            while (coda <= cluster.size() && ! isOnset (std::vector<Ph> (cluster.begin() + static_cast<long> (coda), cluster.end())))
                ++coda;
            starts[v] = clusterStart + static_cast<int> (coda);
        }
        std::vector<SyllablePhones> out;
        for (std::size_t v = 0; v < vowels.size(); ++v)
        {
            const int end = v + 1 < vowels.size() ? starts[v + 1] : static_cast<int> (phones.size());
            Phones part (phones.begin() + starts[v], phones.begin() + end);
            out.push_back ({ part, vowels[v] - starts[v] });
        }
        return out;
    }
}
