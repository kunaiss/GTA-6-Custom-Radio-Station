"""The host's lines: what he can say, and the recordings of it.

A pack (packs/NAME, or ~/.local/share/custom-radio-host/packs/NAME) brings the station's name, logo, voice and general
lines. The player's own song lines live apart, in ~/.local/share/custom-radio-host/player/NAME, in the same format:

  lines.json   "station_ids" (say the station's name), "general", "news" (after a bulletin of the game), "artists"
               (any song of that artist) and "songs" (key "title|artist"); the last two hold a line for "before"
               and/or "after" the song
  audio/       one recording per line, named after the text and the voice
  heard.jsonl  songs that played without a line of their own (written by talk.py, read by writer.py)

Every recording is transcribed back. If the words do not match, another seed is tried; if none works the line stays
out. What goes between {braces} is skipped by that check: names spelled the way they sound.
"""
import fcntl
import hashlib
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time
import tomllib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import settings

LISTS, PAIRS = ('station_ids', 'general', 'news'), ('artists', 'songs')
TAGS = ('[chuckle]', '[sigh]', '[sarcastic]', '[whispering]')
TAG = re.compile(r'\[[a-z ]+\]')
MAX_ERROR = 0.13
SAME = {str(i): n for i, n in enumerate('zero one two three four five six seven eight nine ten eleven twelve'.split())}
SAME |= {'mr': 'mister', 'mrs': 'missus', 'ms': 'miss', 'dr': 'doctor', 'ok': 'okay', 'till': 'til', 'alright': 'all right'}


class Pack:
    def __init__(self, name):
        if not re.fullmatch(r'[A-Za-z0-9_-]+', name):
            raise settings.ConfigError(f'"{name}" is not a valid pack name')
        for folder in (settings.DATA / 'packs' / name, settings.ROOT / 'packs' / name):
            if (folder / 'pack.toml').exists():
                break
        else:
            raise settings.ConfigError(f'there is no pack called "{name}"')
        self.name, self.folder = name, folder
        self.info = tomllib.loads((folder / 'pack.toml').read_text())
        self.voice = self.info['voice']
        self.station = self.info.get('spoken') or self.info['name']
        self.reference = folder / self.voice['reference']
        self.voice_id = hashlib.sha256(self.reference.read_bytes()).hexdigest() if self.reference.exists() else ''
        self.mine = settings.DATA / 'player' / name
        (self.mine / 'audio').mkdir(parents=True, exist_ok=True)
        self.persona = self.named((folder / 'persona.md').read_text()) if (folder / 'persona.md').exists() else ''

    def named(self, text):
        """{station} in the pack's texts is the station's name, the way it sounds."""
        return text.replace('{station}', self.station)

    def lines(self):
        """The pack's lines and the player's together."""
        every = {k: [] for k in LISTS} | {k: {} for k in PAIRS}
        for f in (self.folder / 'lines.json', self.mine / 'lines.json'):
            if f.exists():
                d = json.loads(f.read_text())
                for k in LISTS:
                    every[k] += [x for x in map(self.named, d.get(k, [])) if x not in every[k]]
                for k in PAIRS:
                    every[k] |= {key: {when: self.named(x) for when, x in m.items()} for key, m in d.get(k, {}).items()}
        return every

    def clip(self, text):
        return hashlib.sha256(f"{self.voice_id}|{self.voice['temperature']}|{text}".encode()).hexdigest()[:16] + '.opus'

    def find(self, text):
        name = self.clip(text)
        return next((p for p in (self.folder / 'audio' / name, self.mine / 'audio' / name) if p.exists()), None)

    def add(self, kind, value, key=None):
        """Add one line to the player's file. Never replaces a line that is already there."""
        with open(self.mine / 'lines.lock', 'w') as lock:
            fcntl.flock(lock, fcntl.LOCK_EX)
            f = self.mine / 'lines.json'
            d = json.loads(f.read_text()) if f.exists() else {}
            if key is None:
                if value in d.setdefault(kind, []):
                    return False
                d[kind].append(value)
            else:
                has = d.setdefault(kind, {}).setdefault(key, {})
                if not any(w in value and w not in has for w in ('after', 'before')):
                    return False
                d[kind][key] = value | has
            write_json(f, d)
        return True

    def missing(self):
        return [t for *_, t in spoken(self.lines()) if not self.find(t)]

    def unheard(self, lines=None):
        """Songs that played without a line of their own, from the oldest to the latest."""
        lines, songs, f = lines or self.lines(), {}, self.mine / 'heard.jsonl'
        for row in f.read_text().splitlines() if f.exists() else ():
            try:
                m = json.loads(row)
                k = song_key(m['title'], m['artist'])
            except (ValueError, KeyError):      # half a row: it is still being written
                continue
            if k not in lines['songs']:
                songs.pop(k, None)
                songs[k] = m
        return songs

    def unintroduced(self, lines=None):
        """Songs with a line for after they play and none for before."""
        return {k: dict(zip(('title', 'artist'), k.split('|', 1))) for k, m in (lines or self.lines())['songs'].items() if not m.get('before')}

    def index(self):
        """What he may say right now: full paths of the recordings that exist."""
        ix = {k: [] for k in LISTS} | {k: {} for k in PAIRS}
        for kind, key, when, text in spoken(self.lines()):
            p = self.find(text)
            if p and key is None:
                ix[kind].append(str(p))
            elif p:
                ix[kind].setdefault(key, {})[when] = str(p)
        write_json(self.mine / 'index.json', ix)
        return ix


