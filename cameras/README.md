# Cameras

One folder per camera model, each with its own status, install guide and notes.

| Camera | Folder | Status | Approach |
|---|---|---|---|
| Canon PowerShot SX200 IS | [canon-sx200is](canon-sx200is/) | Test build, checked on a PC only | In camera, CHDK module |
| Canon PowerShot SX70 HS | [canon-sx70hs](canon-sx70hs/) | Computer: works. In camera: builds, never run on one | Script, and a Magic Lantern module |
| Nikon Coolpix P510 | [nikon-p510](nikon-p510/) | Computer: works, not yet tried on a P510 photo. In camera: no known way | Script, on JPEG photos |

## Add a camera

1. Create `cameras/<brand>-<model>/README.md` with its status, supported firmware versions and install steps.
2. Keep anything used only by that camera in its folder. The code shared by the CHDK cameras stays in `src/` and `chdk/`.
3. Add a row to the table above.
