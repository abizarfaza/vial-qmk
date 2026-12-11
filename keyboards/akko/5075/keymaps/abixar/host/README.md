# Akko 5075 host daemon

Host-side companion for the `abixar` Vial-QMK keymap. It handles two jobs:

- sends 22 audio band levels plus overall loudness to the firmware's
  `AUDIO_VIZ` RGB mode (one 32-byte raw HID report per update, ~47 Hz);
- sends CPU activity and the host's 1-minute load average for the keyboard's
  two white indicator LEDs.

The keyboard-side names are unchanged: the `AUDIO` key still toggles
`AUDIO_VIZ`, and the host indicators have a separate `HOST` toggle.

## Firmware prerequisite

Build and flash the `abixar` keymap; it contains the `AUDIO_VIZ` mode, the
custom keycode, the raw HID receiver, and the host indicator logic.

Activation on the keyboard:

- Hold the ALT layer (`LT(1, KC_CAPS)`, i.e. Caps Lock) and press the **encoder
  key** (top right) to toggle `AUDIO_VIZ`.
- Press it again to return to the animation you were using before.
- `SIDE_MODE` cycles all side-glow animations; `AUDIO_VIZ` is last, so cycling
  out of it lands on `SIDE_FOLLOW`.
- `SIDE_PWR` still turns the side-glow feature off/on.
- Hold the ALT layer and press the key **over Tilde** (`` ` ``) to toggle the
  host indicator LEDs. The toggle is persisted in EEPROM; when off, LED2/LED3
  return to their normal Mac/Win and Win Lock behavior.
- The selection is persisted in the keyboard EEPROM.

If you have customized the keymap in Vial, the dynamic keymap may shadow the
new static defaults. Assign `QK_KB_2` (`0x7E02`) for AUDIO or `QK_KB_3`
(`0x7E03`) for HOST in Vial, or clear the dynamic keymap/EEPROM to reload the
defaults.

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
sudo cp keyboards/akko/5075/keymaps/abixar/host/99-akko-5075.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules
sudo udevadm trigger
```

Replug the keyboard after installing the rule.

## Usage

```sh
cd keyboards/akko/5075/keymaps/abixar/host

python3 daemon.py                  # ~47 updates/sec (one report each)
python3 daemon.py --every 2        # ~23 updates/sec
python3 daemon.py --gain 1.5       # hotter levels
python3 daemon.py --list           # verify the raw HID interface
```

Capture a specific sink instead of the default monitor:

```sh
python3 daemon.py --sink "$(pactl get-default-sink).monitor"
```

Tuning: `--gain` (level multiplier), `--gate` (noise gate), `--release`
(decay seconds), `--chunk` (samples per FFT frame), `--every` (send every N
audio frames).

Ctrl+C, or stopping the service, sends a final END report so the firmware drops
back to normal lighting and indicators immediately.

## Host indicator LEDs

When the host indicator toggle is on and the daemon is running:

- **LED2** (white, next to Caps Lock) shows **CPU activity**. It lights when
  smoothed system CPU usage is at least ~19% (48/255) and holds for 150 ms per
  burst, so short spikes are ignored.
- **LED3** (white) runs the Linux `ledtrig-heartbeat` pattern using the host's
  1-minute load average — the same trigger SBC status LEDs use. At idle the
  cycle is 1260 ms with the two beats 315 ms apart; under load it speeds up
  toward 300 ms.
- **LED1** remains the normal Caps Lock indicator and is not touched.
- **Toggle:** `HOST_LEDS` on the ALT layer over Tilde (hold Caps Lock, press
  `` ` ``). When off, LED2/LED3 return to the keyboard's normal Mac/Win and
  Win Lock indicators. The state is saved in EEPROM. In Vial it appears as
  `HOST` (USER03 / `0x7E03`).
- LED2/LED3 are software-PWM dimmed to 1/16 duty (6.25%, 62.5 Hz).
- If the daemon stops or the toggle is off, both LEDs revert to their normal
  keyboard behavior within 2 seconds (or on the next 1 ms keyboard tick for
  the toggle).

The stats are carried in spare bytes of the existing `0x55` audio report
(byte 25 = CPU activity, byte 26 = loadavg × 16), so there is no extra HID
traffic.

## Run as a user service

The daemon needs your login session's audio server and the `uaccess` hidraw
permission, so use a systemd **user** service, not a system service.

```sh
mkdir -p ~/.config/systemd/user
cp keyboards/akko/5075/keymaps/abixar/host/akko-host.service ~/.config/systemd/user/
systemctl --user daemon-reload
systemctl --user enable --now akko-host.service
systemctl --user status akko-host.service
journalctl --user -u akko-host.service -f
```

- The unit assumes the repo is at `~/Projects/vial-qmk`. If yours is elsewhere,
  edit `ExecStart` and `WorkingDirectory` in the copied unit.
- It starts at login and restarts on failure. It does **not** select `AUDIO_VIZ`;
  press the mode key once (the choice is persisted on the keyboard).
- If you change the default audio sink, restart it:
  `systemctl --user restart akko-host.service`.
- Stop/disable: `systemctl --user disable --now akko-host.service`.
- Don't run `daemon.py` manually while the service is active.

## What it draws (AUDIO_VIZ)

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