def write_json(path, value):
    new = path.with_suffix('.new')
    new.write_text(json.dumps(value, ensure_ascii=False, indent=1) + '\n')
    new.replace(path)


def song_key(title, artist):
    """The song without decorations: "Song (feat. X) - Remastered 2011" and "Song" are the same one."""
    t = re.sub(r'\s*[(\[](feat|ft|with|com|part|ao vivo|live|remaster|explicit)[^)\]]*[)\]]', '', title, flags=re.I)
    t = re.sub(r'\s+-\s+.*(remaster|live|ao vivo|version|versão|edit|mix|mono|stereo).*$', '', t, flags=re.I)
    return f'{t.strip().lower()}|{artist.split(", ")[0].strip().lower()}'


def spoken(lines):
    """(kind, key, when, text) of everything he can say."""
    for kind in LISTS:
        for t in lines[kind]:
            yield kind, None, None, t
    for kind in PAIRS:
        for key, m in lines[kind].items():
            for when in ('after', 'before'):
                if m.get(when):
                    yield kind, key, when, m[when]


def words(t, alike=()):
    t = TAG.sub(' ', t).lower().replace('’', "'")
    for pattern, plain in alike:                    # names the transcriber never spells right, from pack.toml
        t = re.sub(pattern, plain, t)
    t = re.sub(r"[^a-z0-9' ]+", ' ', t).replace("'", '')
    return ' '.join(SAME.get(p, p) for p in t.split()).split()


def error(text, heard, alike=()):
    """Share of words changed, added or lost. What is between {braces} matches anything."""
    a = []
    for i, piece in enumerate(re.split(r'\{[^}]*\}', text)):
        a += (['*'] if i else []) + words(piece, alike)
    b = words(heard, alike)
    single = {*a, *b}

    def join(t):                                    # "bright side" and "brightside" sound the same
        r = []
        for p in t:
            if r and r[-1] + p in single:
                r[-1] += p
            else:
                r.append(p)
        return r
    a, b = join(a), join(b)
    d = list(range(len(b) + 1))
    for p in a:
        any_word, before = p == '*', d[:]
        d[0] = before[0] + (0 if any_word else 1)
        for j, q in enumerate(b, 1):
            d[j] = min(before[j], d[j - 1], before[j - 1]) if any_word else min(before[j] + 1, d[j - 1] + 1, before[j - 1] + (p != q))
    return d[-1] / max(1, len([p for p in a if p != '*']))


