"""What the player chose, and where things live.

Nothing personal is ever written inside this folder, which an update of the mod may replace: the configuration (with the
API key, if any) is in ~/.config/custom-radio-host, and the player's own packs, lines, recordings and models are in
~/.local/share/custom-radio-host.
"""
import os
import re
import sys
from pathlib import Path

try:
    import tomllib
except ImportError:
    sys.exit('the host needs Python 3.11 or newer')

ROOT = Path(__file__).resolve().parent
CONFIG = Path(os.environ.get('XDG_CONFIG_HOME') or Path.home() / '.config') / 'custom-radio-host/config.toml'
DATA = Path(os.environ.get('XDG_DATA_HOME') or Path.home() / '.local/share') / 'custom-radio-host'
MODELS = DATA / 'models'
VENV = DATA / 'venv'

DEFAULTS = {
    'host': {'pack': 'mathgus', 'talk_every': 1, 'general_every': 4, 'station_id_minutes': 30, 'news_minutes': 10},
    'jokes': {'when': 'after', 'per_day': 60},
    'ai': {'provider': 'none', 'model': '', 'api_key': ''},
}
CHOICES = {('jokes', 'when'): ('after', 'live', 'off'),
           ('ai', 'provider'): ('none', 'anthropic', 'openai', 'claude-cli', 'codex-cli')}


class ConfigError(Exception):
    pass


def load():
    """The defaults with the player's config.toml on top. Unknown or mistyped fields are refused, not ignored."""
    cfg = {section: dict(fields) for section, fields in DEFAULTS.items()}
    if not CONFIG.exists():
        return cfg
    try:
        mine = tomllib.loads(CONFIG.read_text())
    except tomllib.TOMLDecodeError as e:
        raise ConfigError(f'{CONFIG}: {e}')
    for section, fields in mine.items():
        if section not in cfg or not isinstance(fields, dict):
            raise ConfigError(f'{CONFIG}: there is no [{section}] section')
        for name, value in fields.items():
            if name not in cfg[section]:
                raise ConfigError(f'{CONFIG}: [{section}] has no field "{name}"')
            default = cfg[section][name]
            if type(value) is not type(default):
                raise ConfigError(f'{CONFIG}: [{section}] {name} should look like {default!r}')
            allowed = CHOICES.get((section, name))
            if allowed and value not in allowed:
                raise ConfigError(f'{CONFIG}: [{section}] {name} must be one of: {", ".join(allowed)}')
            cfg[section][name] = value
    if cfg['host']['talk_every'] < 1:
        raise ConfigError(f'{CONFIG}: [host] talk_every starts at 1. For no host, open bridge.py without --host')
    if cfg['ai']['api_key'] and CONFIG.stat().st_mode & 0o077:
        CONFIG.chmod(0o600)         # the key is nobody else's business
    return cfg


def create():
    if not CONFIG.exists():
        CONFIG.parent.mkdir(parents=True, exist_ok=True)
        CONFIG.write_text((ROOT / 'config.example.toml').read_text())
        CONFIG.chmod(0o600)


def set_pack(name):
    """Change the pack in config.toml in place, keeping the comments."""
    create()
    text, n = re.subn(r'(?m)^(\s*pack\s*=\s*)"[^"\n]*"', rf'\g<1>"{name}"', CONFIG.read_text(), count=1)
    if not n:
        raise ConfigError(f'write pack = "{name}" under [host] in {CONFIG}')
    new = CONFIG.with_suffix('.new')
    new.write_text(text)
    new.chmod(0o600)
    new.replace(CONFIG)


def wheel_name(folder):
    """The station's name in radio.ini. folder is linux-bridge, inside plugins/gta6-custom-radio."""
    try:
        for row in (Path(folder).parent / 'radio.ini').read_text(errors='replace').splitlines():
            k, _, v = row.partition('=')
            if k.strip() == 'station_name':
                return v.strip()
    except OSError:
        pass
    return ''


def python():
    """Recording needs packages that live in an environment of their own. Without it, the same Python as now."""
    own = VENV / 'bin/python3'
    return str(own) if own.exists() else sys.executable


def quietly(main):
    """Run a command and end with a plain message instead of a traceback when the setup is at fault."""
    try:
        sys.exit(main())
    except (ConfigError, KeyboardInterrupt) as e:
        sys.exit(str(e) or 130)
