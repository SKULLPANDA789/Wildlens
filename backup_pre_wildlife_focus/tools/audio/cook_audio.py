#!/usr/bin/env python3
"""Cooks the wildlife recordings in assets_src/audio/ into the runtime clips in assets/audio/.

    D:\\wl_toolchain\\audio_venv\\Scripts\\python.exe -I tools\\audio\\cook_audio.py [--src assets_src/audio] [--out assets/audio]

Needs `av` (PyAV, decodes mp3 / ogg / m4a / wav) and `numpy`. Both are used only by this offline tool; the game itself reads the
plain WAV files this writes and has no audio-decoding dependency.

For every entry of CLIPS it: decodes the source, cuts the stated segment, removes low rumble and (where the recording is noisy)
background noise with a spectral gate, fades the ends, scales the call to its species' target loudness, and writes
    assets/audio/<id>.wav      mono, 32 kHz, 16-bit PCM
and finally assets/audio/clips.csv (what the game loads) and assets/audio/CREDITS.md (author, source page, licence of every file).

The zebra has no usable open recording (see CREDITS.md), so its three calls are synthesised here and say so in the credits.
Everything is deterministic: the same inputs give byte-identical outputs.
"""
import argparse, csv, hashlib, io, json, math, os, struct, sys, wave
import av
import numpy as np

RATE = 32000

