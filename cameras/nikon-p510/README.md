# Nikon Coolpix P510

| Part | Status |
|---|---|
| Film looks for its `.JPG` photos on a computer | **Works**, tried on a Coolpix P7100 photo. **Not yet on a P510 photo** |
| Anything inside the camera | **Not possible for now**: no known way to run our own code on it (December 2026) |

The P510 saves no RAW files, so this starts from the finished JPEG. It cannot bring back highlights that are
already white, and it lifts dark photos less than the RAW cameras' develop does (2 stops at most, not 3.5).

## On a computer

Nothing changes in the camera, and your photos are never changed. Download `mfilm-0.2.5-tables.zip` from
[M-Film's v0.2.5 release](https://github.com/HNGSeries/mfilm-canon-film-simulation/releases/tag/v0.2.5), then:

```bash
cameras/nikon-p510/develop.sh LUT_FOLDER portra400 prints DSCN0001.JPG DSCN0002.JPG
```

Films: `portra400` `cinestill800t` `ektar100` `gold200` `superia400` `velvia50` `hp5` `trix400`.
Put `EV=0.5` before the command for brighter prints, `EV=-0.5` for darker ones.

Prints keep the photo's full size, shape, date and orientation.

**Camera settings that suit it:** image quality *Fine*, and Picture Control and Active D-Lighting on their normal
settings (or D-Lighting off). Special effects and black-and-white modes are already a look of their own.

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
- All eight films on the P7100 photo, by eye.

`stb/` holds [stb_image and stb_image_write](https://github.com/nothings/stb) (Sean Barrett, public domain or MIT),
unchanged, from commit `2186693`.
