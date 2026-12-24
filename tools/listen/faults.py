"""Finds what a listener would stumble over: sudden steps in level, clicks, holes, clipping and thin or
canceled lows."""

from dataclasses import dataclass

import numpy as np
from scipy import ndimage

import measure
from measure import STEP, decibels


@dataclass
class Fault:
    seconds: float
    kind: str
    text: str
    size: float = 0.0  # for the order: the larger, the worse


def runs(condition):
    """[(first, past the last)] of every stretch where the condition holds."""
    edges = np.flatnonzero(np.diff(np.concatenate([[False], condition, [False]]).astype(np.int8)))
    return list(zip(edges[::2].tolist(), edges[1::2].tolist()))


def level_jumps(loudness, least=4.0, window=2.0):
    """Where the loudness of the seconds before and after differs by `least` LU or more. A drop does that
    too, so this says what happened and not that it is wrong."""
    count = round(window / STEP)
    power = 10 ** (loudness.momentary / 10)
    total = np.concatenate([[0.0], np.cumsum(power)])
    at = np.arange(count, len(power) - count)
    if not len(at):
        return []
    # The 0.4 s windows next to the step hear both of its sides, so they are left out.
    gap = 2
    before = decibels((total[at - gap] - total[at - count]) / (count - gap), 1e-7)
    after = decibels((total[at + count] - total[at + gap]) / (count - gap), 1e-7)
    step = after - before
    size = np.abs(step)
    peaks = np.flatnonzero((size >= least) & (size == ndimage.maximum_filter1d(size, 2 * count)))
    found, last = [], -count
    for index in peaks:
        if index - last < count:
            continue
        last = index
        a, b = before[index], after[index]
        name = lambda level: "silence" if level < -60 else f"{level:.1f}"
        text = f"{step[index]:+.1f} LU, from {name(a)} to {name(b)}"
        found.append(Fault(float(at[index]) * STEP, "level jump", text, float(size[index])))
    return found


def energies(x):
    """The energy of x between any two frames, as a function of both."""
    total = np.concatenate([[0.0], np.cumsum(np.square(x, dtype=np.float64))])
    return lambda a, b: total[np.clip(b, 0, len(x))] - total[np.clip(a, 0, len(x))]


def clicks(sound, ratio=20.0, at_attack=40.0, quietest=0.01):
    """Steps and spikes of a few samples. After three differences music is quiet and a click is not. A drum
    is loud there as well, but it stays so for some milliseconds after its attack; a click is over at once.
    Sticks and rims begin with a click by nature, so where a sound begins it takes `at_attack` to be a fault."""
    rate, found = sound.rate, []
    near, far = round(0.0004 * rate), round(0.004 * rate)
    for channel in sound.samples:
        sharp = np.abs(np.diff(channel, 3, prepend=np.repeat(channel[:1], 3)))
        at = np.flatnonzero((sharp > quietest) & (sharp == ndimage.maximum_filter1d(sharp, 2 * near + 1)))
        sharpness, power = energies(sharp), energies(channel)
        beside = np.maximum(sharpness(at - far, at - near), sharpness(at + near + 1, at + far + 1))
        around = np.sqrt(np.maximum(beside / (far - near), 1e-14))
        begins = power(at + near, at + 5 * far) > 4 * power(at - 5 * far, at - near) + 1e-9
        some = sharp[at] > np.where(begins, at_attack, ratio) * around
        found += zip(at[some].tolist(), decibels((sharp[at] / around)[some] ** 2).tolist())
    found.sort()
    moments = np.array([frame for frame, _ in found]) / rate
    faults, last = [], -1.0
    for (frame, size), moment in zip(found, moments.tolist()):
        # A saw wave jumps at every period. That is its tone and not a fault.
        if np.searchsorted(moments, moment + 0.15) - np.searchsorted(moments, moment - 0.15) > 12:
            continue
        if moment - last > 0.002:
            faults.append(Fault(moment, "click", f"{size:.0f} dB above the sound around it", size))
        last = moment
    return faults


