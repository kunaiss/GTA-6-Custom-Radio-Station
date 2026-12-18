#!/usr/bin/env python3
"""Prepares the radio host of bridge.py --host: the station on the wheel, your own pack, recordings and lines.

Run it with no arguments to see the commands. Nothing here is needed to hear the pack that comes ready: for that,
"python3 bridge.py --host" is enough.
"""
import argparse
import hashlib
import importlib.util
import json
import os
import random
import re
import shutil
import subprocess
import sys
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import lines
import settings

BRIDGE = HERE.parent
HUB = 'https://huggingface.co/{}/resolve/{}/{}'


def packages(*wanted):
    """Install what is missing, in an environment of its own."""
    missing = [p for p in wanted if not importlib.util.find_spec(p)]
    if not missing:
        return
    print('installing in', settings.VENV, ':', ', '.join(missing), flush=True)
    if not (settings.VENV / 'bin/python3').exists():
        subprocess.run([sys.executable, '-m', 'venv', '--system-site-packages', str(settings.VENV)], check=True)
    subprocess.run([settings.python(), '-m', 'pip', 'install', '--disable-pip-version-check', *missing], check=True)


def setup(a):
    """Create config.toml, and install what the AI chosen in it needs."""
    settings.create()
    cfg = settings.load()
    if cfg['ai']['provider'] in ('anthropic', 'openai'):
        packages(cfg['ai']['provider'])
    print(f'your settings: {settings.CONFIG}')


def voice(a):
    """Download the voice and the checker (3.6 GB), needed only to record."""
    packages('numpy', 'onnxruntime', 'tokenizers')
    for m in json.loads((HERE / 'models.json').read_text()):
        folder = settings.MODELS / m['folder']
        folder.mkdir(parents=True, exist_ok=True)
        for name, (size, digest) in m['files'].items():
            f = folder / Path(name).name
            if not (f.exists() and f.stat().st_size == size and sha256(f) == digest):
                print(f'{f.name}: {size / 1e6:.0f} MB', flush=True)
                part = f.with_suffix(f.suffix + '.part')
                with urllib.request.urlopen(HUB.format(m['repository'], m['revision'], name), timeout=60) as r, open(part, 'wb') as out:
                    shutil.copyfileobj(r, out, 1 << 20)
                if sha256(part) != digest:
                    part.unlink()
                    raise settings.ConfigError(f'{name} arrived different from what was expected; nothing was installed')
                part.replace(f)
    (settings.MODELS / 'ready').write_text('ok\n')
    print('the voice is ready')


