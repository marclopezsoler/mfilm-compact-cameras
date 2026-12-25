# Cameras

One folder per camera model, each with its own status, install guide and notes.

| Camera | Guide | Status | Approach |
|---|---|---|---|
| Canon PowerShot SX200 IS | [Step by step](canon-sx200is/README.md#how-to-use-it) | Full M-Film screen in the camera, as a test build. Checked on a PC only | In camera, CHDK module |
| Canon PowerShot SX70 HS | [Step by step](canon-sx70hs/README.md#how-to-use-it) | Computer: works. In camera: full M-Film screen as a test build, never run on one | Script, and a Magic Lantern module |
| Nikon Coolpix P510 | [Step by step](nikon-p510/README.md#how-to-use-it) | Full M-Film screen on a computer: works, not yet tried on a P510 photo. In camera: no known way | Web page or script, on JPEG photos |

## Add a camera

1. Create `cameras/<brand>-<model>/README.md` with its status, supported firmware versions and install steps.
2. Keep anything used only by that camera in its folder. The code shared by the CHDK cameras stays in `src/` and `chdk/`.
3. Add a row to the table above.
