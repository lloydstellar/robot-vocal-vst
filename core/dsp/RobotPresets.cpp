#include "dsp/Effect.h"
#include "dsp/Effects.h"

namespace rv
{
    Channels RobotPreset::apply (const Channels& channels, const FxContext& ctx) const
    {
        if (stereo)
            return stereo->process (channels, ctx);
        if (effect)
        {
            Channels out;
            for (const auto& c : channels)
                out.push_back (effect->process (c, ctx));
            return out;
        }
        return channels;
    }

    namespace robotPresets
    {
        namespace
        {
            using namespace fx;

            template <typename T, typename... Args>
            std::shared_ptr<const Effect> make (Args&&... args)
            {
                return std::make_shared<const T> (std::forward<Args> (args)...);
            }

            /**
             * Before a robot effect, the chain of a vocal going into a vocoder
             * (docs/research/12): every voice at one working level, no rumble, a fast
             * compressor that catches the peaks and a slow one that evens out the
             * words by about 3 dB, then the level the effects were made for.
             */
            std::shared_ptr<const Effect> chain (std::vector<std::shared_ptr<const Effect>> effects)
            {
                std::vector<std::shared_ptr<const Effect>> all {
                    make<Level> (-20.0),
                    make<Eq> (70.0),
                    make<Compressor> (-16.0, 4.0, 1.0, 60.0),
                    make<Compressor> (-20.0, 3.0, 10.0, 400.0),
                    make<Level> (-18.0),
                };
                all.insert (all.end(), effects.begin(), effects.end());
                return std::make_shared<const Chain> (std::move (all));
            }

            VocoderSettings vocoder (Carrier carrier)
            {
                VocoderSettings s;
                s.carrier = carrier;
                return s;
            }

            RobotPreset preset (const char* id, const char* name, const char* description, std::shared_ptr<const Effect> effect)
            {
                return { id, name, description, std::move (effect), nullptr };
            }

            RobotPreset stereoPreset (const char* id, const char* name, const char* description, std::shared_ptr<const StereoEffect> stereo)
            {
                return { id, name, description, nullptr, std::move (stereo) };
            }

            const RobotPreset& find (const std::vector<RobotPreset>& list, const std::string& id)
            {
                for (const auto& p : list)
                    if (p.id == id)
                        return p;
                return list.front();
            }
        }

