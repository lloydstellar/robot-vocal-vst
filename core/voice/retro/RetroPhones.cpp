#include "voice/retro/Retro.h"

#include <map>

namespace rv::retro
{
    const Frame& defaultFrame()
    {
        static const Frame frame = [] {
            Frame f {};
            f[k::F1] = 500.0;
            f[k::F2] = 1500.0;
            f[k::F3] = 2500.0;
            f[k::F4] = 3300.0;
            f[k::F5] = 3750.0;
            f[k::B1] = 60.0;
            f[k::B2] = 90.0;
            f[k::B3] = 150.0;
            f[k::B4] = 200.0;
            f[k::B5] = 200.0;
            f[k::FNP] = 270.0;
            f[k::BNP] = 100.0;
            f[k::FNZ] = 270.0;
            f[k::BNZ] = 100.0;
            f[k::OQ] = 0.5;
            f[k::TILT] = 5000.0;
            return f;
        }();
        return frame;
    }

    void blend (const Frame& a, const Frame& b, double spectral, double amplitude, Frame& out)
    {
        static const auto isAmplitude = [] {
            std::array<bool, k::size> flags {};
            for (auto i : k::amplitudes)
                flags[static_cast<std::size_t> (i)] = true;
            return flags;
        }();
        for (std::size_t i = 0; i < out.size(); ++i)
        {
            const double t = isAmplitude[i] ? amplitude : spectral;
            out[i] = a[i] + (b[i] - a[i]) * t;
        }
    }

    Partial Partial::operator+ (const Partial& over) const
    {
        Partial out = *this;
        for (std::size_t i = 0; i < values.size(); ++i)
            if (! std::isnan (over.values[i]))
                out.values[i] = over.values[i];
        return out;
    }

    namespace phones
    {
        namespace
        {
            Partial part (std::initializer_list<std::pair<int, double>> settings)
            {
                Partial p;
                for (const auto& [index, value] : settings)
                    p.set (index, value);
                return p;
            }

            constexpr double av = 60; // vowels, a little under unity to leave room for bursts
            constexpr double avc = 57; // sonorant consonants sit a touch lower

            Partial vowel (double f1, double f2, double f3, double b1, double b2, double b3, double level = av)
            {
                return part ({ { k::AV, level }, { k::F1, f1 }, { k::F2, f2 }, { k::F3, f3 }, { k::B1, b1 }, { k::B2, b2 }, { k::B3, b3 } });
            }

            PhoneSpec v (int tran, Partial target, std::optional<Partial> end = std::nullopt)
            {
                PhoneSpec s;
                s.kind = end ? Kind::diphthong : Kind::vowel;
                s.voiced = true;
                s.tran = tran;
                s.target = std::move (target);
                s.endTarget = std::move (end);
                return s;
            }

            PhoneSpec consonant (Kind kind, bool voiced, int tran, Partial target)
            {
                PhoneSpec s;
                s.kind = kind;
                s.voiced = voiced;
                s.tran = tran;
                s.target = std::move (target);
                return s;
            }

            PhoneSpec stop (bool voiced, Partial target, int closure, int vot, Partial burst)
            {
                auto s = consonant (Kind::stop, voiced, 20, std::move (target));
                s.closure = closure;
                s.vot = vot;
                s.burst = std::move (burst);
                return s;
            }

            PhoneSpec affricate (bool voiced, Partial target, int closure, int fric, Partial burst)
            {
                auto s = consonant (Kind::affricate, voiced, 20, std::move (target));
                s.closure = closure;
                s.fric = fric;
                s.burst = std::move (burst);
                return s;
            }

            /**
             * Schwa. CMUdict writes it AH0; it is shorter, quieter and more central
             * than a stressed AH, and treating the two alike sounds like a robot
             * reading (whackintalk's words).
             */
            const PhoneSpec& schwa()
            {
                static const auto s = v (40, vowel (500, 1500, 2500, 70, 100, 180, 55));
                return s;
            }

