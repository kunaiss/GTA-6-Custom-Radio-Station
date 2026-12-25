"""Validate GTA6 Custom Radio i18n language packs against source code keys.

Usage:
  python tools/check_i18n.py            # Validate all package/.../lang/*.ini packs
  python tools/check_i18n.py --dump     # Print all discovered source keys + English fallbacks
  python tools/check_i18n.py --missing  # Print keys missing from each pack
"""
from __future__ import annotations

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
SRC = ROOT / "src"
LANG_DIR = ROOT / "package" / "plugins" / "gta6-custom-radio" / "lang"


def slug(s: str) -> str:
    out = []
    sep = False
    for ch in s:
        if "A" <= ch <= "Z":
            out.append(ch.lower())
            sep = False
        elif ("a" <= ch <= "z") or ("0" <= ch <= "9"):
            out.append(ch)
            sep = False
        elif out and not sep:
            out.append("_")
            sep = True
    while out and out[-1] == "_":
        out.pop()
    return "".join(out)


def unescape_cpp(s: str) -> str:
    return (
        s.replace(r"\"", '"')
        .replace(r"\n", "\n")
        .replace(r"\r", "\r")
        .replace(r"\t", "\t")
        .replace(r"\\", "\\")
    )


def parse_catalog_fields() -> list[dict]:
    cat = (SRC / "menu_catalog.inc").read_text(encoding="utf-8")
    # Match each C++ Field aggregate initializer line by line (handles multi-line strings via re).
    fields = []
    str_pat = r'"((?:[^"\\]|\\.)*)"'
    # First group starts with {"key","label","group","def","kind","choices",...
    entries = re.split(r'\n(?=\{"[a-z0-9_]+",)', cat.strip())
    for entry in entries:
        entry = entry.strip()
        if not entry.startswith('{"'):
            continue
        strs = [unescape_cpp(m.group(1)) for m in re.finditer(str_pat, entry)]
        if len(strs) < 7:
            continue
        key, label, group, _def, kind, choices = strs[:6]
        is_ini = "Tier::ini" in entry
        desc = strs[6]
        note = strs[7] if len(strs) >= 8 else ""
        fields.append(
            {
                "key": key,
                "label": label,
                "group": group,
                "kind": kind,
                "choices": choices,
                "tier_ini": is_ini,
                "desc": desc,
                "note": note,
            }
        )
    return fields


def discover_keys() -> dict[str, str]:
    keys: dict[str, str] = {}

    # 1. Explicit i18n::tr / i18n::trf literal calls (joining adjacent C++ string literals).
    tr_re = re.compile(
        r'i18n::trf?\(\s*"([^"]+)"\s*,\s*((?:"(?:[^"\\]|\\.)*"\s*)+)'
    )
    lit_re = re.compile(r'"((?:[^"\\]|\\.)*)"')
    for p in sorted(SRC.iterdir()):
        if p.suffix not in (".cpp", ".hpp", ".inc"):
            continue
        text = p.read_text(encoding="utf-8")
        for m in tr_re.finditer(text):
            joined = "".join(unescape_cpp(s.group(1)) for s in lit_re.finditer(m.group(2)))
            keys.setdefault(m.group(1), joined)

    # 2. Tabs and groups from menu_settings_layout.hpp.
    layout = (SRC / "menu_settings_layout.hpp").read_text(encoding="utf-8")
    for m in re.finditer(r'\{"([^"]+)",\s*"([^"]+)",\s*[0-9.]+f?\}', layout):
        group, title = m.group(1), m.group(2)
        keys[f"group.{slug(group)}"] = group
        keys[f"tab.{slug(title)}"] = title
        keys[f"section.{slug(title)}"] = title
    keys["group.advanced_settings"] = "Advanced settings"

    # 3. Sections used in menu_native.inc.
    for sec in [
        "Library",
        "Groups",
        "Volume",
        "Spotify in cars",
        "Spotify fades",
        "Game",
        "Folders",
        "After a restart",
        "More",
        "Radio wheel - after a restart",
        "Your sources",
        "Exit Game?",
        "YouTube links",
        "Local files",
        "Confirm removal",
        "Stations",
        "Preset",
        "Controller - Radio wheel",
        "Keyboard shortcuts",
        "Controller - Anytime",
        "Audio",
        "Playback",
        "YouTube",
        "Spotify",
        "Spotifast / Soloist",
        "Apple Music",
        "TIDAL",
        "Appearance",
        "World",
    ]:
        keys.setdefault(f"section.{slug(sec)}", sec)

    # 4. Bindings table in menu_ui.cpp.
    ui = (SRC / "menu_ui.cpp").read_text(encoding="utf-8")
    b_block = re.search(r"static constexpr Binding bindings\[\]\s*=\s*\{(.*?)\};", ui, re.S)
    if b_block:
        for m in re.finditer(r'\{"([^"]+)",', b_block.group(1)):
            lbl = m.group(1)
            keys[f"binding.{slug(lbl)}"] = lbl

    # 5. Visible catalog fields (regular + advanced).
    for f in parse_catalog_fields():
        if f["tier_ini"]:
            continue
        k = f["key"]
        keys[f"field.{k}.label"] = f["label"]
        keys[f"field.{k}.desc"] = f["desc"]
        if f["note"]:
            keys[f"field.{k}.note"] = f["note"]

    keys.setdefault("station.default_name", "Custom")
    keys.setdefault("groups.name_label", "Group name")

    # 6. Core choice translations.
    for ck, cv in [
        ("choice.wheel", "Radio wheel"),
        ("choice.radio_off", "When game radio is off"),
        ("choice.auto", "Automatic"),
        ("choice.playstation", "PlayStation"),
        ("choice.xbox", "Xbox"),
        ("choice.dualsense", "DualSense"),
        ("choice.keyboard", "Keyboard"),
        ("choice.custom", "Custom"),
        ("choice.app", "Desktop app"),
        ("choice.browser", "Web player"),
        ("choice.window", "App window"),
        ("choice.track", "Per track"),
        ("choice.album", "Per album"),
        ("choice.off", "Off"),
        ("choice.songs", "Songs"),
        ("choice.size", "Size"),
        ("choice.language.auto", "Automatic"),
        ("choice.language.zh-cn", "简体中文"),
        ("choice.controls_preset.auto", "Automatic"),
        ("choice.controls_preset.xbox", "Xbox"),
        ("choice.controls_preset.dualsense", "DualSense"),
        ("choice.wheel_cover.0", "Off"),
        ("choice.wheel_cover.1", "Stations without a logo"),
        ("choice.wheel_cover.2", "Every station"),
        ("choice.now_playing.0", "Off"),
        ("choice.now_playing.1", "On radio changes"),
        ("choice.now_playing.2", "Every song"),
        ("choice.soloist_volume_mode.limit", "Limit"),
        ("choice.soloist_volume_mode.unmanaged", "Unmanaged"),
        ("choice.soloist_volume_mode.fixed", "Fixed"),
        ("choice.world_genre.any", "Any taste"),
        ("choice.world_genre.none", "Off"),
    ]:
        keys.setdefault(ck, cv)

    return keys


