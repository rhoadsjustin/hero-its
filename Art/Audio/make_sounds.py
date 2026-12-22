"""Makes every game sound from code (numpy only) and writes 44.1 kHz 16-bit mono WAV files.

    python3 Art/Audio/make_sounds.py Art/Export/Audio

One function per sound, named as in EHeroSound (Source/HeroRTS/Feedback/HeroFeedbackSubsystem.h);
Art/Unreal/import_audio.py imports the files as /Game/Audio/S_<name>. The noise is seeded, so a
rerun gives identical files.
"""
import os
import sys
import wave
import zlib

import numpy as np

RATE = 44100


def t(seconds):
    return np.arange(int(RATE * seconds)) / RATE


def env(seconds, attack=0.004, decay=6.0):
    """Quick rise, then an exponential fall that ends at silence."""
    x = t(seconds)
    rise = np.minimum(1.0, x / max(attack, 1e-4))
    fall = np.exp(-decay * x / seconds)
    tail = np.clip((seconds - x) / 0.02, 0, 1)
    return rise * fall * tail


def noise(rng, seconds, low, high):
    """White noise kept between two frequencies, with soft edges."""
    n = len(t(seconds))
    spectrum = np.fft.rfft(rng.standard_normal(n))
    f = np.fft.rfftfreq(n, 1 / RATE)
    keep = 1 / (1 + (low / np.maximum(f, 1)) ** 4) / (1 + (f / high) ** 4)
    out = np.fft.irfft(spectrum * keep, n)
    return out / np.max(np.abs(out))


def tone(freqs, seconds, shape='sine'):
    """freqs: one number, or (start, end) for a glide."""
    x = t(seconds)
    if isinstance(freqs, tuple):
        f = freqs[0] * (freqs[1] / freqs[0]) ** (x / seconds)
    else:
        f = np.full(len(x), float(freqs))
    phase = 2 * np.pi * np.cumsum(f) / RATE
    if shape == 'horn':  # a few falling harmonics: a natural horn or shout
        return sum(np.sin(k * phase) / k ** 1.3 for k in range(1, 9)) / 2
    return np.sin(phase)


def ring(partials, seconds, decay):
    """Struck metal: partials that are not whole multiples, the high ones dying first."""
    return sum(a * tone(f, seconds) * env(seconds, 0.001, decay * (1 + i * 0.4)) for i, (f, a) in enumerate(partials))


def mix(seconds, *parts):
    """parts: (start time, samples)."""
    out = np.zeros(int(RATE * seconds))
    for start, samples in parts:
        a = int(RATE * start)
        b = min(len(out), a + len(samples))
        out[a:b] += samples[:b - a]
    return out


def notes(sequence, seconds, length, shape='horn'):
    return mix(seconds, *[(at, tone(f, length, shape) * env(length, 0.02, 3.0)) for at, f in sequence])


def swing(r):
    x = t(0.26)
    return noise(r, 0.26, 500, 2600) * np.sin(np.pi * x / 0.26) ** 3


def hit_flesh(r):
    return tone((170, 60), 0.2) * env(0.2, 0.001, 7) + 0.6 * noise(r, 0.2, 200, 1800) * env(0.2, 0.001, 12)


def hit_building(r):
    knock = tone((260, 170), 0.22) * env(0.22, 0.001, 10)
    return knock + 0.7 * noise(r, 0.22, 300, 3500) * env(0.22, 0.001, 14)


def blocked(r):
    metal = ring([(820, 1), (1370, .7), (2210, .5), (3480, .3)], 0.5, 6)
    return metal + 0.5 * noise(r, 0.5, 1500, 7000) * env(0.5, 0.001, 30)


def unit_death(r):
    groan = tone((210, 95), 0.4, 'horn') * env(0.4, 0.02, 4)
    return mix(0.6, (0, 0.7 * groan), (0.2, tone((110, 45), 0.3) * env(0.3, 0.002, 7)), (0.2, 0.4 * noise(r, 0.3, 100, 900) * env(0.3, 0.002, 9)))


def hero_death(r):
    return mix(1.6, (0, tone((230, 70), 0.9, 'horn') * env(0.9, 0.03, 3)), (0.4, tone((90, 35), 1.1) * env(1.1, 0.002, 5)),
               (0.4, 0.4 * noise(r, 0.8, 80, 1200) * env(0.8, 0.002, 8)))


def shield_bash(r):
    return mix(0.6, (0, tone((140, 50), 0.35) * env(0.35, 0.001, 7)), (0, 0.6 * ring([(540, 1), (910, .8), (1490, .5)], 0.55, 7)),
               (0, 0.6 * noise(r, 0.25, 300, 4000) * env(0.25, 0.001, 14)))


def war_cry(r):
    x = t(1.1)
    wobble = 1 + 0.12 * np.sin(2 * np.pi * 27 * x)
    voices = sum(tone((f, f * 1.35), 1.1, 'horn') for f in (147, 152, 220)) / 3
    return (voices * wobble + 0.25 * noise(r, 1.1, 400, 2500)) * np.sin(np.pi * np.clip(x / 1.1, 0, 1)) ** 0.6


