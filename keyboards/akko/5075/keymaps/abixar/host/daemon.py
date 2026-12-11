#!/usr/bin/env python3
"""Host daemon for the Akko 5075 keyboard.

The firmware renders the side VU and the matrix wave; this daemon sends 22
band levels plus an overall level in one 32-byte raw HID report per update
(~47 Hz by default).  The same report also carries CPU activity and the
1-minute load average in spare bytes for the keyboard's white indicator LEDs.
No VialRGB direct mode is used, so normal RGB behaviour and keycodes are
untouched.

Requires firmware built from this keymap (AUDIO_VIZ support).

Activate on the keyboard: hold the ALT layer (Caps Lock) and press the encoder
(top right) to toggle AUDIO_VIZ.  SIDE_MODE also cycles into/out of it.

Host requirements:
    pip install numpy hidapi
    parec            (pulseaudio-utils, or PipeWire's pulse compatibility)

Examples:
    python3 daemon.py
    python3 daemon.py --every 2
    python3 daemon.py --gain 1.5
    python3 daemon.py --list
"""

from __future__ import annotations

import argparse
import shutil
import signal
import subprocess
import sys
import time

import numpy as np

try:
    import hid
except ImportError:
    sys.exit("Missing dependency: pip install hidapi")

HID_ERRORS = (getattr(hid, "HIDException", OSError), OSError)


def _handle_stop(signum, frame):
    raise KeyboardInterrupt

# USB identity of the 5075 (keyboards/akko/5075/keyboard.json).
VID = 0xFFFE
PID = 0x000B
USAGE_PAGE = 0xFF60
USAGE = 0x61

RAW_EPSIZE = 32

# Keep in sync with keymap.c.
AUDIO_VIZ_CMD = 0x55
AUDIO_VIZ_BANDS = 22
AUDIO_VIZ_FLAG_END = 0x80

# Host indicator stats share the same report (must match keymap.c).
HOST_STATS_FLAG = 0x01
CPU_BYTE = 25
LOAD_BYTE = 26

# Smooth CPU activity so a single 0.1 s spike does not light LED2.
CPU_SMOOTHING = 0.35

NBANDS = AUDIO_VIZ_BANDS
F_MIN = 40.0
F_MAX = 16000.0
WARMUP_FRAMES = 5


class Spectrum:
    """Log-spaced band analyser with per-band AGC and fast attack/slow release."""

    def __init__(self, rate: int, chunk: int, gain: float, gate: float, release: float):
        self.window = np.hanning(chunk).astype(np.float32)
        freqs = np.fft.rfftfreq(chunk, 1.0 / rate)
        high = min(F_MAX, rate / 2.0 * 0.98)
        edges = np.logspace(np.log10(F_MIN), np.log10(high), NBANDS + 1)
        self.masks = [(freqs >= lo) & (freqs < hi) for lo, hi in zip(edges[:-1], edges[1:])]
        self.maxima = np.full(NBANDS, 1e-6, dtype=np.float32)
        self.levels = np.zeros(NBANDS, dtype=np.float32)
        self.rms_max = 1e-6
        self.overall = 0.0
        self.gain = gain
        self.gate = gate
        self.release = release
        self.warmup = WARMUP_FRAMES
        self.last = time.monotonic()

    def update(self, frame: np.ndarray) -> tuple[np.ndarray, float]:
        now = time.monotonic()
        dt = max(1e-3, now - self.last)
        self.last = now

        frame = frame - frame.mean()
        spec = np.abs(np.fft.rfft(frame * self.window))
        mags = np.array(
            [spec[m].mean() if m.any() else 0.0 for m in self.masks],
            dtype=np.float32,
        )

        self.maxima = np.maximum(mags, self.maxima * 0.999)
        level = np.clip(mags / (self.maxima + 1e-9), 0.0, 1.0) ** 0.7
        level = np.clip(level * self.gain, 0.0, 1.0)
        level[level < self.gate] = 0.0

        decay = float(np.exp(-dt / self.release))
        self.levels = np.maximum(level, self.levels * decay)

        rms = float(np.sqrt(np.mean(frame * frame))) if frame.size else 0.0
        self.rms_max = max(rms, self.rms_max * 0.999)
        overall = min(1.0, rms / (self.rms_max + 1e-9)) ** 0.7
        overall = min(1.0, overall * self.gain)
        if overall < self.gate:
            overall = 0.0
        self.overall = max(overall, self.overall * decay)

        if self.warmup > 0:
            self.warmup -= 1
            self.levels[:] = 0.0
            self.overall = 0.0
        return self.levels, self.overall