# id, species, kind, source file, start s, end s, target RMS dBFS (over the call), highpass Hz, denoise
#  kind: call = a calm call the animal gives on its own, alert = given when it notices the photographer, alarm = when it bolts or flushes
CLIPS = [
    # --- Red deer stag: two stags roaring in the UK (British Library), and a rutting stag
    ('stag_roar_1', 'RedDeerStag', 'call', 'reddeer_bl_W1CDR0001424_BD3.ogg', 11.75, 13.55, -17, 50, True),
    ('stag_roar_2', 'RedDeerStag', 'call', 'reddeer_bl_W1CDR0001424_BD3.ogg', 14.10, 15.85, -17, 50, True),
    ('stag_roar_3', 'RedDeerStag', 'alert', 'reddeer_bl_W1CDR0001424_BD3.ogg', 32.90, 35.65, -17, 50, True),
    ('stag_roar_4', 'RedDeerStag', 'alert', 'reddeer_bl_W1CDR0001424_BD3.ogg', 39.30, 41.75, -17, 50, True),
    ('stag_roar_5', 'RedDeerStag', 'call', 'reddeer_hirsch_roehrt.ogg', 1.15, 3.55, -18, 50, True),
    # --- Red fox: barks recorded in Gloucestershire (British Library)
    ('fox_bark_1', 'Fox', 'alert', 'fox_bl_W1CDR0001529_BD12.ogg', 2.05, 3.20, -18, 150, True),
    ('fox_bark_2', 'Fox', 'alert', 'fox_bl_W1CDR0001529_BD12.ogg', 15.15, 16.10, -18, 150, True),
    ('fox_bark_3', 'Fox', 'call', 'fox_bl_W1CDR0001529_BD12.ogg', 22.75, 23.85, -18, 150, True),
    ('fox_bark_4', 'Fox', 'alarm', 'fox_bl_W1CDR0001529_BD12.ogg', 28.45, 29.30, -18, 150, True),
    # --- Grey heron: agitated "frank" calls (Xeno-canto XC432231)
    ('heron_call_1', 'Heron', 'alarm', 'heron_XC432231.mp3', 4.55, 6.45, -19, 250, True),
    ('heron_call_2', 'Heron', 'call', 'heron_XC432231.mp3', 6.45, 7.35, -19, 250, True),
    # --- Mallard: quacking (Xeno-canto XC112828, XC62258)
    ('mallard_quacks_1', 'Mallard', 'call', 'mallard_XC112828.mp3', 2.55, 6.70, -20, 250, True),
    ('mallard_quacks_2', 'Mallard', 'alarm', 'mallard_XC112828.mp3', 6.85, 8.90, -19, 250, True),
    ('mallard_quacks_3', 'Mallard', 'call', 'mallard_XC112828.mp3', 11.65, 14.10, -20, 250, True),
    ('mallard_call_4', 'Mallard', 'alert', 'mallard_XC62258.mp3', 0.95, 2.80, -19, 250, True),
    # --- Ptarmigan: display calls recorded at Glenshee, Scotland (British Library)
    ('ptarmigan_call_1', 'Ptarmigan', 'call', 'ptarmigan_bl_W1CDR0001418_BD38.ogg', 1.05, 2.80, -19, 250, True),
    ('ptarmigan_call_2', 'Ptarmigan', 'alarm', 'ptarmigan_bl_W1CDR0001418_BD38.ogg', 7.45, 9.00, -19, 250, True),
    # --- African elephant: trumpet (CC0), alarm rumbles (King et al. 2010), calls recorded in Samburu, Kenya (iNaturalist)
    ('elephant_trumpet_1', 'Elephant', 'alert', 'elephant_trumpeting.ogg', 0.0, 1.35, -14, 60, False),
    ('elephant_rumble_1', 'Elephant', 'call', 'elephant_alarm_king2010_1.ogg', 0.15, 2.45, -16, 20, False),
    ('elephant_rumble_2', 'Elephant', 'call', 'elephant_alarm_king2010_2.ogg', 0.30, 2.55, -16, 20, False),
    ('elephant_rumble_3', 'Elephant', 'alarm', 'elephant_alarm_king2010_3.ogg', 1.00, 5.45, -16, 20, False),
    ('elephant_call_4', 'Elephant', 'alert', 'elephant_inat_103908.mp3', 0.20, 1.95, -17, 40, True),
    ('elephant_call_5', 'Elephant', 'call', 'elephant_inat_103908.mp3', 3.50, 5.15, -17, 40, True),
    ('elephant_call_6', 'Elephant', 'alarm', 'elephant_inat_103908.mp3', 10.65, 12.90, -17, 40, True),
    # --- Lion: roars of a captive lion (Public domain), a roaring bout (Growcott et al. 2025), grunting roars in the Kruger (iNaturalist)
    ('lion_roar_1', 'Lion', 'call', 'lion_roar_tamilnadu.ogg', 0.20, 2.45, -15, 35, False),
    ('lion_roar_2', 'Lion', 'call', 'lion_roar_tamilnadu.ogg', 4.75, 6.60, -15, 35, False),
    ('lion_bout_3', 'Lion', 'alert', 'lion_roar_growcott2025.wav', 15.90, 19.10, -17, 35, True),
    ('lion_grunts_4', 'Lion', 'alarm', 'lion_inat_1590301.mp3', 0.0, 2.25, -15, 35, False),
    ('lion_grunts_5', 'Lion', 'alert', 'lion_inat_1590301.mp3', 2.25, 5.95, -15, 35, False),
    # --- Zebra: synthesised (see synth_zebra); no usable open recording exists
    ('zebra_bark_1', 'Zebra', 'call', None, 0, 0, -16, 0, False),
    ('zebra_bark_2', 'Zebra', 'alert', None, 0, 0, -16, 0, False),
    ('zebra_bark_3', 'Zebra', 'alarm', None, 0, 0, -15, 0, False),
    # --- Distant ambient: a curlew's song (Xeno-canto XC466469), played from far away when nothing else is near
    ('ambient_curlew', 'Ambient', 'call', 'curlew_XC466469.mp3', 3.85, 8.55, -23, 300, True),
]

REJECTED = {
    'zebra_inat_1547380.m4a': 'plains zebra, iNaturalist observation 293825875 (CC0): evaluated and rejected. The recording is noise-dominated (insects, about -64 dB) with only faint low pulses; it cannot be confirmed as a zebra call, so it is not used.',
    'lion_inat_1590302.mp3': 'lion, iNaturalist observation 303066452 (CC0): evaluated and rejected. The file does not decode (invalid data).',
}


