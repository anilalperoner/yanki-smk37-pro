# YANKI controls (M-VAVE SMK-37 Pro)

YANKI is a monophonic synth: saw / square oscillators with a detuned second one, a 2-pole low-pass in the MS-20
manner that screams and self-oscillates, an LFO, glide, a filter envelope and a dirty space delay. Every sound is
synthesized; there are no samples.

## Keys

37 keys, C3–C6 (octave buttons move them ±3 octaves). Mono, **the last key pressed plays**; let it go and the key
still held before it plays again (legato: no new envelope, the glide slides there). Velocity sets the level and how
far the filter envelope opens. The notes also go out over USB MIDI; notes from USB MIDI play YANKI.

## The flow

**C SYNTH → A FREE → B TEMPO → out.** The voice (and its delay) first, then the machine wears it (bank A's
effects, slot 1 → 8), then the tempo cuts it all (bank B's, slot 1 → 8). With no effect on, the output is the voice
as it is.

## Banks (KNOB BANK)

Press KNOB BANK to step through **A → B → C**; the screen's header says which. YANKI starts on **C**.

| Bank | What | Header |
|---|---|---|
| A | the free effects: they run in their own time; their sudden moments land on the grid | A FREE |
| B | the tempo effects: locked to the BPM | B TEMPO |
| C | the synth (the 0.1 voice) and its 16 live pads | C SYNTH |

Hold KNOB BANK while turning a knob: that knob is the synth's (bank C's) for a moment, and the bank stays.

## Tempo (ARP)

| Control | Does |
|---|---|
| ARP held + K8 | BPM, 40 … 240 (a step a detent, 5 turned quickly, 0.1 with SCALE) |
| ARP held + K7 | GRID: OFF, 1/4, 1/8, 1/16, 1/32, 1/8T, 1/16T |
| ARP tapped | tap tempo (two taps or more, up to two seconds apart) |

The ARP light blinks on the beat; the header shows the BPM and the grid. With a grid:
- the synth's **DELAY TIME** (K6) goes in divisions of the beat (1/32 … 1/2, dotted and triplet ones too) and its
  **LFO RATE** (K2) in cycles of 4 bars … 1/32; the screen names them
- bank A's sudden moments (a brownout's sag, a clock drift's jump, a ghost's new vowel, a knock on the resonator,
  MIMIC's answer) wait for the grid's next step

Bank B follows the BPM always; its steps are the grid's, or 1/16 when the grid is OFF. The BPM and the grid start at
120 and 1/16, and are kept (a few seconds after the last change).

**An outside clock** (MIDI clock over USB or the TRS jack: a DAW, a drum machine) leads while it runs: its BPM, "E"
before the BPM in the header, the beat from its Start. Half a second without it, YANKI's own BPM again.

## Key (ARP)

| Control | Does |
|---|---|
| ARP held + K6 | the key's root: C … B |
| ARP held + K5 | its scale: MINOR, MAJOR, DORIAN, PHRYGIAN, HARM MINOR, PENTA MINOR, PENTA MAJOR, BLUES, CHROMATIC |
| ARP held + K4 | right: the keys locked to the scale (a wrong key plays the nearest right note; "*" on the screen); left: free |

The pitched effects keep to the key: the hum and the EMI on its root, the whine on its notes, the resonator on the root,
the fifth and the octave, an underrun's buzz on the root, MARKOV's and MIMIC's notes in the scale; a brownout sags a
fifth, SHEPARD climbs in fourths, fifths and octaves. The header shows the key under the BPM. It starts on C MINOR,
the keys free, and is kept.

### Bank C (synth): knobs K1–K8

