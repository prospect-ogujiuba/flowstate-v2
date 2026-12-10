# Score IR — `flowstate.score.v0`

The score IR is Flowstate's central contract. The model writes it, `core` realizes it into notes, the UI edits it, and sessions persist it. It is symbolic and musical: it describes harmony, motifs, rhythm and patterns, not raw note events (literal notes are an escape hatch).

The machine-readable source of truth is `schema/score.ts` (a Zod schema). `schema/score.v0.schema.json` is generated from it. This document explains the semantics.

`v0` means spike-grade: fields may change until Gate A passes. After that, changes are versioned.

## Design rules

1. **The model owns musical choices; the realizer owns correctness.** Key, meter, length and range are enforced by `core`, never trusted from the IR.
2. **Structured-output friendly.** Only objects with fixed keys, arrays, enums, strings, numbers and booleans. No maps keyed by data, and no recursion.
3. **Text patterns for rhythm.** Rhythm is written as step strings (`"x..x..x."`), because models write and edit them reliably and people can read them.
4. **Deterministic.** The same IR and seed always realize to identical notes.

## Time model

- Bars and beats are **1-based** in the IR: bar 1, beat 1 is the clip start.
- A beat is the meter's denominator unit: a quarter note in 4/4, an eighth note in 6/8.
- `core` works in ticks at **960 PPQ**. A 6/8 bar is 6 eighth notes = 3 quarter notes = 2880 ticks.
- A clip is half-open: `[0, bars × ticksPerBar)`. Notes are clipped to the clip end, never wrapped around (this is v1's timing contract).
- **Step strings:** a part's `grid` is the number of steps per beat (4 = sixteenths in 4/4, 3 = triplet eighths, 2 = eighths). One bar of steps has `beatsPerBar × grid` characters. `|` separates bars in a multi-bar pattern. A pattern shorter than its block repeats. Spaces are ignored, so they can be used for readability.

## Top level

| Field | Type | Meaning |
| --- | --- | --- |
| `ir` | `"flowstate.score.v0"` | Schema id |
| `title` | string | Short name for the idea ("Dusty neo-soul loop") |
| `context` | Context | Tempo, meter, key, length, feel |
| `form` | Section[] | Sections with an energy level for each |
| `harmony` | string (or Chord[]) | The chord timeline shared by every part |
| `motifs` | Motif[] | Reusable melodic cells |
| `parts` | Part[] | The instruments and what they play |

### Context

| Field | Type | Meaning |
| --- | --- | --- |
| `tempo` | number | BPM (informational; the host tempo wins in the plugin) |
| `meterNumerator`, `meterDenominator` | int | e.g. 4/4, 3/4, 6/8, 7/8 |
| `tonic` | enum | `C C# Db D D# Eb E F F# Gb G G# Ab A A# Bb B` |
| `mode` | enum | `major minor dorian phrygian lydian mixolydian locrian harmonic_minor melodic_minor major_pentatonic minor_pentatonic blues` |
| `bars` | int | Clip length in bars. Authoritative. |
| `swing` | number | 0 = straight, 0.5 = heavy swing, applied to off-beat steps. All parts swing on one unit: the drums' grid if it is even, else the finest even grid of any part (so an 8th-grid part and 16th-grid hats agree on the "and") |
| `style` | string[] | Free tags ("neo-soul", "lofi", "trap"), used to pick groove templates |

### Section (`form`)

`{ name, startBar, bars, energy }`. `energy` ranges from 0 to 1. It scales velocity, and it scales density for parts with `density: "auto"`. Sections must tile `1..bars` without gaps. When `form` is empty, the realizer treats the whole clip as one section at energy 0.6.

### Chord (`harmony`)

Write `harmony` as a compact string of chords, played one after another from bar 1, beat 1:

```
"harmony": "Dm9:4 | G13:4 | Em7:4 | Fmaj7:2 A7#9:2"
```

- Each token is `<symbol>:<beats>`, with the duration as a decimal or a fraction. `r:<beats>` is a stretch with no chord. Tokens are separated by spaces.
- Positions are implied: each chord starts where the previous token ended. With 4 beats per bar, `Fmaj7:2 A7#9:2` in the fourth bar puts A7#9 on beat 3.
- A `|` token is a visual mark (e.g. at a bar line) and has no timing effect.
- The total must not run past the clip (`bars × meterNumerator` beats).

**Older form**, still accepted: an array of `{ bar, beat, beats, symbol }`, with `bar` and `beat` 1-based. The two forms realize identically.

- `symbol` is a chord symbol: root, then quality, then extensions and alterations, then an optional slash bass. Examples: `C`, `Cm`, `C7`, `Cmaj7`, `Cm7`, `Cm9`, `C9`, `C11`, `C13`, `Cm11`, `Cdim`, `Cdim7`, `Cm7b5`, `Caug`, `Csus2`, `Csus4`, `C7sus4`, `C6`, `Cm6`, `C69`, `Cadd9`, `C7b9`, `C7#9`, `C7#11`, `C7b13`, `C5`, `C/E`, `Fm9/Ab`.
- A chord lasts `beats` beats. Gaps (rests in the string) mean no chord, so chord parts rest. Overlaps are an error; the later chord wins and a warning is logged.

### Motif

`{ id, notes }`. Write `notes` as a compact string of tokens, played one after another:

```
"notes": "5:.75! 4:.25 b3:1 | r:.5 1+:1/3 #2-:1/3 r:1/3 8:1.5"
```

- Each token is `<pitch>:<beats>`, with an optional `!` for an accent (raises velocity). Tokens are separated by spaces.
- `<pitch>` is a 1-based scale degree of the current mode (1 = tonic), or `r` for a rest. Degrees above 7 or below 1 wrap into neighbouring octaves (8 = tonic, one octave up; 0 = the 7th degree, one octave down).
  - A `b` or `#` prefix alters the degree by a semitone, for chromatic notes that are intended.
  - Each trailing `+` or `-` moves it an octave up or down from the part's register centre (`5+`, `1--`).
- `<beats>` is the duration in beats: a decimal (`1`, `.5`, `1.5`) or a fraction (`1/3` for a triplet).
- Onsets are implied: each note starts where the previous token ended. Leave gaps with rests. Notes in a motif don't overlap.
- A `|` token is a visual mark (e.g. at a bar line) and has no timing effect.

**Older form**, still accepted: `notes: MotifNote[]` with `MotifNote = { degree, octave, alter, beat, beats, accent }`. `beat` is the onset from the motif start (0-based) and `alter` is −1, 0 or +1. The two forms realize identically.

## Part

| Field | Type | Meaning |
| --- | --- | --- |
| `id` | string | Unique per score (`"keys"`, `"bass"`) |
| `role` | enum | `chords pad arp bass melody counter drums` |
| `name` | string | Display name / instrument hint ("Rhodes", "808") |
| `low`, `high` | note name | Register range (`"C2"`, `"G5"`); C4 = MIDI 60 |
| `grid` | int | Steps per beat for this part's step strings |
| `velocity` | int | Base velocity 1–127 before energy and accents |
| `blocks` | Block[] | What the part plays over bar ranges; blocks must not overlap |
| `density` | number, optional | 0..1; absent or 0.5 = as written. Set by the plugin's simplify and intensify tweaks (P1-21); see "Density" below |
| `humanize` | number, optional | 0..1: how far timing and velocity drift from the grid. 0 = on the grid, absent = 0.3 (the default feel), 1 = loose. Set by the humanize tweak |
| `seed` | integer, optional | 0..4294967295. The part's own seed, set by re-roll (P1-22) |
| `touch` | object, optional | Note edits from the Studio's note editor: `{ remove: [{ bar, beat, pitch }], add: [literal notes] }`. See "Touch" below |

The last four are written by the plugin, not by the model. Leave them out when writing a score; keep them as they are when editing one.

### Block

A block covers `startBar..endBar` (inclusive). Only the fields that matter for the part's role are read. Leave the others out; a field that is absent and one that is `null` mean the same.

| Field | Roles | Meaning |
| --- | --- | --- |
| `startBar`, `endBar` | all | Bar range, inclusive |
| `rhythm` | chords, pad, arp, bass, melody, counter | Step string: see tokens below |
| `voicing` | chords, pad | `close open drop2 drop3 rootless shell spread quartal power` |
| `arpPattern` | arp | `up down updown random chord_tones` |
| `motif` | melody, counter | Id of the motif to play |
| `transforms` | melody, counter | Applied in order: `transpose:+2` (degrees), `invert`, `retrograde`, `displace:+0.5` (beats), `augment`, `diminish`, `octave:+1` |
| `repeatEvery` | melody, counter | Motif repeat period in beats; 0 = once at the block start |
| `groove` | drums | A named groove from the table below: an idiomatic pattern with its own feel. Lanes in `drums` add voices the groove doesn't have; a lane for a voice the groove already plays is ignored. |
| `drums` | drums | `[{ voice, steps }]`: one step string per voice |
| `fill` | drums | `none snare_roll tom_run kick_build crash_end half_time_break`: a fill in the block's last bar |
| `notes` | any | Literal notes `[{ bar, beat, beats, pitch, velocity }]`. They are added on top of the block content, then quantized and range-checked. `pitch` is a note name. |
| `articulation` | pitched | `legato normal staccato` |

### Step tokens

| Token | chords / pad / arp | bass | drums | melody / counter (with `rhythm`) |
| --- | --- | --- | --- | --- |
| `.` | rest | rest | rest | rest |
| `-` | hold previous | hold previous | — | hold previous |
| `x` | hit | chord root | hit | next scale step in the line |
| `X` | accented hit | accented root | accent | accented next step |
| `g` | — | ghost root | ghost note | — |
| `R` `3` `5` `7` `8` | — | root, third, fifth, seventh, octave of the current chord | — | chord tone |
| `1` | — | root (same as `R`) | — | — |
| `2` `4` `6` | — | the scale note a 2nd, 4th or 6th above the chord root (passing and neighbour tones) | — | — |
| `a` | — | chromatic approach into the next chord's root | — | — |

For melody, if `motif` is set, `rhythm` is ignored and the motif's own rhythm is used. If only `rhythm` is set, the realizer draws a stepwise line over chord tones. That is the instant-sketch path.

### Drum voices

`kick snare clap rim closed_hat pedal_hat open_hat low_tom mid_tom high_tom crash ride ride_bell shaker tambourine cowbell`, and hand percussion (P1-3, 2026-10-27) for afrobeats, amapiano, latin and dancehall: `conga_high conga_low conga_mute bongo_high bongo_low clave timbale_high timbale_low agogo_high agogo_low cabasa guiro woodblock triangle`. These map to General MIDI on channel 10 (congas 63, 64 and 62; bongos 60 and 61; clave 75; timbales 65 and 66; agogo 67 and 68; cabasa 69; guiro 73; woodblock 76; triangle 81). They also map to v1's seven sublanes (kick, snare, clap_rim, hats, toms, cymbals, aux_kit) for per-sublane export; hand percussion goes to aux_kit.
- **Density:** a clave never changes (it is the pattern the others lock to); cabasa, guiro and triangle fill like hats; the other hand drums and bells get ghost notes between the beats, like the kick and snare.

### Grooves

A drums block can call a groove by name instead of writing every lane. Each groove is for one meter; in another meter it is ignored. The groove's lanes are the groove: `drums` lanes only add voices it doesn't have (a lane for a voice it already plays is ignored). Prefer the groove that fits the style, then vary it with a `fill`, an added voice, or another groove (or your own lanes, without a groove) in a later block for a new section.

| Groove | Meter | What it plays |
| --- | --- | --- |
| `four_on_floor` | 4/4 | House: kick on every beat, clap on 2 and 4, off-beat open hats, rolling 16th shaker |
| `tech_house` | 4/4 | Tech house: four-on-the-floor kick, clap on 2 and 4, off-beat pedal hat, ride on the beat, a pushed ghost snare |
| `boom_bap` | 4/4 | Boom bap: syncopated kick, laid-back snare on 2 and 4, 8th hats (pair with swing around 0.15) |
| `lofi` | 4/4 | Lofi: soft kick with an off-beat push, late snare and clap on 2 and 4, ghosted hats (pair with swing) |
| `trap` | 4/4 | Trap (half-time at 130-170 BPM): sparse kicks, clap on 3, 8th hats with a 32nd roll before the bar line |
| `drill` | 4/4 | UK drill: half-time snare on 3 then on 4 in bar 2, sliding kicks off the downbeat, tresillo hats |
| `dembow` | 4/4 | Reggaeton dembow: kick on every beat, snare on the 3-3-2 dembow accents (soft, then strong), light 8th hats |
| `funk` | 4/4 | Funk (Funky Drummer): syncopated kick, backbeat snare with ghost notes, accented 16th hats opening on the e of 2 and 4 |
| `rock` | 4/4 | Rock: kick on 1 and 3 with pushes, snare on 2 and 4, 8th hats, crash on the first downbeat |
| `pop` | 4/4 | Pop: kick on 1 and the and of 2 and 3, clap and tambourine on 2 and 4, 8th hats |
| `ballad` | 4/4 | Ballad: soft kick on 1 and 3, cross-stick on 2 and 4, gentle 8th hats |
| `neo_soul` | 4/4 | Neo-soul: behind-the-beat pocket, late snare and hats, ghosted 16ths |
| `dnb` | 4/4 | Drum and bass: two-step kick and snare with ghost snares, ride 8ths, off-beat hats |
| `half_time` | 4/4 | Half-time: kick on 1, snare on 3, 8th hats; slow hip hop and builds |
| `cinematic_toms` | 4/4 | Cinematic: big low-tom ostinato over kick on 1 and 3, crash on the first downbeat |
| `sparse_pulse` | 4/4 | Ambient: a soft pulse; kick on 1, ride quarter notes, light shaker |
| `afrobeats` | 4/4 | Afrobeats: Naija afropop pocket; kick on 1, the and of 2 and 3 (a push on the and of 4 in bar 2), rim on the 3-2 clave skips, clap on 4, galloping hats, swung 16th shaker, conga answers (100-115 BPM, pair with swing around 0.15) |
| `afrobeats_bounce` | 4/4 | Afrobeats: bouncy percussion-led afropop; 3-3-2 kick, rim answering on the e and a, clap on 2 and 4, agogo bell line, rolling 16th shaker, interlocking congas and bongos (105-118 BPM, pair with swing around 0.18) |
| `afrobeats_afrofusion` | 4/4 | Afrobeats: slow afro-fusion / afro-R&B; soft kick on 1, the a of 2 and 3, late rim on the clave skips, snap-clap on 4, laid-back hats with ghosts, light shaker and conga (85-100 BPM, pair with swing around 0.22) |
| `afroswing` | 4/4 | Afroswing: UK afroswing (J Hus, Kojo Funds); dancehall-style 3-3-2 kick, clap on 2 and 4, rim skip on the a of 2 and the and of 4, swung galloping hats and shaker (95-110 BPM, pair with swing around 0.25) |
| `amapiano` | 4/4 | Amapiano: classic piano; soft four-on-the-floor kick, quiet clap on 2 and 4, off-beat open hat, swung 16th shaker, syncopated rim and conga clave around the log drum (110-115 BPM, pair with swing around 0.2) |
| `amapiano_private_school` | 4/4 | Amapiano: private school; soft kick on 1 and 3, late rim and shaker, off-beat open hat, brushed snare ghosts, lots of space for keys and log drum (108-113 BPM, pair with swing around 0.25) |
| `amapiano_bacardi` | 4/4 | Amapiano: bacardi / sgija; busy syncopated kick, clipped snare on 2 and 4, rattling accented 16th shaker, syncopated low and mid toms, off-beat open hat, clap pickups (112-118 BPM, pair with swing around 0.15) |
| `afro_house` | 4/4 | Afro house: four-on-the-floor kick, clap on 2 and 4, off-beat open hat, 16th shaker, rim on the 3-2 clave, conga and bongo interplay (118-124 BPM, pair with swing around 0.12) |
| `afro_house_tribal` | 4/4 | Afro house: tribal / percussive; four-on-the-floor kick, no clap, toms carrying the 3-3-2, 16th shaker, clave alternating 3-2 and 2-3, woodblock and off-beat cowbell (118-124 BPM, pair with swing around 0.1) |
| `gqom` | 4/4 | Gqom: Durban broken beat; no four-on-the-floor, kick on 1 and the 3-3-2 skips with gaps, heavy toms answering, snare on 3, sparse off-beat shaker, rim stabs (120-128 BPM) |
| `dancehall` | 4/4 | Dancehall: modern bounce; kick on 1 and the a of 1 in each half bar, snare on the and of 2 and the and of 4 (together the 3-3-2), rim on 2 and 4, 8th hats, 16th shaker (90-105 BPM, pair with swing around 0.08) |
| `dancehall_steppers` | 4/4 | Dancehall: digital steppers; four-on-the-floor kick under a snare punching the full 3-3-2 twice a bar, closed hats around an off-beat open hat (95-110 BPM) |
| `reggae_one_drop` | 4/4 | Reggae one drop (triplet grid): kick and cross-stick together on beat 3 only, nothing on 1, shuffled triplet hats, hat foot on 2 and 4 (65-85 BPM) |
| `reggaeton_perreo` | 4/4 | Reggaeton: modern perreo; four-on-the-floor kick, dembow snare with clap on the strong hits, a pickup in bar 2, accented 16th hats, open hat and timbale fill at the end of bar 2 (88-98 BPM) |
| `moombahton` | 4/4 | Moombahton: Dutch-house reggaeton; four-on-the-floor kick, clap on the dembow accents, rolling 16th hats, off-beat open hat, tom pickup in bar 2 (105-112 BPM) |
| `baile_funk` | 4/4 | Baile funk: tamborzão (funk carioca); heavy kick cell on 1, the a of 1, the and of 2, 3 and the e of 4, conga/atabaque answers, clap on 2 and 4, dry rim (125-135 BPM) |
| `baile_funk_mandelao` | 4/4 | Baile funk: mandelão / funk automotivo (São Paulo); fast, kick on the 3-3-2 every half bar, clap on 2 and 4, off-beat rim, cowbell stabs (130-150 BPM) |
| `trap_triplet` | 4/4 | Trap: triplet-hat flow (16th-triplet grid); kick on 1 and pushes, clap on 3, hats in 8th triplets with a 16th-triplet roll at the end of bar 2, open hat answer (130-160 BPM) |
| `trap_rage` | 4/4 | Trap: rage (half-time); hard kick on 1 and stuttered pushes, clap on 3, snare pickup at the end of bar 2, plain 8th hats, open hat on the and of 4, crash every 2 bars (145-170 BPM) |
| `trap_plugg` | 4/4 | Trap: plugg / pluggnb (half-time); bouncy kick on 1, the a of 2 and the and of 3, clap on 3, 8th hats with occasional 16th doubles, rim on the a of 4, soft open hat (140-160 BPM) |
| `trap_soul` | 4/4 | Trap soul (half-time): Bryson Tiller-style; sparse kick, late clap on 3, 8th hats with 16th flourishes, ghosted rim, soft shaker (120-150 BPM, pair with swing around 0.1) |
| `drill_ny` | 4/4 | Drill: NY / Brooklyn drill (Pop Smoke, 808Melo); half-time snare on 3 with a ghost before it and a pickup in bar 2, bouncy syncopated hats, kick on 1 and the a of 2, perc rim stabs (140-145 BPM) |
| `phonk_drift` | 4/4 | Phonk: drift phonk; hard kick on 1 and the a of 2, clap on 2 and 4, driving cowbell on the 3-3-2, 16th hats, open hat on the and of 4 (120-140 BPM) |
| `phonk_memphis` | 4/4 | Phonk: Memphis / classic phonk (half-time); 808 kick on 1 and pushes, clap and snare on 3, 16th 808 hats, cowbell off-beats (130-150 BPM) |
| `jersey_club` | 4/4 | Jersey club: the five-kick bounce on 1, 2, 3, the a of 3 and the and of 4; clap on 2 and 4, 8th hats, rim on the and (130-145 BPM) |
| `jersey_club_bounce` | 4/4 | Jersey club: kick-roll variant; five-kick pattern in bar 1, bar 2 rolls 1-3-5-9-11-13-15, clap on 2 and 4 with a pickup on the a of 4, 16th hats (135-150 BPM) |
| `uk_garage` | 4/4 | Uk garage: 2-step; kick on 1 and the and of 3 (skipping beat 3), snare on 2 and 4, shuffled off-beat hats with ghosts, syncopated rim, swung shaker (130-138 BPM, pair with swing around 0.45) |
| `uk_garage_shuffle` | 4/4 | Uk garage: 4x4 garage shuffle; kick on 1 with soft off-beat kicks, snare on 2 and 4 with a ghost at the bar end, low clap under, swung ghosted hats and shaker (120-128 BPM, pair with swing around 0.45) |
| `uk_funky` | 4/4 | Uk funky: tribal syncopated kick, clap on 2 and 4, rim on the 3-3-2 skips, congas, off-beat open hat, swung 16th shaker (128-132 BPM, pair with swing around 0.3) |
| `jungle` | 4/4 | Jungle: chopped Amen break; kick on 1, the and of 1 and the and/a of 3, snares on 2 and 4 with the Amen's skipping ghosts, 8th ride, crash in bar 2 (160-175 BPM) |
| `bossa_nova` | 4/4 | Bossa nova: cross-stick on the bossa clave over two bars, kick on 1 and 3 with pickups on the and of 2 and 4, 8th hats, hat foot on 2 and 4 (120-145 BPM) |
| `samba` | 4/4 | Samba: surdo kick on every beat with pickups and accents on 2 and 4, 16th ganzá shaker accented on the a, tamborim rim figure over two bars, two-tone agogo (90-110 BPM) |
| `cumbia` | 4/4 | Cumbia: kick on 1 and 3, guiro scraping an 8th and two 16ths, cowbell on the off-beats, conga mutes on the beat with open tones on the and of 2 and 4, cross-stick on 2 and 4 (85-100 BPM) |
| `salsa` | 4/4 | Salsa: son clave 2-3 (one 4/4 bar = one cut-time clave cycle); campana bell on the beats, conga tumbao with a slap and open tones on 4 and the and of 4, light kick on the bass anticipations (85-105 BPM) |
| `rnb` | 4/4 | R&b: modern R&B (SZA, Summer Walker); sparse kick on 1 and the a of 2, late snap-clap on 2 and 4, 16th hats with rolls, ghost rim, light shaker (60-80 BPM, pair with swing around 0.12) |
| `rnb_new_jack_swing` | 4/4 | R&b: 90s new jack swing; punchy kick on 1, the and of 2 and the and of 3, snare and clap on 2 and 4, heavily swung 16th hats, tambourine on 2 and 4 (100-115 BPM, pair with swing around 0.45) |
| `gfunk` | 4/4 | G-funk: West Coast; laid-back kick on 1, the a of 2 and 3, snare and clap on 2 and 4, accented 16th hats, 8th shaker, open hat on the and of 4 (88-98 BPM, pair with swing around 0.12) |
| `disco` | 4/4 | Disco: four-on-the-floor kick, snare on 2 and 4, open hat on every off-beat with closed hats around it, tambourine on 2 and 4 (110-125 BPM) |
| `jazz_swing` | 4/4 | Jazz swing (triplet grid): spang-a-lang ride, hi-hat foot on 2 and 4, feathered kick, cross-stick on 4 |
| `brush_swing` | 4/4 | Brushes (triplet grid): swirling brush snare, feathered kick, hi-hat foot on 2 and 4 |
| `jazz_waltz` | 3/4 | Jazz waltz (triplet grid): skipping ride, hi-hat foot on 2 and 3, feathered kick |
| `waltz` | 3/4 | Waltz: kick on 1, cross-stick on 2 and 3, 8th hats |
| `six_eight` | 6/8 | 6/8: kick on 1, snare on 4, every eighth on the hats with accents on 1 and 4; ballads and folk |
| `gospel_shuffle` | 6/8 | Gospel 6/8: kick on 1 with a pickup on 6, snare on 4 with a ghost, accented hats |

## Realization (what `core` guarantees)

1. The output is exactly `bars` long, with every note inside the clip.
2. Pitched notes stay inside `[low, high]`. Out-of-range notes are folded by octave.
3. `bass`, `melody` and `counter` are monophonic: an overlapping note is truncated at the next onset.
4. Pitches fit the key and mode unless they come from a chord symbol, an `alter`, or a literal note. The report lists every out-of-key note.
5. Chord voicings minimise voice movement between consecutive chords within the chosen voicing family.
6. `swing` delays off-beat steps. Humanization (timing ±, velocity ±) comes from the seed. The same IR and seed always give the same notes.
7. Output formats: SMF type 1 with one track per part (drums on channel 10), plus a JSON note list and a realization report (warnings, adherence measures).

## Resolved details (as implemented in `core`)

These are the behaviours that matter when writing an IR. The full list is in `core/README.md`.

- **Bar length:** a bar should have `beatsPerBar × grid` steps. A bar whose length is a whole multiple or divisor of that (up to 8 times as long) is a resolution: its steps are spread evenly over the bar, as if the part's grid were that fine. `"x...x..."` on a 16-step bar is a hit on beats 1 and 3, and 32 steps on a 16-step bar are 32nd notes. Other short bars are padded with rests and other long bars truncated. Unknown tokens become rests. Each case warns. Without `|`, the string is cut into bar-sized chunks. Holds (`-`) continue across bar lines.
  - **Update 2026-10-01:** a short bar whose length divided the bar used to be tiled (`"x..."` over 16 steps became 4 repeats), and long bars were always truncated. Every model tested wrote half- and double-resolution bars meaning the same rhythm, so they are now read that way. An older score that relied on tiling plays differently.
- **Swing:** delays off-beat steps by `swing × one step length` (0 to 0.75). Only even grids swing; triplet grids never do. Motif notes swing too; literal notes don't.
- **Energy:** velocity × `1 + (energy − 0.6) × 0.5`, clamped to 0.6–1.25.
- **Chords and pads:** a held hit that crosses a chord change is re-struck at the change. Holds stop at chord gaps. With no rhythm, each chord is struck once and held. Default voicing is `close` for chords and `open` for pads. If a voicing doesn't fit the range, the next fallback is tried, then close, with a warning.
- **Bass:** `7` on a chord without a 7th uses the scale's 7th. `a` approaches the next chord's root by a semitone; after the last chord it approaches the first (the clip loops). A slash bass is the root for `R x X g`.
- **Motifs:** in 5- and 6-note scales, degrees wrap by the scale size. In the compact string, a token that can't be read is skipped with a warning; one with a readable duration but an unknown pitch becomes a rest of that length. `augment` and `diminish` take an optional factor (`augment:1.5`). A motif that leaves the range is shifted whole by octaves first, so its contour survives.
- **Fills** cover the last `max(1, numerator/2)` beats of the block's last bar (`half_time_break` covers the whole bar) and replace the snare, tom and hat hits there.
  - Use a fill to mark a section change (into a chorus, a drop or a new section), not at every phrase end. Most blocks have no fill. An idea of 4 bars or less loops, so a fill in it plays every time round: leave it out unless the user asks for one. An idea of 8 bars or more has one fill at most, at its end.
  - Choose the fill for the style: `crash_end` or none for house, techno and most loop-based electronic music; `kick_build` into a drop; `half_time_break` for a breakdown in trap, drill and hip-hop (their rolls are hat rolls, written in the hat lane); `tom_run` for rock, funk and live-band styles; `snare_roll` for marching, pop, rock and builds.
  - A `snare_roll` has a different shape in each block and each realization (seeded): a build that doubles on the last beat, a short last-beat roll, accents in threes, snare into toms, or a broken pickup with gaps.
- **Drums** ignore `low`/`high`. `-` in a drum lane is a rest.
- **Density** (P1-21): a part's `density` (plus the plugin's live density knob, offset around 0.5) thins or fills every step pattern the part plays: rhythms, drum lanes and named grooves (which keep their feel), and motifs.
  - Below 0.5, onsets go weakest first: ghosts, then by metric weight (sixteenths, eighths, beats, the downbeat), accents last. At 0 only the strongest onset of each pattern bar is left. In pitched parts a removed onset becomes a hold when a note sounds into it, so the note before it lasts longer; otherwise a rest. A motif loses its weakest short notes, merged into the note before them.
  - Above 0.5, onsets are added, up to as many as the pattern has (at 1): chords, pads, arps and melody lines on the strongest empty steps; bass roots on beats and ghost roots between them; hats, ride, shaker and tambourine fill their strongest empty steps; kick, snare, clap, rim and cowbell get ghost notes between the beats; crash, ride bell and toms are never filled. Nothing finer than a sixteenth is added. A motif splits its longest notes, the second half a scale step toward the next note.
  - Literal notes and fills never change. Ties are broken by the seed, so the same score and seed realize identically.
