# How to play it

Unnamed (a working title) turns the M-VAVE FM-1 into a three-track synth: **BASS**, **LEAD** and **DRONE**, a chorus, and
the **TANK**, a feedback reverb you play. The screen is red on black.

When it starts, press any key to skip the boot screen.

## The controls

| Control | What it does |
|---|---|
| **PLAY** | Start and stop. When it stops, the notes let go and the tail rings out |
| **Black keys 1-3** | Pick a track: BASS, LEAD, DRONE |
| **Black keys 4-8** | The DRONE's stack: FIFTH, OCTAVE, MINOR, SUS, DREAD. With a DRONE step held, for that note only |
| **Black keys 9-11** | The held moves: BLOOM, ENTOMB, DROWN (see [Playing live](#playing-live)) |
| **White keys** | The 16 steps of the selected track. On some pages they do other jobs, written on the screen |
| **OCT- / OCT+** | Steps 1-16, 17-32, 33-48 and 49-64. On the ENV, FX and LFO pages they step through the groups |
| **Main encoder** | Picks the track. On the ENV and FX pages it turns the pages |
| **K1-K4** | The four knobs. The screen labels what each one changes, and when you turn one the bottom line says what it does. Turn one quickly and it moves further |
| **SEQ, ENV, FX, GLO, LFO, ARP, SCL, EDIT, SAVE, HOME** | Open the pages below. A quick tap opens a page; holding the button while you press a key does something else |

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
- **Accent:** hold LFO and tap a step.
- **Ratchet** (2, 3 or 4 fast hits): hold ARP and tap the step. Each tap adds one more.
- **Copy a step:** hold it and tap other steps. Notes, lengths and locks go along.
- **Track length** (1-64): hold SCL and tap the last step you want. Tracks of different lengths drift against each other.
- **Mute:** hold EDIT and tap the track's black key.
- **Solo:** hold ARP and tap it. Tap others to add them. When none are left, the earlier mutes come back.
- **Clear the track:** hold EDIT and press OCT- twice. **The whole pattern:** hold EDIT and press SEQ twice.
- **Copy the pattern to the next slot:** EDIT + OCT+.
- **Change pattern (1-16):** hold HOME and tap a white key. While playing, the change waits for the end of the bar.

## The tracks (ENV)

<img src="screens/stack.png" width="240" alt="The DRONE's STACK page"> <img src="screens/osc2.png" width="240" alt="The LEAD's OSC 2 page"> <img src="screens/motion.png" width="240" alt="The DRONE's MOTION page">

ENV shows the track's settings four at a time, with a live picture of what they do. Press **ENV again** or **OCT+** for the
next group and **OCT-** for the one before. Tap a black key (1-3) to hear the track, even when stopped.

| Track | Groups |
|---|---|
| BASS | OSC, FM, FILTER, F.ENV, AMP, GRIT, DIRT, SEND, OUT |
| LEAD | OSC, OSC 2, FILTER, F.ENV, AMP, FOLD, DIRT, SEND, OUT |
| DRONE | STACK, FM, FILTER, F.ENV, AMP, MOTION, DIRT, SEND, OUT |

- **BASS:** a wave with FM and a sub, a resonant filter, two envelopes. GRIT crushes the bits and the sample rate.
- **LEAD:** two oscillators into a wavefolder with its own envelope (FOLD), then the filter.
- **DRONE:** four FM layers in a stack. SPREAD sets them apart, DRIFT detunes them slowly, MOTION makes them breathe
  (RATE, DEPTH, BREATH for air, SWAY for movement side to side).
- **DIRT** is distortion, on every track: drive, type (SOFT, HARD, FOLD, RECT, FUZZ, RASP), shape and bias.
- **DUCK>CUT** on every FILTER page: the duck closes the filter as well.
- **SEND:** how much goes to the chorus and the TANK, how much the track ducks, and how much an accent does.
- **OUT:** level, pan, gate (note length within a step), low cut.

## Effects (FX)

<img src="screens/tank.png" width="240" alt="The TANK page"> <img src="screens/node.png" width="240" alt="The NODE page"> <img src="screens/duck.png" width="240" alt="The DUCK page">

Press FX again, OCT+/- or turn the main encoder to move through them.

- **CHORUS:** RATE, DEPTH, WIDTH, RETURN.
- **TANK:** DENSE goes from plain echoes to a smear. REGEN is the feedback: past 100% the tail feeds itself and stays in
  bounds. TIME is 7 to 97 ms a pass. TONE makes each pass darker or thinner.
- **NODE:** what happens inside the loop. DRIVE, the kind (CLEAN, GRIT, FOLD, RUST), WANDER, and SINK: below 0 the tail
  falls by octaves, above 0 it climbs.
- **DUCK:** what pushes the sound down (FROM), how far (DEPTH), how long it takes to come back (RELEASE), and how much the
  TANK ducks too. FROM is AUTO (a kick drum heard over MIDI, else every beat), BEAT, one drum track, or ANY of them.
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
9-11 pick the row, white keys set its steps. Tap SEQ again to go back.

## Corrupt (tap SCL)

Every white key is a different random change to the selected track. **K1** picks the track, **K2** how many steps change, and
**K3** the kind: DRIFT moves hits, SLIP moves notes, STUTTER adds rolls, ERASE removes hits, SPAWN adds them, ACCENT flips
accents, ALL mixes them. Tap the same key again to undo it, or another key to add a change on top.

## Saving (SAVE)

<img src="screens/files.png" width="240" alt="The FILES page">

16 project slots. **K1** picks a slot, **K3** moves along the project's name and **K4** changes the letter. White key **1**
loads, **2** saves (so does SAVE again), **3** clears the slot, **4** starts an empty project with the same sounds. When
something needs confirming, the screen asks you to press again.

**Nothing saves by itself.** After a save or a load, the FM-1 starts up with that project next time.

## Home (HOME)

<img src="screens/home.png" width="240" alt="The HOME page">

The Mourner, full screen. **UNDERTOW** along the bottom puts the TANK's DRIVE, REGEN and SINK on K1-K3. Press HOME again to
go back.

## With a drum machine

<img src="screens/link.png" width="240" alt="The LINK page">

The synth plays on its own. It can also follow a drum machine. It was made to sit under
[CUdGEL](https://github.com/voxmnemonic/CUdGEL), a separate drum firmware for another FM-1, and its demo is written to go
with CUdGEL's, pattern for pattern.

CUdGEL's side of the USB-C link is still in testing and not in a CUdGEL release yet. With a CUdGEL build that has it,
connect the two with a USB-C data cable, then on CUdGEL hold EDIT and press GLO. Both run on their batteries.

On the LINK page **K1-K4** choose what to follow: its clock and transport, its patterns, which drum ducks, its held moves.

## MIDI

| Message | What it does |
|---|---|
| Clock, Start, Continue, Stop | The steps follow it. A second Stop empties the TANK |
| Program Change 0-15 | Pattern 1-16, at the end of the bar while playing |
| Channels 1-3, notes | Play BASS, LEAD, DRONE |
| Channel 10, notes 36-43 | Eight drums that duck the sound; they make no sound here. 36 is the kick |
| Channel 10, CC 102-105 | Hold BLOOM, ENTOMB, DROWN, DESCENT (64 and up is held) |

---

The pictures come from the firmware's own drawing code: `tools/doc_screens.sh` makes them again after a change to the screens.
