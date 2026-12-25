# Canon PowerShot SX200 IS

Load a film, shoot a roll and develop it **inside the camera**.

> [!WARNING]
> **Test version. It has never run on a real SX200 IS.** It was tested on a computer, with photos from similar
> cameras. Use a spare card, and copy your photos off it first.

Nothing is installed permanently: everything runs from the card. Without the card, the camera is as before.

## How to use it

You need the camera with a charged battery, a spare SD or SDHC card of **32 GB or less**, and a computer with a
card reader (Mac, Windows or Linux).

### 1. Format the card

Put the card in the camera and format it **in the camera**. This **deletes everything on the card**.

### 2. Copy the files

1. Download [`M-Film-SX200IS-card-test1.zip`](https://github.com/marclopezsoler/mfilm-compact-cameras/releases/download/test-1/M-Film-SX200IS-card-test1.zip) and unzip it.
2. Open the unzipped folder and copy **everything inside it** to the card. Do not put it in another folder: when you
   open the card you must see `PS.FI2`, `DISKBOOT.BIN`, `vers.req`, `CHDK` and `MFILM`.
3. Eject the card. Leave its small lock switch **unlocked**, and put it back in the camera.

CHDK, M-Film and the 8 films are all in the zip.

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

1. Press **Print**, then **MENU** → **Miscellaneous** → **Tools** → **M-Film**.
2. Choose **Load film**. Pick the film with up and down, and 24 or 36 exposures with left and right. Press **SET**.
3. Press **MENU** to close M-Film, leave `ALT` with **Print**, and take photos as usual.

The screen does not show the film look while you shoot.

### 7. Develop

1. Open M-Film again, as in step 6. It counts your new photos.
2. Choose **Darkroom**, then the roll, then a photo, and develop it.
3. Wait until it says **Saved**. Do not turn the camera off or open the card door before that.

The prints are JPEG files on the card, in `MFILM/PRINTS`, in one folder per roll. Your original photos are never changed.

### Go back to normal

Turn the camera off and on: CHDK is gone until you start it again. To remove it completely, format the card.

### If something goes wrong

| You see | Do this |
|---|---|
| The camera freezes | Take the battery out, put it back and turn the camera on |
| No **Firm Update...** in the menu | You must be in playback. Check that `PS.FI2` is on the card and not inside another folder |
| M-Film is not under Tools | Check that `CHDK/MODULES/MFILM.FLT` is on the card |
| M-Film does not count your photos | Check step 5: each photo needs its `.DNG` file |
| `Battery too low` | Charge the battery before developing |

**Please tell us how it went**, also if it works: [open an issue](https://github.com/marclopezsoler/mfilm-compact-cameras/issues) with
`MFILM/MFILM.LOG` from the card. For memory problems, also run the script `MFILMPRB.LUA` from CHDK's script menu
and add `MFILM/PROBE.LOG`.

## Known limits

- Colour is approximate: CHDK's SX200 colour matrix is marked "need fixing" in its own source.
- Prints are small (720 x 480), landscape only, cropped from 4:3 to 3:2.
- There are 8 films, and the live view does not show the film look.

## For developers: build the module

The zip already has all of this. To make the card yourself: the **full** CHDK 1.7.0 package for your firmware from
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