def report(payload: bytes | bytearray) -> bytes:
    data = bytearray(RAW_EPSIZE)
    data[: len(payload)] = payload
    return b"\x00" + bytes(data)  # leading 0x00 = report ID


def write(dev, payload: bytes | bytearray) -> None:
    dev.write(report(payload))


def to_u8(value: float) -> int:
    return max(0, min(255, int(round(value * 255.0))))


def read_cpu_times() -> tuple[int, int]:
    """Return (total, idle) jiffies from /proc/stat."""
    with open("/proc/stat", "r") as f:
        parts = f.readline().split()
    values = [int(v) for v in parts[1:9]]
    idle = values[3] + values[4]  # idle + iowait
    total = sum(values[:8])       # user..steal; guest is already in user
    return total, idle


def read_load1() -> float:
    """Return the 1-minute load average."""
    with open("/proc/loadavg", "r") as f:
        return float(f.read().split()[0])


class HostStats:
    """CPU activity and load average for the 5075 indicator LEDs."""

    def __init__(self):
        self.cpu = 0
        self._cpu_ema = 0.0
        self.load16 = 0
        self._cpu_last = read_cpu_times()
        self._cpu_time = time.monotonic()

    def update(self) -> None:
        now = time.monotonic()
        if now - self._cpu_time >= 0.1:
            total, idle = read_cpu_times()
            dtotal = total - self._cpu_last[0]
            didle = idle - self._cpu_last[1]
            if dtotal > 0:
                usage = 1.0 - didle / dtotal
                self._cpu_ema = CPU_SMOOTHING * usage + (1.0 - CPU_SMOOTHING) * self._cpu_ema
                self.cpu = to_u8(self._cpu_ema)
            self.load16 = max(0, min(255, int(round(read_load1() * 16.0))))
            self._cpu_last = (total, idle)
            self._cpu_time = now


def send_audio(dev, levels: np.ndarray, overall: float, flags: int = 0,
               cpu: int | None = None, load: int | None = None) -> None:
    data = bytearray(RAW_EPSIZE)
    data[0] = AUDIO_VIZ_CMD
    data[1] = to_u8(overall)
    data[2] = flags
    for i in range(AUDIO_VIZ_BANDS):
        data[3 + i] = to_u8(levels[i]) if i < len(levels) else 0
    if cpu is not None and load is not None:
        data[2] |= HOST_STATS_FLAG
        data[CPU_BYTE] = cpu
        data[LOAD_BYTE] = load
    write(dev, data)


def device_path(info) -> bytes:
    # This hidapi build passes the path straight to hid_open_path(), which
    # requires bytes.  Enumerate may return either bytes or str.
    path = info.get("path", b"")
    return path if isinstance(path, bytes) else str(path).encode()


def display_path(info) -> str:
    path = info.get("path", b"")
    return path.decode(errors="replace") if isinstance(path, bytes) else str(path)


def find_device():
    for info in hid.enumerate(VID, PID):
        if info.get("usage_page") == USAGE_PAGE and info.get("usage") == USAGE:
            return hid.Device(path=device_path(info))
    return None


