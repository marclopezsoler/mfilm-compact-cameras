# M-Film on the PowerShot SX200 IS

Test build. The develop is tested on a computer with real CHDK DNG files from sibling cameras
(SX20 IS, SX10 IS, D10...), but it has **never run on an SX200 IS**. Use a spare card.
Nothing is flashed: CHDK runs from the card, and without the card the camera is stock.

## 1. Card

1. Use an SD/SDHC card of 32 GB or less, formatted **in the camera**.
2. Unzip the **full** CHDK 1.7.0 package for your firmware from <https://mighty-hoernsche.de/trunk/>
   to the top level of the card (checked against build 6358; 1.6.x does not work).
3. Build the module (below) and copy `build/chdk/d45/MFILM.FLT` to `CHDK/MODULES/`.
4. Optional film looks: copy `LOOK00.LUT` to `LOOK07.LUT` from
   [`mfilm-0.2.5-tables.zip`](https://github.com/HNGSeries/mfilm-canon-film-simulation/releases/tag/v0.2.5)
   to `MFILM/LUT/`. Without them every film gives a neutral print.
5. Optional: copy `scripts/mfilm_probe.lua` to `CHDK/SCRIPTS/MFILMPRB.LUA`.
6. Leave the card's lock switch **unlocked**.

## 2. Check the firmware version first

In playback, hold **FUNC/SET** and press **DISP** (`vers.req` on the card enables this). It must say
**1.00C** or **1.00D**. With anything else, stop: this CHDK is not for that version.

## 3. Start CHDK

Playback → **MENU** → last entry, **Firm Update...** → OK. The CHDK logo appears.
Despite its name, this only loads CHDK into RAM. Repeat it each time the camera is turned on.

## 4. Turn RAW on (once)

1. Half-press the shutter to go to shooting mode, and use **P** mode.
2. Press the **Print** button (this is CHDK's `ALT`), then **MENU** → RAW settings.
3. **Save RAW**: on. **DNG format**: on. Leave the file extension as DNG, the RAW folder on
   `withJPG` and the DNG crop size on `JPEG` (the defaults).
4. Take one picture. A `CRW_xxxx.DNG` of about 18 MB must appear next to the JPEG.

## 5. Shoot a roll

1. `ALT` → **MENU** → Miscellaneous → Tools → **M-Film**.
2. Load film, choose a stock, close M-Film, and shoot.
3. Open M-Film again: it counts the new DNGs. Darkroom → roll → frame → develop.
4. Prints are in `MFILM/PRINTS/Rnnn/`, 720 x 480. The DNG is never changed.

## If something fails

- The camera freezes: take the battery out and put it back.
- Send `MFILM/MFILM.LOG`. For memory problems, also run the script `MFILMPRB.LUA` from CHDK's
  script menu and send `MFILM/PROBE.LOG`.

## Known limits

- Colour is approximate: CHDK's SX200 colour matrix is marked "need fixing" in its own source.
- Prints are small (720 x 480), landscape only, cropped from 4:3 to 3:2.
- There are 8 films, and the live view does not show the film look.

## Build the module

Run from the top folder of this repository. Needs `arm-none-eabi-gcc` 9 to 11 with newlib, `gcc`, Python 3 and a CHDK 1.7.0 source tree. On Ubuntu 22.04:

```bash
sudo apt install gcc libc6-dev gcc-arm-none-eabi binutils-arm-none-eabi libnewlib-arm-none-eabi python3 git
CHDK_SRC=/path/to/chdk bash chdk/build_flt.sh build/chdk d45
```

`d45` is the build for DIGIC 4 and 5 cameras. See [chdk-module.md](../../docs/chdk-module.md) for details.
