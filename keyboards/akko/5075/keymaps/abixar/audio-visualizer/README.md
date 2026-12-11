# Akko 5075 audio visualizer (AUDIO_VIZ firmware mode)

This version moves the rendering into the firmware. The host daemon only sends
22 band levels plus an overall loudness value in **one 32-byte raw HID report
per update** (~47 Hz by default). No VialRGB direct mode is used, so normal RGB
behaviour and keycodes are untouched.

## Firmware prerequisite

Build and flash the `abixar` keymap; it contains the `AUDIO_VIZ` mode, the
custom keycode, and the raw HID receiver.

Activation on the keyboard:

- Hold the ALT layer (`LT(1, KC_CAPS)`, i.e. Caps Lock) and press the **encoder
  key** (top right) to toggle `AUDIO_VIZ`.
- Press it again to return to the animation you were using before.
- `SIDE_MODE` cycles all side-glow animations; `AUDIO_VIZ` is last, so cycling
  out of it lands on `SIDE_FOLLOW`.
- `SIDE_PWR` still turns the side-glow feature off/on.
- The selection is persisted in the keyboard EEPROM.

If you have customized the keymap in Vial, the dynamic keymap may shadow the
new static default. Assign `QK_KB_2` (`0x7E02`) to the ALT encoder key in Vial,
or clear the dynamic keymap/EEPROM to reload the defaults.

## Requirements

- Python 3.10+, `numpy`, and `hidapi`:

  ```sh
  pip install numpy hidapi
  ```

- `parec` (from `pulseaudio-utils`, or PipeWire's Pulse compatibility layer).
- The keyboard connected over USB with the new firmware flashed.

## Permissions

Access to `/dev/hidraw*` needs a udev rule (or root — not recommended). The
repo ships one in `host/99-akko-5075.rules`:

```sh
sudo cp keyboards/akko/5075/keymaps/abixar/audio-visualizer/99-akko-5075.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules
sudo udevadm trigger
```

Replug the keyboard after installing the rule.

## Usage

```sh
cd keyboards/akko/5075/keymaps/abixar/audio-visualizer

python3 visualizer.py                  # ~47 updates/sec (one report each)
python3 visualizer.py --every 2        # ~23 updates/sec
python3 visualizer.py --gain 1.5       # hotter levels
python3 visualizer.py --list           # verify the raw HID interface
```

Capture a specific sink instead of the default monitor:

```sh
python3 visualizer.py --sink "$(pactl get-default-sink).monitor"
```

Tuning: `--gain` (level multiplier), `--gate` (noise gate), `--release`
(decay seconds), `--chunk` (samples per FFT frame), `--every` (send every N
audio frames).

Ctrl+C, or stopping the service, sends a final END report so the firmware drops
back to normal lighting immediately.

## Run as a user service

The daemon needs your login session's audio server and the `uaccess` hidraw
permission, so use a systemd **user** service, not a system service.

```sh
mkdir -p ~/.config/systemd/user
cp keyboards/akko/5075/keymaps/abixar/audio-visualizer/akko-audio-viz.service ~/.config/systemd/user/
systemctl --user daemon-reload
systemctl --user enable --now akko-audio-viz.service
systemctl --user status akko-audio-viz.service
journalctl --user -u akko-audio-viz.service -f
```

- The unit assumes the repo is at `~/Projects/vial-qmk`. If yours is elsewhere,
  edit `ExecStart` and `WorkingDirectory` in the copied unit.
- It starts at login and restarts on failure. It does **not** select `AUDIO_VIZ`;
  press the mode key once (the choice is persisted on the keyboard).
- If you change the default audio sink, restart it:
  `systemctl --user restart akko-audio-viz.service`.
- Stop/disable: `systemctl --user disable --now akko-audio-viz.service`.
- Don't run `visualizer.py` manually while the service is active.

## What it draws

Rendering happens in the firmware at the RGB matrix's native frame rate:

- **Side strips:** VU meter of the overall loudness. Brightness follows the
  level; the color moves green (quiet) → yellow → red (loud).
- **Key matrix:** spectrum bars rising from the bottom row, one band per
  horizontal position. The hue is a rainbow gradient that travels over time;
  the cycling rate follows the Vial RGB speed setting.
- **Brightness:** the Vial RGB brightness setting scales both effects.
- **Fallback:** if no report arrives for 2 seconds, the firmware returns to the
  normal effect. If the host sends the END flag, it falls back immediately.

The daemon does **not** switch modes by itself — press `AUDIO_VIZ` on the
keyboard to enable it. The host can run all the time; data is ignored unless
`AUDIO_VIZ` is selected.

## Notes

- If nothing reacts, check that the new firmware is flashed, that `AUDIO_VIZ` is
  actually selected, and that Vial's RGB brightness is not at zero.
- This path sends ~47 reports/sec instead of up to ~190 (or the old full-board
  VialRGB direct bursts), so it should avoid the earlier USB resets.
- The daemon is read-only for audio and only sends reports — no EEPROM or
  bootloader access. USB disconnect errors are caught and retried.
- `side_glow.enabled` must be on for the visuals; `SIDE_PWR` toggles it.
- Vial can stay open while the service runs: `AUDIO_VIZ` reports are not echoed
  back on the raw HID interface. If you are on older firmware that echoes them,
  stop the service before opening Vial and start it afterwards.
- Keep flashing patterns moderate (photosensitivity).