def list_devices() -> None:
    found = False
    for info in hid.enumerate(VID, PID):
        raw = info.get("usage_page") == USAGE_PAGE and info.get("usage") == USAGE
        print(
            f"{display_path(info)}  usage_page=0x{info.get('usage_page', 0):04X}"
            f" usage=0x{info.get('usage', 0):02X}{'  <- raw HID' if raw else ''}"
        )
        found = found or raw
    if not found:
        print("No matching raw HID interface found.")


def spawn_audio(sink: str, rate: int, chunk: int) -> subprocess.Popen:
    if shutil.which("parec") is None:
        sys.exit("parec not found (install pulseaudio-utils / PipeWire pulse tools)")
    cmd = [
        "parec",
        "--device", sink,
        "--format=float32le",
        "--rate", str(rate),
        "--channels", "1",
        "--latency-msec=20",
    ]
    return subprocess.Popen(cmd, stdout=subprocess.PIPE)


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Host daemon for the Akko 5075 keyboard."
    )
    parser.add_argument("--sink", default="@DEFAULT_MONITOR@",
                        help="Pulse/PipeWire source to capture (default: default sink monitor)")
    parser.add_argument("--rate", type=int, default=48000, help="sample rate")
    parser.add_argument("--chunk", type=int, default=1024, help="samples per FFT frame")
    parser.add_argument("--every", type=int, default=1, help="send every N audio frames")
    parser.add_argument("--gain", type=float, default=1.0, help="level multiplier")
    parser.add_argument("--gate", type=float, default=0.06, help="noise gate (0..1)")
    parser.add_argument("--release", type=float, default=0.12, help="release time in seconds")
    parser.add_argument("--list", action="store_true",
                        help="list matching raw HID interfaces and exit")
    args = parser.parse_args()

    if args.list:
        list_devices()
        return

    signal.signal(signal.SIGTERM, _handle_stop)

    args.every = max(1, args.every)
    fps = args.rate / args.chunk / args.every
    print(f"Capturing {args.sink}")
    print(f"Sending {AUDIO_VIZ_BANDS} bands to raw HID {VID:04X}:{PID:04X} at ~{fps:.1f} Hz")
    print("Activate AUDIO_VIZ on the keyboard: hold ALT (Caps Lock) and press the encoder.")

    audio = spawn_audio(args.sink, args.rate, args.chunk)
    spectrum = Spectrum(args.rate, args.chunk, args.gain, args.gate, args.release)
    stats = HostStats()
    frame_bytes = args.chunk * 4
    dev = None
    last_connect = 0.0
    frames = 0

    try:
        while True:
            buf = audio.stdout.read(frame_bytes)
            if len(buf) < frame_bytes:
                print("Audio stream ended.", file=sys.stderr)
                break
            frame = np.frombuffer(buf, dtype="<f4")
            levels, overall = spectrum.update(frame)
            stats.update()

            frames += 1
            if frames % args.every:
                continue

            now = time.monotonic()
            if dev is None and now - last_connect > 1.0:
                last_connect = now
                try:
                    dev = find_device()
                except Exception as exc:  # noqa: BLE001 - keep running
                    print(f"HID enumeration failed: {exc}", file=sys.stderr)
                if dev is not None:
                    print("Connected; audio data will render while AUDIO_VIZ is active.")
            if dev is None:
                continue

            try:
                send_audio(dev, levels, overall, cpu=stats.cpu, load=stats.load16)
            except HID_ERRORS as exc:
                print(f"Raw HID lost ({exc}); reconnecting...", file=sys.stderr)
                try:
                    dev.close()
                except Exception:
                    pass
                dev = None
    except KeyboardInterrupt:
        pass
    finally:
        if dev is not None:
            try:
                send_audio(dev, [0.0] * AUDIO_VIZ_BANDS, 0.0, AUDIO_VIZ_FLAG_END)
            except Exception:
                pass
            try:
                dev.close()
            except Exception:
                pass
        audio.terminate()
        try:
            audio.wait(timeout=1)
        except subprocess.TimeoutExpired:
            audio.kill()
        print("\nStopped.")


if __name__ == "__main__":
    main()
