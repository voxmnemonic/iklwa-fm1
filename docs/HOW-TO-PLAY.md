# How to play it

IKLwA turns the M-VAVE FM-1 into a three-track synth: **BASS**, **LEAD** and **DRONE**, a chorus, and
the **TANK**, a feedback reverb you play. The screen is red on black.

When it starts, the boot screen sinks and a few words to She Who Weeps scroll up. They clear by themselves, or press any key to
skip to the grid. Then press **PLAY**. The first time, that is DEAD PARADE, the [stock project](#the-stock-project).

**On this page:** [the controls](#the-controls) · [the stock project](#the-stock-project) · [the grid](#the-grid-seq) ·
[a sound for every pattern](#a-sound-for-every-pattern) ·
[the tracks](#the-tracks-env) · [pitch bends](#pitch-bends) · [effects](#effects-fx) · [global and song](#global-link-and-song-glo) ·
[LFOs](#lfos-tap-lfo) · [mixer](#mixer-tap-arp) · [playing live](#playing-live) · [corrupt](#corrupt-tap-scl) ·
[saving and sounds](#saving-save) · [home](#home-home) · [with a drum machine](#with-a-drum-machine) · [MIDI](#midi)

## The controls

| Control | What it does |
|---|---|
| **PLAY** | Start and stop. When it stops, the notes let go and the tail rings out |
| **Black keys 1-3** | Pick a track: BASS, LEAD, DRONE |
| **Black keys 4-8** | The DRONE's stack: FIFTH, OCTAVE, MINOR, SUS, DREAD. With a DRONE step held, for that note only |
| **Black keys 9-11** | The held moves: BLOOM, ENTOMB, DROWN (see [Playing live](#playing-live)) |
| **White keys** | The 16 steps of the selected track. On some pages they do other jobs, written on the screen |
| **OCT- / OCT+** | Steps 1-16, 17-32, 33-48 and 49-64. On the ENV, FX and LFO pages they step through the groups. Held, they [bend the pitch](#pitch-bends) |
| **Main encoder** | Picks the track. On the ENV and FX pages it turns the pages |
| **K1-K4** | The four knobs. The screen labels what each one changes, and when you turn one the bottom line says what it does. Turn one quickly and it moves further |
| **SEQ, ENV, FX, GLO, LFO, ARP, SCL, EDIT, SAVE, HOME** | Open the pages below. A quick tap opens a page; holding the button while you press a key does something else |

## The stock project

**DEAD PARADE** is in slot 16: twelve patterns at 124 BPM in D phrygian, each with its own three sounds and its own effects. Between
them they play all 18 [built-in sounds](#sounds). Nothing else needs to be plugged in.

| Pattern | | What it is |
|---|---|---|
| 1 | Haunting | A lullaby on a music box in an empty house |
| 2 | Haunting | A voice under the floor, sliding between notes |
| 3 | Haunting | Mostly wind. The bell's pattern is shorter than the others, so it keeps landing somewhere new, and the tail climbs |
| 4 | Haunting | A procession: a slow heartbeat and a church organ |
| 5 | Heavy | The riff, at half speed, bass and wall together |
| 6 | Heavy | The foundry: a gallop, with chains on the backbeat |
| 7 | Heavy | One long note at a time, bending and dropping an octave |
| 8 | Heavy | The storm: sixteenths under a tremolo lead |
| 9 | Dance | Four to the floor, stabs and metal hats |
| 10 | Dance | A rolling bass that never stops |
| 11 | Dance | Acid, in a pattern of 24 steps over the kick's 16 |
| 12 | Dance | The lullaby comes back, over the kick |

**To load it:** tap SAVE, turn K1 to slot 16, and tap white key 1.

**To play it:** hold HOME and tap white keys 1 to 12. While it plays, the change comes at the end of the bar. Or turn on its song,
which goes through all twelve, eight bars each: tap GLO three times, then white key 3. Patterns 13 to 16 are empty, for yours.

It stays in the last slot until you save over it. Clear the slot and it is back.

## The grid (SEQ)

<img src="screens/grid_bass.png" width="240" alt="The grid for BASS"> <img src="screens/grid_drone.png" width="240" alt="The grid for DRONE">

One track at a time: its name, its length and 16 of its steps. The lane under the grid shows how far the duck pushes the
sound down, step by step.

The knobs shape the track from here: **K1** drive, **K2** cutoff, **K3** decay (DRONE: release), **K4** tune.

- **Step on or off:** tap its white key. A new DRONE step holds until the next one.
- **Note:** hold the step and turn K4.
- **Note length:** hold the step and turn the main encoder: 1 to 31 steps, or HELD until the next note.
- **Lock a sound to one step:** hold the step and turn a knob. On the grid, K1-K3 lock drive, cutoff and decay. On an ENV
  page, K1-K4 lock that page's settings. Each pattern holds 16 locks. Hold EDIT and tap a step to clear its locks.
- **Bend:** hold the step and tap OCT+ or OCT- (see [Pitch bends](#pitch-bends)).
- **Accent:** hold LFO and tap a step.
- **Ratchet** (2, 3 or 4 fast hits): hold ARP and tap the step. Each tap adds one more.
- **Copy a step:** hold it and tap other steps. Notes, lengths, bends and locks go along.
- **Track length** (1-64): hold SCL and tap the last step you want. Tracks of different lengths drift against each other.
- **Mute:** hold EDIT and tap the track's black key.
- **Solo:** hold ARP and tap it. Tap others to add them. When none are left, the earlier mutes come back.
- **Clear the track:** hold EDIT and press OCT- twice. **The whole pattern:** hold EDIT and press SEQ twice.
- **Copy the pattern to the next slot,** sound and all: EDIT + OCT+.
- **Change pattern (1-16):** hold HOME and tap a white key. While playing, the change waits for the end of the bar.

## A sound for every pattern

Each pattern has its own sound: everything on the ENV pages, the LFOs, the bend RANGE and SLIDE, the mixer levels and all the FX
pages. Turn a knob and it changes the pattern you are on, and no other. When the next pattern starts, by hand, in a song or from a
drum machine, all three tracks and the effects change at once, on its first step.

- **To build a contrast:** make a pattern, copy it with EDIT + OCT+, go to the copy (hold HOME and tap its key) and twist it. A
  copy starts with the same sound.
- **To carry one track's sound to a pattern further away,** save it on [FILES](#sounds) and load it there.
- **The same everywhere:** tempo, swing, key, scale, mutes and what the LINK page follows (which drum ducks belongs to the
  pattern).
- A note still ringing when the pattern changes goes on with the new sound. The TANK's tail rings on, in the new tank.
- A project from before patterns had their own sounds gives every pattern the one it had.

## The tracks (ENV)

<img src="screens/osc1.png" width="240" alt="BASS's OSC 1 page"> <img src="screens/bass_filter.png" width="240" alt="BASS's FILTER page"> <img src="screens/stack.png" width="240" alt="The DRONE's STACK page">

ENV shows the track's settings four at a time, with a live picture of what they do. Press **ENV again** or **OCT+** for the
next group and **OCT-** for the one before. Tap a black key (1-3) to hear the track, even when stopped.

| Track | Groups |
|---|---|
| BASS | OSC 1, OSC 2, OSC 3, FILTER, F.ENV, AMP, DIRT, SEND, OUT |
| LEAD | TABLE, SCAN, OSC 2, FILTER, F.ENV, AMP, DIRT, SEND, OUT |
| DRONE | STACK, FM, MOTION, FILTER, F.ENV, AMP, DIRT, SEND, OUT |

### BASS: three oscillators and a ladder

In the style of the Model D. Each oscillator has its own WAVE: TRI, SHARK (between a triangle and a saw), SAW, SQUARE, WIDE
or NARROW. OSC 1 sets the root (TUNE), adds NOISE and has GLIDE. OSC 2 and OSC 3 have PITCH in semitones, FINE to
thicken it, and LEVEL. All of it goes through a four-pole low-pass that rounds off when pushed and whistles in tune with RES
at the top.

### LEAD: ten wavetables

<img src="screens/table.png" width="240" alt="LEAD's TABLE page"> <img src="screens/scan.png" width="240" alt="LEAD's SCAN page"> <img src="screens/table_step.png" width="240" alt="A step held on the TABLE page, with its own place">

A table is eight waves in a row, and the sound moves smoothly between them. On **TABLE**, K1 picks one of SAW, SQUARE, PULSE,
SYNC, FOLD, FM, VOWEL, ORGAN, BELL and GLITCH, and K3 (POSITION) is where in it the sound starts.

The picture shows both halves of it. On the left are the table's eight waves, first at the bottom; the heavy line is what
you hear now. On the right are the 16 steps, each drawn at the height of the wave it plays.

**SCAN** moves the sound through the table as the pattern plays. **PATH** is the route: RISE, BOUNCE, BEAT (once a beat),
ZIGZAG or RANDOM. **TRAVEL** is how far, up or down. **ENV>POS** starts every note away from its place, and **ENV TIME** is how
long it takes to come back.

**To put one step exactly where you want it,** hold the step on the TABLE page and turn K3. It gets a hollow block in the
picture and ignores the path.

**OSC 2** plays the same table: OFFSET reads it further on, and PITCH 2, FINE 2 and LEVEL 2 set the rest. On LEAD's **FILTER**
page, **TYPE** is LOW, BAND, HIGH, NOTCH or PEAK.

### DRONE: a stack of FM

<img src="screens/motion.png" width="240" alt="The DRONE's MOTION page"> <img src="screens/lead_filter.png" width="240" alt="LEAD's FILTER page, with TYPE">

Four FM layers. SPREAD sets them apart, DRIFT detunes them slowly, MOTION makes them breathe (RATE, DEPTH, BREATH for air,
SWAY for movement side to side).

### Every track

- **DIRT** is distortion, on every track: drive, type (SOFT, HARD, FOLD, RECT, FUZZ, RASP), shape and bias.
- **DUCK>CUT** on the FILTER pages of BASS and DRONE: the duck closes the filter as well.
- **SEND:** how much goes to the chorus and the TANK, how much the track ducks, and how much an accent does.
- **OUT:** level, pan, gate (note length within a step), low cut.

## Pitch bends

<img src="screens/bend.png" width="240" alt="The BEND page"> <img src="screens/bend_step.png" width="240" alt="A step held on the grid, bent up">

- **By hand:** hold **OCT+** or **OCT-**. The selected track bends for as long as you hold it and then slides back. A quick
  tap still does what OCT does on that page.
- **On a step** (BASS and LEAD): hold the step on the grid and tap OCT+ or OCT-. Each tap goes one level further: a semitone,
  a whole tone, then the full RANGE. A slanted line on the step shows it.
- **Recorded** (BASS and LEAD): with REC and PLAY on, a bend you hold goes into the steps that pass.
- **The BEND page:** tap **SEQ** until it shows (grid, punch-in lane, BEND). **K1** picks a bend and the white keys paint it on
  steps; the same key again straightens the step. **K2** is RANGE, 1 to 24 semitones. **K3** is SLIDE, from a snap to about three
  seconds. **K4** picks the track. RANGE and SLIDE are each track's own.

A bent step doesn't need a note. Put bends on the steps under a long note and its pitch moves while it rings. The dotted line
on the BEND page is the pitch now. The DRONE bends by hand and over MIDI, not on its steps.

## Effects (FX)

<img src="screens/tank.png" width="240" alt="The TANK page"> <img src="screens/node.png" width="240" alt="The NODE page"> <img src="screens/duck.png" width="240" alt="The DUCK page">

Press FX again, OCT+/- or turn the main encoder to move through them.

- **CHORUS:** RATE, DEPTH, WIDTH, RETURN.
- **TANK:** DENSE goes from plain echoes to a smear. REGEN is the feedback: past 100% the tail feeds itself and stays in
  bounds. TIME is 7 to 97 ms a pass. TONE makes each pass darker or thinner.
- **NODE:** what happens inside the loop. DRIVE, the kind (CLEAN, GRIT, FOLD, RUST), WANDER, and SINK: below 0 the tail
  falls by octaves, above 0 it climbs.
- **DUCK:** what pushes the sound down (FROM), how far (DEPTH), how long it takes to come back (RELEASE), and how much the
  TANK ducks too. FROM is AUTO (a kick drum heard over MIDI, else every beat), BEAT, one drum track, or ANY of them. A drum
  track is one heard over MIDI, so on its own the synth ducks only on AUTO or BEAT. The bottom line says which it is doing.
- **OUTPUT:** the TANK's return, a little DIRT on the whole mix, TONE, OUT.

## Global, link and song (GLO)

**GLO** has tempo, swing, the selected track's length and the pattern. Press it again for **LINK** (see
[With a drum machine](#with-a-drum-machine)), and once more for **SONG**, a list of up to 64 patterns played in order:

- K1 picks an entry, K2 its pattern, K3 how many bars it plays, K4 whether the song loops or stops at the end.
- White key 1 adds an entry, 2 deletes it, 3 turns song mode on or off, 4 makes PLAY start from that entry.

## LFOs (tap LFO)

<img src="screens/lfo.png" width="240" alt="The LFO page">

Every track has two. **K1** what it moves, **K2** how fast (1/16 to 8 bars, in time with the tempo), **K3** how far and
which way, **K4** the shape: sine, triangle, saw, square or random. Press LFO again or OCT+/- for the other one. Your own
setting stays as it is, so a save keeps what you set.

## Mixer (tap ARP)

**K1** picks a track, the chorus, the TANK or the main output, and **K2** sets how loud it is.

## Playing live

<img src="screens/keys.png" width="240" alt="The KEYS page"> <img src="screens/drown.png" width="240" alt="The grid with DROWN held">

- **Tap EDIT** for **KEYS:** the white keys play the selected track. **K1** key, **K2** scale, **K3** octave, **K4** track. A
  held key holds the note. Tap EDIT again for the grid with the keyboard still on, and once more to turn it off.
- **REC** turns on live mode. With PLAY on too, what you play on KEYS is recorded. On the grid, black keys 1-3 play and
  record the tracks.

Hold these for as long as you want them:

| Hold | What it does |
|---|---|
| Black 9 | **BLOOM:** the tail grows |
| Black 10 | **ENTOMB:** the tail freezes |
| Black 11 | **DROWN:** the whole mix goes into the TANK |
| LFO | **DESCENT:** the tail falls by octaves |

While one is held, its name sits in the top bar and the rest of the page stays readable. On HOME she reacts to it, with the
name across the middle.

**The punch-in lane:** tap **SEQ** on the grid to sequence BLOOM, ENTOMB and DROWN, one bar of each per pattern. Black keys
9-11 pick the row, white keys set its steps. Tap SEQ again for the bends, and once more to go back.

## Corrupt (tap SCL)

Every white key is a different random change to the selected track. **K1** picks the track, **K2** how many steps change, and
**K3** the kind: DRIFT moves hits, SLIP moves notes, STUTTER adds rolls, ERASE removes hits, SPAWN adds them, ACCENT flips
accents, ALL mixes them. Tap the same key again to undo it, or another key to add a change on top.

## Saving (SAVE)

<img src="screens/files.png" width="240" alt="The FILES page">

16 project slots, the last with the [stock project](#the-stock-project) in it until you save there. **K1** picks a slot, **K3** moves along the project's name and **K4** changes the letter. White key **1**
loads, **2** saves (so does SAVE again), **3** clears the slot, **4** starts an empty project with the same sounds. When
something needs confirming, the screen asks you to press again.

### Sounds

<img src="screens/sounds.png" width="240" alt="LEAD's sounds">

Each track also has 16 places for sounds, apart from the projects, so a sound you like can go into any project. On FILES, tap
the track's **black key** (1-3). **OCT+/-** or the PRESETS knob also moves through the lists: projects, BASS, LEAD, DRONE.

- **K1** picks a place. White key **1** loads it, **2** saves the track's sound there (so does SAVE), **3** clears it.
- **K3** and **K4** write the name, as for a project.
- **4 is BACK:** the track as it was when you opened its list, or when this pattern came in. Try as many as you like, playing or stopped.
- The track's black key again plays it. When stopped, loading plays it too.

The first six places start with a built-in sound. You can save over one; clear the place and the built-in is back. The small
square marks the one you loaded or saved last.

| Place | BASS | LEAD | DRONE |
|---|---|---|---|
| 1 | **OBSIDIAN** hard and dark, a place to start | **WIDOW** a voice sliding between its vowels | **MAUSOLEUM** a minor stack, breathing slowly |
| 2 | **LEVIATHAN** hold a note: it surfaces slowly and churns | **MUSIC BOX** small, cold, a little out of tune | **GHOST CHOIR** many voices, none of them close |
| 3 | **IRON LUNG** folded metal that gasps in eighths | **REQUIEM** a drowned pipe organ | **COLD AIR** more wind than note |
| 4 | **HEARTBEAT** a thump like a kick drum | **BONESAW** sync torn through a fuzz | **WALL OF ASH** fifths through a burning amp |
| 5 | **NIGHT DRIVE** a rubbery pluck for sixteenths | **CHAIN** struck metal: snare, hats, clank | **RAVE KNIFE** a short minor stab |
| 6 | **ABYSS** a slow, round swell from below | **ACID VEIN** a line that bites on the accents | **ENGINE ROOM** machinery that pumps in eighths |

A sound is everything on the track's ENV pages, its two LFOs, and its bend RANGE and SLIDE. Notes, locks, the effects and the
mix stay as they are. The sound you load goes to the pattern you are on and is part of the project, so save the project too if you
want it there next time.

**Nothing saves by itself.** After a save or a load, the FM-1 starts up with that project next time.

## Home (HOME)

<img src="screens/home.png" width="240" alt="HOME: She Who Weeps, the three tracks' filter shapes, and the knobs"> <img src="screens/face0.png" width="240" alt="Another of her faces glitching in">

She Who Weeps, and every track's filter. Press HOME again to go back.

**The filters:** black keys 1-3 or the main encoder pick the track. **K1** is its cutoff, **K2** its resonance, **K3** how far the
filter envelope moves it, and **K4** DUCK>CUT, or on LEAD the filter TYPE. They are the settings of the FILTER page on ENV.
The three shapes follow the knobs as you turn. While a track sounds, the upright line in its shape shows where the cutoff is at
that moment, moved by the envelope, LFOs, locks and duck.

Now and then another of her faces glitches through. The harder you push the TANK (REGEN on its FX page, DRIVE and SINK on
NODE), the worse she takes it: static in her face, the screen tearing, and her other faces breaking through. During DESCENT the
scream stays.

## With a drum machine

<img src="screens/link.png" width="240" alt="The LINK page">

The synth plays on its own, and the stock project is complete without drums. It can also follow a drum machine: its clock, its
pattern changes, and its kick for the duck. It has the same buttons and pages as
[CUdGEL](https://github.com/voxmnemonic/CUdGEL), a separate drum firmware for another FM-1.

CUdGEL's side of the USB-C link is still in testing and not in a CUdGEL release yet. With a CUdGEL build that has it,
connect the two with a USB-C data cable, then on CUdGEL hold EDIT and press GLO. Both run on their batteries.

On the LINK page **K1-K4** choose what to follow: its clock and transport, its patterns, which drum ducks, its held moves.
While a clock comes in, the bottom line shows its wobble: how far off its pulses come, in milliseconds. Over Bluetooth 5 to 15 is
normal. The steps even it out.

<img src="screens/talk.png" width="240" alt="HOME while linked: She Who Weeps says I CAN HEAR YOU THROUGH THE WATER">

**They talk.** With a CUdGEL build that does it too, She Who Weeps and the Magic Maker hold a conversation, a line at a time in
turn. Open HOME on both to watch: whoever is listening opens their eyes and looks aside, and shows three dots. Their lines are
also at the bottom of the grid and the other pages. If he falls silent, she says so and goes back to her own lines.

## MIDI

| Message | What it does |
|---|---|
| Clock, Start, Continue, Stop | The steps follow it. A second Stop empties the TANK |
| Program Change 0-15 | Pattern 1-16, at the end of the bar while playing |
| Channel 10, CC 106 | Whose line it is when the characters talk: the line times 2, plus 1 if it is hers |
| Channels 1-3, notes | Play BASS, LEAD, DRONE |
| Channels 1-3, pitch bend | Bends that track, as far as its RANGE |
| Channel 10, notes 36-43 | Eight drums that duck the sound; they make no sound here. 36 is the kick |
| Channel 10, CC 102-105 | Hold BLOOM, ENTOMB, DROWN, DESCENT (64 and up is held) |
| Channel 10, CC 107 | Answers with CC 108 and the same value, so the other end knows it is IKLwA |

---

The pictures come from the firmware's own drawing code: `tools/doc_screens.sh` makes them again after a change to the screens.