def sha256(path):
    with open(path, 'rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


# ---- the station on the wheel ----

def ini_edit(path, values):
    """Set fields of radio.ini in place. Returns what they were."""
    raw, before = path.read_bytes().decode('utf-8', 'surrogateescape'), {}
    end = '\r\n' if '\r\n' in raw else '\n'
    rows = raw.split(end)
    for i, row in enumerate(rows):
        k = row.split('=', 1)[0].strip()
        if '=' in row and k in values:
            before[k] = row.split('=', 1)[1]
            rows[i] = f'{k}={values[k]}'
    rows += [f'{k}={v}' for k, v in values.items() if k not in before]
    new = path.with_suffix('.ini.new')
    new.write_bytes(end.join(rows).encode('utf-8', 'surrogateescape'))
    new.replace(path)
    return before


def wheel(folder, pack):
    """Put the pack's name and logo on the radio wheel, or yours back when pack is None. folder holds radio.ini."""
    ini, logo, kept, yours = folder / 'radio.ini', folder / 'logo.png', folder / 'host-before.json', folder / 'logo.before.png'
    if not ini.exists():
        raise settings.ConfigError(f'there is no radio.ini in {folder}: run this from the linux-bridge folder inside the game')
    if pack:
        before = ini_edit(ini, {'station_name': pack.info['name'], 'custom_logo': 'logo.png'})
        if not kept.exists():
            lines.write_json(kept, {'station_name': before.get('station_name', 'Custom'), 'custom_logo': before.get('custom_logo', 'logo.png')})
            if logo.exists():
                logo.rename(yours)
        if pack.info.get('logo'):
            shutil.copyfile(pack.folder / pack.info['logo'], logo)
        else:
            logo.unlink(missing_ok=True)
        return pack.info['name']
    if kept.exists():
        before = json.loads(kept.read_text())
        ini_edit(ini, before)
        logo.unlink(missing_ok=True)
        if yours.exists():
            yours.rename(logo)
        kept.unlink()
        return before['station_name']
    return settings.wheel_name(BRIDGE)


def station(a):
    """Put the pack's name and logo on the radio wheel ("on"), or yours back ("off")."""
    name = wheel(BRIDGE.parent, current_pack()[1] if a.which == 'on' else None)
    print(f'the station is now "{name}"; start the game again to see it')


def choose_pack(a):
    """Choose the pack: its name, voice and lines."""
    lines.Pack(a.name)
    settings.set_pack(a.name)
    print(f'pack: {a.name}. For its name and logo on the radio wheel: host.py station on')


def new_pack(a):
    """Start a pack of your own from the template."""
    if not re.fullmatch(r'[A-Za-z0-9_-]+', a.name):
        raise settings.ConfigError('use only letters, digits, - and _ in the name')
    folder = settings.DATA / 'packs' / a.name
    if folder.exists() or (settings.ROOT / 'packs' / a.name).exists():
        raise settings.ConfigError(f'the pack "{a.name}" already exists')
    shutil.copytree(settings.ROOT / 'packs/template', folder)
    shutil.copyfile(settings.ROOT / 'packs/mathgus/voice.wav', folder / 'voice.wav')
    print(f'{folder}\nEdit pack.toml, persona.md and lines.json there. Then: host.py pack {a.name}, host.py voice and host.py record')


# ---- lines ----

def current_pack():
    cfg = settings.load()
    return cfg, lines.Pack(cfg['host']['pack'])


def record(a):
    """Record every line that has no recording yet."""
    import writer
    _, pack = current_pack()
    other = [x for x in pack.lines()['station_ids'] if pack.station.lower() not in x.lower()]
    if other:
        print(f'{len(other)} of the station IDs do not say "{pack.station}". If you changed the name, rewrite them or use {{station}} in its place.')
    todo, n = pack.missing(), 0
    if not todo:
        pack.index()
        print('every line is recorded')
        return 0

    def show(i, n, r):
        print(f'{i}/{n} {"ok " if r["ok"] else "OUT"} {r["seconds"]:4.1f} s  {r["text"]}' + ('' if r['ok'] else f'\n      heard: {r["heard"]}'), flush=True)
    bad = [r for r in lines.record(pack, todo, hold=writer.Game(BRIDGE).open, tell=show) if not r['ok']]
    pack.index()
    if bad:
        print(f'{len(bad)} did not pass the check: the voice said something else. Rewrite the words that came out wrong and run it again.')
    return bool(bad)


def write(a):
    """Write and record the line of one song now."""
    import writer
    cfg, pack = current_pack()
    key = lines.song_key(a.title, a.artist)
    if key in pack.lines()['songs']:
        raise settings.ConfigError(f'that song already has a line: {pack.lines()["songs"][key]}')
    if a.text_only:
        text = writer.write(cfg, pack, a.title, a.artist)
        print(text, *(f'\nrefused: {p}' for p in [writer.flaw(text)] if p))
        return 0
    return not writer.Writer(cfg, pack, writer.Game(BRIDGE)).attend(key, {'title': a.title, 'artist': a.artist})


def hear(a):
    """Play a recorded line: any one, or the ones with a word in them."""
    _, pack = current_pack()
    found = [(t, pack.find(t)) for *_, t in lines.spoken(pack.lines()) if not a.word or a.word.lower() in t.lower()]
    found = [x for x in found if x[1]]
    for t, f in random.sample(found, min(a.n, len(found))):
        print(t)
        subprocess.run([*(['ffplay', '-v', 'error', '-nodisp', '-autoexit'] if shutil.which('ffplay') else ['mpv', '--no-video', '--really-quiet']), str(f)])


def status(a):
    """What is chosen, installed and recorded."""
    cfg, pack = current_pack()
    d = pack.lines()
    on = settings.wheel_name(BRIDGE)
    print(f'settings   {settings.CONFIG}{"" if settings.CONFIG.exists() else " (not created yet: host.py setup)"}')
    print(f'pack       {pack.name}, "{pack.info["name"]}"; on the radio wheel: "{on}"' + ('' if on == pack.info['name'] else ', so the station IDs stay out'))
    print('lines      ' + ', '.join(f'{len(d[k])} {k.replace("_", " ")}' for k in lines.LISTS + lines.PAIRS) + f'; {len(pack.missing())} not recorded')
    print(f'voice      {"installed" if (settings.MODELS / "ready").exists() else "not installed (only needed to record): host.py voice"}')
    print(f'AI         {cfg["ai"]["provider"]}{" " + cfg["ai"]["model"] if cfg["ai"]["model"] else ""}; new songs: {cfg["jokes"]["when"]}; {len(pack.unheard(d))} without a line')


def main():
    if settings.python() != sys.executable and settings.VENV.exists() and Path(sys.prefix) != settings.VENV:
        os.execv(settings.python(), [settings.python(), '-B', str(Path(__file__).resolve()), *sys.argv[1:]])
    p = argparse.ArgumentParser(prog='host.py', description=__doc__.split('\n')[0])
    sub = p.add_subparsers(title='commands', metavar='COMMAND')

    def command(name, f, *args):
        s = sub.add_parser(name, help=f.__doc__.split('\n')[0], description=f.__doc__)
        s.set_defaults(f=f)
        for names, options in args:
            s.add_argument(*names, **options)
    command('status', status)
    command('station', station, (['which'], {'choices': ['on', 'off']}))
    command('setup', setup)
    command('write', write, (['title'], {}), (['artist'], {}), (['--text-only'], {'action': 'store_true', 'help': 'show a text and record nothing'}))
    command('hear', hear, (['word'], {'nargs': '?'}), (['-n'], {'type': int, 'default': 1}))
    command('new-pack', new_pack, (['name'], {'metavar': 'NAME'}))
    command('pack', choose_pack, (['name'], {'metavar': 'NAME', 'help': '"mathgus" or one of yours'}))
    command('voice', voice)
    command('record', record)
    a = p.parse_args()
    if not hasattr(a, 'f'):
        p.print_help()
        return 0
    return a.f(a)


if __name__ == '__main__':
    settings.quietly(main)