def holes(sound, below=-66.0, shortest=0.003, around=-45.0):
    """Silence inside the music, down to a few milliseconds. The silence before and after it isn't a fault."""
    size = max(1, round(0.001 * sound.rate))
    count = sound.samples.shape[1] // size
    level = np.abs(sound.samples[:, : count * size]).reshape(2, count, size).max(axis=(0, 2))
    quiet = decibels(np.square(level)) < below
    # A short gap is a fault if the sound stops and starts at once; between notes that die away it isn't.
    loud = decibels(np.square(level)) > around
    found = []
    for a, b in runs(quiet):
        length = (b - a) * size / sound.rate
        if a == 0 or b == count or length < shortest or (length < 0.05 and not (loud[a - 1] and loud[b])):
            continue
        text = f"{length * 1000:.0f} ms" if length < 1 else f"{length:.1f} s"
        found.append(Fault(a * size / sound.rate, "silence", text, length))
    return found


def edges(sound, below=-60.0):
    """Seconds of silence at the start and at the end."""
    loud = np.flatnonzero(np.abs(sound.samples).max(axis=0) > 10 ** (below / 20))
    if not loud.size:
        return sound.seconds, sound.seconds
    return loud[0] / sound.rate, (sound.samples.shape[1] - 1 - loud[-1]) / sound.rate


def clipping(sound, shortest=3):
    """Flat tops: several samples in a row at the very same high level. Close ones are told as one."""
    faults, marks, groups = [], [], []
    for channel in sound.samples:
        level = np.abs(channel)
        same = (np.diff(channel, prepend=0) == 0) & (level > 0.5)
        marks += [(a - 1, b) for a, b in runs(same) if b - a + 1 >= shortest]
        marks += [(a, b) for a, b in runs(level > 1.0)]
    marks.sort()
    gap = round(0.5 * sound.rate)
    for a, b in marks:
        if groups and a - groups[-1][1] < gap:
            groups[-1] = (groups[-1][0], max(b, groups[-1][1]), groups[-1][2] + 1)
        else:
            groups.append((a, b, 1))
    for a, b, many in groups:
        highest = float(np.abs(sound.samples[:, a:b]).max())
        text = (
            f"{many} flat or over full scale within {(b - a) / sound.rate:.2f} s, at {decibels(highest**2):+.1f} dBFS"
        )
        faults.append(Fault(a / sound.rate, "clipping", text, float(many)))
    return faults


def lasting(curve, seconds):
    """The median over this time, so that single hits and gaps between hits don't count."""
    return ndimage.median_filter(curve, size=max(1, round(seconds / STEP)), mode="nearest")


def stretches(condition, seconds, kind, tell):
    return [
        Fault(a * STEP, kind, f"{tell(slice(a, b))} for {(b - a) * STEP:.0f} s", (b - a) * STEP)
        for a, b in runs(condition)
        if (b - a) * STEP >= seconds
    ]


def stereo(lows, width):
    bass = lasting(lows.level, 2)
    present = bass > -40
    alike = lasting(lows.likeness, 2)
    wide = lasting(width.likeness, 2)
    lean = lasting(width.lean, 4)
    median = lambda curve: lambda place: float(np.median(curve[place]))
    likeness = lambda curve: lambda place: f"left and right are {median(curve)(place):+.2f} alike"
    return (
        stretches(present & (alike < 0.5), 2, "lows not in mono", likeness(lows.likeness))
        + stretches(wide < -0.1, 2, "cancels in mono", likeness(width.likeness))
        + stretches(np.abs(lean) > 4, 4, "leans to one side", lambda place: f"right {median(lean)(place):+.1f} dB")
    )


def thin_lows(loudness, lows, least=9.0):
    """Stretches where the bass is missing while the rest goes on. In a mix that is a swap that came too late,
    or two basses that cancel; in a breakdown it is meant."""
    loud = lasting(loudness.short, 2)
    bass = lasting(lows.level, 2)
    heard = loud > measure.SILENT + 20
    if not heard.any():
        return []
    usual = np.percentile(bass[heard], 75)
    thin = heard & (loud > loudness.integrated - 8) & (bass < usual - least)
    return stretches(thin, 2, "thin lows", lambda place: f"{np.median(bass[place]) - usual:+.0f} dB against the usual")


def find(sound, loudness, lows, width):
    found = level_jumps(loudness) + clicks(sound) + holes(sound) + clipping(sound)
    found += stereo(lows, width) + thin_lows(loudness, lows)
    return sorted(found, key=lambda fault: fault.seconds)