def decode(path):
    c = av.open(path)
    st = c.streams.audio[0]
    rs = av.AudioResampler(format='s16', layout='mono', rate=RATE)
    out = []
    for fr in c.decode(st):
        for f in rs.resample(fr):
            out.append(f.to_ndarray().reshape(-1))
    for f in rs.resample(None):
        out.append(f.to_ndarray().reshape(-1))
    c.close()
    return np.concatenate(out).astype(np.float64) / 32768.0


def highpass(x, fc):
    if fc <= 0:
        return x
    # 4th-order Butterworth as two biquads, run forward and backward (zero phase)
    def bq(x, b, a):
        y = np.zeros_like(x); z1 = z2 = 0.0
        for i, v in enumerate(x):
            o = b[0] * v + z1
            z1 = b[1] * v - a[1] * o + z2
            z2 = b[2] * v - a[2] * o
            y[i] = o
        return y
    w0 = 2 * math.pi * fc / RATE
    for q in (0.5412, 1.3066):
        al = math.sin(w0) / (2 * q); cw = math.cos(w0)
        b = np.array([(1 + cw) / 2, -(1 + cw), (1 + cw) / 2]) / (1 + al)
        a = np.array([1, -2 * cw / (1 + al), (1 - al) / (1 + al)])
        x = bq(bq(x, b, a)[::-1], b, a)[::-1]
    return x


