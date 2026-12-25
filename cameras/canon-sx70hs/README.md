# Canon PowerShot SX70 HS

| Part | Status |
|---|---|
| Develop `.CR3` photos on a computer | **Works** |
| Develop inside the camera (Magic Lantern module) | Builds, tested on a PC with a pretend camera. **Never run on an SX70 HS** |
| Film rolls, blind shooting, film look in live view | Not made |

## How to use it

You need a Mac or a Linux computer (not Windows). Nothing is installed in the camera, and your photos are never changed.

### 1. Download

Get [`M-Film-SX70HS-computer-test1.zip`](https://github.com/marclopezsoler/mfilm-compact-cameras/releases/download/test-1/M-Film-SX70HS-computer-test1.zip)
and double-click it to unzip. You get a folder called `M-Film-SX70-computer`. The films are already inside.

### 2. Take RAW photos and add them

1. In the camera, set the image quality to **RAW**. Not **C-RAW**: that kind cannot be developed.
2. Take photos, and copy the `.CR3` files from the card into the `PHOTOS` folder.

### 3. Prepare the computer (first time only)

- **Mac:** open **Terminal** (press Cmd + Space, type `Terminal`, press Enter). Paste this, press Enter, and accept
  the window that opens. If it says the tools are already installed, go on.

  ```bash
  xcode-select --install
  ```

- **Linux:** install a C compiler. On Ubuntu or Debian: `sudo apt install gcc libc6-dev`

### 4. Make the prints

In Terminal, type `bash` and a **space**, drag the file `develop-all.sh` from the folder onto the Terminal window,
and press Enter. The line looks like this:

```bash
bash /Users/you/Downloads/M-Film-SX70-computer/develop-all.sh
```

### 5. See the result

The new photos are in the `PRINTS` folder, with the film in the name: `IMG_0001_portra400.JPG`. They are small
(720 x 480), always landscape, and cropped a little to the 3:2 shape of film.

### Choose another film

Without a name you get Portra 400. For another film, add a space and its name at the end of the line in step 4:

```bash
bash /Users/you/Downloads/M-Film-SX70-computer/develop-all.sh gold200
```

| Type this | Film |
|---|---|
| `portra400` | Portra 400 |
| `cinestill800t` | CineStill 800T |
| `ektar100` | Ektar 100 |
| `gold200` | Gold 200 |
| `superia400` | Superia 400 |
| `velvia50` | Velvia 50, slide film: strong colour and contrast |
| `hp5` | HP5, black and white |
| `trix400` | Tri-X 400, black and white |

### If something goes wrong

| You see | Do this |
|---|---|
| `Put some .CR3 photos in the PHOTOS folder first.` | The `PHOTOS` folder is empty: do step 2 |
| `cc: command not found`, or a message about developer tools | Do step 3 and wait until it finishes |
| `unknown film` | Check the name in the table above: small letters, no spaces |
| `E-RAW: C-RAW or damaged file` | Set the camera to RAW, not C-RAW. If it was RAW, copy the file from the card again |

Wrong colours or brightness? Please [open an issue](https://github.com/marclopezsoler/mfilm-compact-cameras/issues)
and attach the original `.CR3` photo in a `.zip` (GitHub does not take `.CR3` files).

## From the source code

With a clone of this repository, and `mfilm-0.2.5-tables.zip` from
[M-Film's v0.2.5 release](https://github.com/HNGSeries/mfilm-canon-film-simulation/releases/tag/v0.2.5) unzipped:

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
