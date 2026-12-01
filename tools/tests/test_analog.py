"""Analog commands: DAC, ADC, waveform generator and acquisition.

The generator ("dac gen") runs on DAC1 OUT1 until the next "dac gen"; the
acquisition ("dac acq") samples ADC1 IN1 and IN5 at the same rate (TIM7, 20 kHz)
and replies with the points.
"""

import pytest

VREF_MV = 3300
FULL_SCALE = 4095
CENTER = 2048
FS = 20000  # TIM7, set in CubeMX
GEN_TABLE_LEN = 1000  # ATO_DAC_GEN_TABLE_LEN
MAX_POINTS = 4096  # upper bound, only to size the reply timeout


def raw(mv: int) -> int:
    return mv * FULL_SCALE // VREF_MV


# DAC ---------------------------------------------------------------------


def test_dac_set(cli):
    reply = cli.command("dac set 1 1 1000")
    assert reply["raw"] == raw(1000)
    assert abs(reply["mv"] - 1000) <= 1


def test_dac_list(cli):
    cli.command("dac set 1 1 1000")
    outputs = {(o["dac"], o["ch"]): o for o in cli.command("dac list")["outputs"]}
    assert (2, 1) not in outputs  # DAC2 is not configured in CubeMX
    out = outputs[(1, 1)]
    assert out["enabled"]
    # exact value only if the generator is not running on this channel:
    # its DMA rewrites the output at each sample
    assert 0 <= out["raw"] <= FULL_SCALE
    assert abs(out["mv"] - out["raw"] * VREF_MV // FULL_SCALE) <= 1


@pytest.mark.parametrize("line, error", [
    ("dac set 2 1 1000", "no DAC2"),
    ("dac set 1 1 4000", "<mv>: out of range 0..3300"),
    ("dac set 1 3 1000", "<ch>: out of range 1..2"),
])
def test_dac_errors(cli, line, error):
    assert cli.request(line)["error"] == error


# ADC ---------------------------------------------------------------------


def test_adc_list(cli):
    adcs = {a["adc"]: a for a in cli.command("adc list")["adcs"]}
    # the scope ADC: timer triggered, input and output of the circuit
    assert adcs[1]["trigger"] == "timer"
    assert adcs[1]["channels"] == [1, 5]
    assert 2 not in adcs


def test_adc_missing(cli):
    # ADC2 is not configured in CubeMX (no hadc2)
    assert cli.request("adc read 2")["error"] == "ADC2 not configured in CubeMX"


def test_adc_read_every_adc(cli):
    """Software triggered (polling) and timer triggered (DMA): rank 1."""
    for a in cli.command("adc list")["adcs"]:
        reply = cli.command(f"adc read {a['adc']}")
        assert 0 <= reply["raw"] <= FULL_SCALE, a
        assert 0 <= reply["mv"] <= VREF_MV, a


# Generator ---------------------------------------------------------------


@pytest.mark.parametrize("shape", ["sine", "square", "saw"])
def test_gen(cli, shape):
    assert cli.command(f"dac gen {shape} 100 2000") == {
        "shape": shape, "f": 100, "vpp": 2000, "ok": True}


def test_gen_actual_frequency(cli):
    # FS / f = 6.67: 6 points per period, f = 3333 Hz
    assert cli.command("dac gen sine 3000 2000")["f"] == FS // (FS // 3000)


@pytest.mark.parametrize("line, error", [
    ("dac gen step 100 2000", "<shape>: expected sine|square|saw"),
    # the table holds one period, of at least 4 points
    (f"dac gen sine {FS // GEN_TABLE_LEN - 1} 2000",
     f"<f>: out of range {FS // GEN_TABLE_LEN}..{FS // 4}"),
    (f"dac gen sine {FS // 4 + 1} 2000",
     f"<f>: out of range {FS // GEN_TABLE_LEN}..{FS // 4}"),
    ("dac gen sine 100 4000", "<vpp>: out of range 0..3300"),
])
def test_gen_errors(cli, line, error):
    assert cli.request(line)["error"] == error


# Acquisition -------------------------------------------------------------


def acquire(cli) -> dict:
    # up to "4095," per value, 2 values per point
    d = cli.command("dac acq", reply_bytes=10 * MAX_POINTS + 300)
    assert len(d["in"]) == d["n"] and len(d["out"]) == d["n"]
    return d


def test_acq(cli):
    d = acquire(cli)
    assert d["fs"] == FS
    assert d["n"] > 0
    assert d["vref"] == VREF_MV and d["full"] == FULL_SCALE
    assert d["in_label"] == "ADC1 IN1" and d["out_label"] == "ADC1 IN5"
    assert all(0 <= v <= FULL_SCALE for v in d["in"] + d["out"])


@pytest.mark.loopback
def test_loopback_square_levels(cli):
    """DAC output wired to both ADC inputs: they see the two levels."""
    # 20 Hz: one period lasts 1000 samples, the acquisition sees both levels
    cli.command(f"dac gen square {FS // GEN_TABLE_LEN} 2000")
    d = acquire(cli)
    half = raw(2000) / 2
    low, high = CENTER - half, CENTER + half
    tol = 60  # raw counts, ~50 mV
    for ch in ("in", "out"):
        v = d[ch]
        n_low = sum(abs(x - low) < tol for x in v)
        n_high = sum(abs(x - high) < tol for x in v)
        # a few samples on the edges, while the DAC settles
        assert n_low + n_high >= len(v) - 4, ch
        assert n_low > len(v) // 4 and n_high > len(v) // 4, ch


@pytest.mark.loopback
def test_loopback_sine_amplitude(cli):
    cli.command("dac gen sine 100 2000")
    d = acquire(cli)
    for ch in ("in", "out"):
        v = d[ch]
        assert max(v) - min(v) == pytest.approx(raw(2000), abs=60), ch
        assert (max(v) + min(v)) / 2 == pytest.approx(CENTER, abs=60), ch