| Knob | Does | Range |
|---|---|---|
| **K1** | PITCH | −24 … +24 semitones, a semitone a detent; **SCALE held:** 0.1 semitone |
| K2 | LFO RATE | 0.05 … 40 Hz |
| K3 | LFO AMOUNT | 0 … ±12 semitones (to pitch) or ±4 octaves (to the filter) |
| K4 | CUTOFF | 20 Hz … 18 kHz (the CUTOFF faders of fader banks A and C are the same value) |
| K5 | PEAK | resonance; near the top it rings, at the top (~90 %) it oscillates by itself |
| K6 | DELAY TIME | 20 ms … 1.3 s. It **glides** to the new time: turning it bends the echoes' pitch |
| K7 | FEEDBACK | as the little analog delays: long tails from the middle, near endless at three quarters, past it the delay runs away on its own (all pads blink red) |
| K8 | GLIDE | 0 … ~1.5 s |

1 % a detent, 4 % turned quickly, 0.2 % with SCALE held.

### Bank C (synth): pads (live effects)

While a pad is held its effect is on; velocity sets how much where it says so. **SCALE + pad** latches it; press it
again to let it go.

| | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|---|---|---|---|---|---|---|---|---|
| **Top** | THROW | FREEZE | FB MAX | TIME ½ | TIME ×2 | DRY KILL | LFO MAX | CLEAR |
| **Bottom** | FILT DOWN | FILT UP | PEAK MAX | OCT −1 | OCT +1 | OCT +2 | LFO SYNC | GLIDE MAX |

THROW everything into the delay; FREEZE the delay loops what it holds; FB MAX feedback past the edge (it runs away
and sings, and every pad blinks red); TIME ½ / ×2 the delay time halved / doubled (the echoes bend); DRY KILL only
the echoes; LFO MAX the LFO amount up to the velocity; CLEAR empties the delay; FILT DOWN / UP the cutoff thrown up
to 4 octaves by velocity; PEAK MAX the resonance pushed up; OCT shifts while held; LFO SYNC each note restarts the
LFO; GLIDE MAX a long glide while held.

### Banks A and B: the effects

Each bank has 8 **slots**, one a column: the knob, and the two pads under it.

| Control | Does |
|---|---|
| Knob | the slot's amount (what it means: the screen says, under the big value) |
| Top pad, tapped | the slot on / off (bright: on) |
| Top pad held + its knob turned | which effect the slot holds (each effect in one slot: the two swap). Remembered |
| Lower pad held | the effect at its edge while held; velocity how far. SCALE + lower pad latches it |

The slots run in order, FX A 1 → 8 then FX B 1 → 8, after the voice and its delay. Each effect's pads have its own
colour; dim off, bright on.

**Bank A — free**

| Slot | Effect | Knob | Lower pad (edge) | On the grid |
|---|---|---|---|---|
| 1 | GROUND HUM: mains ripple and buzz, on the key's root | level | loud hum, driven | — |
| 2 | COIL WHINE: a thin tone that climbs with the load, from note to note of the key | load | screaming coils | — |
| 3 | BROWNOUT: the voltage sags: level, brightness and pitch drop, recover | how often | blackout | a sag begins |
| 4 | CLOCK DRIFT: the sample clock wanders | how far | two clocks fight | a jump |
| 5 | VOCODER GHOST: three vowel formants wander: a machine trying to speak | babble | fast babble | a new vowel |
| 6 | RESONATOR ROOM: the rack's metal cabinet rings with what plays | cabinet size | knocks on it | a knock |
| 7 | BIT ROT: bits of the delay's memory flip: the echoes decay into dust | rot | the high bits too | — |
| 8 | MIMIC: after a pause it plays your last phrase back once, a little wrong | mutation | again and again | its answer begins |

**Bank B — tempo**

| Slot | Effect | Knob | Lower pad (edge) |
|---|---|---|---|
| 1 | GLITCH SCHEDULER: a slice a step: repeated, reversed, double speed or cut | chaos | every slice, half as long |
| 2 | BUFFER UNDERRUN: on a step it sticks: the last step again, half as long each time (a roll), to a buzz | how often | stuck |
| 3 | FAN SHEAR: fan blades chop it, turning with the beat (1/2 … 12 a beat) | blades a beat | the fan to a buzz |
| 4 | PACKET LOSS: packets of a step (or half): dropped, or the last one sent again | loss | the link collapses |
| 5 | DOPPLER PASS: it passes by every 4, 2, 1 or 1/2 bars (louder and brighter, in tune) | how often | it circles, its pitch bending |
| 6 | MARKOV ECHO: a second voice answers each note, on the steps, with what came after it in your playing | echoes | endless, every step |
| 7 | EMI BLEED: a phone's "dit-didit" bursts on the steps; a note wakes them | how often | constant |
| 8 | SHEPARD: echoes an eighth apart, each a fourth, fifth or octave higher (right of the middle) or lower (left) | interval | octaves |

