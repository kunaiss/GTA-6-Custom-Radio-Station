# The radio host

`python3 bridge.py --host` puts a host on Custom while Spotify plays. When a song is ending the music goes down, he says one
line over the change and the next song comes up. From time to time he also puts the game's own news on. He is off
unless you ask for him, and only exists on Linux, because his voice is mixed in by the bridge.

There are three ways to use him, from the simplest to the one that takes the most work:

1. [Just run it](#just-run-it): the station that comes ready, with 160 recorded lines. No AI, no account, nothing to record.
2. [Jokes about your own songs](#jokes-about-your-own-songs): an AI of your choice writes them and your computer records them.
3. [Your own station](#your-own-station): another name, host, voice and lines.

## Just run it

You need NumPy and ffmpeg, besides what the bridge already asks for:

| | |
| --- | --- |
| Fedora | `sudo dnf install python3-numpy ffmpeg-free` |
| Arch | `sudo pacman -S python-numpy ffmpeg` |
| Debian, Ubuntu | `sudo apt install python3-numpy ffmpeg` |

Then open the bridge with `python3 bridge.py --host`, in the `linux-bridge` folder.

The host that comes ready is the Fennec, a tiny desert fox who runs MathGus Radio from a swamp. His 100 general jokes never
mention a song or a station, so they fit yours whatever it is called, and neither do the 40 he says after the news. He also
has 20 station IDs that say "MathGus Radio". Those only play if that is the name on your radio wheel, so he never announces
a station you don't have.

For the whole station, with its name and logo on the wheel, close the game and run:

```bash
python3 host/host.py station on       # MathGus Radio on the radio wheel
python3 host/host.py station off      # your own name and logo again
```

## Settings

`python3 host/host.py setup` creates `~/.config/custom-radio-host/config.toml`, with a comment on each field. Without that
file he uses these values:

| Field | What it does |
| --- | --- |
| `[host] pack` | the station: its name, voice and lines (`mathgus`) |
| `[host] talk_every` | he speaks every N song changes (1) |
| `[host] general_every` | one in every N lines is a general one (4) |
| `[host] station_id_minutes` | minutes between station IDs (30) |
| `[host] news_minutes` | minutes of music between searches for the game's news (10). Not every search finds one, see [The news](#the-news). 0 turns them off |
| `[jokes] when` | `after` records new jokes when the game closes, `live` during the game, `off` never |
| `[jokes] per_day` | most requests made to the AI in one day (60) |
| `[ai] provider` | who writes the jokes about your songs (`none`) |

Close the bridge and open it again after a change.

## Jokes about your own songs

While you play, every song that goes past 12 seconds without jokes of its own is written down in a file on your computer.
It gets two lines: one to introduce it and one for after it. With `provider = "none"`, that list just waits there. With an AI
chosen, the rest is automatic:

1. The game closes. Leave the bridge open.
2. The AI gets the title and the artist of each new song, the description of the host and some lines he already says. It
   answers with one line, and is asked twice for each song.
3. Your computer records that line with the host's voice, without internet, and transcribes it back. If the words don't
   match, it tries again, and after three texts it gives up on that song.
4. The next time that song plays, he has something to say about it. Ctrl+C in the terminal stops everything, and the songs
   that are left wait for the next time.

To turn it on:

```bash
python3 host/host.py setup            # then choose the provider in config.toml, and run it once more
python3 host/host.py voice            # downloads the voice, 3.6 GB
python3 host/host.py write --text-only "Africa" "TOTO"      # shows one joke, to see if it works
```

| `provider` | What it uses | Tested |
| --- | --- | --- |
| `none` | nothing: only the recorded lines | yes |
| `anthropic` | an API key from the [Claude Console](https://platform.claude.com/) | not with a real key |
| `openai` | an API key from the [OpenAI platform](https://platform.openai.com/) | not with a real key |
| `claude-cli` | [Claude Code](https://code.claude.com/docs), signed in with your plan | yes |
| `codex-cli` | [Codex](https://developers.openai.com/codex), with the login it already has | yes |

- **Cost.** With an API key, about 1 to 2 US cents per joke in December 2026, two jokes per song, with the models used by default.
  The two `-cli` ones count towards the limits of your plan: read its terms first.
- **What is sent.** Only what step 2 says, and nothing at all with `none`. The key stays in `config.toml`, readable only by you.
- **Recording is heavy.** About 25 seconds per line, on 8 processor threads. That is why it waits for the game to close. With
  `live` my frame rate went from 45 to 32 while it recorded.

## Your own station

A station is a folder, called a pack. Yours lives in `~/.local/share/custom-radio-host/packs`, so an update of the mod never
touches it.

```bash
python3 host/host.py new-pack my-radio      # copies the template and says where it is
```

In that folder:

| File | What goes in it |
| --- | --- |
| `pack.toml` | `name` is what the radio wheel shows. `spoken` is the same name the way it sounds. `logo` is a 256 x 256 PNG |
| `persona.md` | who the host is. The AI reads it to write in the same tone, so it only matters if you use one |
| `lines.json` | `station_ids`, which say the name, `general`, for between any two songs, and `news`, for right after a bulletin |
| `voice.wav` | the sample that the voice imitates: 24 kHz, mono, 16 bits, 10 to 30 seconds of clean speech |

Then:

```bash
python3 host/host.py pack my-radio
python3 host/host.py voice            # only once
python3 host/host.py record           # about 20 seconds per line
python3 host/host.py hear             # plays one of them
python3 host/host.py station on       # with the game closed
```

What works with this voice:

- English only, 8 to 40 words, short sentences, the punchline last. Start with about 5 station IDs, 20 general lines and 5 for
  after the news: the fewer there are, the sooner they repeat.
- Write `{station}` where the name goes. If you change the name later, `record` only records those lines again.
- Write names the way they sound: "Math Gus Radio", not "MathGus". No digits, no abbreviations, no words in capitals.
- Up to two of these per line: `[chuckle]`, `[sigh]`, `[sarcastic]`, `[whispering]`.
- A name in another language goes between braces, spelled for an American reader: `{Kah dah Ah see den chee}`. The check skips
  what is inside.
- `record` marks with `OUT` the lines that came out with some word wrong. Rewrite that word and run it again.

A new pack starts with the Fennec's voice. Use your own instead, one you have permission to use, or a synthetic one. Never
the voice of somebody who did not agree. A new sample makes every recording obsolete, so run `record` again.

## How it works

```
Spotify --> bridge.py --> talk.py lays the voice over the music --> sound.bin --> Custom, in the game
               |
               +--> what is playing: talk.py picks the line, and writes down the songs that have none
                                                                          |
                         the next time that song plays <-- writer.py, after the game closes
```

| File | Role |
| --- | --- |
| `talk.py` | decides when he speaks and what he says, mixes the voice, and asks for the news |
| `lines.py`, `speech.py` | the lines of a pack, how they are recorded and how each recording is checked |
| `writer.py`, `ai.py` | ask for the joke about a new song and check it before recording |
| `host.py` | the commands above |
| `settings.py` | `config.toml`, and where things live |

Once most of your songs have an introduction, he takes turns: he comments on a song as it ends and, at the next change, introduces
the one that starts. He also introduces the song that is on when you come back to the car after a minute or more. A line that was
cut in its first half, because the radio went off, can come back later.

He never speaks outside the game and only holds Spotify while a bulletin plays. Skipping songs does not make him talk, the same line
does not come back for 6 hours, and he stays quiet while Spotify's own DJ is on. He tells the mod when he is speaking, so
that it doesn't touch the hidden song under Custom in the middle of a sentence.

With "Crossfade songs" on in Spotify he comes in with the next song instead. I only tried that for a few songs, and liked it
better off.

The tests that need neither the game nor Spotify are in `tests/linux_host_test.py`.

### The news

The game mixes news bulletins into what its stations play between songs. Custom is set to songs only, so it never got one.
Now, when it is time, the song fades out a few seconds before its end and the bridge asks the mod. The mod lifts songs-only
and runs quickly and unheard through Custom's schedule until a bulletin comes up. It plays with its own sound while Spotify
is held, then the host says something about it and the next song starts.

- The mod gives up after 1.5 seconds. With 1.9.1 the 7 searches of my tests found a bulletin, in 0.3 to 0.4 seconds each;
  with 1.9.0 it was 19 in 164. A search that finds none costs 4 to 5 seconds of silence between two songs.
- With `long_show=1` the hidden song is the long show, and the search passes over it: it is an item of 83 minutes,
  not a bulletin.
- A bulletin is an item of 40 to 120 seconds that is neither a song of the catalogue nor in `src/known_items.inc`, the adverts
  and talk of that length that I noted down. An advert missing from that list could be taken for news.

## Credits

Voice: [Chatterbox Turbo](https://huggingface.co/ResembleAI/chatterbox-turbo-ONNX), by Resemble AI (MIT). The Fennec's
sample is synthetic speech, made with a [Piper](https://github.com/rhasspy/piper) voice trained on public domain recordings.
The recordings are checked with [Whisper base.en](https://huggingface.co/onnx-community/whisper-base.en) (Apache 2.0).
