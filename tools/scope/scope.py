"""Drive the STM32 analog scope through its CLI and plot the curves.

The board generates a waveform on the DAC ("dac gen"), samples the input
and the output of the circuit under test with the ADC ("adc acq"), and replies
with the points. The sample rate and the number of points are set by the
firmware. The CLI is put in json mode: each command gets one JSON object on
one line, whose "ok" member tells if the rest is valid:

    {"fs":20000,"n":1000,...,"in":[1023,...],"out":[1022,...],"ok":true}

Examples:
    uv run scope.py --port /dev/ttyUSB0 --shape square --freq 20 --vpp 2000 \
        --rc 10e3 100e-9
    uv run scope.py --port /dev/ttyUSB0 --shape sine --freq 160 --vpp 2000 \
        --rc 10e3 100e-9
"""

import argparse
import csv
import math
import sys

import matplotlib.pyplot as plt
import numpy as np
from atocli import DEFAULT_BAUDRATE, Cli


# Upper bound of the number of points, only to size the reply timeout
MAX_POINTS = 4096


def acquire(cli: Cli) -> tuple[dict, np.ndarray]:
    """Acquire: header fields, and the points as columns in, out."""
    # up to "4095," per value, 2 values per point
    reply = cli.command("adc acq", reply_bytes=10 * MAX_POINTS + 300)
    data = np.column_stack([reply.pop("in"), reply.pop("out")]).astype(float)
    if len(data) != reply["n"]:
        raise RuntimeError(f"expected {reply['n']} points, got {len(data)}")
    return reply, data


def rc_lowpass(vin: np.ndarray, v0: float, dt: float, rc: float) -> np.ndarray:
    """Exact first order low-pass response to a piecewise constant input."""
    k = 1.0 - math.exp(-dt / rc)
    out = np.empty_like(vin)
    y = v0
    for i, x in enumerate(vin):
        out[i] = y
        y += k * (x - y)
    return out


def sine_fit(t: np.ndarray, v: np.ndarray, f: float) -> tuple[float, float]:
    """Amplitude and phase (rad) of the component at f (least squares)."""
    w = 2 * math.pi * f
    m = np.column_stack([np.ones_like(t), np.sin(w * t), np.cos(w * t)])
    _, a, b = np.linalg.lstsq(m, v, rcond=None)[0]
    return math.hypot(a, b), math.atan2(b, a)


def main() -> int:
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("--port", required=True, help="CLI serial port")
    p.add_argument("--baud", type=int, default=DEFAULT_BAUDRATE)
    p.add_argument("--shape", choices=["sine", "square", "saw"],
                   default="square")
    p.add_argument("--freq", type=int, default=20,
                   help="Hz; the firmware rounds it to fs / integer")
    p.add_argument("--vpp", type=int, default=2000, help="mV peak to peak")
    p.add_argument("--rc", nargs=2, type=float, metavar=("R", "C"),
                   help="overlay the theory of an RC low-pass (ohm, farad)")
    p.add_argument("--save", metavar="FILE", help="also save t,vin,vout as CSV")
    args = p.parse_args()

    cli = Cli(args.port, args.baud)
    gen = cli.command(f"dac gen {args.shape} {args.freq} {args.vpp}")
    print(gen)
    header, data = acquire(cli)

    fs = header["fs"]
    f = gen["f"]  # actual frequency
    to_volt = header["vref"] / header["full"] / 1000.0
    vin, vout = data[:, 0] * to_volt, data[:, 1] * to_volt
    t = np.arange(len(vin)) / fs

    fig, ax = plt.subplots(figsize=(10, 5))
    ax.plot(t * 1e3, vin, label=f"input ({header['in_label']})")
    ax.plot(t * 1e3, vout, label=f"output ({header['out_label']})")
    title = f"{gen['shape']}, f = {f:g} Hz, {gen['vpp']} mVpp, fs = {fs:g} Hz"

    if args.rc:
        r, c = args.rc
        rc = r * c
        theory = rc_lowpass(vin, vout[0], 1.0 / fs, rc)
        ax.plot(t * 1e3, theory, "--", label="RC low-pass theory")
        title += f"\nRC = {rc * 1e3:g} ms, fc = {1 / (2 * math.pi * rc):.1f} Hz"
        if gen["shape"] == "sine":
            a_in, ph_in = sine_fit(t, vin, f)
            a_out, ph_out = sine_fit(t, vout, f)
            wrc = 2 * math.pi * f * rc
            gain_th = 1 / math.sqrt(1 + wrc**2)
            phase_th = -math.degrees(math.atan(wrc))
            phase = math.degrees(math.remainder(ph_out - ph_in, 2 * math.pi))
            title += (f"\ngain {a_out / a_in:.3f} (theory {gain_th:.3f}), "
                      f"phase {phase:.1f}° (theory {phase_th:.1f}°)")

    ax.set_title(title)
    ax.set_xlabel("time (ms)")
    ax.set_ylabel("voltage (V)")
    ax.grid(True)
    ax.legend()

    if args.save:
        with open(args.save, "w", newline="") as fp:
            w = csv.writer(fp)
            w.writerow(["t", "vin", "vout"])
            w.writerows(zip(t, vin, vout))

    plt.show()
    return 0


if __name__ == "__main__":
    sys.exit(main())