(Any effect can go in any slot: the top pad held while its knob turns. An effect keeps its kind wherever it is.)

## Faders (FADER BANK)

FADER BANK steps through **A → B → C** (its light: off on A, lit on B, blinking on C).

| Fader | A | B | C |
|---|---|---|---|
| 1 | DELAY LEVEL | CUTOFF | LFO RATE |
| 2 | ENV (the filter envelope's amount and length) | PAN (the middle: both sides whole) | LFO INT (the LFO's amount) |
| 3 | DETUNE (bottom: second oscillator off; up to an octave) | FX MIX (the effects' wet; 100 % at the top) | CUTOFF |
| 4 | MASTER in dB: bottom silent, then −60 … 0 | MASTER | DELAY FEEDBACK |

A is 0.1's faders. C's faders are the synth's knobs too (K2, K3, K4, K7): the last one moved wins. After FADER BANK a fader **takes
over when it reaches or passes** its value (MOVE TO PICK UP until then); MASTER keeps its level while bank C's
fader 4 is FEEDBACK.

## Wheels

- **PITCH:** bend ±2 semitones. Its centre calibrates itself and follows slow drift at rest; SCALE + KNOB BANK
  teaches it exactly (below).
- **MOD:** adds to the LFO amount (K3 + wheel).

## Buttons

| Button | Does | Light |
|---|---|---|
| OCTAVE − / + | the keys' octave, −3 … +3 | lit when not 0 |
| PATCH | wave: SAW → SQUARE → SAW+SQUARE | lit when not SAW |
| CHORD | LFO shape: TRIANGLE / SQUARE | lit on SQUARE |
| NOTE REPEAT | LFO target: PITCH / FILTER | lit on FILTER |
| SEQ PLAY | clears the delay and the effects' buffers | lit while a note plays |
| SCALE | held: fine steps on the knobs; SCALE + pad latches the pad | lit while held |
| KNOB BANK | the knobs' bank (above) | lit on A / B, blinks on C |
| FADER BANK | the faders' bank | off A, lit B, blinks C |
| SCALE + KNOB BANK | teaches the pitch wheel: then KNOB BANK at rest, full down, full up. Saved | |

## Screen

A Nokia's green LCD in a server rack. The header: YANKI, the bank, the
note playing. Below: the bank (SYNTH: eight knob boxes; FX: eight slots with on / off, amount and how hard each
works); a knob turned shows its value big for a moment. At the bottom the machine's log on the left and the output's
waveform in a box on the right. The footer: the master level, the pan, the fader bank and
the audio's real load (CPU %; at 90 % or more it is drawn inverted and the log says so: nothing turns itself off). The log tells notes, effects, faults, and now and then a line
that should not be there; left alone for 8 s the log takes the left half of the screen and the waveform the right. With effects on the
screen frays a little too. At power-on the rack boots: its lines, then the logo with its echoes.

## Not in this version

No sequencer, no presets (the knobs start at their defaults at power-on; the slots' effects and the pitch wheel's
teaching are remembered), no Bluetooth MIDI.

## Flash

| Range | Use |
|---|---|
| 0x04000–0x9CFFF | the app (written only by the update loader) |
| 0x9D000–0xA2FFF | YANKI's settings (the pitch wheel as taught, the slots' effects) and the panel's, an A/B pair each |
| 0xBB000–0xBFFFF | the update loader and its record |
| 0x0–0x3FFF, **0xC0000–0xC1FFF** (Bluetooth pairing + calibration), 0xF4000–0xFDFFF, 0xFF000– | **never written**: the firmware's flash code and the loader both refuse them |
