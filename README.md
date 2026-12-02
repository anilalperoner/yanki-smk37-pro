# YANKI — a mono synth with a dirty space delay for the M-VAVE SMK-37 Pro

[![release](https://img.shields.io/github/v/release/anilalperoner/yanki-smk37-pro?include_prereleases&label=release)](../../releases)
[![build](https://github.com/anilalperoner/yanki-smk37-pro/actions/workflows/build.yml/badge.svg)](../../actions/workflows/build.yml)
[![licence](https://img.shields.io/badge/licence-MPL--2.0-blue)](LICENSE)

**YANKI** (Turkish for *echo*) is an unofficial, open-source firmware for the **M-VAVE SMK-37 Pro** keyboard. It
turns the keyboard into a small monophonic synth in the spirit of the pocket analog synths with a delay built in:

- **Oscillators:** saw, square or both, with a second oscillator detuned above the first (from a slow beat to an octave)
- **Filter:** a 2-pole low-pass in the MS-20 manner (Sallen-Key, zero-delay feedback, tanh in the loop): it screams,
  and at the top of PEAK it oscillates by itself
- **LFO:** triangle or square, to the pitch or to the filter; the mod wheel adds to it
- **Glide** and a **filter envelope** (velocity opens it further)
- **Space delay:** a dirty line whose time *glides*, so turning it bends the echoes' pitch; the loop darkens as the
  time grows; from the middle of FEEDBACK the tails run long, at the top it runs away; FREEZE, THROW, TIME ½ / ×2 on the pads
- **16 pads = live effects** (velocity = amount, SCALE + pad latches): delay throw, freeze, feedback max, filter
  throws, peak max, octave shifts, LFO sync, glide max
- **16 machine effects** on two more knob banks, a column each (knob amount, top pad on/off, lower pad the edge),
  in a chain: synth → A → B.
  A FREE (their own time; their sudden moments land on the grid): ground hum, coil whine, brownout, clock drift,
  vocoder ghost, resonator room, bit rot, mimic;
  B TEMPO (locked to the BPM): glitch scheduler, buffer underrun, fan shear, packet loss, doppler pass, markov echo,
  EMI bleed, shepard
- **Tempo:** ARP held + K8 = BPM, + K7 = grid (1/4 … 1/32, triplets), ARP tapped = tap tempo; with a grid the delay
  time and the LFO go in divisions of the beat; a MIDI clock (USB, TRS) leads when it runs
- **Key:** ARP held + K6 = root, + K5 = scale, + K4 = keys locked to it; the pitched effects keep to the key
- **Three fader banks:** delay level, envelope, detune, master (as 0.1) / cutoff, pan, FX mix, master / LFO rate,
  LFO int, cutoff, feedback
- **A Nokia LCD in a server rack:** the machine's log and a scope of the output, a boot
- Every sound is synthesized: no samples
- Identity `SMK-37 Pro_9XY` from the version X.Y (0.6: `SMK-37 Pro_906`): the installer's `--info` tells it apart

Unofficial; not affiliated with or endorsed by M-VAVE. **Beta**: 0.1 to 0.4 run on one SMK-37 Pro; 0.5 and 0.6 (the feedback, the key, the MIDI clock) are tested on a computer: the engine,
the controls (in a simulator) and the flash safety (on a real unit's flash image).

Full control map: [YANKI.md](YANKI.md).

## Hear it

Recorded from YANKI's own engine (the code that runs on the keyboard, run on a computer), at 120 BPM:

| | |
|---|---|
| [space delay](docs/audio/space-delay.mp3) | turning the delay's time: the echoes bend |
| [filter scream](docs/audio/filter-scream.mp3) | PEAK up, the filter oscillating |
| [bass glide](docs/audio/bass-glide.mp3) | low notes, gliding |
| [all the effects](docs/audio/all-effects.mp3) | the machine effects one after another |
| [buffer underrun](docs/audio/underrun.mp3) | a roll, halving to a buzz on the key's root |
| [resonator room](docs/audio/resonator.mp3) | the rack's cabinet ringing in key |
| [vocoder ghost](docs/audio/vocoder-ghost.mp3) | a machine trying to speak |
| [shepard](docs/audio/shepard.mp3) | echoes climbing in fourths, fifths or octaves |

## See it

<p>
<img src="docs/img/boot.png" width="240" alt="boot">
<img src="docs/img/synth.png" width="240" alt="the synth's knobs">
<img src="docs/img/key.png" width="240" alt="the tempo and the key">
<img src="docs/img/bank-a.png" width="240" alt="bank A: free effects">
<img src="docs/img/bank-b.png" width="240" alt="bank B: tempo effects">
<img src="docs/img/runaway.png" width="240" alt="the delay running away">
<img src="docs/img/idle.png" width="240" alt="idle: the log and the scope">
</p>

Problems installing or playing: [open an issue](../../issues/new/choose). What changed in each version:
[CHANGELOG.md](CHANGELOG.md). Building and changing it: [CONTRIBUTING.md](CONTRIBUTING.md).

## Before you install

1. **Make a full flash backup first** (section 3 of the
   [port kit's update and recovery guide](https://github.com/genkigenki/fm1-to-smk37/blob/main/docs/02-update-and-recovery.md)):
   two 1 MiB dumps with the same SHA-256, kept in two places. `0xC0000–0xC1FFF` (Bluetooth pairing and calibration)
   is unique to your unit. One command on Linux, with a check:
   [smk37-first-backup](https://github.com/anilalperoner/smk37-first-backup).
2. **Start from the stock firmware V016** (`SMK-37 Pro_016`). If another custom firmware is installed, go back to
   V016 first.

## Install

Download `yanki-smk37-0.6.fwsc` from the [releases](../../releases), check its SHA-256, then:

```
python3 fm1_install.py yanki-smk37-0.6.fwsc
python3 fm1_install.py --info      # the running identity: SMK-37 Pro_906
```

(`fm1_install.py` is fm1-base's installer with the SMK-37 layer, in `base/tools/` after `scripts/bootstrap.sh`;
it needs `pip install mido python-rtmidi`; on the SMK-37 it uses the classic, whole-package install.)

**What it writes:** the app area (`0x04000–0x9CFFF`), the update loader (`0xBB000–0xBFFFF`) and YANKI's settings
(`0x9D000–0xA2FFF`). **It never writes** `0x0–0x3FFF`, `0xC0000–0xC1FFF` (Bluetooth pairing and calibration),
`0xF4000–0xFDFFF` or `0xFF000–`: the firmware's flash code and the update loader both refuse those addresses.

**Back to stock:** install M-VAVE's `SMK-37 Pro_016.fwsc` the same way.

## Build

Linux x86-64:

```
scripts/bootstrap.sh     # fm1-base + felucca-bsp at tested commits with patches/ (the SMK-37 layer), the JieLi toolchain, 3 SDK files
./build.sh               # app/build/yanki-smk37-0.6.fwsc  (identity SMK-37 Pro_906)
./build.sh --host        # the simulator: app/build/host/yanki-smk37_host tests/scenarios/smk37.txt OUTDIR
tests/run.sh             # the engine's demos (build/wav), the controls, the flash, loader and installer tests
```

`DUMP=your-backup.bin STOCK="SMK-37 Pro_016.fwsc" FM1=any-fm1-package.fwsc tests/run.sh` runs the loader on your
own flash image and checks that the stock package is accepted and an FM-1 one refused. Those files are yours and
never go into the repository.

## Layout

| Path | What |
|---|---|
| `app/dsp/yk.c` | the voice and its delay (plain C, no platform) |
| `app/dsp/fx.c` | the machine effects |
| `app/px5x7.h`, `tools/font5x7.py` | YANKI's own 5 x 7 pixel font |
| `app/app.c` | the controls, the screen, the pad lights |
| `tests/render.c`, `tests/render_fx.c` | the voice and each effect on a computer: demos to WAV |
| `tests/cpu_fx.c` | the effects' CPU against the voice |
| `tests/scenarios/smk37.txt` | the controls in fm1-base's host simulator |
| `patches/` | the SMK-37 layer on fm1-base and felucca-bsp (`BOARD=smk37`): the same layer as the CHOPPAH SMK-37 Pro port's beta 1 (pad release, pitch wheel), plus firmware.json naming the SMK |
| `docs/audio/`, `docs/img/` | the recordings and the screens above |
| `.github/ISSUE_TEMPLATE/` | the forms for an issue |
| `fmhub.json` | the card on The Firmware Hub |

## Write your own

YANKI's way from fm1-base to the SMK-37: [smk37-porting-guide](https://github.com/anilalperoner/smk37-porting-guide).
A starter firmware that reads every control: [hello-smk37](https://github.com/anilalperoner/hello-smk37).

## Credits and licence

YANKI by Anıl Öner. Built on [fm1-base](https://github.com/charlesvestal/fm1-base) by Charles Vestal and
[felucca-bsp](https://github.com/hugelton/felucca-bsp) by Leo Kuroshita (MPL-2.0). The SMK-37 board layer follows
the [fm1-to-smk37 port kit](https://github.com/genkigenki/fm1-to-smk37) by genkigenki. The filter after
V. Zavalishin's *The Art of VA Filter Design*.

Licence: **MPL-2.0** ([LICENSE](LICENSE)). No M-VAVE material is in this repository.