def worker(pack_name, job):
    """Inside the sandbox: record each text, check it, save it. One JSON row per text on the output."""
    import numpy as np
    import speech
    pack, job = Pack(pack_name), json.loads(Path(job).read_text())
    v, alike = pack.voice, pack.voice.get('alike', [])
    voice, ears, out = speech.Voice(pack.reference), speech.Ears(), Path(job['out'])
    gap = np.zeros(int(speech.RATE * 0.22), np.float32)
    for text in job['texts']:
        # Very short sentences come out unstable: join them in blocks of up to about 110 letters.
        blocks = []
        for s in re.split(r'(?<=[.!?])\s+(?![^\[]*\])', text.replace('{', '').replace('}', '')):
            if blocks and len(blocks[-1]) + len(s) < 110:
                blocks[-1] += ' ' + s
            else:
                blocks.append(s)
        final = out / pack.clip(text)
        tmp, best = final.with_suffix('.tmp.opus'), None
        for seed in range(1, job['seeds'] + 1):
            parts = []
            for b in blocks:
                parts += [voice.say(b, seed, v['temperature'], v['top_p'], v['repetition']), gap]
            wave = np.concatenate(parts[:-1])
            with tempfile.TemporaryDirectory() as d:
                speech.save(f'{d}/raw.wav', wave)
                heard = ears.transcribe(speech.load(f'{d}/raw.wav', 16000))
                e = error(text, heard, alike)
                if best is None or e < best['error']:
                    best = {'text': text, 'error': round(e, 3), 'seed': seed, 'seconds': round(len(wave) / speech.RATE, 1), 'heard': heard}
                    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', f'{d}/raw.wav', '-af', v['filter'], '-ar', '48000', '-ac', '1',
                                    '-c:a', 'libopus', '-b:a', '64k', str(tmp)], check=True)
            if e <= 0.07:
                break
        best['ok'] = best['error'] <= MAX_ERROR
        tmp.rename(final) if best['ok'] else tmp.unlink()
        print(json.dumps(best, ensure_ascii=False), flush=True)


def economy():
    """Lowest priority and, on processors that have them, only the efficiency cores: recording is never urgent."""
    os.nice(19)
    try:
        os.sched_setscheduler(0, os.SCHED_IDLE, os.sched_param(0))
        low, _, high = Path('/sys/devices/cpu_atom/cpus').read_text().strip().partition('-')
        os.sched_setaffinity(0, range(int(low), int(high or low) + 1))
    except (OSError, ValueError):
        pass


def record(pack, texts, out=None, seeds=6, hold=None, tell=None):
    """Record the texts and return one result per text. While hold() is true the work is frozen: recording takes
    about a quarter of the frame rate away from a running game. No network: bubblewrap shuts it out when installed."""
    if not (settings.MODELS / 'ready').exists():
        raise settings.ConfigError('the voice is not installed yet: run "host.py voice"')
    out = out or pack.mine / 'audio'
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=settings.DATA) as d:
        job, rows = Path(d) / 'job.json', Path(d) / 'rows'
        job.write_text(json.dumps({'texts': texts, 'seeds': seeds, 'out': str(out)}))
        cmd = [settings.python(), '-B', os.path.abspath(__file__), pack.name, str(job)]
        if shutil.which('bwrap'):
            cmd = ['bwrap', '--ro-bind', '/', '/', '--dev', '/dev', '--proc', '/proc', '--tmpfs', '/tmp', '--ro-bind', str(settings.ROOT), str(settings.ROOT),
                   '--bind', str(settings.DATA), str(settings.DATA), '--bind', str(out), str(out), '--unshare-net', '--unshare-pid', '--die-with-parent', *cmd]
        results, frozen = [], False
        with open(rows, 'w') as sink, open(Path(d) / 'errors', 'w+') as errors:
            p = subprocess.Popen(cmd, stdout=sink, stderr=errors, start_new_session=True, preexec_fn=economy)
            try:
                while True:
                    ended = p.poll() is not None
                    done = [json.loads(r) for r in rows.read_text().split('\n')[:-1]]
                    for r in done[len(results):]:
                        if tell:
                            tell(len(results) + 1, len(texts), r)
                        results.append(r)
                    if ended:
                        break
                    busy = bool(hold and hold())
                    if busy != frozen:
                        os.killpg(p.pid, signal.SIGSTOP if busy else signal.SIGCONT)
                        frozen = busy
                    time.sleep(0.5)
            finally:
                if p.poll() is None:
                    os.killpg(p.pid, signal.SIGCONT)
                    os.killpg(p.pid, signal.SIGTERM)
                    p.wait()
            if p.returncode:
                errors.seek(0)
                raise RuntimeError(f'the recording stopped with code {p.returncode}: {errors.read()[-400:].strip()}')
    return results


if __name__ == '__main__':
    worker(*sys.argv[1:3])
