"""Big Red Launcher's settings, each written once (data/dropin-settings.json; its "about" explains
the fields). dropin-build calls write(): it checks the table against src/dropin/BRRFIX.INI (the
players' copy, which explains each setting) and the launcher's resource.h, and makes, in
work/build/dropin/:
  settings.h     PATCH.DLL's reader table (main.c's read_settings fills cfg from it)
  settings_ui.h  the launcher's choice lists, its rows (launcher.c's load and save) and each
                 setting's default (DEFAULT_<SECTION>_<KEY>) and Period default (PERIOD_...)
Not a brr.py command."""

import json
import re

TYPES = {"int", "milli", "choice", "text", "custom", "launcher"}
LAUNCHER_FIELDS = {"control", "list", "choices", "period", "listed", "flag", "alias", "not_9x", "keep", "custom"}


class SettingsError(Exception):
    pass


def c_string(text):
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'


def milli(text):
    """The thousandths main.c's ini_milli reads from text ("70.0" -> 70000)."""
    value, decimals, negative = 0, -1, text.startswith("-")
    for ch in text[1:] if negative else text:
        if ch == "." and decimals < 0:
            decimals = 0
            continue
        if not ch.isdigit():
            break
        if decimals >= 3:
            continue
        value = value * 10 + int(ch)
        if decimals >= 0:
            decimals += 1
    value *= 10 ** (3 - max(decimals, 0))
    return -value if negative else value


def settings(doc):
    """The table's settings, each with what the generators need, checked."""
    out, seen, lists = [], set(), set()
    for s in doc["settings"]:
        where = f"[{s.get('section')}] {s.get('key')}"
        if s.get("type") not in TYPES or "default" not in s:
            raise SettingsError(f"{where}: needs a type ({', '.join(sorted(TYPES))}) and a default")
        name = (s["section"].lower(), s["key"].lower())
        if name in seen:
            raise SettingsError(f"{where}: listed twice")
        seen.add(name)
        s = dict(s)
        s["text"] = str(s["default"])
        s["hidden"] = s.get("hidden", False) or s["section"] == "debug"
        s.setdefault("field", ("debug_" if s["section"] == "debug" else "") + s["key"])
        if s["type"] == "choice":
            values = [c["value"].lower() for c in s.get("choices", [])]
            if s["text"].lower() not in values or "other" not in s:
                raise SettingsError(f"{where}: a choice needs choices with its default among them, and other")
        if s["type"] in ("int", "milli"):
            if s["type"] == "milli":
                s["value"] = milli(s["text"])
            elif re.fullmatch(r"-?\d+", s["text"]):
                s["value"] = int(s["text"])
            elif s["text"].lower() in {k.lower() for k in s.get("keywords", {})}:
                s["value"] = 0  # main.c reads the number only when the key is there
            else:
                raise SettingsError(f"{where}: the default {s['text']!r} isn't a number or a keyword")
            s.setdefault("invalid", s["value"])
        launcher = s.get("launcher")
        if launcher:
            unknown = set(launcher) - LAUNCHER_FIELDS
            if unknown:
                raise SettingsError(f"{where}: unknown launcher fields {', '.join(sorted(unknown))}")
            if "choices" not in launcher and s["type"] == "choice" and launcher.get("list"):
                launcher["choices"] = [[c["label"], c["value"]] for c in s["choices"] if "label" in c]
            if bool(launcher.get("list")) != bool(launcher.get("choices")):
                raise SettingsError(f"{where}: a launcher list needs its choices, and choices a list")
            if launcher.get("list"):
                if launcher["list"] in lists:
                    raise SettingsError(f"{where}: the list name {launcher['list']} is taken")
                lists.add(launcher["list"])
            if not launcher.get("custom") and not launcher.get("control"):
                raise SettingsError(f"{where}: a launcher row needs a control, unless it's custom")
            s["period"] = str(launcher.get("period", s["text"]))
        out.append(s)
    return out


