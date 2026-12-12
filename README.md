ESPHome LVGL display for Home Assistant

Extends https://github.com/agillis/esphome-modular-lvgl-buttons (Copyright (c) 2024 Andrew Gillis)

## ESPHome Setup

1. Create/activate the project virtual environment (PowerShell example):
	```powershell
	& .\.venv\Scripts\Activate.ps1
	```
2. Make sure `pip` itself is current so it can pull the latest wheels:
	```powershell
	python -m pip install --upgrade pip
	```
3. Install the required Python packages (adds the ESPHome CLI entry point):
	```powershell
	python -m pip install -r packages.txt
	```
	If you prefer the dashboard UI, use `python -m pip install "esphome[dashboard]"` instead of the requirements file.
4. Verify the installation before building firmware:
	```powershell
	python -m esphome version
	```
	A semantic version string confirms the CLI is available; an error about `esphome.__main__` indicates the install did not succeed.
5. Build/flash your node:
	```powershell
	python -m esphome run custom_slider.yaml
	or
	python -m esphome run living-room-display.yaml --device living-room-display.local
	```

Troubleshooting tips:
- Ensure VS Code and ESPHome are both pointing to the same virtual environment (`Ctrl+Shift+P` → `Python: Select Interpreter`).
- Re-run step 3 if the environment changes or the dependency cache is cleared.

## Round display: recreation room (ESP32-2424S012)

`recreation-room-display.yaml` runs on a 1.28" round ESP32-2424S012 (ESP32-C3, GC9A01A 240×240, CST816D touch)
and controls the recreation room's TV spotlights (`light.tv_spotlights`) and gaming RGB strip.

- Two upright tiles in the Guition style: tap toggles, drag up or down sets the brightness (sent on release),
  a long press with the finger held still opens the round colour popup.
- The popup has a hue ring with a knob along the rim. Inside it: a colour temperature slider (lights with
  `color_temp`), brightness, an effect roller (lights with effects) and a white button (RGB-only lights).
- The rim glows in each light's colour while it is on: TV spotlights on the left, the strip on the right.
- The GAMING button at the bottom turns on `scene.gaming`.
- Full brightness while in use, 25 % after 30 s, off after 5 min. A touch or the BOOT button wakes it; the touch
  that wakes a dark screen does nothing else.

Files: `include/esp32-2424s012.yaml` (hardware), `include/round_theme.yaml` (fonts, images, styles),
`include/round_light_tile.yaml` + `include/round_light_tile_state.yaml`, `include/round_light_popup.yaml`,
`include/round_time_and_backlight.yaml`. `round/make_images.py` draws the popup's hue ring
(`uv run --with pillow --with numpy round/make_images.py`).

![Main screen, TV popup and gaming popup](round/screenshots.png)

Screenshots: `http://recreation-room-display.local/screenshot` (component `components/lvgl_screenshot`). The panel
keeps no frame buffer in RAM, so the component has LVGL redraw the screen 24 rows at a time and copies the rows
on their way to the display. It shows what LVGL draws, not the glass, so it can't show colour-order or mirroring
problems. While the screen is off it answers 503: wake it first with the HA action
`esphome.recreation_room_display_wake_screen`. The popups open with `esphome.recreation_room_display_open_tv_popup`
and `..._open_gaming_popup`, and `..._tap_tile` (which 0 = TV spotlights, 1 = strip) does what tapping a tile does.

The ESP32-C3-MINI-1U module has no antenna of its own, only a u.FL socket; without an external 2.4 GHz antenna
WiFi is weak. Transmit power is capped at 11 dB because the board resets when the radio starts at full power.
It is mounted with the USB cable at the top (`display_rotation: "180"`, `touch_mirror: "true"`): the panel rotates in
hardware, so the touch has to be mirrored separately.
First flash over USB (`esphome run recreation-room-display.yaml --device COM<n>`), later over WiFi.