        const std::vector<RobotPreset>& robots()
        {
            static const std::vector<RobotPreset> list = [] {
                std::vector<RobotPreset> out;
                out.push_back (preset ("dry", "DRY", "The voice as the engine made it", nullptr));
                {
                    auto v = vocoder (Carrier::saw);
                    v.dry = 0.22;
                    out.push_back (preset ("brazen1", "BRAZEN HEAD I", "Twenty-band vocoder on a raw sawtooth, some bare voice, coarse steps",
                        chain ({ make<Vocoder> (v), make<Crusher> (48'000, 5) })));
                }
                out.push_back (preset ("brazen2", "BRAZEN HEAD II", "The vocoder on a choir of detuned minor triads", chain ({ make<Vocoder> (vocoder (Carrier::chord)) })));
                out.push_back (preset ("brazen3", "BRAZEN HEAD III", "The vocoder on a sub bass an octave and two below", chain ({ make<Vocoder> (vocoder (Carrier::sub)) })));
                {
                    auto v = vocoder (Carrier::saw);
                    v.q = 3.0;
                    out.push_back (preset ("flat20", "FLAT TWENTY", "Wider bands, clearer words", chain ({ make<Vocoder> (v) })));
                }
                {
                    auto v = vocoder (Carrier::pulse);
                    v.bands = 16;
                    v.low = 50.0;
                    v.high = 5080.0;
                    v.q = 5.0;
                    v.attackMs = 6.0;
                    out.push_back (preset ("sixteen", "SIXTEEN CHANNEL", "Sixteen bands from 50 Hz to 5 kHz on a pulse wave", chain ({ make<Vocoder> (v) })));
                }
                {
                    auto v = vocoder (Carrier::supersaw);
                    v.q = 5.0;
                    out.push_back (preset ("supersaw", "SUPERSAW CHOIR", "Seven detuned saws, wide and bright", chain ({ make<Vocoder> (v) })));
                }
                {
                    auto v = vocoder (Carrier::pulse);
                    v.bands = 24;
                    v.q = 4.5;
                    v.hiss = 0.6;
                    v.dry = 0.08;
                    out.push_back (preset ("monotone", "MONOTONE UNIT", "Any voice on one note, clear and level", chain ({ make<Vocoder> (v) })));
                }
                out.push_back (preset ("mouthtube", "MOUTH TUBE", "A talkbox on a sawtooth synth", chain ({ make<Talkbox> (Carrier::saw) })));
                out.push_back (preset ("talktube", "TALK TUBE", "Talkbox with the hiss of the voice for clear consonants", chain ({ make<Talkbox> (Carrier::pulse, 0.6) })));
                out.push_back (preset ("spellchip", "SPELLING CHIP", "Ten-pole LPC at 8 kHz, the way a 1978 talking toy spoke", chain ({ make<LpcChip>() })));
                out.push_back (preset ("exterminator", "EXTERMINATOR", "Ring modulation at 30 Hz, lifted mids, driven", chain ({ make<RingMod> (30.0, 2.5) })));
                {
                    auto v = vocoder (Carrier::pulse);
                    v.bands = 16;
                    out.push_back (preset ("centurion", "CENTURION", "A pulse-wave vocoder through a slow phaser, dark",
                        chain ({ make<Vocoder> (v), make<Phaser> (2.0), make<Eq> (0.0, 8000.0) })));
                }
                out.push_back (preset ("phase", "PHASE ROBOT", "A phaser that sweeps once a bar", chain ({ make<Phaser> (1.0, 0.6) })));
                out.push_back (preset ("jet", "JET", "A flanger sweeping over two bars", chain ({ make<Flanger> (2.0) })));
                out.push_back (preset ("tincan", "TIN CAN", "Telephone band, a metal ring and coarse steps",
                    chain ({ make<Eq> (400.0, 3200.0), make<Comb> (2.5, 0.7, 0.7), make<Crusher> (11'025, 6) })));
                out.push_back (preset ("tight", "TIGHT DELAY", "A very short ringing echo and a slap one 16th later", chain ({ make<Comb> (4.0, 0.55, 0.5, 1, 0.3) })));
                {
                    auto v = vocoder (Carrier::square);
                    v.q = 4.0;
                    out.push_back (preset ("stutter", "STUTTER", "A square-wave vocoder cut in 16ths on the beat", chain ({ make<Vocoder> (v), make<Gate> ("xx.xx.x.xx.xx.x.") })));
                }
                {
                    auto v = vocoder (Carrier::square);
                    v.octave = -1;
                    out.push_back (preset ("droid", "BASS DROID", "A vocoder on a square an octave down, driven", chain ({ make<Vocoder> (v), make<Drive> (2.5) })));
                }
                {
                    auto v = vocoder (Carrier::noise);
                    v.q = 4.0;
                    v.hiss = 0.7;
                    out.push_back (preset ("whisper", "WHISPER UNIT", "A vocoder on noise: words without pitch", chain ({ make<Vocoder> (v) })));
                }
                out.push_back (preset ("eightbit", "EIGHT BIT", "Eight bits at 11 kHz, nothing more", make<Crusher> (11'025, 8)));
                return out;
            }();
            return list;
        }

        const std::vector<RobotPreset>& motions()
        {
            static const std::vector<RobotPreset> list {
                preset ("none", "NONE", "No movement", nullptr),
                preset ("ensemble", "ENSEMBLE", "Three slowly drifting copies, as the choir ensembles of 1979", make<Ensemble>()),
                preset ("sweep", "FILTER SWEEP", "A resonant filter that opens and closes every two bars", make<FilterSweep>()),
                preset ("sweepfast", "FILTER WAH", "The filter sweep once a bar, narrower", make<FilterSweep> (1.0, 500.0, 4000.0, 5.0)),
                preset ("repeat", "BEAT REPEAT", "The last beat of every two bars stutters in 16ths", make<BeatRepeat> (2, 4)),
                preset ("repeat8", "BEAT REPEAT 8", "A roll over the last half bar of every four bars", make<BeatRepeat> (4, 8)),
                preset ("tapestop", "TAPE STOP", "The last word of every line slows to a standstill", make<TapeStop>()),
                stereoPreset ("widechorus", "WIDE CHORUS", "Two drifting copies, one left and one right. Stereo", std::make_shared<const WideChorus>()),
                stereoPreset ("autopan", "AUTO PAN", "The voice moves from side to side once a bar. Stereo", std::make_shared<const AutoPan> (4.0)),
                stereoPreset ("autopan2", "AUTO PAN 1/2", "From side to side every two beats. Stereo", std::make_shared<const AutoPan> (2.0)),
            };
            return list;
        }

        const std::vector<RobotPreset>& spaces()
        {
            static const std::vector<RobotPreset> list = [] {
                const auto delay = [] (double beats, double feedback, double mix, double highCut = 4500.0, bool saturate = false, bool onlyLineEnds = false) {
                    return make<BeatDelay> (DelaySettings { beats, feedback, mix, highCut, 250.0, saturate, onlyLineEnds });
                };
                const auto plate = [] (double room, double damping, double mix, double preDelayMs = 12.0, double gateBeats = 0.0) {
                    return make<Plate> (PlateSettings { room, damping, mix, preDelayMs, gateBeats, 0 });
                };
                return std::vector<RobotPreset> {
                    preset ("none", "NONE", "No delay, no reverb", nullptr),
                    preset ("delay316", "DELAY 3/16", "Echoes a dotted 8th apart, the classic electro bounce", delay (0.75, 0.4, 0.35)),
                    preset ("delay14", "DELAY 1/4", "Echoes on every beat", delay (1.0, 0.35, 0.35)),
                    preset ("delay18", "DELAY 1/8", "Quick echoes on the 8ths, tucked behind the voice", delay (0.5, 0.3, 0.28)),
                    preset ("dub", "DUB DELAY", "Long, dark repeats on the beat that slowly fall apart", delay (1.0, 0.62, 0.35, 2200.0, true)),
                    preset ("throw", "ECHO THROW", "Only the last word of every line echoes, as in rap records", delay (0.75, 0.5, 0.5, 4500.0, false, true)),
                    preset ("plate", "SMALL PLATE", "A short, bright plate", plate (0.5, 0.5, 0.16)),
                    preset ("bigplate", "BIG PLATE", "A long plate for held words", plate (0.86, 0.35, 0.22, 25.0)),
                    preset ("gated", "GATED PLATE", "A big plate cut off an 8th after the voice, 1980s style", plate (0.88, 0.3, 0.35, 12.0, 0.5)),
                    preset ("delayplate", "DELAY AND PLATE", "Dotted 8th echoes in a small plate",
                        std::make_shared<const Chain> (std::vector<std::shared_ptr<const Effect>> { delay (0.75, 0.35, 0.3), plate (0.55, 0.45, 0.14) })),
                    preset ("reverse", "REVERSE SWELL", "Backwards reverb that grows into every line", make<ReverseSwell>()),
                    stereoPreset ("pingpong316", "PING-PONG 3/16", "Dotted 8th echoes from left to right. Stereo", std::make_shared<const PingPong> (0.75)),
                    stereoPreset ("pingpong18", "PING-PONG 1/8", "8th echoes bouncing between the sides. Stereo", std::make_shared<const PingPong> (0.5, 0.4, 0.4)),
                    stereoPreset ("stereoplate", "STEREO PLATE", "A wide plate around the voice. Stereo", std::make_shared<const StereoPlate>()),
                };
            }();
            return list;
        }

        const RobotPreset& robot (const std::string& id) { return find (robots(), id); }
        const RobotPreset& motion (const std::string& id) { return find (motions(), id); }
        const RobotPreset& space (const std::string& id) { return find (spaces(), id); }
    }
}