def spectral_gate(x, noise, alpha=1.3, floor=.18):
    n, hop = 1024, 256
    win = np.hanning(n)
    def stft(s):
        s = np.pad(s, (n, n))
        return np.array([np.fft.rfft(s[i:i + n] * win) for i in range(0, len(s) - n, hop)])
    N = np.abs(stft(noise)).mean(axis=0) if len(noise) > n else np.zeros(n // 2 + 1)
    X = stft(x)
    mag = np.abs(X)
    g = np.clip(1 - alpha * N[None, :] / (mag + 1e-9), floor, 1.0)
    # smooth the gain a little in time so it does not warble
    g = (g + np.roll(g, 1, axis=0) + np.roll(g, -1, axis=0)) / 3
    Y = X * g
    out = np.zeros(len(x) + 2 * n)
    wsum = np.zeros_like(out)
    for k, fr in enumerate(Y):
        i = k * hop
        out[i:i + n] += np.fft.irfft(fr) * win
        wsum[i:i + n] += win ** 2
    out = out / np.maximum(wsum, 1e-6)
    return out[n:n + len(x)]


def finish(x, rms_target_db, fade_in=.012, fade_out=.18):
    n = len(x)
    fi, fo = int(fade_in * RATE), min(int(fade_out * RATE), n // 2)
    env = np.ones(n)
    env[:fi] = np.linspace(0, 1, fi) ** 2
    env[n - fo:] = np.linspace(1, 0, fo) ** 2
    x = x * env
    # level over the part of the call that is actually sounding
    fr = 320
    m = n // fr
    r = np.sqrt((x[:m * fr].reshape(m, fr) ** 2).mean(axis=1))
    active = r > r.max() * .25
    rms = math.sqrt(float((r[active] ** 2).mean())) if active.any() else float(r.max() + 1e-9)
    x = x * (10 ** (rms_target_db / 20) / max(rms, 1e-9))
    # soft limiter: nothing above -1 dBFS and no hard clipping
    ceiling = 10 ** (-1 / 20)
    x = np.tanh(x / ceiling) * ceiling
    return x


# ---------------------------------------------------------------------------------------------- the synthetic zebra
def synth_zebra(variant):
    """A plains zebra's bark: a two-part 'kwa-ha'. A harmonic voice (jittered glottal pulses) rising through the first part and falling
    through the second, shaped by two moving resonances, with breath noise and a short gap for the intake. Variants differ in pitch,
    tempo and the number of repeats. This is a stylised imitation, not a recording."""
    rng = np.random.default_rng(5150 + variant)
    base = [390.0, 355.0, 430.0][variant]
    tempo = [1.0, 1.12, .9][variant]
    repeats = [2, 1, 3][variant]
    out = []
    for r in range(repeats):
        for part, (dur, f0a, f0b, f1, f2, noise) in enumerate([(.17, .86, 1.18, 780, 1800, .06), (.30, 1.0, .64, 560, 1300, .22)]):
            n = int(dur * tempo * RATE)
            t = np.arange(n) / RATE
            ph = np.linspace(0, 1, n)
            f0 = base * (f0a + (f0b - f0a) * ph ** (1.4 if part == 0 else 1.0)) * (1 + .018 * np.sin(2 * math.pi * 28 * t) + .006 * rng.standard_normal(n).cumsum() / np.sqrt(n))
            phase = 2 * math.pi * np.cumsum(f0) / RATE
            s = np.zeros(n)
            for h in range(1, 14):
                fh = f0 * h
                formant = np.exp(-((fh - f1) / (.55 * f1)) ** 2) + .7 * np.exp(-((fh - f2) / (.5 * f2)) ** 2) + .06
                s += formant * np.sin(h * phase + rng.uniform(0, 6.28)) / h ** .55
            br = rng.standard_normal(n)
            br = np.convolve(br, np.ones(5) / 5, mode='same')
            s = s + noise * br * (1.4 if part == 1 else .6)
            env = np.minimum(1, ph * 18) * (1 - ph ** (3.0 if part == 0 else 1.6))
            out.append(s * env * (1.0 if part == 0 else .7))
        out.append(np.zeros(int((.16 + .05 * rng.random()) * RATE)))
    return np.concatenate(out[:-1])


def write_wav(path, x):
    pcm = np.clip(np.round(x * 32767), -32768, 32767).astype('<i2')
    with wave.open(path, 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(RATE)
        w.writeframes(pcm.tobytes())
    return pcm


def sha256(path):
    return hashlib.sha256(open(path, 'rb').read()).hexdigest()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--src', default='assets_src/audio')
    ap.add_argument('--out', default='assets/audio')
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    sources = {r['file']: r for r in json.load(io.open(os.path.join(a.src, 'SOURCES.json'), encoding='utf-8'))}
    cache = {}
    rows = []
    for cid, species, kind, src, t0, t1, target, hp, denoise in CLIPS:
        if src is None:
            x = synth_zebra(int(cid[-1]) - 1)
            x = finish(highpass(x, 120), target, fade_out=.12)
            origin = 'synthesised by tools/audio/cook_audio.py (synth_zebra)'
        else:
            if src not in cache:
                cache[src] = decode(os.path.join(a.src, src))
            full = cache[src]
            x = full[int(t0 * RATE):int(t1 * RATE)].copy()
            x = highpass(x, hp)
            if denoise:
                # the quietest 0.3 s of the whole file is its noise profile
                fr = int(.3 * RATE)
                best, at = 1e9, 0
                for i in range(0, max(1, len(full) - fr), fr // 2):
                    e = float((full[i:i + fr] ** 2).mean())
                    if e < best: best, at = e, i
                x = spectral_gate(x, highpass(full[at:at + fr], hp))
            x = finish(x, target)
            origin = src
        path = os.path.join(a.out, cid + '.wav')
        pcm = write_wav(path, x)
        peak = float(np.abs(pcm).max()) / 32768
        rms = math.sqrt(float((pcm.astype(np.float64) ** 2).mean())) / 32768
        rows.append({'id': cid, 'species': species, 'kind': kind, 'file': cid + '.wav', 'seconds': round(len(pcm) / RATE, 3), 'peak': round(peak, 4), 'rms_db': round(20 * math.log10(rms + 1e-9), 1),
                     'source': origin, 'segment': '' if src is None else '%.2f-%.2f s' % (t0, t1)})
        print('%-20s %-10s %-6s %5.2f s  peak %.3f  rms %6.1f dB  <- %s' % (cid, species, kind, len(pcm) / RATE, peak, rows[-1]['rms_db'], origin))

    with io.open(os.path.join(a.out, 'clips.csv'), 'w', encoding='utf-8', newline='') as f:
        w = csv.writer(f, lineterminator='\n')
        w.writerow(['id', 'species', 'kind', 'file', 'seconds', 'peak', 'rms_db'])
        for r in rows:
            w.writerow([r['id'], r['species'], r['kind'], r['file'], r['seconds'], r['peak'], r['rms_db']])

    # ------------------------------------------------------------------------------------------------ credits
    used = {}
    for r in rows:
        if r['source'] in sources:
            used.setdefault(r['source'], []).append(r)
    L = []
    L.append('# Wildlife audio: sources and licences\n')
    L.append('Every call the game plays is cut from a recording published under a Creative Commons licence or in the public domain, '
             'except the zebra, which is synthesised (explained below). The original files, with their licence metadata and SHA-256, '
             'are in `assets_src/audio/` (`SOURCES.json`); `tools/audio/cook_audio.py` turns them into the clips in this folder. '
             'The cooked clips are adaptations of the recordings (cut, filtered, noise-reduced, level-matched), as the licences allow.\n')
    L.append('**Share-alike.** Several recordings are CC BY-SA. The clips cut from them in this folder are therefore also available under the same '
             'CC BY-SA licence (the clips only: the game code and the other assets keep their own licences). A build that ships these clips must keep this file.\n')
    L.append('## Recordings used\n')
    L.append('| Species | Clips | Recordist / author | Source | Licence |\n|---|---|---|---|---|')
    for src, rs in used.items():
        s = sources[src]
        author = (s.get('author') or '').strip() or 'British Library (recordist not stated on Commons)'
        title = s['title'].replace('|', '/')
        L.append('| %s | %s | %s | [%s](%s) | [%s](%s) |' % (', '.join(sorted({r['species'] for r in rs})), ', '.join(r['id'] for r in rs), author.replace('|', '/'), title, s['page'], s['licence'], s.get('licenceUrl') or s['page']))
    L.append('\n## Zebra: synthesised\n')
    L.append('`zebra_bark_1` to `zebra_bark_3` are not recordings. No plains zebra call under an open licence that could be confirmed as a zebra was available: the one '
             'Wikimedia Commons file (Gr\u00e9vy\'s zebra "Sound Effects", CC BY-SA 4.0) is described by its author as a combination of hippo and donkey sounds, and the '
             'one iNaturalist recording (CC0, observation 293825875) is noise with only faint low pulses. The game therefore uses three short barks generated by '
             '`synth_zebra()` in `tools/audio/cook_audio.py` (a two-part harmonic "kwa-ha" with moving resonances and breath noise). They are original to this project and are '
             'released under CC0. They are a stylised imitation of a plains zebra\'s bark and should be replaced by a real recording when a suitably licensed one is found.\n')
    L.append('## Evaluated and rejected\n')
    for k, v in REJECTED.items():
        L.append('* `%s`: %s' % (k, v))
    spare = [k for k in sources if k not in used and k not in REJECTED]
    if spare:
        L.append('
## Downloaded but not used
')
        for k in spare:
            s = sources[k]
            L.append('* `%s` (%s, %s, %s): kept in `assets_src/audio/` with the others, but no clip is cut from it: another file of the same species gave the cleaner calls.' % (k, s['species'], (s.get('author') or '').strip() or 'British Library', s['licence']))
    L.append('\n## Not covered\n')
    L.append('The hind, the calf and the mountain hare have no clips: no suitable open recording of their calls was found, and the hare is almost silent in the wild. '
             'They make no call sound. Footsteps, the shutter, wind, rain and water are synthesised in code (`src/audio/audio.cpp`).\n')
    L.append('## Clips\n')
    L.append('| Clip | Species | Kind | Seconds | Cut from |\n|---|---|---|---|---|')
    for r in rows:
        L.append('| %s | %s | %s | %.2f | %s %s |' % (r['id'], r['species'], r['kind'], r['seconds'], r['source'], ('(' + r['segment'] + ')') if r['segment'] else ''))
    io.open(os.path.join(a.out, 'CREDITS.md'), 'w', encoding='utf-8', newline='\n').write('\n'.join(L) + '\n')
    print('COOK AUDIO OK: %d clips, %.1f s, %.2f MB' % (len(rows), sum(r['seconds'] for r in rows), sum(os.path.getsize(os.path.join(a.out, r['file'])) for r in rows) / 1e6))


if __name__ == '__main__':
    main()
