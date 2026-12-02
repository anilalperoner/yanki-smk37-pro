# YANKI controls (M-VAVE SMK-37 Pro)

YANKI is a monophonic synth: saw / square oscillators with a detuned second one, a 2-pole low-pass in the MS-20
manner that screams and self-oscillates, an LFO, glide, a filter envelope and a dirty space delay. Every sound is
synthesized; there are no samples.

## Keys

37 keys, C3–C6 (octave buttons move them ±3 octaves). Mono, **the last key pressed plays**; let it go and the key
still held before it plays again (legato: no new envelope, the glide slides there). Velocity sets the level and how
far the filter envelope opens. The notes also go out over USB MIDI; notes from USB MIDI play YANKI.

## Banks (KNOB BANK)

Press KNOB BANK to step through **A → B → C**; the screen's header says which. YANKI starts on **C**.

| Bank | What | Header |
|---|---|---|
| A | the machine effects: 8 slots | A MACHINE |
| B | the room and mind effects: 8 slots | B ROOM+MIND |
| C | the synth (the 0.1 voice) and its 16 live pads | C SYNTH |

Hold KNOB BANK while turning a knob: that knob is the synth's (bank C's) for a moment, and the bank stays.

### Bank C (synth): knobs K1–K8

| Knob | Does | Range |
|---|---|---|
| **K1** | PITCH | −24 … +24 semitones, a semitone a detent; **SCALE held:** 0.1 semitone |
| K2 | LFO RATE | 0.05 … 40 Hz |
| K3 | LFO AMOUNT | 0 … ±12 semitones (to pitch) or ±4 octaves (to the filter) |
| K4 | CUTOFF | 20 Hz … 18 kHz (the CUTOFF faders of fader banks A and C are the same value) |
| K5 | PEAK | resonance; near the top it rings, at the top (~90 %) it oscillates by itself |
| K6 | DELAY TIME | 20 ms … 1.3 s. It **glides** to the new time: turning it bends the echoes' pitch |
| K7 | FEEDBACK | 0 … 100 %; near 100 % the delay keeps singing on its own |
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

**Bank A — machine internals**

| Slot | Effect | Knob | Lower pad (edge) |
|---|---|---|---|
| 1 | GROUND HUM: 50 Hz mains ripple and buzz | level | loud hum, driven |
| 2 | COIL WHINE: a thin tone that climbs with the load | load | screaming coils |
| 3 | BROWNOUT: the voltage sags: level, brightness and pitch drop, recover | how often | blackout |
| 4 | FAN SHEAR: the sound chopped by fan blades that spin up and down | speed | the fan to a buzz |
| 5 | EMI BLEED: a phone's "dit-didit" bursts; notes wake them | how often | constant bursts |
| 6 | CLOCK DRIFT: the sample clock wanders | how far | two clocks fight |
| 7 | PACKET LOSS: 10–40 ms packets dropped or sent twice | loss | the link collapses |
| 8 | BUFFER UNDERRUN: the last moment repeats, shorter each time, to a buzz | how often | stuck |

**Bank B — the room and the mind**

| Slot | Effect | Knob | Lower pad (edge) |
|---|---|---|---|
| 1 | VOCODER GHOST: three vowel formants wander: a machine trying to speak | babble | fast babble |
| 2 | GLITCH SCHEDULER: slices repeated, reversed, sped up or cut, on a grid | chaos | every slice, shorter |
| 3 | RESONATOR ROOM: the rack's metal cabinet rings with what plays | cabinet size | knocks on it |
| 4 | DOPPLER PASS: the sound passes by again and again | passes | it circles fast |
| 5 | BIT ROT: bits of the delay's memory flip: the echoes decay into dust | rot | the high bits too |
| 6 | MARKOV ECHO: a second voice answers each note with what came after it in your playing | echoes | endless, faster |
| 7 | MIMIC: after a pause it plays your last phrase back once, a little wrong | mutation | again and again |
| 8 | SHEPARD: each echo higher (right of the middle) or lower (left), forever | climb | steeper |

(The slots run A 1–8 then B 1–8, in signal order.)

## Faders (FADER BANK)

FADER BANK steps through **A → B → C** (its light: off on A, lit on B, blinking on C).

| Fader | A | B | C |
|---|---|---|---|
| 1 | DELAY LEVEL | ENV (the filter envelope's amount and length) | LFO RATE |
| 2 | CUTOFF | DETUNE (bottom: second oscillator off; up to an octave) | LFO INT (the LFO's amount) |
| 3 | PAN | FX MIX (the effects' wet; 100 % at the top) | CUTOFF |
| 4 | MASTER in dB: bottom silent, then −60 … 0 | MASTER | DELAY FEEDBACK |

C's faders are the synth's knobs too (K2, K3, K4, K7): the last one moved wins. After FADER BANK a fader **takes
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

A Nokia's green LCD in a server rack. The output's waveform runs behind everything. The header: YANKI, the bank, the
note playing. Below: the bank (SYNTH: eight knob boxes; FX: eight slots with on / off, amount and how hard each
works); a knob turned shows its value big for a moment. The footer: the master level, the pan, the fader bank and
the audio's real load (CPU %; at 90 % or more it is drawn inverted and the log says so: nothing turns itself off). At the bottom the machine's log (notes, effects, faults, and
now and then a line that should not be there); left alone for 8 s the log takes the screen. With effects on the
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
