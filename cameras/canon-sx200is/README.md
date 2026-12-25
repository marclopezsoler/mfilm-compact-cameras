# Canon PowerShot SX200 IS

The M-Film screen with its film canisters, rolls and darkroom, **inside the camera**.

![The film shelf, the home page with a roll loaded, the roll, and another shelf](screens.png)

*Pictures from the simulator on a computer, not from a real camera.*

> [!WARNING]
> **Test version. It has never run on a real SX200 IS.** It was tested against a pretend camera on a computer, with
> a photo from a similar one. Colours, speed, memory and buttons may not work on the real camera. Use a spare card,
> and copy your photos off it first.

Nothing is installed permanently, and the camera's firmware is not changed: everything runs from the card. Without
the card, the camera is as before.

## How to use it

You need the camera with a charged battery, a spare SD or SDHC card of **32 GB or less**, and a computer with a
card reader (Mac, Windows or Linux).

### 1. Format the card

Put the card in the camera and format it **in the camera**. This **deletes everything on the card**.

### 2. Copy the files

1. Download [`M-Film-SX200IS-film-shelf-test4.zip`](https://github.com/marclopezsoler/mfilm-compact-cameras/releases/download/test-4/M-Film-SX200IS-film-shelf-test4.zip) and unzip it.
2. Open the unzipped folder and copy **everything inside it** to the card. Do not put it in another folder: when you
   open the card you must see `PS.FI2`, `DISKBOOT.BIN`, `vers.req`, `CHDK` and `MFILM`.
3. Eject the card. Leave its small lock switch **unlocked**, and put it back in the camera.

CHDK, M-Film and all the films are in the zip.

### 3. Check your camera's version

1. Turn the camera on in playback (the mode for looking at photos).
2. Hold **FUNC/SET** and press **DISP**.
3. It must say **1.00C** or **1.00D**. **With anything else, stop here**: these files are not for your camera.

### 4. Start CHDK (each time you turn the camera on)

1. In playback, press **MENU**.
2. Go to the last entry, **Firm Update...**, and choose OK.
3. The CHDK logo appears.

The name sounds serious, but this does not update the camera. CHDK is only loaded until you turn it off.

### 5. Turn RAW on (only once)

1. Press the shutter button halfway to go to shooting mode, and use **P** mode.
2. Press the **Print** button. This turns on CHDK's own mode, called `ALT`.
3. Press **MENU** and open the RAW settings.
4. Turn on **Save RAW** and **DNG format**. Leave the rest as it is.
5. Leave the menu, press **Print** again to leave `ALT`, and take one photo.

To check it, look at the card on a computer: there must be a `CRW_....DNG` file of about 18 MB next to the JPEG.

### 6. Load a film and shoot

1. Press **Print**, then **MENU** → **Miscellaneous** → **Tools** → **M-Film film shelf**.
2. Choose **Load film** and press **SET**. Left and right move along the films; up and down change the shelf (colour,
   slide, black and white, cine). **DISP** changes the number of exposures.
3. Press **SET** to load the film.
4. If M-Film is still open, press the shutter button halfway to close it. Take photos as usual.

The screen does not show the film look or a frame counter while you shoot. Your frames are counted when you open
M-Film again.

### 7. Develop

1. Open M-Film again, as in step 6.
2. Choose your roll, press **SET**, and choose **Develop now**.
3. Wait until it says **Done**. Do not turn the camera off or open the card door before that.
4. Press **SET** to see the prints.

The prints are JPEG files on the card, in `MFILM/PRINTS`. Your original photos are never changed.

### Buttons

| Button | In M-Film |
|---|---|
| Arrows, dial, **SET** | Move and choose |
| **MENU** | Back |
| **DISP** | What the screen calls `DISP` |
| Zoom lever | What the screen calls `ZOOM`: sample picture, prints |
| Shutter halfway, or **Print** | Close M-Film |

### Go back to normal

Turn the camera off and on: CHDK is gone until you start it again. To remove it completely, format the card.

### If something goes wrong

| You see | Do this |
|---|---|
| The camera freezes | Take the battery out, put it back and turn the camera on |
| No **Firm Update...** in the menu | You must be in playback. Check that `PS.FI2` is on the card and not inside another folder |
| Wrong colours after closing M-Film | Turn the camera off and on |
| M-Film opens and closes at once | There was not enough memory: turn the camera off and on, start CHDK, and open M-Film first |
| M-Film is not under Tools | Check that `CHDK/MODULES/MFILMOS.FLT` is on the card |
| M-Film does not count your photos | Check step 5: each photo needs its `.DNG` file |
| `Battery too low` | Charge the battery before developing |

**Please tell us how it went**, also if it works: [open an issue](https://github.com/marclopezsoler/mfilm-compact-cameras/issues) with
`MFILM/MFILM.LOG` from the card. For memory problems, also run the script `MFILMPRB.LUA` from CHDK's script menu
and add `MFILM/PROBE.LOG`.

## Known limits

- Colour is approximate: CHDK's SX200 colour matrix is marked "need fixing" in its own source.
- Prints are small (720 x 480), landscape only, cropped from 4:3 to 3:2.
- The live view does not show the film look.
- The screen has 240 rows and M-Film draws 480, so small text looks coarser than on other cameras.
- CHDK has 4 MB on this camera. M-Film works within that in the simulator; the real camera may leave less.

### The simple menu

The earlier version, a text menu with 8 films, needs much less memory. If the film shelf does not work on your
camera, try [`M-Film-SX200IS-card-test1.zip`](https://github.com/marclopezsoler/mfilm-compact-cameras/releases/download/test-1/M-Film-SX200IS-card-test1.zip)
on a freshly formatted card. It has never run on a real camera either.

## For developers: build the module

The film shelf (`chdk/filmos/`):

```bash
CHDK_SRC=/path/to/chdk MFILM_EOS=/path/to/mfilm-canon-film-simulation MF_CARD_DIR=/path/to/unpacked-v0.3.0-eos-m \
    bash chdk/build_filmos_sx200.sh build/sx200
CHDK_SRC=/path/to/chdk bash tests/run_filmos_sx200.sh build/sx200 PHOTO.DNG build/sx200-test
```

`MFILMOS.FLT` goes in `CHDK/MODULES/`, and `MFILM` on the card. The test runs all but `cf_module.c` (the screen
memory, palette and buttons of the real camera) with no more memory than the camera has.

The simple menu: to make its card yourself, the **full** CHDK 1.7.0 package for your firmware from
<https://mighty-hoernsche.de/trunk/> (checked against build 6358; 1.6.x does not work), `MFILM.FLT` in
`CHDK/MODULES/`, `LOOK00.LUT` to `LOOK07.LUT` from
[`mfilm-0.2.5-tables.zip`](https://github.com/HNGSeries/mfilm-canon-film-simulation/releases/tag/v0.2.5) in
`MFILM/LUT/` (without them every film gives a neutral print), and optionally `scripts/mfilm_probe.lua` as
`CHDK/SCRIPTS/MFILMPRB.LUA`.

Run from the top folder of this repository. Needs `arm-none-eabi-gcc` 9 to 11 with newlib, `gcc`, Python 3 and a CHDK 1.7.0 source tree. On Ubuntu 22.04:

```bash
sudo apt install gcc libc6-dev gcc-arm-none-eabi binutils-arm-none-eabi libnewlib-arm-none-eabi python3 git
CHDK_SRC=/path/to/chdk bash chdk/build_flt.sh build/chdk d45
```

`d45` is the build for DIGIC 4 and 5 cameras. See [chdk-module.md](../../docs/chdk-module.md) for details.
