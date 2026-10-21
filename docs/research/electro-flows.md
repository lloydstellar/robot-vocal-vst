# Electro flows for 128 to 142 BPM

Six flow presets for electro with robot, vocoder and speech-synthesis vocals,
added to the presets of the Android app (docs/research/03 there). Labels:
[D] a source documents it, [I] inferred from lyric structure or knowledge of
the track, not checked by listening. All tempos come from automatic analysis
sites (Tunebat, SongBPM, Songdata, Musicstax, GetSongBPM, Beatport).

## What the tracks share

- Sparse vocals: hooks of 2 to 8 syllables per bar, lists, counts, title
  loops and commands, with much rest. Dense 16th-note rap is rare. [D] The
  Planet Rock MCs found the beat too fast to rap on; MC G.L.O.B.E. answered with
  "MC popping", off the beat with a half-time feel (Sound On Sound).
- At 128 to 142 BPM a 16th lasts 106 to 117 ms, under the 120 ms below which
  syllables get hard to follow. Stressed syllables need an 8th or more; single
  16ths suit unstressed pickups only.
- Room for the bass: [D] Cybotron's "Clear" lyrics were cut for Miami DJs to
  leave space for it (Spin, Dave Tompkins).
- Repetition over story: [D] "It's More Fun to Compute" and "Musique Non Stop"
  repeat their titles, "Expo 2000" sings its title in six languages, "Numbers"
  counts in about seven, Computer World's speech device recites noun lists.

## Tracks in or near the range

| Track | BPM | Vocal | Phrasing |
|---|---|---|---|
| Kraftwerk, Numbers | 129 | vocoder, speech synthesis [D] | count of 1 to 8, staccato, other languages layered [D]; one count per beat [I] |
| Kraftwerk, Computer World | 129 | TI Language Translator [D] | noun lists, about one noun per beat [I] |
| Kraftwerk, Pocket Calculator | 133 to 136 | TI translator [D] | running 8ths with an inner rhyme [I] |
| Kraftwerk, Tour de France | 134 to 136 | sampled breathing, vocoder [D] | 8-syllable couplets, title chant [I] |
| Anthony Rother, Destroy Him My Robots | 129 | vocoder in his hardware set-up [D] | title hooks with a pickup, short statements [I] |
| Anthony Rother, Simulationszeitalter, Back Home | 128 to 135 | as above | title mantras [I] |
| Aux 88 catalogue | 130 to 142 | not documented | spelled letters, short chants and commands [I] |
| Afrika Bambaataa, Planet Rock | 126 to 127 | Lexicon PCM41 short delay [D] | MC popping, call and response, place lists [D] |
| Cybotron, Techno City | 136 | C64 speech software on Clear [D] | short statements [I] |
| Jonzun Crew, Pack Jam | 118 to 124 | vocoder lead [D] | live-drummer swing [D] |
| Egyptian Lover, Egypt Egypt | 127 | Roland SVC-350 [D] | 4-syllable title chant [I] |
| Miss Kittin & The Hacker, 1982 | 132 | not documented | deadpan spoken [I] |

## The presets

| Preset | Bars | Syll./bar | BPM | Basis |
|---|---|---|---|---|
| COUNTDOWN | `X...X...X...R.x.` / `X...X...X..R..x.` | 3 to 5 | 128 to 136 | Numbers, Expo 2000, Computer World lists |
| MANTRA | `X.x.r..pX.x.R..p` | 5 to 8 | 128 to 142 | title chants; a hook every half bar with a 16th pickup |
| BACKBEAT POP | `..x.X.x...x.X.x.` / `..x.X.x...x.R.x.` | 4 to 6 | 128 to 138 | Planet Rock's MC popping: off beats 1 and 3, room for the kick |
| DOTTED DRIVE | `X..X..X..X..X.R.` / `X..X..X..X.X..R.` | 5 to 6 | 130 to 142 | Ohriner's 3+3+3+3+2+2 groove classes at the Aux 88 and Rother tempos; dotted 8ths keep vocoder words clear [I] |
| SHUFFLE BOT | `X.xX.xX.xR.p` (12 steps) | 5 to 8 | 128 to 140 | swung 8ths: Jonzun Crew's live swing, West Coast 808 electro |
| COMMAND | `X.x.R.x.x....ppp` | 3 to 6 | 130 to 142 | short commands on beats 1 and 2, a long rest, up to three pickups; stressed syllables at least 150 ms |

A HALF COUNT preset (words on beats 1 and 3) was tried and left out: lines of
everyday words took three or four bars. A test places nine electro lines with
every preset at 128, 135 and 142 BPM and checks that each stressed syllable
gets at least 120 ms.

## Sources

- Sound On Sound, Classic Tracks: Planet Rock. https://www.soundonsound.com/techniques/classic-tracks-afrika-bambaataa-soulsonic-force-planet-rock
- Spin, Cybotron "Clear" reissue (Dave Tompkins). https://www.spinmagazine.com/2013/10/cybotron-clear-reissue-dave-tompkins-sci-fi-techno/
- Songfacts, Kraftwerk "Numbers". https://www.songfacts.com/facts/kraftwerk/numbers
- Wikipedia: Computer World, The Robots, Musique Non-Stop, Expo 2000, Electric Café, Egyptian Lover, Jonzun Crew, Planet Rock, AUX 88.
- Rock & Roll Globe, Computer World at 45. https://rockandrollglobe.com/electronics/numbers-kraftwerks-computer-world-at-45/
- Waldorf, Anthony Rother interview. https://waldorfmusic.com/anthony-rother-interview/
- Rhythm Obscura, Teknology and voice in rap. https://rhythmobscura.substack.com/p/teknology-and-voice-in-rap
- Toltz, J. (2011). "Dragged into the Dance": the role of Kraftwerk in the development of electro-funk. In Albiez and Pattie (eds.), Kraftwerk: Music Non-Stop.
- Adams, K. (2009). On the metrical techniques of flow in rap music. Music Theory Online 15.5.
- Ohriner, M. (2019). Flow: The Rhythmic Voice in Rap Music. Oxford University Press.
- Tempos: tunebat.com, songbpm.com, songdata.io, musicstax.com, getsongbpm.com, beatport.com pages for each track.
