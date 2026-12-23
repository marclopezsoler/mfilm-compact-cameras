# Canon PowerShot SX70 HS

| Part | Status |
|---|---|
| Develop `.CR3` photos on a computer | **Works** |
| Develop inside the camera (Magic Lantern module) | Builds, tested on a PC with a pretend camera. **Never run on an SX70 HS** |
| Film rolls, blind shooting, film look in live view | Not made |

Prints are 720 x 480, landscape, cropped to 3:2. Set the camera to **RAW**: C-RAW cannot be developed.

## On a computer

Nothing changes in the camera. Download `mfilm-0.2.5-tables.zip` from
[M-Film's v0.2.5 release](https://github.com/HNGSeries/mfilm-canon-film-simulation/releases/tag/v0.2.5), then:

```bash
cameras/canon-sx70hs/develop.sh LUT_FOLDER portra400 prints IMG_0001.CR3 IMG_0002.CR3
```

Films: `portra400` `cinestill800t` `ektar100` `gold200` `superia400` `velvia50` `hp5` `trix400`.

## In the camera: for developers, not ready to install

CHDK does not run on this camera. Magic Lantern has an experimental port for **firmware 1.1.1**, which its own
notes call less stable than the ones for the EOS R and SX740 HS. `ml/mfilm` is a module for it: *Shoot > M-Film* in its menu, with the
film, *Develop newest photo*, *Develop all new photos* and *Stop*. It only reads RAW files, and writes prints to
`MFILM/ML` and a log to `MFILM/ML.LOG`. It changes no camera setting.

Build it with GCC ARM 10.3, make, zip, Python 3 and docutils:

```bash
git clone https://github.com/reticulatedpines/magiclantern_simplified
ML_SRC=$PWD/magiclantern_simplified ml/build_sx70.sh
```

**Before anyone tries it, know this:**

- A camera starts Magic Lantern only after its *boot flag* is turned on. That is a lasting change in the camera's
  own memory, not on the card. Magic Lantern's developers say it can be reverted, and that there is a small
  chance of things going wrong.
- We have not found a confirmed way to turn it on for the SX70 HS, nor a report of how to turn it off again.
  Ask in the [Magic Lantern forum thread for these cameras](https://www.magiclantern.fm/forum/index.php?topic=23296.0) first.
- With the flag on, a bootable card without `autoexec.bin` makes the camera hang until the battery is taken out.
- The port copies the camera's ROM to the card. Keep that copy private: it is Canon's firmware.

## How it was checked

- CR3 decoder: two real SX70 HS photos against LibRaw 0.22.2, every sample of the picture area identical
  (20,155,392 per photo).
- `tests/test_mfilm_cr3.c`: made-up CR3 files, bit for bit, and 600 damaged ones, under the address and
  undefined-behaviour sanitizers.
- `tests/ml_sim.c`: the module's own code on a pretend camera. Its prints equal the computer's, byte for byte.
- The build stops if the module needs a function that this Magic Lantern does not have.

The CR3 decoder follows LibRaw's `crx.cpp` (Alexey Danilchenko, LibRaw LLC), used under the LGPL 2.1.