- **Re-roll** (P1-22): a part with its own `seed` realizes from that seed instead of the clip's, and makes seeded choices. The score's choices stay: chords, motifs, rhythm, groove, range. The take changes:
  - Chords and pads start from one of the few best first voicings (another inversion or top note) and voice-lead from there, with a little seeded freedom on the way. Held chords may be struck again halfway through.
  - Each bar of a rhythm or drum lane has a chance of one small move: a weak onset pushed a step earlier, a held chord re-struck on a beat, a bass root turned into a fifth or octave, a held bass note split, a chromatic approach on the bar's last eighth, a ghost note added or a weak hat dropped. Crash, ride bell and toms don't move.
  - A bass may sit its roots a little higher or lower; an arp starts elsewhere in its figure; a rhythm-only line starts the other way and arches higher or lower.
  - Each motif statement has a chance of one change: a short note moved a scale step, or two touching notes swapping lengths. The first note and accents never change.
  - Every rule above still holds (range, monophony, key: the moves use chord tones, scale steps and approaches, which are intentional). A part without `seed` realizes exactly as before.
- **Humanize amount:** `humanize` scales the timing drift (up to 8 ms at 0.3, chords moving together) and the velocity drift (±6, ±3 for soft notes) linearly. Literal notes are never humanized.
- **Touch** (P1-23): a part's `touch` is applied to its realized notes after everything else (density, re-roll, humanize, range, monophony), so the rest of the part stays generative and the edits stay put.
  - Each `remove` takes out the note of that pitch whose onset is nearest `bar`/`beat`, within a 32nd note either way (so humanize drift still matches). If no note is that close, it does nothing.
  - Each `add` is a literal note (same fields as a block's `notes`), played exactly: not quantized, humanized or range-folded, and never reported as out of key. It replaces a note of the same pitch at the same onset; in a monophonic part (bass, melody, counter) it replaces any note at that onset and cuts a note sounding into it.
  - The plugin writes it from the note editor (`editNotes`, docs/bridge-spec.md): a move, resize or velocity change is a removal plus an addition, and removing a note an earlier edit added takes that addition back. When nothing is left, `touch` goes, and the part realizes as written again. A part without `touch` realizes exactly as before.
- **Literal notes:** `bar` is the absolute clip bar. Timing and velocity are exact: not quantized, and not humanized (P1-20, 2026-10-03), so a captured performance keeps its feel.
- **Overlapping blocks:** the later block in IR order owns the shared bars. On overlapping chords, the later onset wins.
- **Harmony:** empty harmony means an implicit tonic chord, with a warning. `C2` is read as Csus2 and `C4` as Csus4. Dominant and major `11` chords are voiced without the 3rd.
- **Out of key:** tones from chord symbols, `alter`, literal notes and bass approaches count as intentional and are not reported.

## Example

```json
{
  "ir": "flowstate.score.v0",
  "title": "Late-night dorian loop",
  "context": { "tempo": 88, "meterNumerator": 4, "meterDenominator": 4, "tonic": "D", "mode": "dorian", "bars": 4, "swing": 0.15, "style": ["neo-soul"] },
  "form": [ { "name": "A", "startBar": 1, "bars": 4, "energy": 0.55 } ],
  "harmony": "Dm9:4 | G13:4 | Em7:4 | Fmaj7:2 A7#9:2",
  "motifs": [ { "id": "m1", "notes": "5:.75! 4:.25 3:1 r:.5 1:1.5" } ],
  "parts": [
    { "id": "keys", "role": "chords", "name": "Rhodes", "low": "A2", "high": "D5", "grid": 4, "velocity": 76,
      "blocks": [ { "startBar": 1, "endBar": 4, "rhythm": "x--- ..x- .x-- ....", "voicing": "rootless" } ] },
    { "id": "bass", "role": "bass", "name": "Finger bass", "low": "E1", "high": "G2", "grid": 4, "velocity": 90,
      "blocks": [ { "startBar": 1, "endBar": 4, "rhythm": "R--- ..5. R-.. ..a." } ] },
    { "id": "lead", "role": "melody", "name": "Flute", "low": "D4", "high": "A5", "grid": 4, "velocity": 84,
      "blocks": [ { "startBar": 1, "endBar": 2, "motif": "m1", "repeatEvery": 4 },
                  { "startBar": 3, "endBar": 4, "motif": "m1", "transforms": ["transpose:+2", "displace:+0.5"], "repeatEvery": 4 } ] },
    { "id": "drums", "role": "drums", "name": "Kit", "low": "C1", "high": "C6", "grid": 4, "velocity": 96,
      "blocks": [ { "startBar": 1, "endBar": 4, "fill": "snare_roll", "drums": [
        { "voice": "kick", "steps": "x.....x. ..x..... " },
        { "voice": "snare", "steps": "....X... ....X..g" },
        { "voice": "closed_hat", "steps": "x.x.x.x. x.x.xgx." } ] } ] }
  ]
}
```

In the example, block fields that do not apply are left out. Every other key is required.
