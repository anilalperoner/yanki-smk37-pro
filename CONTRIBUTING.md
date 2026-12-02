# Contributing

Bug reports and ideas are welcome: [open an issue](../../issues/new/choose). For a sound or a control, say the
identity (`fm1_install.py --info`), the bank and the slot, and what you expected; a short recording helps.

## Building and testing

Linux x86-64:

```sh
scripts/bootstrap.sh     # once: fm1-base + the SMK-37 layer, JieLi's toolchain, three files of the AC79 SDK
tests/run.sh             # the engine and the effects to WAV, the build, the controls in the simulator, the flash tests
```

The build is reproducible: the same source and VERSION give the same `.fwsc`, byte for byte, so a release can be
checked against its source (the **build** workflow does it: run it by hand with a release's tag).

## Changes

- Keep to plain C in `app/dsp/` (no platform there) and to the platform's canvas and input calls in `app/app.c`.
- No `memmove`, `strlen` or `strchr` on the device: `app.c` has its own.
- A control changed: change `YANKI.md` and the scenario in `tests/scenarios/smk37.txt` with it.
- Never write outside the app's flash areas (`firmware.json`); the flash tests check it.
- Nothing of M-VAVE's (firmware, images, manuals) goes into the repository.

By contributing you agree your work is under the repository's licence (MPL-2.0).