            const std::map<Ph, PhoneSpec>& table()
            {
                static const std::map<Ph, PhoneSpec> t {
                    { Ph::IY, v (50, vowel (270, 2290, 3010, 45, 200, 400)) },
                    { Ph::IH, v (45, vowel (400, 1990, 2550, 50, 100, 140)) },
                    { Ph::EH, v (45, vowel (530, 1840, 2480, 60, 90, 140)) },
                    { Ph::AE, v (50, vowel (660, 1720, 2410, 70, 100, 180)) },
                    { Ph::AA, v (50, vowel (730, 1090, 2440, 80, 90, 160)) },
                    { Ph::AO, v (50, vowel (570, 840, 2410, 70, 80, 160)) },
                    { Ph::UH, v (45, vowel (440, 1020, 2240, 55, 90, 160)) },
                    { Ph::UW, v (50, vowel (300, 870, 2240, 45, 80, 160)) },
                    { Ph::AH, v (45, vowel (640, 1190, 2390, 80, 90, 160)) },
                    { Ph::ER, v (55, vowel (490, 1350, 1690, 60, 80, 70)) },

                    { Ph::EY, v (50, vowel (500, 1800, 2500, 60, 90, 140), vowel (330, 2200, 2900, 45, 150, 300)) },
                    { Ph::AY, v (50, vowel (730, 1090, 2440, 80, 90, 160), vowel (340, 2100, 2900, 45, 150, 300)) },
                    { Ph::OW, v (50, vowel (500, 900, 2400, 70, 80, 160), vowel (330, 800, 2200, 45, 80, 160)) },
                    { Ph::AW, v (50, vowel (730, 1090, 2440, 80, 90, 160), vowel (320, 900, 2200, 45, 80, 160)) },
                    { Ph::OY, v (50, vowel (570, 840, 2410, 70, 80, 160), vowel (340, 2100, 2900, 45, 150, 300)) },

                    /* a low murmur plus an antiformant where the mouth is closed: the zero makes a nasal sound nasal */
                    { Ph::M, consonant (Kind::nasal, true, 25, part ({ { k::AV, avc }, { k::F1, 250 }, { k::F2, 1100 }, { k::F3, 2150 }, { k::B1, 90 }, { k::B2, 110 }, { k::B3, 200 }, { k::FNP, 270 }, { k::BNP, 90 }, { k::FNZ, 450 }, { k::BNZ, 120 }, { k::TILT, 2200 } })) },
                    { Ph::N, consonant (Kind::nasal, true, 25, part ({ { k::AV, avc }, { k::F1, 250 }, { k::F2, 1600 }, { k::F3, 2700 }, { k::B1, 90 }, { k::B2, 110 }, { k::B3, 200 }, { k::FNP, 270 }, { k::BNP, 90 }, { k::FNZ, 1450 }, { k::BNZ, 200 }, { k::TILT, 2200 } })) },
                    { Ph::NG, consonant (Kind::nasal, true, 25, part ({ { k::AV, avc }, { k::F1, 250 }, { k::F2, 2000 }, { k::F3, 2600 }, { k::B1, 90 }, { k::B2, 110 }, { k::B3, 200 }, { k::FNP, 270 }, { k::BNP, 90 }, { k::FNZ, 3000 }, { k::BNZ, 250 }, { k::TILT, 2200 } })) },

                    /* r is its low, narrow F3 */
                    { Ph::R, consonant (Kind::liquid, true, 45, part ({ { k::AV, avc }, { k::F1, 310 }, { k::F2, 1060 }, { k::F3, 1380 }, { k::B1, 70 }, { k::B2, 100 }, { k::B3, 80 } })) },
                    { Ph::L, consonant (Kind::liquid, true, 30, part ({ { k::AV, avc }, { k::F1, 310 }, { k::F2, 1050 }, { k::F3, 2880 }, { k::B1, 60 }, { k::B2, 100 }, { k::B3, 280 } })) },
                    { Ph::W, consonant (Kind::glide, true, 55, part ({ { k::AV, avc }, { k::F1, 290 }, { k::F2, 610 }, { k::F3, 2150 }, { k::B1, 55 }, { k::B2, 80 }, { k::B3, 160 } })) },
                    { Ph::Y, consonant (Kind::glide, true, 50, part ({ { k::AV, avc }, { k::F1, 260 }, { k::F2, 2070 }, { k::F3, 3020 }, { k::B1, 45 }, { k::B2, 180 }, { k::B3, 300 } })) },

                    /* sibilants get their spectrum from the parallel branch: only the cavity in front of the tongue counts */
                    { Ph::S, consonant (Kind::fricative, false, 25, part ({ { k::AV, 0 }, { k::AF, 60 }, { k::F2, 1400 }, { k::F3, 2700 }, { k::F4, 4400 }, { k::F5, 5500 }, { k::B3, 200 }, { k::B4, 300 }, { k::B5, 400 }, { k::A4, 44 }, { k::A5, 52 }, { k::A6, 50 } })) },
                    { Ph::Z, consonant (Kind::fricative, true, 25, part ({ { k::AV, 50 }, { k::AF, 50 }, { k::F1, 250 }, { k::F2, 1400 }, { k::F3, 2700 }, { k::F4, 4400 }, { k::F5, 5500 }, { k::B1, 70 }, { k::B3, 200 }, { k::B4, 300 }, { k::B5, 400 }, { k::A4, 47 }, { k::A5, 55 }, { k::A6, 51 }, { k::TILT, 2000 } })) },
                    { Ph::SH, consonant (Kind::fricative, false, 25, part ({ { k::AV, 0 }, { k::AF, 60 }, { k::F2, 1700 }, { k::F3, 2400 }, { k::F4, 3300 }, { k::F5, 4200 }, { k::B3, 250 }, { k::B4, 300 }, { k::B5, 400 }, { k::A3, 58 }, { k::A4, 61 }, { k::A5, 54 }, { k::A6, 32 } })) },
                    { Ph::ZH, consonant (Kind::fricative, true, 25, part ({ { k::AV, 50 }, { k::AF, 50 }, { k::F1, 250 }, { k::F2, 1700 }, { k::F3, 2400 }, { k::F4, 3300 }, { k::F5, 4200 }, { k::B1, 70 }, { k::B3, 250 }, { k::B4, 300 }, { k::B5, 400 }, { k::A3, 53 }, { k::A4, 57 }, { k::A5, 49 }, { k::TILT, 2000 } })) },
                    /* the weak ones are near flat; the bypass is the only route for noise across the whole band */
                    { Ph::F, consonant (Kind::fricative, false, 25, part ({ { k::AV, 0 }, { k::AF, 58 }, { k::F2, 1000 }, { k::F3, 2200 }, { k::AB, 34 }, { k::A5, 28 }, { k::A6, 30 } })) },
                    { Ph::V, consonant (Kind::fricative, true, 25, part ({ { k::AV, 51 }, { k::AF, 44 }, { k::F1, 250 }, { k::F2, 1000 }, { k::F3, 2200 }, { k::B1, 70 }, { k::AB, 30 }, { k::A5, 24 }, { k::TILT, 2000 } })) },
                    { Ph::TH, consonant (Kind::fricative, false, 25, part ({ { k::AV, 0 }, { k::AF, 54 }, { k::F2, 1600 }, { k::F3, 2600 }, { k::AB, 36 }, { k::A5, 26 }, { k::A6, 28 } })) },
                    { Ph::DH, consonant (Kind::fricative, true, 25, part ({ { k::AV, 51 }, { k::AF, 40 }, { k::F1, 250 }, { k::F2, 1600 }, { k::F3, 2600 }, { k::B1, 70 }, { k::AB, 28 }, { k::TILT, 2000 } })) },
                    /* h has no place of its own: the track gives it the shape of the sound after it */
                    { Ph::HH, consonant (Kind::aspirate, false, 30, part ({ { k::AV, 0 }, { k::AH, 49 } })) },

                    /* the target of a stop is the posture at its release, the locus the vowels around it glide to */
                    { Ph::P, stop (false, part ({ { k::AV, 0 }, { k::F1, 250 }, { k::F2, 900 }, { k::F3, 2100 }, { k::B1, 80 } }), 70, 45, part ({ { k::AF, 56 }, { k::AB, 42 }, { k::A2, 38 }, { k::A3, 34 }, { k::A4, 30 } })) },
                    { Ph::B, stop (true, part ({ { k::AV, 0 }, { k::F1, 220 }, { k::F2, 900 }, { k::F3, 2100 }, { k::B1, 80 } }), 60, 12, part ({ { k::AF, 52 }, { k::AB, 38 }, { k::A2, 40 }, { k::A3, 36 } })) },
                    { Ph::T, stop (false, part ({ { k::AV, 0 }, { k::F1, 250 }, { k::F2, 1750 }, { k::F3, 2600 }, { k::F4, 4000 }, { k::B1, 80 } }), 65, 50, part ({ { k::AF, 60 }, { k::A4, 50 }, { k::A5, 56 }, { k::A6, 54 } })) },
                    { Ph::D, stop (true, part ({ { k::AV, 0 }, { k::F1, 220 }, { k::F2, 1750 }, { k::F3, 2600 }, { k::F4, 4000 }, { k::B1, 80 } }), 55, 15, part ({ { k::AF, 56 }, { k::A4, 51 }, { k::A5, 55 }, { k::A6, 51 } })) },
                    /* velar bursts sit where the lips help least, so they are written louder */
                    { Ph::K, stop (false, part ({ { k::AV, 0 }, { k::F1, 250 }, { k::F2, 1900 }, { k::F3, 2400 }, { k::B1, 80 } }), 70, 55, part ({ { k::AF, 60 }, { k::A2, 54 }, { k::A3, 64 }, { k::A4, 58 } })) },
                    { Ph::G, stop (true, part ({ { k::AV, 0 }, { k::F1, 220 }, { k::F2, 1900 }, { k::F3, 2400 }, { k::B1, 80 } }), 55, 18, part ({ { k::AF, 58 }, { k::A2, 54 }, { k::A3, 62 }, { k::A4, 56 } })) },

                    { Ph::CH, affricate (false, part ({ { k::AV, 0 }, { k::AF, 60 }, { k::F2, 1700 }, { k::F3, 2400 }, { k::F4, 3300 }, { k::F5, 4200 }, { k::B3, 250 }, { k::B4, 300 }, { k::B5, 400 }, { k::A3, 58 }, { k::A4, 61 }, { k::A5, 54 } }), 65, 65, part ({ { k::AF, 60 }, { k::A3, 60 }, { k::A4, 62 }, { k::A5, 54 } })) },
                    { Ph::JH, affricate (true, part ({ { k::AV, 50 }, { k::AF, 50 }, { k::F1, 250 }, { k::F2, 1700 }, { k::F3, 2400 }, { k::F4, 3300 }, { k::F5, 4200 }, { k::B1, 70 }, { k::B3, 250 }, { k::B4, 300 }, { k::B5, 400 }, { k::A3, 53 }, { k::A4, 57 }, { k::A5, 49 }, { k::TILT, 2000 } }), 50, 50, part ({ { k::AF, 58 }, { k::A3, 57 }, { k::A4, 60 }, { k::A5, 52 } })) },
                };
                return t;
            }
        }