def parse_pack(path: pathlib.Path) -> tuple[dict[str, str], list[str], dict[str, str]]:
    raw = path.read_bytes()
    if raw.startswith(b"\xef\xbb\xbf"):
        raw = raw[3:]
    text = raw.decode("utf-8")
    values: dict[str, str] = {}
    meta: dict[str, str] = {}
    dups: list[str] = []
    for lineno, line in enumerate(text.splitlines(), 1):
        s = line.strip()
        if not s or s.startswith(";") or s.startswith("#"):
            continue
        if "=" not in line:
            raise ValueError(f"{path.name}:{lineno}: missing '='")
        k, v = line.split("=", 1)
        k = k.strip()
        if v.startswith(" "):
            v = v[1:]
        v = (
            v.replace(r"\n", "\n")
            .replace(r"\r", "\r")
            .replace(r"\t", "\t")
            .replace(r"\\", "\\")
        )
        if k.startswith("@"):
            meta[k] = v.strip()
            continue
        if k in values:
            dups.append(f"{path.name}:{lineno}: duplicate key '{k}'")
        values[k] = v
    return values, dups, meta


def placeholders(s: str) -> set[str]:
    return set(re.findall(r"\{[0-9]+\}", s))


def main() -> int:
    expected = discover_keys()
    if "--dump" in sys.argv:
        for k in sorted(expected):
            val = expected[k].replace("\\", "\\\\").replace("\n", "\\n")
            print(f"{k} = {val}")
        print(f"# total: {len(expected)}", file=sys.stderr)
        return 0

    packs = sorted(LANG_DIR.glob("*.ini"))
    if not packs:
        print(f"No language packs found in {LANG_DIR}", file=sys.stderr)
        return 1

    errors = 0
    show_missing = "--missing" in sys.argv
    for pack in packs:
        values, dups, meta = parse_pack(pack)
        for d in dups:
            print(f"ERROR {d}")
            errors += 1
        if "@code" not in meta or "@name" not in meta:
            print(f"ERROR {pack.name}: missing @code or @name metadata")
            errors += 1
        missing = sorted(set(expected) - set(values))
        for k in missing:
            if show_missing:
                print(f"MISSING {pack.name}: {k}")
        if missing:
            print(f"ERROR {pack.name}: {len(missing)} missing key(s) (run with --missing to list)")
            errors += 1
        for k, v in values.items():
            if k in expected:
                ep = placeholders(expected[k])
                vp = placeholders(v)
                if ep != vp:
                    print(f"ERROR {pack.name}: placeholder mismatch for '{k}': expected {sorted(ep)}, got {sorted(vp)}")
                    errors += 1
        # Warn about extra keys not referenced directly (e.g. world_genre choices or helper aliases).
        extra = sorted(set(values) - set(expected))
        print(f"OK/CHECK {pack.name}: {len(values)} entries, {len(missing)} missing, {len(extra)} extra")
    return 1 if errors else 0


if __name__ == "__main__":
    raise SystemExit(main())
