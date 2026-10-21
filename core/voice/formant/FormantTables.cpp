#include "voice/formant/FormantTables.h"

#include <map>

namespace rv::formant
{
    namespace
    {
        Target vowel (double f1, double f2, double f3)
        {
            Target t;
            t.kind = Kind::vowel;
            t.f1 = f1;
            t.f2 = f2;
            t.f3 = f3;
            return t;
        }

        Target diph (double f1, double f2, double f3, double t1, double t2, double t3)
        {
            Target t = vowel (f1, f2, f3);
            t.kind = Kind::diphthong;
            t.to = std::array<double, 3> { t1, t2, t3 };
            return t;
        }

        /** A consonant target, filled in by [set]. */
        template <typename Setter>
        Target consonant (Kind kind, double f1, double f2, double f3, Setter set)
        {
            Target t;
            t.kind = kind;
            t.f1 = f1;
            t.f2 = f2;
            t.f3 = f3;
            set (t);
            return t;
        }

        std::array<Target, phonemeCount> build()
        {
            std::map<Ph, Target> m;
            m[Ph::IY] = vowel (270, 2290, 3010);
            m[Ph::IH] = vowel (390, 1990, 2550);
            m[Ph::EH] = vowel (530, 1840, 2480);
            m[Ph::AE] = vowel (660, 1720, 2410);
            m[Ph::AA] = vowel (730, 1090, 2440);
            m[Ph::AO] = vowel (570, 840, 2410);
            m[Ph::UH] = vowel (440, 1020, 2240);
            m[Ph::UW] = vowel (300, 870, 2240);
            m[Ph::AH] = vowel (620, 1200, 2550);
            m[Ph::ER] = vowel (490, 1350, 1690);
            m[Ph::EY] = diph (480, 1950, 2550, 330, 2250, 2900);
            m[Ph::AY] = diph (720, 1150, 2450, 380, 2050, 2700);
            m[Ph::AW] = diph (720, 1150, 2450, 420, 900, 2300);
            m[Ph::OY] = diph (560, 860, 2400, 380, 1950, 2600);
            m[Ph::OW] = diph (540, 950, 2400, 380, 800, 2300);

            m[Ph::W] = consonant (Kind::sonorant, 290, 610, 2150, [] (Target& t) { t.av = 0.8; });
            m[Ph::Y] = consonant (Kind::sonorant, 260, 2070, 3020, [] (Target& t) { t.av = 0.8; });
            m[Ph::L] = consonant (Kind::sonorant, 350, 1050, 2600, [] (Target& t) { t.av = 0.75; });
            m[Ph::R] = consonant (Kind::sonorant, 420, 1300, 1600, [] (Target& t) { t.av = 0.8; });

            const auto nasal = [] (Target& t) { t.av = 0.55; t.b1 = 100.0; };
            m[Ph::M] = consonant (Kind::nasal, 280, 1000, 2200, nasal);
            m[Ph::N] = consonant (Kind::nasal, 280, 1550, 2600, nasal);
            m[Ph::NG] = consonant (Kind::nasal, 280, 2000, 2700, nasal);

            m[Ph::F] = consonant (Kind::fricative, 340, 1100, 2080, [] (Target& t) { t.av = 0.0; t.af = 0.35; t.fricF = 6500; t.fricB = 3000; t.bypass = 0.7; });
            m[Ph::TH] = consonant (Kind::fricative, 320, 1290, 2540, [] (Target& t) { t.av = 0.0; t.af = 0.3; t.fricF = 6000; t.fricB = 3000; t.bypass = 0.8; });
            m[Ph::S] = consonant (Kind::fricative, 320, 1390, 2530, [] (Target& t) { t.av = 0.0; t.af = 0.6; t.fricF = 6200; t.fricB = 1600; t.fricF2 = 8500; t.fricMix = 0.3; });
            m[Ph::SH] = consonant (Kind::fricative, 300, 1840, 2750, [] (Target& t) { t.av = 0.0; t.af = 0.6; t.fricF = 2900; t.fricB = 900; t.fricF2 = 4600; t.fricMix = 0.4; });
            m[Ph::V] = consonant (Kind::fricative, 220, 1100, 2080, [] (Target& t) { t.av = 0.45; t.af = 0.2; t.fricF = 6500; t.fricB = 3000; t.bypass = 0.7; });
            m[Ph::DH] = consonant (Kind::fricative, 270, 1290, 2540, [] (Target& t) { t.av = 0.45; t.af = 0.15; t.fricF = 6000; t.fricB = 3000; t.bypass = 0.8; });
            m[Ph::Z] = consonant (Kind::fricative, 240, 1390, 2530, [] (Target& t) { t.av = 0.4; t.af = 0.4; t.fricF = 5800; t.fricB = 1400; t.fricF2 = 8200; t.fricMix = 0.3; });
            m[Ph::ZH] = consonant (Kind::fricative, 300, 1840, 2750, [] (Target& t) { t.av = 0.4; t.af = 0.4; t.fricF = 2900; t.fricB = 900; t.fricF2 = 4600; t.fricMix = 0.4; });
            m[Ph::HH] = consonant (Kind::aspirate, 500, 1500, 2500, [] (Target& t) { t.av = 0.0; t.ah = 0.8; });

            /* stops: f1 to f3 are the formant loci the neighbouring vowels move towards; the burst is the noise band */
            m[Ph::P] = consonant (Kind::stop, 300, 900, 2100, [] (Target& t) { t.av = 0.0; t.af = 0.5; t.fricF = 1200; t.fricB = 2000; t.bypass = 0.6; t.aspirated = true; });
            m[Ph::B] = consonant (Kind::stop, 250, 900, 2100, [] (Target& t) { t.av = 0.25; t.af = 0.4; t.fricF = 1200; t.fricB = 2000; t.bypass = 0.6; });
            m[Ph::T] = consonant (Kind::stop, 300, 1750, 2700, [] (Target& t) { t.av = 0.0; t.af = 0.6; t.fricF = 4500; t.fricB = 2000; t.fricF2 = 6500; t.fricMix = 0.3; t.aspirated = true; });
            m[Ph::D] = consonant (Kind::stop, 250, 1750, 2700, [] (Target& t) { t.av = 0.25; t.af = 0.5; t.fricF = 4500; t.fricB = 2000; t.fricF2 = 6500; t.fricMix = 0.3; });
            m[Ph::K] = consonant (Kind::stop, 300, 2100, 2600, [] (Target& t) { t.av = 0.0; t.af = 0.6; t.fricF = 2400; t.fricB = 1000; t.aspirated = true; });
            m[Ph::G] = consonant (Kind::stop, 250, 2100, 2600, [] (Target& t) { t.av = 0.25; t.af = 0.5; t.fricF = 2400; t.fricB = 1000; });
            m[Ph::CH] = consonant (Kind::affricate, 300, 1840, 2750, [] (Target& t) { t.av = 0.0; t.af = 0.6; t.fricF = 2900; t.fricB = 900; t.fricF2 = 4600; t.fricMix = 0.4; });
            m[Ph::JH] = consonant (Kind::affricate, 250, 1840, 2750, [] (Target& t) { t.av = 0.3; t.af = 0.45; t.fricF = 2900; t.fricB = 900; t.fricF2 = 4600; t.fricMix = 0.4; });

            std::array<Target, phonemeCount> out {};
            for (const auto& [ph, t] : m)
                out[static_cast<std::size_t> (ph)] = t;
            return out;
        }
    }

    const Target& target (Ph ph)
    {
        static const auto table = build();
        return table[static_cast<std::size_t> (ph)];
    }
}