        const PhoneSpec& of (Ph ph, bool stressed) { return ph == Ph::AH && ! stressed ? schwa() : table().at (ph); }

        /** The voice bar heard through the closure of b, d and g. */
        const Partial& voiceBar()
        {
            static const auto p = part ({ { k::AV, 44 }, { k::F1, 200 }, { k::B1, 120 }, { k::TILT, 700 } });
            return p;
        }

        const Partial& silence()
        {
            static const auto p = part ({ { k::AV, 0 }, { k::AF, 0 }, { k::AH, 0 } });
            return p;
        }

        const Partial& neutral()
        {
            static const Partial p;
            return p;
        }
    }

    const std::vector<Voice>& voices()
    {
        static const std::vector<Voice> all = [] {
            const auto voice = [] (const char* id, const char* name, const char* description, int note, double formantScale, double openQuotient, double tiltFc, double flutter) {
                Voice v;
                v.id = id;
                v.name = name;
                v.description = description;
                v.note = note;
                v.formantScale = formantScale;
                v.openQuotient = openQuotient;
                v.tiltFc = tiltFc;
                v.flutter = flutter;
                return v;
            };
            std::vector<Voice> out;
            out.push_back (voice ("desktop", "DESKTOP", "Low, level and a little nasal, like a desktop computer of 1984", 42, 0.98, 0.46, 3200, 0.22));
            out.push_back (voice ("monotone", "MONOTONE", "A machine: dead flat, no flutter, a pressed buzz", 43, 1.0, 0.28, 6500, 0.0));
            {
                auto v = voice ("gravel", "GRAVEL", "Deep, with some gravel in it", 35, 0.91, 0.4, 2300, 0.35);
                v.f1Scale = 0.97;
                v.breathiness = 10;
                out.push_back (v);
            }
            {
                auto v = voice ("kid", "KID", "A short vocal tract, young and bright", 51, 1.22, 0.5, 3900, 0.3);
                v.f1Scale = 1.04;
                v.breathiness = 6;
                out.push_back (v);
            }
            {
                auto v = voice ("alto", "ALTO", "A higher register and a breathier source", 54, 1.15, 0.58, 3500, 0.22);
                v.f1Scale = 1.02;
                v.breathiness = 20;
                out.push_back (v);
            }
            {
                auto v = voice ("treble", "TREBLE", "Young, high and bright", 60, 1.3, 0.6, 4200, 0.28);
                v.f1Scale = 1.05;
                v.breathiness = 22;
                out.push_back (v);
            }
            {
                auto v = voice ("wheeze", "WHEEZE", "Low, wheezy and a little unwell", 37, 1.06, 0.34, 1700, 0.65);
                v.breathiness = 32;
                out.push_back (v);
            }
            {
                auto v = voice ("alien", "ALIEN", "A tiny vocal tract and a hard buzz", 48, 1.45, 0.33, 6800, 0.5);
                v.f1Scale = 1.1;
                out.push_back (v);
            }
            {
                auto v = voice ("hush", "HUSH", "Breath through the formants, no voice at all", 43, 1.0, 0.7, 5000, 0.0);
                v.whisper = true;
                out.push_back (v);
            }
            {
                auto v = voice ("underwater", "UNDERWATER", "Muffled, as if under water", 49, 0.86, 0.66, 850, 0.7);
                v.breathiness = 14;
                out.push_back (v);
            }
            {
                auto v = voice ("bleat", "BLEAT", "A sheep: nearly all of it is pitch flutter", 41, 1.0, 0.42, 2600, 1.0);
                v.breathiness = 8;
                out.push_back (v);
            }
            {
                auto v = voice ("unhinged", "UNHINGED", "Jumps all over the place, with a bad wobble", 46, 1.05, 0.44, 4200, 0.9);
                v.breathiness = 10;
                v.melody = { 0, 10, -3, 7, -5, 14, 2, -7 };
                out.push_back (v);
            }
            {
                auto v = voice ("giggle", "GIGGLE", "Very high and far too pleased, jumping up", 55, 1.28, 0.5, 4600, 0.55);
                v.f1Scale = 1.05;
                v.breathiness = 12;
                v.melody = { 0, 7, 4, 12, 9, 16 };
                out.push_back (v);
            }
            {
                auto v = voice ("arpeggio", "ARPEGGIO", "Sings a rising arpeggio over your notes", 54, 1.1, 0.34, 7000, 0.05);
                v.melody = { 0, 4, 7, 12, 7, 4 };
                out.push_back (v);
            }
            {
                auto v = voice ("fanfare", "FANFARE", "Sings a bright major fanfare, with vibrato", 50, 1.06, 0.42, 4400, 0.12);
                v.breathiness = 4;
                v.melody = { 0, 0, 4, 7, 12, 7, 9, 7, 4, 5, 4, 0 };
                v.vibratoHz = 5.5;
                v.vibratoCents = 22;
                out.push_back (v);
            }
            {
                auto v = voice ("mountain", "MOUNTAIN KING", "Sings Grieg's Mountain King figure, dark, with vibrato", 42, 0.95, 0.4, 2100, 0.1);
                v.breathiness = 6;
                v.melody = { 0, 2, 3, 5, 7, 3, 7, 5, 1, 2, 3, 5, 3, 2, 3 };
                v.vibratoHz = 5.2;
                v.vibratoCents = 35;
                out.push_back (v);
            }
            {
                auto v = voice ("dirge", "DIRGE", "Sings a funeral march in minor, low and resigned", 39, 0.93, 0.38, 1900, 0.15);
                v.breathiness = 10;
                v.melody = { 0, 0, 0, 0, 3, 2, 0, 3, 2, 0, -2, 0 };
                v.vibratoHz = 4.6;
                v.vibratoCents = 28;
                out.push_back (v);
            }
            {
                auto v = voice ("organ", "ORGAN", "Sings a solemn line that steps down and back", 37, 0.9, 0.36, 2700, 0.04);
                v.melody = { 0, 0, -2, -4, -5, -4, -2, 0, 3, 0 };
                out.push_back (v);
            }
            return out;
        }();
        return all;
    }
}
