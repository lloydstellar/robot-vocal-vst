#include "render/Excitation.h"

#include <algorithm>

namespace rv::excitation
{
    namespace
    {
        constexpr double burstMs = 20.0;

        double noise (Ph ph)
        {
            if (! isVoiced (ph))
                return 1.0;
            if (manner (ph) == Manner::fricative)
                return 0.5;
            return 0.0;
        }
    }

    std::vector<Part> parts (Ph ph, double start, double end, double rate)
    {
        double split;
        switch (ph)
        {
            case Ph::B:
            case Ph::D:
            case Ph::G:
                split = end - std::min (rate * burstMs / 1000.0, (end - start) * 0.4);
                break;
            case Ph::JH:
                split = (start + end) / 2;
                break;
            default:
                return { { start, end, noise (ph) } };
        }
        return { { start, split, 0.0 }, { split, end, 1.0 } };
    }

    std::vector<Part> carrier (Ph ph, double start, double end, double rate)
    {
        switch (ph)
        {
            case Ph::P:
            case Ph::T:
            case Ph::K:
                return { { end - std::min (rate * burstMs / 1000.0, (end - start) * 0.4), end, 1.0 } };
            case Ph::CH:
                return { { (start + end) / 2, end, 1.0 } };
            default:
                return parts (ph, start, end, rate);
        }
    }

    bool endsVoiced (Ph ph) { return isVoiced (ph) && ph != Ph::B && ph != Ph::D && ph != Ph::G && ph != Ph::JH; }
}
