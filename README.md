# GTA6 Custom Radio

Your own radio station on GTA VI's radio wheel (PC, game version 1.0.2.1, VISE).

GTA6 Custom Radio adds a **Custom** station to the radio wheel. On it you can play your own music
(MP3, FLAC, WAV, OGG, MP4 / M4A / AAC, WMA), **YouTube / YouTube Music** playlists, or **Spotify** (desktop app or web
player) while you drive. Custom has its own name on the wheel. By default it uses the game's own sound engine,
so it sounds like a car radio, and speakers in the world can play it too.

**[Download the latest release](https://github.com/kunaiss/GTA-6-Custom-Radio-Station/releases/latest)**

![The Custom station, named "My Playlist", on the radio wheel](docs/screenshot.png)

## Credits

This mod is a PC/VISE port of **GTA6-FM** by **mastersword64**, originally a PS5 mod:
https://github.com/mastersword64/GTA6-FM

It's built on his work: the idea, the radio-wheel approach and the music player design all come
from GTA6-FM. The audio decoders (dr_mp3, dr_flac,
dr_wav by David Reid, stb_vorbis by Sean Barrett) come with his project.
It runs on **VISE** by letilav0: https://github.com/letilav0/VISE

### Contributors

| | Contribution |
| :--- | :--- |
| [mastersword64](https://github.com/mastersword64) | [GTA6-FM](https://github.com/mastersword64/GTA6-FM): the original PS5 mod this is built on |
| [letilav0](https://github.com/letilav0) | [VISE](https://github.com/letilav0/VISE): the script extender and SDK the mod runs on |
| [kunaiss](https://github.com/kunaiss) | GTA6 Custom Radio: the PC/VISE port |
| [gcardoso93](https://github.com/gcardoso93) | Song title and artist on the radio wheel, the fix for a crash after loading a save, and YouTube songs that aren't downloaded yet playing again (HTTP 403), with a faster start and scrubbing |
| [Switchbladd](https://github.com/Switchbladd) | Your own logo, in-game audio, world radios and speakers, Spotify through the game, direct PlayStation controller support, other cars and places playing Custom (`world_genre`), the `music_boost` limiter, WMA files, deleting the song that plays, the Radio clock, adding music while you play, and the volume curve |
| [JaredWogan](https://github.com/JaredWogan) | In-game audio on runners that decode sound on their own threads, such as vodka |
| [Mbappinho](https://github.com/Mbappinho) | The fix for a crash when a media player hands back an empty session |

---

## Requirements

- GTA VI **1.0.2.1** on a PC runner that VISE supports (Larp / CNF-Larp, LARPSLOP, VIctory,
  ReVIctory, Vesper)
- For standalone runners, **VISE** installed: `xinput1_4.dll`, `vise_core.dll` and a `plugins` folder next to your runner `.exe`

## Install

### With the installer (easiest)

1. Download **`Install-GTA6-Custom-Radio.cmd`** from the [releases](https://github.com/kunaiss/GTA-6-Custom-Radio-Station/releases/latest)
   (it's also in the zip).
2. Close the game and double-click the installer, then choose **[1] Install / Update**.
3. Pick your runner folder from the list it finds, paste or drag it in, or press **B** to browse. The root
   folder is fine too (for example `Larp\`): the installer finds `bin\` by itself.

For a standalone runner the installer then:

- installs or updates **VISE** to its latest version, by running VISE's own installer;
- turns on VISE's overlay (`enable_overlay = true` in `vise.ini`), so the song bar shows in the game and in clips;
- installs **GTA6 Custom Radio** from the extracted ZIP, or the latest release if run separately. Your `radio.ini`, YouTube links, music,
  logo and YouTube cache are kept;
- on Larp and Vodka, offers to turn off `vise-mnk.asi` (see [Troubleshooting](#troubleshooting)).

Use a fresh ZIP or the standalone installer to update. **[2] Uninstall** removes the mod and asks before deleting your music
and settings; VISE stays. You can also drag your runner folder onto the installer, or run
`Install-GTA6-Custom-Radio.cmd /install "<runner folder>"` without any questions.

### By hand

Use the installer instead on an integrated script host such as Frontier. See [runner compatibility](#windows-runner-compatibility).

1. Download `GTA6-Custom-Radio.zip` from the [releases](https://github.com/kunaiss/GTA-6-Custom-Radio-Station/releases/latest) and unzip it.
   You also need [VISE](https://github.com/letilav0/VISE/releases/latest) in your runner folder.
2. Copy the `plugins` folder from the zip into the folder that holds your runner `.exe`
   (for Larp that's `Larp\bin\`). It merges with the `plugins` folder that's already there.
   You should end up with:

   ```
   <runner folder>\plugins\gta6-custom-radio.asi
   <runner folder>\plugins\gta6-custom-radio\radio.ini
   <runner folder>\plugins\gta6-custom-radio\custom-index.lsix
   <runner folder>\plugins\gta6-custom-radio\dj-index.lsix
   <runner folder>\plugins\gta6-custom-radio\music\
   ```

3. Put your music in `plugins\gta6-custom-radio\music\`. Sub-folders are fine.
4. Start the game, get in a car, open the radio wheel and pick the new station.

**Updating:** replace `gta6-custom-radio.asi` and copy `custom-index.lsix` and `dj-index.lsix` into
`plugins\gta6-custom-radio\`. Copy the `fonts` folder. Keep any personal theme files in place.
Keep your own `radio.ini`;
settings added in newer versions are appended to your `radio.ini` automatically. The native pause menu needs no separate helper.

**Coming from the earlier test version (`gta6-fm.asi`):** delete `plugins\gta6-fm.asi`. The first
time the game starts, your `plugins\gta6-fm` folder (settings and music) is moved to
`plugins\gta6-custom-radio` automatically. The mod stays off while the old `gta6-fm.asi` is still there.

**Uninstalling:** delete `plugins\gta6-custom-radio.asi` and the `plugins\gta6-custom-radio` folder.
The mod doesn't change any game files or saves; everything happens in memory while the game runs.

### ViceMods 6

If you got the mod through **ViceMods 6**, ViceMods installs it inside its own copy of VISE, in your GTA VI
folder (the one with the game's `.rpf` files), not in your runner folder. The mod's folder is:

```
<GTA VI folder>\vicemods\plugins\vicemods\vise-menu\vise\plugins\gta6-custom-radio\
```

- **Music:** put your songs in the `music` folder there:
  `<GTA VI folder>\vicemods\plugins\vicemods\vise-menu\vise\plugins\gta6-custom-radio\music\`
- **YouTube / YouTube Music playlists:** put your links in `youtube.txt` there:
  `<GTA VI folder>\vicemods\plugins\vicemods\vise-menu\vise\plugins\gta6-custom-radio\youtube.txt`
- **Plex:** your server and token go in `plex.txt` there:
  `<GTA VI folder>\vicemods\plugins\vicemods\vise-menu\vise\plugins\gta6-custom-radio\plex.txt`
- **Settings and your own logo:** `radio.ini` and `logo.png` go in the same folder, and `radio.log` is there too.

For example, with the game in `D:\Games\GTA 6`, the music folder is
`D:\Games\GTA 6\vicemods\plugins\vicemods\vise-menu\vise\plugins\gta6-custom-radio\music\`.
Music and YouTube links can also be added while the game runs (see below). Everywhere this README says `plugins\gta6-custom-radio\`,
ViceMods users use this folder instead.

---

## How to use

- **Pick Custom on the radio wheel** in any car to hear your music. Pick another station to switch back.
- Custom **pauses** with the game. To also pause when switching apps, enable **Pause when unfocused**.
- **Getting out of the car:** the music stays on while the car's radio does, like the game's radio
  (the game turns the radio off when you get out normally; double-tap the exit button to leave the
  engine and radio running).
- **Speakers in the world** tuned to Custom play your music too; see [Through the game's own sound](#through-the-games-own-sound).
- **Your own logo** on the wheel: drop a `logo.png` in the mod's folder; see [Your own logo](#your-own-logo).
- **PlayStation button names** on screen: see [PlayStation button names](#playstation-button-names).
- **How often other cars play Custom:** change `world_share` in `radio.ini`; see [How often other cars play Custom](#how-often-other-cars-play-custom).
- **Songs play at the same loudness:** quiet and loud songs are evened out; see [Song loudness](#song-loudness-replaygain).
- **Turning the car radio off** silences Custom too, and its buttons stop working until the radio is on again.
- After you **load a save**, the game usually puts your car back on Custom by itself. If it doesn't,
  pick Custom on the wheel again.

### In-game radio settings

Open Pause → Custom Radio Settings, directly below Settings (or the [compatibility panel](#windows-runner-compatibility) if the runner owns this screen). Use the game's on-screen
prompts to navigate. Restore default resets one option immediately. Restore all resets only the current tab.
If a changed setting conflicts with an external edit, the entire reset is cancelled.
The keyboard and controller bindings in Controls are for playback, not for opening the menu.

- Sources → Library has Local Files and YouTube Links. Local Files lists playable tracks, lets you open
  the music folder, and confirms moves into the recoverable removed-music folder. A YouTube link
  shows Checking, Ready, Failed, or
  No free slot. Select a failed link to retry it. Removing a link keeps its cached audio. Share and watch
  URLs for the same video count once; playlists stay separate. Direct edits to youtube.txt still work.
- The Advanced tab groups less-used options by category. The YouTube cache offers presets and exact entry.
- Switches, inline sliders and selected options save automatically. Use Save for text, custom numbers and
  recorded shortcuts. Opening Settings does not rewrite your profile.
- Type or paste a station name. Backspace deletes, Enter saves, Esc cancels. To rebind a control, select Change key or
  Change button, press the new shortcut, then Save. Controls groups wheel actions and keyboard
  shortcuts separately. Only the seek keys need the radio wheel or speaker screen. Other controller bindings are
  in Advanced. Button prompt style is in Appearance. Wheel and shortcut volumes save automatically.

Game audio is the default. Fallback audio controls (including legacy activation overrides, muting, range
and simulated spatial sound) remain available only in `radio.ini`. The menu does not change your existing
values when it opens. The game handles opening and closing the native settings screen.

Highlight a setting to read its description. See the [settings reference](SETTINGS.md) for
all settings, including `radio.ini`-only options.

See [the full menu guide](docs/pause-row.md) for editing, reset and source controls.
The HUD uses the included Barlow fonts and built-in keyboard, PlayStation and Xbox button
shapes. No game fonts or button images are distributed. To use your own optional theme,
put body.ttf and heading.ttf under plugins/gta6-custom-radio/radio-menu-theme/ and individual
PNG files under its prompts/ folder. See [the prompt names](src/menu_prompts.hpp). Existing
personal files are preserved; missing artwork falls back to the built-in shapes.
Fonts are loaded only for the game, not installed in Windows.

### Windows runner compatibility

- An integrated script host (Frontier) already includes a radio. Turn **Custom Radio**
  off in the launcher before installing the external build. The installer uses
  `bin/script-host/plugins` and keeps the existing `bin/script-host/gta6-custom-radio`
  profile. If either host folder is missing, repair Frontier first. Select the
  runner folder, not `script-host`. Setup stops on incomplete layouts rather
  than installing a second host. Do not enable both radios. To switch back,
  uninstall the external plugin first. Linked music folders allow listening,
  but the in-game removal action intentionally refuses linked paths.
- If another provider owns the game's settings screen, use the **Custom Radio Settings**
  button at the lower left while paused. This Windows compatibility panel uses
  the same settings model, but not the game's widgets. See [menu controls](docs/pause-row.md).
- On Nerr, review the existing XInput loader before agreeing to a replacement.
  The installer stops rather than silently replacing it. On Vodka, avoid two
  keyboard mappers. The wheel also reads `bindings.ini`, configured runner
  paths and Native TrueKeys' vehicle radio layer. Remaps refresh within a second.
- The supported game revision is 1.0.2.1. Runner combinations still need in-game checks.

### Controls (defaults)

Upgrades keep your existing bindings, including any older F8 or RB shortcuts. New installations
leave the keyboard toggle and anytime controller shortcuts unassigned.

| Action | Controller | Keyboard |
| :--- | :--- | :--- |
| Next song | D-pad Up (Custom wheel) | End |
| Previous song (restarts the song if more than 3 s in) | D-pad Down (Custom wheel) | Home |
| Pause / play | (not set) | Pause |
| Seek forward / back on the Custom radio wheel | RT / LT | O / U |
| Volume up / down, with the radio wheel open | Y / B | |
| Next music source (Local Music / Spotify / Plex / YouTube links), with the radio wheel open on Custom | X | Page Down (Page Up = previous) |
| Custom volume up / down | (not set) | `=` / `-` |
| Custom on / off without the wheel | (not set) | (not set) |

The song and pause buttons only work while Custom is playing (in your car or from a speaker
near you), so they don't get in the way of the game's own controls.

**PlayStation controllers** (DualSense, DualSense Edge, DualShock 4) work directly, without DSX or
DS4Windows. Their buttons: RB = R1, LB = L1, A = Cross, B = Circle, X = Square, Y = Triangle,
RT / LT = R2 / L2, View = Create, Menu = Options. The controls box and the scrub hints show the names of
the controller you use (`button_names` in `radio.ini`).

**Seeking:** with the Custom radio wheel or speaker screen open, press **R2 / RT** to fast-forward or **L2 / LT**
to rewind. A light press moves one second; a full press uses **Controls > Controller - Radio wheel >
Seek step** (default five seconds). Hold to repeat. Release the accelerator or brake first.
On the same wheel, hold U to rewind or O to seek forward in one-second steps.

With the car radio wheel open on Custom, tap D-pad Up for the next song or Down for the
previous one. Set these under Controls > Controller - Radio wheel without including the wheel opener.
Advanced > Controller - Anytime holds the optional song, volume and source shortcuts
that work with the wheel closed. Keyboard End and Home still skip songs on Custom.

On a supported speaker screen, Custom also accepts the wheel's next/previous song, volume and next-source buttons. Seeking works there too, except on live streams. The legend shows assigned shortcuts, including previous source when multiple sources are available.

**Volume on the radio wheel:** while the radio wheel is open, **Y** turns the volume up and **B**
turns it down, 5 at a time (hold to keep going). It works on every station:

- On **Custom** it changes Custom's volume.
- On any **game station** it changes the volume of the game's radio stations, separately from the
  game's own Media volume setting (TV and other sounds aren't affected).

Volume uses Y / B because **A** on the radio wheel is the game's own "Turn Off" button. Both levels save automatically.
The optional anytime volume shortcuts always adjust Custom, even when the wheel is closed.

The last source is remembered by identity, even when the list changes. A library that finishes
loading later won't replace a newer manual choice. Restoring a source does not launch Spotify.

**Music sources:** Custom can play from several sources: **Local Music** (your files), **Spotify**, **Plex**,
and one source for each YouTube link. With the radio wheel open on Custom, press **X** to go to the
next one; the source's name shows on screen for a moment. Custom remembers the source you used last,
so picking Custom on the wheel (or starting the game) goes straight back to it.

### On the radio wheel

- **Song title and artist:** shown under the station name while Custom plays, and they change as soon as
  the song changes.
- **Progress bar:** an orange bar under the song info, with your place in the song on the left and the
  song's length on the right, and **LT** / **RT** at its ends as a reminder of the scrub buttons. It moves as the song plays and when you scrub. It only shows while the
  radio wheel is open on Custom.
- **Volume bar:** a vertical bar under the progress bar shows the volume while you change it with Y / B,
  and fades away after a couple of seconds.
- **Controls:** a small box in the bottom-left corner lists the controller buttons while the radio
  wheel is open: on Custom, its own controls; on the game's stations, the volume buttons. It follows
  your `radio.ini`, so a button you change or turn off changes there too (`show_controls=0` hides it).

The progress bar, volume bar and controls box are drawn inside the game through VISE's overlay, so they also show up in
recordings and clips. That needs `enable_overlay = true` in `vise.ini` (VISE leaves it off unless you turn it on). Without it, the mod
draws them in a small see-through window over the game instead; then the game has to run borderless or
windowed, and the bars won't show in recordings.

### Through the game's own sound

With `game_sound=1` (the default) the game plays Custom like its own stations and the mod puts your
music in place of its songs. So Custom sounds like a real car radio: inside the car, muffled from
outside, from the car's direction, fading with distance and through walls, at the game's radio volume.
That works the same for your files, YouTube and Spotify. It needs `custom-index.lsix` next to
`radio.ini` (it comes in the zip). Without it, or with `game_sound=0`, the mod plays Custom itself as
before.

- **Speakers in the world** (portable speakers, stereos, parked cars): tune one to Custom and it plays
  your music. Its menu shows Custom's song, artist and logo, the progress bar and the controls box, and
  song, pause and seek controls work there too (except seeking in live streams). Use the configured source button (Square / X
  by default) while the menu shows Custom, or Page Down / Page Up. A speaker more than 40 m away
  doesn't keep your music running.
- **Cars and places in the world** can play Custom too: drivers and shops pick their station by genre,
  and with `world_genre=any` (the default) `world_share` percent of them (10) play Custom whatever their
  taste. Or give Custom one genre (`modern_hip_hop`, ...), or `none` for never. See
  [How often other cars play Custom](#how-often-other-cars-play-custom).
- **No DJ, ads or talk:** Custom plays songs only, and the DJ's lines at the end of songs are silenced by
  matching the DJ's recordings (`dj-index.lsix`). Nothing else is: horns, alarms, sirens, dialogue and
  phone calls play as usual. See [Known limitations](#known-limitations) for the shared Back Country recordings.

### Your music

Custom plays the music files in `plugins\gta6-custom-radio\music\` (MP3, FLAC, WAV, OGG, MP4, M4A, AAC, WMA).
MP4 videos work too: Custom plays their sound. MP4, M4A, AAC and WMA are decoded by Windows itself (on
Windows "N" editions that needs Microsoft's free Media Feature Pack).
Sub-folders are scanned too. Songs you add or delete while the game runs are picked up a few seconds
later, no restart needed: new songs join the shuffle among the ones not played yet. That works with an
empty folder too: Local Music shows up as a source once it has songs.
With ViceMods 6, the music folder is somewhere else; see [ViceMods 6](#vicemods-6).

The song that plays can be deleted or moved while it plays; it plays to its end first.

Song names come from the files' own tags (ID3 in MP3, Vorbis comments in FLAC and OGG, INFO or ID3
in WAV, iTunes-style tags in MP4 and M4A, the tags Windows shows in Explorer for WMA) and show as **Artist - Title**. A file without tags shows its file name instead. The song
playing on Custom is shown on the radio wheel under the station name, on the wheel's own title and
artist lines like the game's stations (see `song_lines`), and written to `radio.log`.

### YouTube and YouTube Music

1. Start the game once; the mod creates `plugins\gta6-custom-radio\youtube.txt` (with ViceMods 6, it's in
   another folder; see [ViceMods 6](#vicemods-6)).
2. Put your links in it, one per line: playlists, albums or single videos, from YouTube or YouTube
   Music. You can put a name before a link: `Chill Mix=https://music.youtube.com/playlist?list=...`
3. Save the file. Each link becomes a music source on Custom, also while the game runs: a link you put in
   is added within a second or two, and a link you take out leaves Custom (the next source plays if it
   was playing).

A message above the song bar shows how a link added while you play goes; it's named after the playlist
or video unless you put a name before it. A song that hasn't been downloaded before takes about 10
seconds to start (YouTube makes every download wait a few seconds), so Custom downloads songs ahead: the
one after the song playing, and the first song of a link as soon as it's added.

The first time, the mod downloads the free tools it needs to play YouTube (about 150 MB, once) into
`plugins\gta6-custom-radio\tools`: [yt-dlp](https://github.com/yt-dlp/yt-dlp),
[deno](https://github.com/denoland/deno) and [ffmpeg](https://github.com/yt-dlp/FFmpeg-Builds), all
from their official GitHub releases. `radio.log` shows the progress. yt-dlp updates itself at each
start, because YouTube changes often.

Everything works as with your own files: song title and artist on the wheel, the progress bar,
scrubbing, next / previous and shuffle. A song that hasn't played before takes a few seconds to start;
after it plays it's kept in `plugins\gta6-custom-radio\cache` (up to 2 GB, see `youtube_cache_mb`), so it
starts instantly next time. The mod also saves the next song ahead, and with shuffle on a link starts on a
song that's already saved, so it usually plays at once. Your `music` folder is never touched.

Playing YouTube this way uses yt-dlp, which YouTube's terms of service don't allow. Use it at your own
risk, and only with music you're allowed to listen to.

### Plex

Music from your own [Plex Media Server](https://www.plex.tv/) plays on Custom, with each song's title and
artist on the wheel.

1. Start the game once; the mod creates `plugins\gta6-custom-radio\plex.txt` (with ViceMods 6, it's in
   another folder; see [ViceMods 6](#vicemods-6)).
2. Fill in `server=`, the address of your server with its port (e.g. `http://192.168.1.20:32400`, or
   `http://127.0.0.1:32400` when Plex runs on the same PC), and `token=`, your Plex token. To find your
   token, open Plex in a browser, open a song's **...** menu > **Get Info** > **View XML**: the address of
   the page that opens ends with `X-Plex-Token=` and your token. Keep it to yourself: it lets anyone use
   your server.
3. Under them, list the music sources, one per line: `*` for every music playlist on the server (the
   default), `library` for all the music in your Plex music libraries, or a playlist's name.
4. Restart the game. Each playlist becomes a music source on Custom (`library` is called Plex Library).

Songs come straight from your server as they are, in their own format, so the sound is the same as in
Plex. The mod downloads the song that plays and the next one ahead, and keeps them in
`plugins\gta6-custom-radio\cache\plex` (up to 2 GB, see `cache_mb=` in `plex.txt`). Songs in a format the mod
can't play itself (Opus, ALAC in some files, surround) are converted to MP3 by your server. Song loudness
and ReplayGain tags work as with your own files. `radio.log` lines starting with `plex:` show what happened:
whether the server was reached, each playlist and its number of songs, and each song downloaded.

### Spotify

Pick the **Spotify** source on Custom and the mod controls Spotify for you: play / pause, next /
previous, scrubbing, the song title and artist and the progress bar on the wheel, volume, and the fade
when you get out of the car. It works with the **Spotify desktop app** and the **web player**
(open.spotify.com) in your browser. No login or Premium is needed; Spotify just has to be open. If no
player is open when you pick the source, the mod starts the desktop app.

With the Spotify **desktop app** and `game_sound=1`, Spotify's sound is recorded and played through the
game like your music (car, speakers, direction, muffling, distance), while the app itself is turned almost
silent. Its level is brought to a normal music level automatically (`spotify_boost` adds or takes off dB).
This needs Windows [process loopback support](https://learn.microsoft.com/en-us/windows/win32/api/audioclientactivationparams/ne-audioclientactivationparams-audioclient_activation_type) (documented minimum build 20348).
Use `game_sound=0` for direct playback if desktop capture is unavailable or you use the web player.
The mod steers Spotify through Windows' media controls (the same ones the media keys and the media box
in quick settings use). Loading a saved Spotify source does not by itself open the app or adjust its
volume. Tune Custom or select Spotify to start playback. If the game loads with Custom already tuned,
switch away and back. A pause in the Spotify app is respected.
On leaving the source or closing normally, the mod restores each audio session's previous mixer
volume and mute state. A later manual mixer change takes precedence over restoring that field.

- **Web player:** Windows sets volume per app, so with the web player Y / B and the fade change your
  whole browser's volume, not just the Spotify tab. Windows also only says which browser is playing, not
  which tab, so keep other tabs quiet (or use `spotify_player=app`).
- **Scrubbing** works when the player allows it; if it doesn't, `radio.log` says so.
- **It needs Windows' media controls:** when Spotify plays, the media box with the song should appear in
  quick settings. If it doesn't, see Troubleshooting.

### Your own logo

The plugin includes the CUSTOM artwork. Your personal logo.png takes priority.
The installer and ZIP do not include a loose logo.png, so upgrades keep your picture.

1. Pick a picture: **square** works best (ideally **256x256**). PNG, JPG, BMP, GIF and TIFF all work;
   other sizes are resized automatically, and a non-square picture is stretched. Flat colours and bold
   shapes come out sharpest.
2. Name it **`logo.png`** (for a JPG, rename it to `logo.png` anyway, or set `custom_logo=logo.jpg` in
   `radio.ini`).
3. Put it in the mod's folder, next to `radio.ini`:

   ```
   <runner folder>\plugins\gta6-custom-radio\logo.png
   ```

4. **Restart the game.** The logo is read once when the game starts, so changing it needs a restart too.

To use the included artwork, keep `custom_logo=logo.png`, set `station_icon=-1` and move your personal
`logo.png` out of the mod folder. The former default slot (0) also uses this artwork when no personal
image is present. To use a game icon instead, set `custom_logo=` to empty. Nothing in the
game's files is changed: the logo takes the slot of Thrillbilly Mud Club Radio, a hidden station, so no
other station changes. It's made for GTA VI 1.0.2.1; if it can't be applied, `radio.log` says why
(lines starting with `logo:`) and Custom shows the Thrillbilly logo.

### PlayStation button names

The controls box and the scrub hints can show PlayStation buttons (Cross, Circle, Square, Triangle,
L1 / R1, L2 / R2) instead of Xbox ones (A, B, X, Y, LB / RB, LT / RT).

- **Automatic (default):** a DualSense, DualSense Edge or DualShock 4 that the mod reads directly shows
  PlayStation icons on the wheel; an Xbox-style controller shows Xbox icons.
- **Always PlayStation**, for example when DSX or DS4Windows makes your controller look like an Xbox one:
  1. Open `plugins\gta6-custom-radio\radio.ini` in Notepad.
  2. Find the line `button_names=auto` and change it to **`button_names=playstation`**.
  3. Save the file and restart the game.
- **Always Xbox:** `button_names=xbox`.

**Larp users:** VISE comes with `vise-mnk.asi`, which adds a virtual Xbox controller for mouse and
keyboard. Larp has its own mouse-and-keyboard controls, so rename `plugins\vise-mnk.asi` to
`vise-mnk.asi.off` (see [Troubleshooting](#troubleshooting)). The mod reads your DualSense either way.

The buttons themselves stay the same, only their names change: Cross = A, Circle = B, Square = X,
Triangle = Y, L1 / R1 = LB / RB, L2 / R2 = LT / RT. You can also write the PlayStation names when you
change buttons in `radio.ini`, for example `pad_next_track=L1+CROSS` (see
[Controller](#controller-xbox-and-playstation)).

### Song loudness (ReplayGain)

Songs from different sources are often mastered at very different levels: one can be hard to hear while
the next one blasts. Custom evens this out for your own music and YouTube songs, so every song plays at
about the same loudness. (Spotify does this itself.)

- If a song has a **ReplayGain tag** (for example from foobar2000, MusicBrainz Picard or Mp3tag), Custom
  uses it right away.
- Otherwise Custom **measures the song once**, the way ReplayGain does, on a low-priority thread in the
  background: the song you're playing first, then the rest of your music folder and your downloaded
  YouTube songs. The results are kept in `loudness.txt`, so later sessions don't measure again. A song
  played before it's measured adjusts a moment after it starts.
- A limiter keeps songs that are turned up from distorting.

Settings in `radio.ini` (close the game, change them, start it again):

- `level_songs=1`: on (the default). `0` = songs play at their own loudness.
- `level_target=-12`: how loud songs are brought, in LUFS. Higher is louder (`-10`), lower is quieter
  (`-16`). If Custom sounds quieter than you'd like overall, try `-10`.
- `level_mode=track`: every song on its own. `album` = songs with album ReplayGain tags keep the loud and
  quiet songs of their album as the artist made them.

`radio.log` shows each song's loudness and the change, for example
`level: Song: measured -7.7 LUFS, gain -4.3 dB`.

### How often other cars play Custom

With the in-game sound on (`game_sound=1`, the default), other drivers, shops, bars and parked cars
sometimes pick Custom and play your music. By default that's about **1 in 10** of the stations they pick.
To change it:

1. Close the game.
2. Open `plugins\gta6-custom-radio\radio.ini` in Notepad.
3. Find the line `world_share=10` and change the number to the percent you want, for example:
   - `world_share=5`: rarely (about 1 in 20)
   - `world_share=10`: about 1 in 10 (default)
   - `world_share=25`: about 1 in 4
   - `world_share=50`: about half of them
   - `world_share=100`: every car and place that picks a station
4. Save the file and start the game.

The change applies to cars and places as they pick a station, so ones already playing keep their station
for now. Cars and places that are set to one fixed station never switch to Custom.

- **To turn it off:** change `world_genre=any` to **`world_genre=none`**. Only you ever tune to Custom.
- **To match a genre instead:** set `world_genre` to one of the game's genres, for example
  `world_genre=modern_hip_hop`. Then only drivers and places that like that genre pick Custom, and
  `world_share` isn't used. The genres are listed in `radio.ini` above `world_genre`.

---

## Settings (`plugins\gta6-custom-radio\radio.ini`)

Changes made directly in the INI are read at startup. The logo filename is INI-only. Switching apps leaves the menu and any unsaved text where you left them. Lines starting
with `;` are comments.

### General

| Setting | Default | What it does |
| :--- | :--- | :--- |
| `mode` | `wheel` | `wheel`: Custom is a station on the radio wheel. `hotkey`: no wheel entry, assign `key_toggle` or `pad_toggle` first. `radio_off`: Custom plays whenever the radio wheel is set to OFF. |
| `station_name` | `Custom` | The name shown on the radio wheel. |
| `station_icon` | `-1` | Fallback logo on the wheel. `0` = legacy, `1`-`22` = use the logo of that wheel station (copied, that station keeps its own). The numbers follow the game's internal station order, so try a few. `-1` = the logo of Thrillbilly Mud Club Radio, a hidden station that is not on the wheel, so no other station shows the same logo; see [Your own logo](#your-own-logo). |
| `custom_logo` | `logo.png` | Your own logo for Custom: a picture with this name in `plugins\gta6-custom-radio\`. The default uses the bundled CUSTOM artwork unless a personal file exists. Empty = game icon only. See [Your own logo](#your-own-logo). |
| `volume` | `90` | Saved volume, `0`-`100`. About `90` is as loud as the game's own stations, `100` as loud as a song gets cleanly; each halving of the number is about half as loud. |
| `radio_clock` | `1` | `1` = Custom keeps "playing" while you're away (another station, radio off, out of range), like the game's stations: when you come back, it has moved on by that much time, into later songs if needed. Pausing it yourself, the pause menu and loading screens don't count. Works for Local Music and YouTube, and each source keeps its own clock: switch to another source and back, and the first has moved on too. Not for Spotify / Apple Music: the app plays on its own, and Custom only pauses and resumes it. `0` = it waits where you left it. |
| `shuffle` | `1` | `1` = play Local Music in random order (each song once before any repeats), `0` = folder order. |
| `pause_when_unfocused` | `0` | `1` = pause when you switch away from the game window. |
| `play_outside_car` | `1` | `1` = Custom stays on after you get out of the car and fades with distance. |
| `outside_range` | `35` | How far Custom can still be heard from the car (5-100 metres). |
| `outside_volume` | `0.7` | Volume just outside the car, `0`-`1`. |
| `show_controls` | `1` | `1` = show the controls box in the bottom-left corner while the radio wheel (or a speaker's menu on Custom) is open. |
| `button_names` | `auto` | Button names on screen: `auto` (from the controller you use), `playstation` or `xbox`. |
| `game_sound` | `1` | In wheel mode, `1` = Custom is played by the game's own sound engine (car, speakers, outside); needs `custom-index.lsix`. `0` = the mod plays it itself (the settings for outside the car, world radios and 3D sound below apply then). |
| `level_songs` | `1` | Even out how loud songs are (your music and YouTube): ReplayGain tags, otherwise measured once (see [Song loudness](#song-loudness-replaygain)). `0` = off. |
| `level_target` | `-12` | Loudness songs are brought to, from -20 to -10 LUFS. Higher = louder. |
| `level_mode` | `track` | `track` = every song on its own. `album` = use album ReplayGain tags when a song has them. |
| `music_boost` | `6` | Extra loudness in dB for Custom through the game's sound (`game_sound=1`), since the game plays radio quieter than the mod's own player. A limiter keeps loud songs from distorting. `0` = none. |
| `world_genre` | `any` | With `game_sound=1`: passing cars and world radios (shops, bars, parked cars) play Custom too. `any` = whatever their taste, `world_share` percent of the time. A genre (e.g. `modern_hip_hop`) = only those whose taste suits it; `none` = never. The genres are listed in `radio.ini`. |
| `world_share` | `10` | With `world_genre=any`: percent of the stations the game picks for cars and places that become Custom (0-100). Places and cars set to one fixed station keep it. |
| `mute_game_radio` | `1` | With `game_sound=0`, `1` turns the car's radio volume down while Custom plays. |
| `silence_clone` | `1` | With `game_sound=0`: `1` = Custom has no game songs of its own, so only your music plays. Leave on. (With `game_sound=1` the game plays the songs and your music replaces them.) |
| `play_from_radios`, `radio_range`, `radio_volume` | `1`, `15`, `0.8` | With `game_sound=0`: world radios tuned to Custom play your music from where they stand (range 5-100 metres, level next to them). |
| `spatial_sound`, `car_muffle` | `1`, `0.5` | With `game_sound=0`: sound from outside comes from its direction and is muffled behind you, far away and through the car (`car_muffle` 0-1). |
| `song_lines` | `1` | `1` = show the song title and artist on the radio wheel's own song lines (the smaller text under the station name), like the game's stations. Needs `custom_text=1`. |
| `show_song` | `1` | `1` = also put the song in Custom's name on the wheel, as `wheel_text` says. Needs `custom_text=1`. |
| `wheel_text` | `"{station}"` | Custom's name on the wheel while a song plays. `{station}` = `station_name`, `{title}` and `{artist}` come from the file's tags, `{song}` = `Artist - Title`, `~n~` starts a new line. With `song_lines=0`, try `"{station} \| {song}"` or `"{station}~n~{title}~n~{artist}"`. |
| `song_max_chars` | `40` | Longest title, artist or song on the wheel, 1-128 characters; longer names end in `...`. `0` = no limit. |
| `custom_text` | `1` | `1` = Custom has its own name. `0` = safe mode: Custom shows a hidden station's name instead. Wheel controls and the overlay still work without the custom labels. |

### Radio wheel

| Setting | Default | What it does |
| :--- | :--- | :--- |
| `song_bar` | `1` | `1` = show the progress bar under the song info while the wheel is open. |
| `bar_x`, `bar_y` | `0.4350`, `0.2850` | Where the progress bar starts, as a fraction of the game window (`0.5` = middle). |
| `speaker_bar_x`, `speaker_bar_y` | `0.4350`, `0.2800` | Optional position of the progress bar under a speaker menu, as fractions of the game window. |
| `bar_width`, `bar_height` | `0.1220`, `0.0055` | Size of the progress bar, as a fraction of the game window. |
| `bar_text` | `0.0250` | Height of the times next to the bar, as a fraction of the window height. |
| `bar_color` | `FD8AB4` | Colour of the bar, `RRGGBB` (or `RRGGBBAA`). |
| `wheel_volume` | `1` | `1` = Y / B change the volume while the radio wheel is open. |
| `pad_wheel_next_track`, `pad_wheel_prev_track` | `UP`, `DOWN` | Next / previous song on the radio wheel or speaker screen. |
| `pad_wheel_vol_up`, `pad_wheel_vol_down` | `Y`, `B` | The volume buttons on the wheel. Avoid `A` (the game's "Turn Off"). |
| `volume_step` | `5` | Wheel volume change per press: 1 to 10 percentage points. |
| `game_radio_volume` | `100` | Saved volume of the game's radio stations, `0`-`100`. |
| `vol_bar_height` | `0.085` | Height of the volume bar, as a fraction of the window height. |
| `vol_bar_seconds` | `2` | Seconds on the open wheel after a volume change (0-10), then a half-second fade. |
| `now_playing` | `1` | "Now playing" card with the song and its artist, bottom left above the vehicle's name: `1` = when you skip to the next or previous song, turn the car radio on, switch stations (any station) or switch Custom's music source, `2` = also every new song on Custom, `0` = off. |
| `now_playing_seconds` | `4` | How long the card stays before it fades (0.5-10 s). |
| `now_playing_x`, `now_playing_y` | `0.0165`, `0.695` | The card's left edge and bottom edge, as fractions of the window. |

### Music sources, YouTube and Spotify

| Setting | Default | What it does |
| :--- | :--- | :--- |
| `pad_wheel_source` | `X` (Square) | Next source while the radio wheel or speaker menu shows Custom. |
| `pad_next_source`, `pad_prev_source` | (empty) | Controller combos to switch source at any time, e.g. `LB+RIGHT`. |
| `key_next_source`, `key_prev_source` | `PGDN`, `PGUP` | Keyboard keys to switch source. |
| `youtube_auto_download` | `1` | `1` = download yt-dlp, deno and ffmpeg when needed. `0` = put `yt-dlp.exe`, `deno.exe` and `ffmpeg.exe` in the `tools` folder yourself. |
| `youtube_auto_update` | `1` | `1` = update yt-dlp at each start. |
| `youtube_cache_mb` | `2048` | YouTube cache limit in MiB (`0` = no cache). Values above 16 GiB show a disk space warning. |
| `spotify` | `1` | `1` = add the Spotify source. |
| `spotify_player` | `auto` | `auto` = the desktop app if it's open, else the web player in a browser (a browser playing something without an album, such as a YouTube video, isn't taken for it). `app` or `browser` to use only one (`browser` = whatever the browser plays). |
| `spotify_launch` | `1` | `1` = start the Spotify app when you pick the source and no player is open. |
| `spotify_boost` | `0` | Extra loudness for Spotify through the game, in dB (`3` = louder, `-3` = quieter), on top of its automatic level. |

### Scrubbing

| Setting | Default | What it does |
| :--- | :--- | :--- |
| `scrub_step_seconds` | `5` | Full trigger press: 1 to 20 seconds per step. A light press always moves one second. |
| `key_scrub_fwd`, `key_scrub_back` | `O` / `U` | Hold to seek forward or back on the Custom radio wheel or speaker screen. Leave either binding blank to disable it. |

### Keyboard

Values: `F1`-`F12`, `PGUP`, `PGDN`, `HOME`, `END`, `INSERT`, `DELETE`, `PAUSE`, `NUMPLUS`, `NUMMINUS`,
a letter or digit, `[` `]` `-` `=` `,`, or a hex key code. Leave empty to turn a key off.

| Setting | Default | Action |
| :--- | :--- | :--- |
| `key_next_track` | `END` | Next song |
| `key_prev_track` | `HOME` | Previous song |
| `key_pause` | `PAUSE` | Pause / play |
| `key_vol_up` | `=` | Volume up |
| `key_vol_down` | `-` | Volume down |
| `key_shuffle` | (empty) | Shuffle on / off |
| `key_toggle` | (empty) | Custom on / off (mainly for `hotkey` mode) |

### Controller (Xbox and PlayStation)

Values: buttons joined with `+`: `RB` `LB` `A` `B` `X` `Y` `UP` `DOWN` `LEFT` `RIGHT` `BACK` `START` `LS` `RS`
(for example `LB+A` or `LB+UP`), or the PlayStation names `R1` `L1` `CROSS` `CIRCLE` `SQUARE` `TRIANGLE`
`OPTIONS` `CREATE` (or `SHARE`) `L3` `R3` (for example `L1+CROSS`). Leave empty to turn a button combo off.

| Setting | Default | Action |
| :--- | :--- | :--- |
| `pad_next_track` | (empty) | Next song |
| `pad_prev_track` | (empty) | Previous song |
| `pad_pause` | (empty) | Pause / play |
| `pad_vol_up` | (empty) | Volume up |
| `pad_vol_down` | (empty) | Volume down |
| `pad_shuffle` | (empty) | Shuffle on / off |
| `pad_toggle` | (empty) | Custom on / off (mainly for `hotkey` mode) |

---

## Files the mod writes

- `plugins\gta6-custom-radio\radio.log`: what the mod did this session (also mirrored into VISE's `vise.log`).
  Include it when reporting a problem.
- `plugins\gta6-custom-radio\state.ini`: remembers whether your last station was Custom, and Custom's
  last music source. Safe to delete.
- `plugins\gta6-custom-radio\youtube.txt`: your YouTube links.
- `plugins\gta6-custom-radio\plex.txt`: your Plex server, token and playlists.
- `plugins\gta6-custom-radio\tools\`: yt-dlp, deno and ffmpeg (only if you use YouTube).
- `plugins\gta6-custom-radio\cache\`: YouTube songs kept after they play, and Plex songs in `cache\plex`. Safe to
  delete at any time.
- `plugins\gta6-custom-radio\loudness.txt`: how loud each song measured (song loudness). Safe to delete:
  songs are measured again.

`custom-index.lsix` and `dj-index.lsix` come with the mod (it only reads them): fingerprints of the game's
radio songs and of the DJ's recordings, no audio.

## Known limitations

- If a real Back Country radio near you plays the very same song as Custom at the same time, the two can
  occasionally swap (that radio plays your music, Custom the original song) until the song ends.
- A real Back Country radio right next to Custom loses its DJ lines while Custom plays near you (Custom's
  DJ is Back Country's DJ: the same recordings).
- The first fraction of a second of some Custom songs can be the game's original song, before the mod
  recognizes it.
- The Spotify web player isn't captured. Set `game_sound=0` for direct browser playback.
- At speakers, Custom follows the game's own radio volume (low / medium / high); Custom's volume applies
  on top.
- `custom-index.lsix` and `dj-index.lsix` are made for GTA VI 1.0.2.1 (see `tools/` to make them again).

## Troubleshooting

- **Larp: controller buttons or mouse and keyboard act strangely:** rename `plugins\vise-mnk.asi` to
  `vise-mnk.asi.off` and restart the game. vise-mnk comes bundled with VISE and turns the keyboard into
  a virtual Xbox controller, but Larp already has its own mouse-and-keyboard controls (F10 → Controls),
  so the game gets both at once. Updating VISE may put the file back; rename it again if so.
- **Custom isn't on the wheel:** get out of the car and back in. Check `radio.log` for lines starting with `wheel:`.
- **The game stays on a black screen while loading:** set `custom_text=0` in `radio.ini`.
- **No music:** make sure `music\` has supported files (the first line of `radio.log` says how many were found).
- **A song plays under your music:** with `game_sound=1`, check that the indexes match your game
  version. With `game_sound=0`, check that `silence_clone=1`.
- **The progress bar doesn't show:** check that `vise.ini` has `enable_overlay = true`. If it shows in the
  wrong place, move it with `bar_x` and `bar_y`.
- **YouTube doesn't play:** read the lines starting with `youtube:` in `radio.log`. Downloading the tools
  needs an internet connection the first time; if a song can't be found, yt-dlp may need an update
  (keep `youtube_auto_update=1`).
- **Spotify isn't picked up** (`radio.log` says `0x80070422`, or no media box appears in quick settings when
  Spotify plays): Windows' **Now Playing Session Manager** service (`NPSMSvc`) is disabled, often by a
  "debloat" tool. In an administrator Command Prompt run
  `reg add "HKLM\SYSTEM\CurrentControlSet\Services\NPSMSvc" /v Start /t REG_DWORD /d 3 /f`, and the same for
  the per-user copy named in `radio.log` (`NPSMSvc_` followed by letters and numbers), then restart the PC.
  `3` is Windows' normal setting (Manual).
- **Saves:** with the mod installed, a save made on Custom usually loads back onto Custom; if not, pick it on
  the wheel. Without the mod, the game most likely just picks a normal station for that car. To be safe,
  switch to a normal station before saving.

## Technical notes

- No game files are modified. The mod runs entirely in memory through VISE.
- The mod hooks the game's text, station and radio UI functions. Game-audio mode also replaces
  matching decoded radio audio and tracks nearby radio objects.
- The progress and volume bars are drawn through VISE's in-game overlay. VISE hands that overlay to the
  first plugin by file name that asks for it, which is this one; the mod passes it straight on, so other
  plugins that draw with it (for example `speedometer.asi`) and `.luau` scripts keep working.
  Without the overlay it falls back to its own click-through window on top of the game.
- Spotify is controlled through Windows' media controls. When the game runner doesn't allow those inside the
  game, the mod runs that part in a small helper (`rundll32` with the plugin file) that ends with the game.
- YouTube: yt-dlp finds each song's audio, ffmpeg decodes it, and the mod plays it like your own files.
  The tools are downloaded from their official releases, not shipped with the mod.
- Custom is a copy of a station in the mod's own memory. Game-audio mode keeps the copy's songs
  and replaces their output; the mod's own player can remove the songs instead.
- Built for GTA VI 1.0.2.1 only. If the game functions aren't where the mod expects, it turns those
  parts off and says so in `radio.log`.

---

## Building from source

The plugin is a VISE C++ plugin built with CMake and MSVC (Windows, x64). The GitHub Actions workflow in
`.github/workflows/build.yml` builds it on every push. When `VERSION` changes on `main`, it publishes a release (`v` + VERSION)
with the zip. A commit message containing `[republish]` replaces the release of the current version.

To build locally, install Visual Studio 2022 with C++ and the Windows SDK, CMake 3.24+
and current stable Rust with Cargo (x86_64-pc-windows-msvc). CMake builds the native menu
adapter with the checked-in Cargo.lock. The first build needs access to the Rust dependencies.

```
git clone https://github.com/letilav0/VISE vise-sdk-src
cmake -S . -B build -A x64 -DVISE_ROOT=vise-sdk-src
cmake --build build --config Release
```

The plugin ends up in `build\modules\Release\gta6-custom-radio.asi`.

| Folder | Contents |
| :--- | :--- |
| `src/` | The plugin: music player, radio-wheel station, text and audio-data hooks, settings. M4A, AAC and WMA are decoded by Windows' own Media Foundation (`mf_audio.cpp`) |
| `third_party/` | dr_mp3, dr_flac, dr_wav (David Reid) and stb_vorbis (Sean Barrett), public domain / MIT-0, as shipped with GTA6-FM |
| `third_party/radio-native/` | Native Settings adapter ([notice](third_party/radio-native/NOTICE.md), [GPL-3.0-or-later](third_party/radio-native/LICENSE)) |
| `third_party/minhook/` | MinHook ([license](third_party/minhook/LICENSE.txt)) |
| `package/` | The files that go into the release zip next to the built plugin |
| [`tools/`](tools/README.md) | Release data generators; not needed to build or install the plugin |

The original GTA6-FM is provided as-is for educational and personal use.

The optional desktop test helper is not needed for the native pause menu.