def ini_settings(text):
    """{(section, key): value} of BRRFIX.INI text, and any key listed twice."""
    found, twice, section = {}, [], None
    for line in text.splitlines():
        line = line.strip()
        if not line or line.startswith(";"):
            continue
        if line.startswith("[") and line.endswith("]"):
            section = line[1:-1].strip().lower()
            continue
        key, _, value = line.partition("=")
        name = (section, key.strip().lower())
        if name in found:
            twice.append(name)
        found[name] = value.strip()
    return found, twice


def check_ini(table, ini_text):
    """BRRFIX.INI has every setting that isn't hidden, with its default, and nothing else."""
    found, twice = ini_settings(ini_text)
    problems = [f"[{s}] {k} is there twice" for s, k in twice]
    listed = set()
    for s in table:
        name = (s["section"].lower(), s["key"].lower())
        listed.add(name)
        if s["hidden"]:
            if name in found:
                problems.append(f"[{s['section']}] {s['key']} is there, but the table hides it")
        elif name not in found:
            problems.append(f"[{s['section']}] {s['key']} is missing")
        elif found[name] != s["text"]:
            problems.append(f"[{s['section']}] {s['key']}={found[name]}, but its default is {s['text']}")
    problems += [f"[{s}] {k} isn't in data/dropin-settings.json" for s, k in sorted(set(found) - listed)]
    if problems:
        raise SettingsError("src/dropin/BRRFIX.INI and data/dropin-settings.json differ: " + "; ".join(problems))


def macro(prefix, s):
    return f"{prefix}_{s['section']}_{s['key']}".upper()


def render_dll(table):
    lines = ["/* Generated by python3 brr.py dropin-build from data/dropin-settings.json: the settings",
             " * PATCH.DLL reads from BRRFIX.INI (main.c, read_settings; custom ones by hand after). */",
             "#include <stddef.h>",
             "#include <limits.h>",
             "enum { SET_INT, SET_MILLI, SET_CHOICE, SET_TEXT };",
             "#define SET_RANGE 1  /* min and max apply */",
             "#define SET_CLAMP 2  /* outside them, the nearer limit rather than invalid */",
             "struct setting_word { const char *word; int number; };",
             "struct setting {",
             "    const char *section, *key, *text;  /* text: the default, as BRRFIX.INI writes it */",
             "    unsigned char kind, flags;",
             "    unsigned short offset, size;       /* the member of cfg */",
             "    int value, min, max, invalid;      /* value: the default's number; invalid: a number outside",
             "                                        * min and max, or a word not in words (choice) */",
             "    const struct setting_word *words;  /* a choice's words, or an int's keywords */",
             "};"]
    for s in table:
        if s["type"] == "custom":
            lines.append(f"#define {macro('DEFAULT', s)} {c_string(s['text'])}")
    rows, ints = [], []
    for s in table:
        if s["type"] not in ("int", "milli", "choice", "text"):
            continue
        words = "NULL"
        pairs = ([(c["value"], c["number"]) for c in s["choices"]] if s["type"] == "choice"
                 else list(s.get("keywords", {}).items()))
        if pairs:
            words = f"WORDS_{s['section']}_{s['key']}"
            lines.append(f"static const struct setting_word {words}[] = {{"
                         + ", ".join(f"{{{c_string(w)}, {n}}}" for w, n in pairs) + ", {NULL, 0}};")
        kind = {"int": "SET_INT", "milli": "SET_MILLI", "choice": "SET_CHOICE", "text": "SET_TEXT"}[s["type"]]
        flags, low, high = "0", "0", "0"
        if "min" in s or "max" in s:
            flags = "SET_RANGE | SET_CLAMP" if s.get("clamp") else "SET_RANGE"
            low, high = str(s.get("min", "INT_MIN")), str(s.get("max", "INT_MAX"))
        value = s.get("value", 0)
        invalid = s["other"] if s["type"] == "choice" else s.get("invalid", 0)
        field = s["field"]
        rows.append(f"    {{{c_string(s['section'])}, {c_string(s['key'])}, {c_string(s['text'])}, {kind}, {flags}, "
                    f"offsetof(struct brr_config, {field}), sizeof cfg.{field}, {value}, {low}, {high}, {invalid}, "
                    f"{words}}},")
        if s["type"] != "text":
            ints.append(f"sizeof cfg.{field} == 4")
    lines.append("static const struct setting SETTINGS[] = {")
    lines += rows
    lines.append("    {NULL}};")
    lines.append("/* every number's member is 4 bytes, as read_settings writes */")
    lines.append(f"typedef char settings_numbers_are_4_bytes[({' && '.join(ints)}) ? 1 : -1];")
    return "\n".join(lines) + "\n"


