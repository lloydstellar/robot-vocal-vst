#!/bin/bash
# Temporary: finds which function of the speech chip's encoder makes -O3 on
# Apple Silicon give results that depend on what is left in freed memory.
set -u
mkdir -p bisect
flags="-std=c++20 -arch arm64 -Icore -DNDEBUG"
for f in tools/chipdiag.cpp core/voice/retro/RetroPhones.cpp core/voice/retro/RetroSynth.cpp core/voice/retro/RetroTrack.cpp core/render/Excitation.cpp core/text/Phonemes.cpp; do
    clang++ $flags -O3 -c "$f" -o "bisect/$(basename "$f" .cpp).o"
done

# $1 label, $2 chip source, $3 chip -O, $4 lpc source, $5 lpc -O
variant() {
    clang++ $flags "$3" -c "$2" -o bisect/Chip.o && clang++ $flags "$5" -c "$4" -o bisect/Lpc.o \
        && clang++ -arch arm64 bisect/*.o -o bisect/chipdiag || { echo "$1: build failed"; return; }
    echo "$1: $(bisect/chipdiag | tail -1) / $(bisect/chipdiag | tail -1)"
}

# [file] with __attribute__((optnone)) in front of the line that starts with [signature]
optnone() {
    local out="bisect/$(basename "$1" .cpp)-$3.cpp"
    awk -v sig="$2" '{ s = $0; sub (/^ +/, "", s); if (index (s, sig) == 1) print "__attribute__((optnone))"; print }' "$1" > "$out"
    echo "$out"
}

chip=core/voice/chip/Chip.cpp
lpc=core/dsp/Lpc.cpp
variant "all -O3" $chip -O3 $lpc -O3
variant "Chip.cpp -O1" $chip -O1 $lpc -O3
variant "Lpc.cpp -O1" $chip -O3 $lpc -O1
for fn in "std::vector<double> power (" "std::vector<double> chirpPower (" "void roots (" "std::vector<double> widen (" \
          "Analysis analyse (" "double unitRms (" "int energyCode (" "int nearest (" "std::vector<Frame> encode ("; do
    name=$(echo "$fn" | sed 's/.* \([a-zA-Z]*\) ($/\1/')
    variant "optnone $name" "$(optnone $chip "$fn" "$name")" -O3 $lpc -O3
done
variant "optnone fromCorrelation" $chip -O3 "$(optnone $lpc "lpc::Result lpc::fromCorrelation (" fromCorrelation)" -O3
