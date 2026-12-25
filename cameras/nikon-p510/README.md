# Nikon Coolpix P510

| Part | Status |
|---|---|
| The M-Film screen (film canisters, rolls, darkroom) on a computer, with your P510 photos | **Works**, tried on a Coolpix P7100 photo. **Not yet on a P510 photo** |
| The same looks with a script, many photos at once | **Works**, tried on a Coolpix P7100 photo. **Not yet on a P510 photo** |
| Anything inside the camera | **Not possible for now**: no known way to run our own code on it (December 2026) |

The P510 saves no RAW files, so this starts from the finished JPEG. It cannot bring back highlights that are
already white, and it lifts dark photos less than the RAW cameras' develop does (2 stops at most, not 3.5).

## How to use it

![M-Film with the film shelf open in the browser](page.png)

You need a computer (Mac, Windows or Linux) with an up-to-date Chrome, Edge, Firefox or Safari. Nothing is installed,
nothing is sent over the internet, and your photos are never changed.

1. Download [`M-Film-P510-film-shelf-test4.zip`](https://github.com/marclopezsoler/mfilm-compact-cameras/releases/download/test-4/M-Film-P510-film-shelf-test4.zip) and unzip it.
   On Windows, right-click it and choose **Extract All**.
2. Open the folder and double-click `index.html`. M-Film opens in your browser.
3. **Choose a film.** The arrows move along the films and between the shelves. Press **SET** (or Enter) to load one.
4. **Add photos.** Press **Add photos** and choose `.JPG` files from the camera's card. A roll takes up to 36.
5. **Develop.** Press **Develop**, then **SET** twice. Wait until it says **Done**.
6. **Save.** The prints appear below the screen. Click one to save it, or press **Save all prints (ZIP)**.

> [!IMPORTANT]
> Save your prints before you close or reload the page: it forgets everything.

The prints keep the photo's full size, date and exposure details.

| You see | Do this |
|---|---|
| The page stays on *Starting* | Unzip the whole folder first, and open `index.html` from inside it |
| `not a JPG photo` | That file is not a JPEG |
| `the roll is full` | Develop it, load another film, and add the rest |
| *Load a film first* | Press **SHUTTER** (or Space) to close M-Film's screen; if no film is loaded, choose one |

### Best camera settings

Image quality *Fine*, and Picture Control and Active D-Lighting on their normal settings (or D-Lighting off).
Special effects and black-and-white modes are already a look of their own.

Wrong colours or brightness? Please [open an issue](https://github.com/marclopezsoler/mfilm-compact-cameras/issues)
and attach the original photo.

## With a script, many photos at once

The earlier version, without the screen: 8 films, for Mac and Linux.

### 1. Download

Get [`M-Film-P510-computer-test1.zip`](https://github.com/marclopezsoler/mfilm-compact-cameras/releases/download/test-2/M-Film-P510-computer-test1.zip)
and double-click it to unzip. You get a folder called `M-Film-P510-computer`. The films are already inside.

### 2. Add your photos

Copy `.JPG` photos from the camera's card into the `PHOTOS` folder.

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
bash /Users/you/Downloads/M-Film-P510-computer/develop-all.sh
```

### 5. See the result

The new photos are in the `PRINTS` folder, with the film in the name: `DSCN0001_portra400.JPG`. They keep the
photo's full size, date and orientation.

### Choose another film

Without a name you get Portra 400. For another film, add a space and its name at the end of the line in step 4:

```bash
bash /Users/you/Downloads/M-Film-P510-computer/develop-all.sh gold200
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

### Too dark or too bright?

Put `EV=0.5` at the start of the line for brighter prints, or `EV=-0.5` for darker ones. This replaces the earlier
print of the same film:

```bash
EV=0.5 bash /Users/you/Downloads/M-Film-P510-computer/develop-all.sh gold200
```

### If something goes wrong

| You see | Do this |
|---|---|
| `Put some .JPG photos in the PHOTOS folder first.` | The `PHOTOS` folder is empty: do step 2 |
| `cc: command not found`, or a message about developer tools | Do step 3 and wait until it finishes |
| `unknown film` | Check the name in the table above: small letters, no spaces |
| `not a whole JPEG photo` | That file is damaged or not a JPEG: copy it from the card again |

Wrong colours or brightness? Please [open an issue](https://github.com/marclopezsoler/mfilm-compact-cameras/issues)
and attach the original photo.

## From the source code

With a clone of this repository, and `mfilm-0.2.5-tables.zip` from
[M-Film's v0.2.5 release](https://github.com/HNGSeries/mfilm-canon-film-simulation/releases/tag/v0.2.5) unzipped:

```bash
cameras/nikon-p510/develop.sh LUT_FOLDER portra400 prints DSCN0001.JPG DSCN0002.JPG
```

The page:

```bash
MFILM_EOS=/path/to/mfilm-canon-film-simulation MF_CARD_DIR=/path/to/unpacked-v0.3.0-eos-m bash cameras/nikon-p510/filmos/build.sh build/p510
node tests/p510_page_test.js build/p510/page build/p510-test PHOTO.JPG
```

## How it works

A camera JPEG already has the camera's own contrast in it, while the film tables expect plain scene light. So
`film_jpg.c` first undoes the camera's tone curve, then takes the same steps as the in-camera develop: exposure
meter, vignette, film table.

The curve is an estimate. It was measured on one photo from a Coolpix P7100, a camera of the same generation
that saves both RAW and JPEG (public sample from [raw.pixls.us](https://raw.pixls.us)). The middle tones are the
least certain part. The P510's own curve cannot be measured this way, since it has no RAW.

## How it was checked

- `tests/test_film_jpg.c`: made-up JPEG files, with and without EXIF, cut short and damaged, also under the
  address and undefined-behaviour sanitizers.
- The page (`filmos/`): `tests/p510_page_test.js` loads a film, adds a photo, develops it and checks the print; the
  same with the page's own buttons in Chrome, opened from a folder. Firefox, Safari, Edge and Windows were not tried.
- All eight films of the script on the P7100 photo, by eye.

`stb/` holds [stb_image and stb_image_write](https://github.com/nothings/stb) (Sean Barrett, public domain or MIT),
unchanged, from commit `2186693`.
