"""The host on the air: what he says, when, how his voice is laid over the music, and when the game's news comes on.

bridge.py --host uses this file. Everything else in this folder only prepares lines before that.
"""
import json
import random
import shutil
import struct
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import lines
import settings

MUSIC_UNDER, DOWN, UP, WAIT = 0.24, 0.8, 1.2, 0.6       # music volume under the voice, and times in seconds
BACK = 0.6                                              # the next song comes up faster when nobody spoke before it
FADE = 3.0                                              # the end of a song fades out before the news
SEARCH = 2.3                                            # how long before the end the mod looks for the news, unheard
ACROSS = 3.8                                            # he starts this long before the end, so that his voice covers the change


def say(*a):
    print(time.strftime('[%H:%M:%S]'), 'host:', *a, flush=True)


class Mixer:
    """Lays the voice over the music: turns the music down, speaks as loud as it was, and brings it back."""

    def __init__(self):
        import numpy
        self.np = numpy
        self.voice, self.pos, self.gain = None, 0, 1.0
        self.faded = False                                    # the music goes down to nothing, or stays there
        self.quick = False                                    # nobody spoke since it did
        self.level, self.measured, self.instant = 0.0, 0, 1.0

    def speak(self, path):
        r = subprocess.run(['ffmpeg', '-v', 'error', '-i', str(path), '-f', 'f32le', '-ac', '1', '-ar', '48000', '-'],
                           capture_output=True, stdin=subprocess.DEVNULL, timeout=5)
        v = self.np.frombuffer(r.stdout[:len(r.stdout) // 4 * 4], '<f4')
        if r.returncode or len(v) < 4800:
            raise ValueError(f'could not read {path}: {r.stderr.decode(errors="replace").strip()}')
        loud = v[self.np.abs(v) > 0.02]
        strength = float(self.np.sqrt((loud ** 2).mean())) if len(loud) else 1.0
        music = self.level ** 0.5 if self.level > 1e-6 else 0.1
        v = v * min(8.0, 1.3 * music / strength, 0.95 / float(self.np.abs(v).max()))
        self.pos, self.voice = -int((0.15 + (WAIT - 0.15) * self.gain) * 48000), v      # no need to wait for silent music
        return len(v) / 48000

    def hush(self):
        self.voice, self.faded = None, False

    def apply(self, b):
        """One piece of Spotify's sound (48 kHz stereo floats), on its way to the game."""
        np, voice = self.np, self.voice
        if voice is None and self.gain >= 1.0 and not self.faded and self.level:
            x = np.frombuffer(b, '<f4')
            self._measure(float(np.dot(x, x)) / len(x), len(x) // 2)
            return b
        x = np.frombuffer(b, '<f4').reshape(-1, 2)
        n = len(x)
        if voice is None:
            self._measure(float((x * x).mean()), n)
        target = MUSIC_UNDER if voice is not None else 0.0 if self.faded else 1.0
        self.quick = voice is None and (self.faded or self.quick and self.gain < 1.0)
        step = 1 / 48000 / ((BACK if self.quick else UP) if target > self.gain else DOWN if voice is not None else FADE)
        ramp = self.gain + np.sign(target - self.gain) * step * np.arange(1, n + 1)
        ramp = np.maximum(ramp, target) if target < self.gain else np.minimum(ramp, target)
        self.gain = float(ramp[-1])
        y = (x * ramp[:, None]).astype('f4')
        if voice is not None:
            start, end = max(self.pos, 0), min(self.pos + n, len(voice))
            if end > start:
                y[start - self.pos:end - self.pos] += voice[start:end, None]
                loud = np.abs(y) > 0.8                        # a loud song plus the voice: rounded off instead of clipped
                y[loud] = np.sign(y[loud]) * (0.8 + 0.2 * np.tanh((np.abs(y[loud]) - 0.8) / 0.2))
            self.pos += n
            if self.pos >= len(voice) and self.voice is voice:
                self.voice = None
        return y.tobytes()

    def _measure(self, power, n):
        """level: loudness of the music, not counting silence or a quiet ending. instant: the loudness right now."""
        self.instant += (power - self.instant) * min(1.0, n / (48000 * 0.3))
        if power > max(1e-6, self.level / 30):
            self.measured = min(self.measured + n, 48000 * 25)
            self.level += (power - self.level) * min(1.0, n / self.measured)

    def silent(self):
        return self.instant < max(1e-6, self.level / 300)


class Ending:
    """Tells a song that ended from one that was skipped. Spotify can put the position back to zero an instant before it
    announces the next song, so the last position alone is not enough: the end of a song is remembered for a moment."""

    def __init__(self):
        self.near, self.left = -1e9, 0.0
        self.seen, self.early = [], 0.0

    def step(self, now, pos, length):
        if length and length - pos < 15:
            self.near = now
            self.left = length - pos

    def changed(self):
        """With crossfade, Spotify goes to the next song before this one ends. How long before is learned from the last two
        changes, and the lower one counts: the other may have been a song skipped near its end. 0 until there are two, and
        below 2.5 s: without crossfade it is 1 s or so."""
        self.seen = (self.seen + [self.left])[-2:]
        self.early = min(self.seen) if len(self.seen) == 2 and min(self.seen) > 2.5 else 0.0

    def ended(self, now):
        return now - self.near < 1.5


class Host:
    """Decides when the host speaks and what he says. He only knows the song that is playing, so the order never matters."""
    BEFORE_END, REST, NO_DJ = 5.0, 6 * 3600, 8      # seconds before the end; seconds before the same line again; songs
    AWAY, GAP = 60, 90                              # off for this long, the radio is being turned on again; seconds between his lines then

    def __init__(self, pack, options):
        self.pack, self.every = pack, options['talk_every']
        self.general_every, self.id_every = options['general_every'], options['station_id_minutes'] * 60
        self.ix, self.seen, self.check, self.noted = {}, 0, 0.0, set()
        self.introductions = False                            # most songs have a line for before they play
        self.introduce = True                                 # the next change is for introducing a song, not for commenting on the last one
        pack.index()
        self.reload()
        if not any(self.ix.values()):
            raise settings.ConfigError(f'the pack "{pack.name}" has no recorded lines')
        try:
            self.said = json.loads((pack.mine / 'said.json').read_text())
        except (OSError, ValueError):
            self.said = {}
        self.mixer = Mixer()
        self.named = None                                     # whether the radio wheel shows the name that the station IDs say
        self.changes, self.due_id = self.every - 1, True      # speaks at the first change; the first station ID comes when the radio goes on
        self.in_a_row, self.since_id = 0, 0.0                 # song lines since the last general one; seconds since the station ID
        self.track = None
        self.now = {}
        self.heard = self.last = 0.0
        self.voiced = -1e9
        self.ending = Ending()
        self.spoke = self.logged = self.opening = False
        self.introducing = False                              # this song starts with its introduction, over the music
        self.off_at, self.tuned, self.talked, self.undo = -1e9, None, -1e9, None
        self.late, self.dj, self.news = None, 0, False
        self.news_next = self.searching = False               # the game's news is asked for when this song ends; it is being looked for
        self.news_every, self.station = options['news_minutes'] * 60, ''
        self.writer = None

    def reload(self):
        """Lines for new songs get ready while the bridge is open (writer.py): read the index again when it changes."""
        f = self.pack.mine / 'index.json'
        seen = f.stat().st_mtime_ns
        if seen != self.seen:
            ix = json.loads(f.read_text())
            if self.seen:
                say(f"{len(ix['songs'])} songs with a line of their own")
            self.ix, self.seen = ix, seen
            every = [a for k in lines.PAIRS for a in ix[k].values()]
            self.introductions = sum('before' in a for a in every) * 2 > len(every)

    def look_at_the_wheel(self, folder):
        """The station IDs say a name: they are only for a radio that has it. Called every time the game opens."""
        self.station = settings.wheel_name(folder) or 'Custom'
        before, self.named = self.named, self.station == self.pack.info['name']
        if before != self.named and not self.named and self.ix['station_ids']:
            say(f'your station is not called "{self.pack.info["name"]}", so the station IDs stay out')

    def _rested(self, clip):
        return time.time() - self.said.get(clip, 0) > self.REST

    def _own(self, m, when):
        """The line of the song or, if there is none or it was said lately, the one of the artist."""
        k = m.get('key', '|')
        for kind, key in (('songs', k), ('artists', k.split('|')[1])):
            a = self.ix[kind].get(key, {}).get(when)
            if a and self._rested(a):
                return a

    def _any(self, kind='general'):
        """One of those not heard for the longest time."""
        every = sorted(self.ix.get(kind, []), key=lambda a: (self.said.get(a, 0), random.random()))
        return random.choice(every[:max(1, len(every) // 3)]) if every else None

    def _choose(self, own, why):
        """The song's line, except when it is the turn of a general one. Returns the clip and the reason."""
        if not own or self.general_every and self.in_a_row >= self.general_every - 1:
            g = self._any()
            if g:
                self.in_a_row = 0
                return g, 'general line'
        self.in_a_row += 1
        return own, why

    def _say(self, clip, why):
        if not clip:
            return False
        try:
            s = self.mixer.speak(clip)
        except (OSError, ValueError, subprocess.TimeoutExpired) as e:
            say(e)
            return False
        say(f'{why}, {s:.1f} s ({Path(clip).stem[:8]})')
        self.undo = clip, self.said.get(clip), self.changes, self.introduce, self.due_id, self.since_id
        self.talked = self.last
        self.said[clip] = time.time()
        lines.write_json(self.pack.mine / 'said.json', self.said)
        return True

    def speaking(self, now):
        """For the mod: the game hears the voice a moment after it is mixed."""
        if self.mixer.voice is not None:
            self.voiced = now
        return now - self.voiced < 1.5

    def hush(self):
        if self.mixer.voice is not None:
            unheard = self.undo and self.mixer.pos < 0.6 * len(self.mixer.voice)
            say('quiet, the radio stopped' + ('; that line can come back' if unheard else ''))
            if unheard:
                clip, at, self.changes, self.introduce, self.due_id, self.since_id = self.undo
                self.said[clip], self.spoke, self.talked = at or 0, False, -1e9
                lines.write_json(self.pack.mine / 'said.json', self.said)
        self.mixer.hush()
        self.undo = None
        if self.last:
            self.off_at = self.last
        self.last = 0.0

    def close(self):
        if self.writer:
            self.writer.terminate()

    def _id_due(self):
        return bool(self.named and self.id_every and self.since_id > self.id_every and (self.changes or self.every == 1))

    def _introduces(self):
        return self.introductions and self.introduce

    def left(self, pos, length):
        """Seconds until the next song comes in."""
        return length - pos - self.ending.early

    def _fade(self, now, pos, length, repeating):
        """His voice covers the change of song. When it can't (the news, or a line about the next song, which isn't known yet),
        the first song fades out, and the next one only comes up after he has spoken. With crossfade there is no gap to cover:
        he comes in with the next song."""
        left = self.left(pos, length)
        turn = self._id_due() or not self.spoke and self.changes + 1 >= self.every and not self._introduces()
        across = turn and not self.ending.early
        # With no news, he still has time to cover the change: it is looked for before his turn.
        search = FADE + SEARCH + (ACROSS if across else 0)
        ending = length > 40 and not repeating and (self.news_next and left < search
                                                    or left < FADE + 0.4 and turn and not self.ending.early)
        # Once down, down until the change. Spotify announces it 1 s or so before the next song is heard.
        ending = ending or self.mixer.faded and (pos < 1.2 or self.heard > 1 and self.ending.ended(now))
        starting = pos < 2 and (self.news or self.opening and not self.introducing or self._id_due())
        self.mixer.faded = bool(not self.dj and self.mixer.voice is None and (ending or starting or self.searching))

    def step(self, now, track, title, artist, pos, length, repeating=False):
        """Called on every turn while the station plays."""
        if not title:
            return
        if now > self.check:
            self.check = now + 2
            try:
                self.reload()
            except (OSError, ValueError) as e:
                say(e)
        if artist.startswith('DJ ') and length < 20:          # Spotify's own DJ: one host is enough
            if not self.dj:
                say("Spotify's DJ is on, I stay quiet")
                self.mixer.hush()
            self.dj = self.NO_DJ
            return
        if not self.last and now - self.off_at > self.AWAY:
            self.tuned = now
        passed = min(now - self.last, 0.5) if self.last else 0
        self.heard += passed
        self.since_id += passed
        self.last = now
        if track != self.track:
            old, ended = self.now, self.track is not None and self.ending.ended(now)
            if ended:
                self.ending.changed()
            counts, spoke = self.heard > 45 or ended, self.spoke
            self.track, self.spoke, self.logged, self.heard = track, False, False, 0.0
            self.now = {'key': lines.song_key(title, artist)}
            if self.dj:
                self.dj -= 1
                self.changes, old = self.every - 1, None
            self.changes += bool(old and counts and not spoke)
            self.opening = bool(old) and ended and not spoke and self.changes >= self.every
            self.introducing = self.opening and self._introduces()
            if passed:
                self.tuned = None
            # If the song ended early (crossfade, cut), the comment on it still fits at the start of the next.
            self.late = self._own(old, 'after') if self.opening else None
        elif not self.dj and self.mixer.voice is None and not self.searching:
            if self.news:
                if 0.2 < pos < 12:
                    self._say(self._any('news'), 'comments on the news')
                    self.news = self.opening = False
                    self.changes = 0
            elif self.opening and 0.2 < pos < 12:
                a = self._own(self.now, 'before')
                if self._say(*((a, 'introduces the song') if a else self._choose(self.late, 'comments on the last song'))):
                    self.changes, self.introduce = 0, not a
                self.opening = False
            elif self.named and (self.due_id and self.heard > 2.5 and 2 < pos < length - 30
                                 or self._id_due() and 0.2 < pos < 12):
                self._say(self._any('station_ids'), 'station ID')
                self.due_id, self.since_id, self.tuned = False, 0.0, None      # the next ones come at the start of a song that had no line
            elif self.tuned and now - self.tuned > 2.5 and 2 < pos < length - 30:     # in the car again, in the middle of a song
                self.tuned, own = None, self._own(self.now, 'before')
                if own and now - self.talked > self.GAP:
                    self._say(own, 'introduces the song that is on')
            elif not self.spoke and not repeating and length > 40 and self.heard > 1 and 0 < self.left(pos, length) < 20 \
                    and not self.news_next:
                left = self.left(pos, length)
                turn, quiet = self.changes + 1 >= self.every and not self._introduces(), self.mixer.silent()
                own = self._own(self.now, 'after') if turn else None
                if own:
                    if left < self.BEFORE_END or quiet:
                        self.spoke = self._say(*self._choose(own, 'comments on the song'))
                elif (left < ACROSS + WAIT or quiet) and not self.ending.early:
                    if self._id_due():
                        self.spoke = self._say(self._any('station_ids'), 'station ID')
                        self.since_id = 0.0
                    elif turn:
                        self.spoke = self._say(*self._choose(None, ''))
                if self.spoke:
                    self.changes, self.introduce = 0, True
        self._fade(now, pos, length, repeating)
        self.ending.step(now, pos, length)
        if not self.logged and self.heard > 12:
            self.logged = True
            # Songs only: an advert or a podcast episode gets no joke.
            if (self.now['key'] not in self.ix['songs'] and self.now['key'] not in self.noted and artist and length > 60
                    and not any(x in track[0] for x in ('/ad/', 'episode'))):
                self.noted.add(self.now['key'])
                with open(self.pack.mine / 'heard.jsonl', 'a') as f:
                    f.write(json.dumps({'title': title, 'artist': artist}, ensure_ascii=False) + '\n')


class News:
    """From time to time, asks the mod for one of the game's news bulletins.

    The mod looks for it in the station's schedule, which can't be heard meanwhile. So the song fades out a little early
    and the mod looks during its last, silent seconds. With no bulletin the next song comes in on time; with one,
    Spotify goes to the next song and is held until it has played. Both sides talk through control.bin: the wish at 148,
    the answer at 100.
    """
    SEARCHING, ON_AIR, DONE, NONE = 1, 2, 3, 4      # answers from the mod

    def __init__(self, control, host, next_song, rewind):
        self.c, self.host, self.every = control, host, host.news_every
        self.next_song, self.rewind = next_song, rewind
        self.heard = max(0.0, self.every - 60)       # the first one early in the session
        self.last, self.track = 0.0, None
        self.state = None
        self.drop()

    def drop(self):
        struct.pack_into('<I', self.c, 148, 0)
        self.silent = self.asked = self.moved = self.held = self.release = 0.0
        self.host.searching = False

    def _over(self, why, aired=False):
        say(why)
        self.heard, self.host.news, self.host.news_next = 0.0, aired, False
        struct.pack_into('<I', self.c, 148, 0)

    def step(self, now, wanted, playing, track, pos, length):
        """Returns True while Spotify must stay held."""
        if not wanted:
            if self.asked or self.silent:
                self.drop()
            return False
        e = struct.unpack_from('<I', self.c, 100)[0]
        if not self.asked:
            self.heard += min(now - self.last, 0.5) if self.last and playing else 0
            self.last = now
            self.host.news_next = bool(self.every and self.heard >= self.every)
            faded = self.host.news_next and self.host.mixer.faded and self.host.mixer.gain <= 0 and self.host.mixer.voice is None
            if not faded:
                self.silent = 0.0
            elif not self.silent:
                self.silent = now
            elif now - self.silent > 0.25 and e == 0:            # the game still has some 0.5 s to play, all but silent by now
                struct.pack_into('<I', self.c, 148, 1)
                self.asked, self.track, self.host.searching = now, track, True
            return False
        if self.release:
            # Until the mod is back at a song the car's radio is silent, the host included.
            if now < self.release or e and now - self.release < 5:
                return bool(self.held)
            self.drop()
            return False
        if self.held:
            if e != self.ON_AIR or now - self.held > 240:
                self._over('end of the news', aired=now - self.held > 5)
                self.release = now + 0.4
            return True
        if e == self.ON_AIR:
            # The silent end of the last song is of no use after the news. Spotify is only held once it is at the next one:
            # a song that comes in after the pause would play by itself, outside the game.
            if track == self.track and (not self.moved or now - self.moved < 2):
                if not self.moved:
                    self.moved = now
                    self.next_song()
                return False
            if not self.moved:
                self.rewind()
            say("the game's news is on the air")
            self.held = now
            return True
        if e in (self.DONE, self.NONE) or now - self.asked > (4 if e else 1.5):
            self._over('no news came up' if e else 'the mod did not answer the news request')
            self.release = now + 0.4
        return False

    def on_air(self):
        return bool(self.held) and not self.release


def start(folder):
    """The host chosen in config.toml, and the program that writes about new songs if an AI was chosen too."""
    if not shutil.which('ffmpeg'):
        raise settings.ConfigError('the host needs ffmpeg')
    cfg = settings.load()
    try:
        host = Host(lines.Pack(cfg['host']['pack']), cfg['host'])
    except ImportError:
        raise settings.ConfigError('the host needs NumPy. Fedora: python3-numpy. Arch: python-numpy. Debian and Ubuntu: python3-numpy.')
    say(f"on, every {host.every} song changes, with {len(host.ix['general'])} general lines and {len(host.ix['songs'])} about songs")
    host.look_at_the_wheel(folder)
    if cfg['ai']['provider'] != 'none' and cfg['jokes']['when'] != 'off':
        host.writer = subprocess.Popen([settings.python(), '-B', str(Path(__file__).with_name('writer.py')), str(folder)], stdin=subprocess.DEVNULL)
    return host