def arrow(r):
    return tone((420, 190), 0.12) * env(0.12, 0.001, 8) * 0.7 + mix(0.12, (0.0, 0.7 * noise(r, 0.12, 1200, 6000) * env(0.12, 0.01, 5)))


def building_placed(r):
    knocks = [(at, hit_building(r)) for at in (0.0, 0.16, 0.3)]
    return mix(0.8, *knocks, (0.42, tone((120, 55), 0.35) * env(0.35, 0.002, 6)))


def building_falls(r):
    rumble = noise(r, 2.2, 30, 260) * env(2.2, 0.05, 3.5)
    cracks = [(float(at), 0.6 * hit_building(r)) for at in np.sort(r.uniform(0, 1.2, 14))]
    return mix(2.2, (0, 1.4 * rumble), (0, tone((75, 30), 1.4) * env(1.4, 0.01, 4)), *cracks)


def unit_ready(r):
    return notes([(0, 294), (0.13, 440)], 0.5, 0.3)


def order(r):
    return tone((520, 640), 0.09) * env(0.09, 0.004, 4)


def refused(r):
    return notes([(0, 165), (0.12, 131)], 0.34, 0.18)


def gear_pickup(r):
    return ring([(1046, 1), (1568, .7), (2093, .5)], 0.6, 5) + mix(0.6, (0.09, ring([(1568, .8), (2349, .5)], 0.5, 5)))


def level_up(r):
    return notes([(0, 392), (0.11, 494), (0.22, 587), (0.33, 784)], 1.0, 0.55)


def age_up(r):
    drums = [(at, tone((120, 48), 0.4) * env(0.4, 0.002, 6)) for at in (0.0, 0.2, 0.4)]
    return mix(1.9, *drums, (0.4, 0.8 * notes([(0, 294), (0, 440), (0.35, 392), (0.35, 587)], 1.5, 1.0)))


def alarm(r):
    # Two blasts of a war horn.
    blast = tone((196, 208), 0.6, 'horn') * np.sin(np.pi * t(0.6) / 0.6) ** 0.4
    return mix(1.5, (0, blast), (0.7, blast))


def victory(r):
    return notes([(0, 294), (0.18, 370), (0.36, 440), (0.54, 587), (0.54, 440), (0.54, 294)], 2.4, 1.6)


def defeat(r):
    return notes([(0, 294), (0.35, 262), (0.7, 233), (1.05, 147), (1.05, 175)], 2.8, 1.6)


def menu_move(r):
    return tone(620, 0.05) * env(0.05, 0.002, 5)


def menu_confirm(r):
    return mix(0.2, (0, tone(520, 0.08) * env(0.08, 0.002, 4)), (0.06, tone(780, 0.13) * env(0.13, 0.002, 4)))


def wind(r):
    """Loops: built from whole cycles of an 8 s spectrum, so the end meets the start."""
    base = noise(r, 8.0, 90, 520)
    x = t(8.0)
    gusts = 0.6 + 0.25 * np.sin(2 * np.pi * x / 8) + 0.15 * np.sin(2 * np.pi * 3 * x / 8 + 1)
    return base * gusts


# Asset name -> (function, peak level). Sounds heard constantly sit lower than rare ones.
SOUNDS = {
    'Swing': (swing, 0.35), 'HitFlesh': (hit_flesh, 0.6), 'HitBuilding': (hit_building, 0.5), 'Blocked': (blocked, 0.5),
    'UnitDeath': (unit_death, 0.5), 'HeroDeath': (hero_death, 0.8), 'ShieldBash': (shield_bash, 0.7), 'WarCry': (war_cry, 0.75),
    'Arrow': (arrow, 0.4), 'BuildingPlaced': (building_placed, 0.6), 'BuildingFalls': (building_falls, 0.85),
    'UnitReady': (unit_ready, 0.4), 'Order': (order, 0.25), 'Refused': (refused, 0.35), 'GearPickup': (gear_pickup, 0.45),
    'LevelUp': (level_up, 0.55), 'AgeUp': (age_up, 0.7), 'Alarm': (alarm, 0.6), 'Victory': (victory, 0.7), 'Defeat': (defeat, 0.7),
    'MenuMove': (menu_move, 0.2), 'MenuConfirm': (menu_confirm, 0.3), 'Wind': (wind, 0.3),
}


def main(folder):
    os.makedirs(folder, exist_ok=True)
    for name, (make, peak) in SOUNDS.items():
        samples = make(np.random.default_rng(zlib.crc32(name.encode())))
        samples = samples / np.max(np.abs(samples)) * peak
        with wave.open(os.path.join(folder, 'S_%s.wav' % name), 'wb') as f:
            f.setnchannels(1)
            f.setsampwidth(2)
            f.setframerate(RATE)
            f.writeframes((samples * 32767).astype('<i2').tobytes())
    print('made %d sounds in %s' % (len(SOUNDS), folder))


if __name__ == '__main__':
    main(sys.argv[1])