def render_launcher(table, resource_ids):
    lines = ["/* Generated by python3 brr.py dropin-build from data/dropin-settings.json: the launcher's",
             " * settings (launcher.c: the choice lists, and the rows load and save handle; custom rows",
             " * by hand), and each setting's default and Period default. */"]
    for s in table:
        if not s["hidden"]:
            lines.append(f"#define {macro('DEFAULT', s)} {c_string(s['text'])}")
        if "period" in s:
            lines.append(f"#define {macro('PERIOD', s)} {c_string(s['period'])}")
    for s in table:
        launcher = s.get("launcher") or {}
        if launcher.get("list"):
            lines.append(f"static const struct choice {launcher['list']}[] = {{"
                         + ", ".join(f"{{{c_string(label)}, {c_string(value)}}}" for label, value in launcher["choices"])
                         + ", {0, 0}};")
    lines += ["#define ROW_FLAG 1    /* a 0/1 setting shown in a box, read as a flag */",
              "#define ROW_LISTED 2  /* a value the list doesn't have shows the default, not the first */",
              "#define ROW_NOT_9X 4  /* saved only on Windows NT onwards */",
              "#define ROW_KEEP 8    /* left as it is by the defaults buttons */",
              "struct row {",
              "    int id;",
              "    const char *section, *key, *modern, *period;  /* the Modern and Period defaults */",
              "    const struct choice *list;                    /* a box's choices; none: a tick box */",
              "    int flags;",
              "    const char *alias, *alias_to;                 /* an older version's value, shown as another */",
              "};",
              "static const struct row rows[] = {"]
    for s in table:
        launcher = s.get("launcher") or {}
        if not launcher or launcher.get("custom"):
            for name in [launcher.get("control")] if launcher.get("control") else []:
                if name not in resource_ids:
                    raise SettingsError(f"[{s['section']}] {s['key']}: {name} isn't in src/launcher/resource.h")
            continue
        if launcher["control"] not in resource_ids:
            raise SettingsError(f"[{s['section']}] {s['key']}: {launcher['control']} isn't in src/launcher/resource.h")
        flags = [flag for flag, on in (("ROW_FLAG", launcher.get("flag")), ("ROW_LISTED", launcher.get("listed")),
                                       ("ROW_NOT_9X", launcher.get("not_9x")), ("ROW_KEEP", launcher.get("keep")))
                 if on] or ["0"]
        alias = launcher.get("alias")
        lines.append(f"    {{{launcher['control']}, {c_string(s['section'])}, {c_string(s['key'])}, "
                     f"{c_string(s['text'])}, {c_string(s['period'])}, {launcher.get('list') or 'NULL'}, "
                     f"{' | '.join(flags)}, {c_string(alias[0]) if alias else 'NULL'}, "
                     f"{c_string(alias[1]) if alias else 'NULL'}}},")
    lines.append("    {0}};")
    return "\n".join(lines) + "\n"


def write(path, out, ini_text, resource_text):
    """Check the table and BRRFIX.INI, write settings.h and settings_ui.h into out; return
    (settings, the DLL reads, launcher rows)."""
    doc = json.loads(path.read_text())
    table = settings(doc)
    check_ini(table, ini_text)
    resource_ids = set(re.findall(r"#define\s+(ID\w+)", resource_text))
    (out / "settings.h").write_text(render_dll(table))
    (out / "settings_ui.h").write_text(render_launcher(table, resource_ids))
    read = sum(s["type"] in ("int", "milli", "choice", "text") for s in table)
    rows = sum(1 for s in table if s.get("launcher") and not s["launcher"].get("custom"))
    return len(table), read, rows
