"""One picture of a mix: spectrogram, loudness, lows and stereo above each other, with the same bar lines."""

import matplotlib
import numpy as np
from scipy import signal

matplotlib.use("Agg")

from matplotlib import pyplot
from matplotlib.colors import LinearSegmentedColormap

from measure import LOW, STEP

INK, SOFT, GRID = "#191919", "#666666", "#e7e7e7"
BLUE, ORANGE, RED = "#257de0", "#f47230", "#dc3c3d"
LEVELS = LinearSegmentedColormap.from_list("levels", ["#ffffff", "#cce3fd", "#84b9f3", "#338ced", "#1757ac", "#0a2448"])


def spectrogram(sound, columns, low=30.0, high=18000.0, rows=240):
    """Decibels on a logarithmic scale of frequency. Long blocks for the lows, short ones for the highs."""
    mono = sound.mono()
    edges = np.geomspace(low, min(high, sound.rate / 2.1), rows + 1)
    out = np.full((rows, columns), -120.0)
    limits = np.linspace(0, len(mono), columns + 1)
    for size, a, b in ((16384, 0, 250), (4096, 250, 2000), (1024, 2000, 1e9)):
        hop = max(size // 4, int(len(mono) / columns / 4))
        padded = np.pad(mono, size // 2)
        frequencies, times, power = signal.spectrogram(
            padded, sound.rate, "hann", size, size - min(hop, size), scaling="spectrum"
        )
        column = np.clip(np.searchsorted(limits, times * sound.rate - size // 2, side="right") - 1, 0, columns - 1)
        sums = np.zeros((len(frequencies), columns))
        np.add.at(sums.T, column, power.T)
        many = np.bincount(column, minlength=columns)
        sums /= np.maximum(many, 1)
        full = np.flatnonzero(many)  # a column narrower than a hop takes what its neighbor has
        sums = sums[:, full[np.abs(np.arange(columns)[:, None] - full[None]).argmin(axis=1)]]
        total = np.vstack([np.zeros(columns), np.cumsum(sums, axis=0)])
        places = np.concatenate([[0], frequencies + frequencies[1] / 2])
        for row in range(rows):
            if a <= edges[row] < b:
                x = np.interp(edges[row : row + 2], places, np.arange(len(places)))
                whole = x.astype(int)
                upper = np.minimum(whole + 1, len(total) - 1)
                inside = total[whole] + (total[upper] - total[whole]) * (x - whole)[:, None]
                out[row] = 10 * np.log10(np.maximum(inside[1] - inside[0], 1e-12))
    return edges, out


def spacing(bars, seconds):
    """How many bars lie between two lines, so that there are at most about 24."""
    inside = max(1, int(np.sum(bars.starts <= seconds)))
    return next(step for step in (1, 2, 4, 8, 16, 32, 64, 128, 1024) if inside / step <= 24)


def draw(path, title, sound, start, bars, loudness, lows, width, faults):
    seconds = sound.seconds
    figure, axes = pyplot.subplots(
        5, 1, figsize=(16, 11.5), dpi=100, sharex=True, height_ratios=(3.4, 1.7, 1.4, 1.4, 0.9), layout="constrained"
    )
    moments = start + np.arange(len(loudness.short)) * STEP
    limits = (start, start + seconds)

    edges, levels = spectrogram(sound, 1400)
    top = np.percentile(levels, 99.5)
    columns = np.linspace(*limits, levels.shape[1] + 1)
    axes[0].pcolormesh(columns, edges, levels, cmap=LEVELS, vmin=top - 65, vmax=top, rasterized=True)
    axes[0].set_yscale("log")
    axes[0].set_yticks(
        [50, 100, 200, 500, 1000, 2000, 5000, 10000], ["50", "100", "200", "500", "1k", "2k", "5k", "10k"]
    )
    axes[0].minorticks_off()
    axes[0].set_ylabel("Hz")
    axes[0].set_title(title, loc="left", color=INK, pad=22)

    axes[1].plot(moments, loudness.momentary, color="#b6d5f8", lw=1, label="over 0.4 s")
    axes[1].plot(moments, loudness.short, color=BLUE, lw=2, label="over 3 s")
    highest = max(loudness.momentary.max(), -20)
    axes[1].set_ylim(highest - 32, highest + 3)
    axes[1].set_ylabel("Loudness, LUFS")

    axes[2].plot(moments, lows.level, color=BLUE, lw=1.5)
    highest = max(lows.level.max(), -30)
    axes[2].set_ylim(highest - 36, highest + 3)
    axes[2].set_ylabel(f"Below {LOW:.0f} Hz, dBFS")

    axes[3].plot(moments, width.likeness, color=BLUE, lw=1.5, label=f"above {LOW:.0f} Hz")
    axes[3].plot(moments, lows.likeness, color=ORANGE, lw=1.5, label=f"below {LOW:.0f} Hz")
    axes[3].set_ylim(-1.05, 1.1)
    axes[3].set_yticks([-1, 0, 1], ["-1 canceled", "0 wide", "1 mono"])
    axes[3].set_ylabel("Left against right")

    kinds = list(dict.fromkeys(fault.kind for fault in faults)) or ["nothing found"]
    for row, kind in enumerate(kinds):
        places = [start + fault.seconds for fault in faults if fault.kind == kind]
        axes[4].plot(places, [row] * len(places), "|", color=RED, ms=9, mew=2)
    axes[4].set_yticks(range(len(kinds)), kinds)
    axes[4].set_ylim(len(kinds) - 0.4, -0.6)
    axes[4].set_xlabel("Seconds")

    for axis in (axes[1], axes[3]):
        axis.legend(loc="lower left", ncols=2, frameon=False, fontsize=9)

    lines = start + bars.starts if bars else []
    step = spacing(bars, seconds) if bars else 1
    for axis in axes:
        axis.set_xlim(*limits)
        axis.grid(axis="y", color=GRID, lw=0.8)
        axis.set_axisbelow(True)
        for side in ("top", "right", "left"):
            axis.spines[side].set_visible(False)
        axis.tick_params(colors=SOFT, length=0)
        axis.yaxis.label.set_color(SOFT)
        for index in range(0, len(lines), step):
            axis.axvline(lines[index], color="#9c9c9c", lw=0.7, alpha=0.8)
    for index in range(0, len(lines), step):
        if limits[0] <= lines[index] < limits[1]:
            place = (lines[index], 1.02)
            axes[0].annotate(str(index + 1), place, xycoords=("data", "axes fraction"), color=SOFT, ha="center")
    axes[4].xaxis.label.set_color(SOFT)
    figure.align_ylabels(axes)
    figure.savefig(path, facecolor="white")
    pyplot.close(figure)
