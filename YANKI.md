# YANKI controls (M-VAVE SMK-37 Pro)

YANKI is a monophonic synth: saw / square oscillators with a detuned second one, a 2-pole low-pass in the MS-20
manner that screams and self-oscillates, an LFO, glide, a filter envelope and a dirty space delay. Every sound is
synthesized; there are no samples.

## Keys

37 keys, C3–C6 (octave buttons move them ±3 octaves). Mono, **the last key pressed plays**; let it go and the key
still held before it plays again (legato: no new envelope, the glide slides there). Velocity sets the level and how
far the filter envelope opens. The notes also go out over USB MIDI; notes from USB MIDI play YANKI.

## Knobs K1–K8

| Knob | Does | Range |
|---|---|---|
| **K1** | PITCH | −24 … +24 semitones, a semitone a detent; **SCALE held:** 0.1 semitone |
| K2 | LFO RATE | 0.05 … 40 Hz |
| K3 | LFO AMOUNT | 0 … ±12 semitones (to pitch) or ±4 octaves (to the filter) |
| K4 | CUTOFF | 20 Hz … 18 kHz |
| K5 | PEAK | resonance; near the top it rings, at the top (~90 %) it oscillates by itself |
| K6 | DELAY TIME | 20 ms … 1.3 s. It **glides** to the new time: turning it bends the echoes' pitch |
| K7 | FEEDBACK | 0 … 100 %; near 100 % the delay keeps singing on its own |
| K8 | GLIDE | 0 … ~1.5 s |

1 % a detent, 4 % turned quickly, 0.2 % with SCALE held.

## Faders

| Fader | Does |
|---|---|
| 1 | DELAY LEVEL (the echoes' level) |
| 2 | ENV: the filter envelope's amount and length (bottom: off) |
| 3 | DETUNE: bottom = second oscillator off; then a slow beat, about a semitone near the middle, an octave at the top |
| 4 | MASTER in dB: bottom silent, then −60 … 0 dB (nothing above 0 dB) |

## Wheels

- **PITCH:** bend ±2 semitones. Its centre calibrates itself and follows slow drift at rest (by time); KNOB BANK teaches it exactly (below).
- **MOD:** adds to the LFO amount (K3 + wheel).

## Buttons

| Button | Does | Light |
|---|---|---|
| OCTAVE − / + | the keys' octave, −3 … +3 | lit when not 0 |
| PATCH | wave: SAW → SQUARE → SAW+SQUARE | lit when not SAW |
| CHORD | LFO shape: TRIANGLE / SQUARE | lit on SQUARE |
| NOTE REPEAT | LFO target: PITCH / FILTER | lit on FILTER |
| SEQ PLAY | clears the delay (stops a runaway feedback) | lit while a note plays |
| SCALE | held: fine steps on the knobs; SCALE + pad latches the pad | lit while held |
| KNOB BANK | teaches the pitch wheel: press, let the wheel rest, press; push it full down, press; full up, press. Saved; the screen says each step | |

## Pads (live effects)

While a pad is held its effect is on; **velocity sets how much** where it says so. **SCALE + pad** latches it;
press it again to let it go.

| | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|---|---|---|---|---|---|---|---|---|
| **Top** | THROW | FREEZE | FB MAX | TIME ½ | TIME ×2 | DRY KILL | LFO MAX | CLEAR |
| **Bottom** | FILT DOWN | FILT UP | PEAK MAX | OCT −1 | OCT +1 | OCT +2 | LFO SYNC | GLIDE MAX |

- **THROW:** everything into the delay, louder, and the echoes up.
- **FREEZE:** the delay loops what it holds; nothing new goes in.
- **FB MAX:** feedback past the edge: it runs away and sings.
- **TIME ½ / ×2:** the delay time halved / doubled; it glides there (the echoes bend up / down an octave).
- **DRY KILL:** only the echoes.
- **LFO MAX:** the LFO amount up to the pad's velocity.
- **CLEAR:** empties the delay (one press).
- **FILT DOWN / UP:** the cutoff thrown down / up, up to 4 octaves by velocity.
- **PEAK MAX:** the resonance pushed up by velocity (the scream).
- **OCT −1 / +1 / +2:** the pitch shifted while held.
- **LFO SYNC:** each new note restarts the LFO.
- **GLIDE MAX:** a long glide while held.

Pad colours: blue/cyan the delay, violet the LFO, orange/red the filter, yellow the octaves, green the glide. Dim at
rest, bright when on.

## Screen

The header shows the wave, the octave and the note playing (or the last thing changed). Below: the eight knobs, the
four faders, the LFO (shape, target, a dot moving with it), the delay's output level and its state (FREEZE, FB MAX,
THROW), and the 16 pads as they are lit.

## Not in this first version

No sequencer, no presets (the knobs start at their defaults at power-on), no Bluetooth MIDI.

## Flash

| Range | Use |
|---|---|
| 0x04000–0x9CFFF | the app (written only by the update loader) |
| 0x9D000–0xA2FFF | YANKI's settings (the pitch wheel as taught) and the panel's, an A/B pair each |
| 0xBB000–0xBFFFF | the update loader and its record |
| 0x0–0x3FFF, **0xC0000–0xC1FFF** (Bluetooth pairing + calibration), 0xF4000–0xFDFFF, 0xFF000– | **never written**: the firmware's flash code and the loader both refuse them |
