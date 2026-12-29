"""Finds the desktop's features and says which variant of each holds.

A feature is a folder with a feature.toml (docs/features.md): something the
desktop can do in more than one way, or not at all. The shell's own are in
shell/features/; a folder in ~/.config/mavernix/features/ adds more variants to
one there is (`variant_of`), or another feature made of ordinary settings.

What a variant changes is written in the desktop's settings, never here:
either under [features], by the variant's name, or, for a variant with a
`set` table, in the ordinary settings that table names. So the Settings
window and the setups window always show the same thing.
"""

import re
import sys
import tomllib

from paths import SHELL_DIR
from themes import theme_available
from user_choices import laid_over, settings_home

API = 1
FEATURE_KEYS = {"api", "title", "summary", "area", "since", "default", "variants", "brings"}
ADDITION_KEYS = {"api", "variant_of", "variants"}
VARIANT_KEYS = {"title", "summary", "since", "file", "off", "set", "requires_theme", "usual_from", "needs"}
NEEDS_KEYS = {"theme", "features", "system", "because"}
SYSTEM_NEEDS = {"clearstem"}
VERSION = re.compile(r"\d+(\.\d+)*")
BRINGS_KEYS = {"panel_items", "actions"}


def problems_of(manifest, folder):
    """What is wrong with a feature.toml, in words; empty if nothing is."""
    problems = []
    adds = "variant_of" in manifest
    if manifest.get("api") != API:
        problems.append(f"`api` must be {API}")
    for key in sorted(set(manifest) - (ADDITION_KEYS if adds else FEATURE_KEYS)):
        problems.append(f"unknown key `{key}`")
    if not adds and not isinstance(manifest.get("title"), str):
        problems.append("`title` is missing")
    problems += problems_of_texts(manifest, {"summary", "area", "since", "default", "variant_of"}, "")
    brings = manifest.get("brings", {})
    if not isinstance(brings, dict):
        problems.append("[brings] must be a table")
        brings = {}
    for key, names in brings.items():
        if key not in BRINGS_KEYS:
            problems.append(f"unknown key `{key}` in [brings]")
        elif not isinstance(names, list) or not all(isinstance(name, str) for name in names):
            problems.append(f"[brings] {key} must be a list of names")

    variants = manifest.get("variants")
    if not isinstance(variants, dict) or not variants:
        return problems + ["it has no [variants]"]
    for name, variant in variants.items():
        where = f"variant \"{name}\""
        if not isinstance(variant, dict):
            problems.append(f"{where} must be a table")
            continue
        for key in sorted(set(variant) - VARIANT_KEYS):
            problems.append(f"unknown key `{key}` in {where}")
        if not isinstance(variant.get("title"), str):
            problems.append(f"{where} has no `title`")
        problems += problems_of_texts(variant, {"summary", "since", "requires_theme"}, f"{where}: ")
        if sum(key in variant for key in ("file", "off", "set")) != 1:
            problems.append(f"{where} needs one of `file`, `set` or `off = true`")
        if "file" in variant and not (isinstance(variant["file"], str) and (folder / variant["file"]).is_file()):
            problems.append(f"{where} names a file that is not there: {variant['file']}")
        if "off" in variant and variant["off"] is not True:
            problems.append(f"{where}: `off` can only be true")
        usual = variant.get("usual_from", "10.0")
        if not all(isinstance(one, str) and VERSION.fullmatch(one) for one in (usual if isinstance(usual, list) else [usual])):
            problems.append(f"{where}: `usual_from` must be a version such as \"10.7\", or a list of them")
        problems += problems_of_needs(variant.get("needs", {}), where)
        changes = variant.get("set", {})
        if not isinstance(changes, dict) or not all(isinstance(table, dict) and table for table in changes.values()):
            problems.append(f"{where}: `set` must hold settings by table, as {{ window = {{ snap_to_edges = true }} }}")
    if not adds and isinstance(manifest.get("default"), str) and manifest["default"] not in variants:
        problems.append(f"`default` names \"{manifest['default']}\", which is no variant")
    sets = ["set" in variant for variant in variants.values() if isinstance(variant, dict)]
    if any(sets) and not all(sets):
        problems.append("either every variant has a `set` table or none has")
    if not adds and not any(sets) and "default" not in manifest:
        problems.append("`default` is missing")
    return problems


def problems_of_texts(table, keys, where):
    return [f"{where}`{key}` must be a text" for key in sorted(keys & set(table)) if not isinstance(table[key], str)]


def problems_of_needs(needs, where):
    if not isinstance(needs, dict):
        return [f"{where}: `needs` must be a table"]
    problems = [f"unknown key `{key}` in `needs` of {where}" for key in sorted(set(needs) - NEEDS_KEYS)]
    for key in ("theme", "features"):
        if not isinstance(needs.get(key, {}), dict):
            problems.append(f"{where}: `needs.{key}` must be a table")
    features = needs.get("features", {})
    for name, wanted in features.items() if isinstance(features, dict) else ():
        if not all(isinstance(one, str) for one in (wanted if isinstance(wanted, list) else [wanted])):
            problems.append(f"{where}: `needs.features.{name}` must be a variant's name, or a list of them")
    if "system" in needs and (not isinstance(needs["system"], str) or needs["system"] not in SYSTEM_NEEDS):
        problems.append(f"{where}: `needs.system` must be one of {', '.join(sorted(SYSTEM_NEEDS))}")
    if "theme" in needs and not isinstance(needs.get("because"), str):
        problems.append(f"{where}: `needs.theme` wants a `because`, a sentence for the user")
    return problems


def feature_folders():
    """Every feature's folder: the shell's own, then the user's."""
    folders = []
    for parent in (SHELL_DIR / "features", settings_home() / "features"):
        if parent.is_dir():
            folders += sorted(folder for folder in parent.iterdir()
                              if (folder / "feature.toml").is_file() and not folder.name.startswith("."))
    return folders


def load_features():
    """Every feature by name, each variant's file as a full path. A broken
    one is reported and left out: the desktop always starts."""
    features = {}
    additions = []
    for folder in feature_folders():
        try:
            with open(folder / "feature.toml", "rb") as file:
                manifest = tomllib.load(file)
        except (OSError, ValueError) as error:
            print(f"features: leaving out {folder}: {error}", file=sys.stderr)
            continue
        problems = problems_of(manifest, folder)
        if problems:
            print(f"features: leaving out {folder}: {'; '.join(problems)}", file=sys.stderr)
            continue
        variants = {}
        for name, variant in manifest["variants"].items():
            # Something only an imported look brings is not offered before.
            if "requires_theme" in variant and not theme_available(variant["requires_theme"]):
                continue
            variants[name] = dict(variant)
            if "file" in variant:
                variants[name]["file"] = str(folder / variant["file"])
        if "variant_of" in manifest:
            additions.append((folder, manifest["variant_of"], variants))
        elif folder.name in features:
            print(f"features: leaving out {folder}: there is a feature of that name; "
                  "use `variant_of` to add to it", file=sys.stderr)
        elif folder.parent != SHELL_DIR / "features" and not by_settings(manifest):
            # The shell has a place only for its own: it would be offered and do nothing.
            print(f"features: leaving out {folder}: the shell has no place for its files; use `variant_of` "
                  "to add to a feature, or make it an extension (docs/extensions.md)", file=sys.stderr)
        else:
            features[folder.name] = {
                "title": manifest["title"],
                "summary": manifest.get("summary", ""),
                "area": manifest.get("area", "Other"),
                "since": manifest.get("since", ""),
                "default": manifest.get("default", ""),
                "brings": manifest.get("brings", {}),
                "variants": variants,
            }
    for folder, name, variants in additions:
        if name not in features:
            print(f"features: leaving out {folder}: there is no feature \"{name}\"", file=sys.stderr)
            continue
        own = features[name]["variants"]
        if by_settings(features[name]) != any("set" in variant for variant in variants.values()):
            print(f"features: leaving out {folder}: its variants are of another kind than \"{name}\"'s", file=sys.stderr)
            continue
        for variant_name, variant in variants.items():
            if variant_name in own:
                print(f"features: leaving out \"{variant_name}\" of {folder}: \"{name}\" has one", file=sys.stderr)
            else:
                own[variant_name] = variant
    return features


def by_settings(feature):
    """Whether the feature's variants are ordinary settings (`set`)."""
    return any("set" in variant for variant in feature["variants"].values())


def changes_for(name, feature, variant):
    """The settings that make `variant` hold: {table: {key: value}}."""
    if by_settings(feature):
        return feature["variants"][variant]["set"]
    return {"features": {name: variant}}


def chosen_variant(name, feature, config):
    """The variant that holds under `config`; "" if the settings match none,
    as when one was changed by itself in the Settings window."""
    if by_settings(feature):
        for variant_name, variant in feature["variants"].items():
            if all(config.get(table, {}).get(key) == value
                   for table, keys in variant["set"].items() for key, value in keys.items()):
                return variant_name
        return ""
    chosen = config.get("features", {}).get(name)
    return chosen if chosen in feature["variants"] else feature["default"]


def unmet_need(variant, theme, config, features):
    """Why `variant` would do nothing in a desktop of these settings and this
    theme (the theme.toml's tables), as a sentence; "" if nothing is missing."""
    needs = variant.get("needs", {})
    for place, wanted in needs.get("theme", {}).items():
        held = theme
        for key in place.split("."):
            held = held.get(key) if isinstance(held, dict) else None
        if held is None or (wanted is not True and held != wanted):
            return needs["because"]
    for name, wanted in needs.get("features", {}).items():
        feature = features.get(name)
        allowed = [one for one in (wanted if isinstance(wanted, list) else [wanted])
                   if feature is not None and one in feature["variants"]]
        if not allowed:
            return f"It needs the feature “{name}”, which is not there."
        if chosen_variant(name, feature, config) not in allowed:
            titles = " or ".join(f"“{feature['variants'][one]['title']}”" for one in allowed)
            return f"It needs {feature['title']} to be {titles}."
    if needs.get("system") == "clearstem":
        from font_rendering import clearstem_missing_reason

        reason = clearstem_missing_reason()
        if reason:
            return reason
    return ""


def version_key(version):
    return tuple(int(part) for part in version.split("."))


def usual_variant(feature, version):
    """What a Mac of that version did as it came: the variant with the
    latest `usual_from` up to then. "" if the feature does not say."""
    known = []
    for name, variant in feature["variants"].items():
        usual = variant.get("usual_from", [])
        for start in usual if isinstance(usual, list) else [usual]:
            if version_key(start) <= version_key(version):
                known.append((version_key(start), name))
    return max(known)[1] if known else ""


def settings_as_in(version, config, theme):
    """The settings that have a desktop of `config` and this theme (the
    theme.toml's tables) behave as Macs of that version did, as far as the
    theme can."""
    features = load_features()
    changes = {}
    for name, feature in features.items():
        variant = usual_variant(feature, version)
        if variant and variant != chosen_variant(name, feature, config):
            changes = laid_over(changes, changes_for(name, feature, variant))
    # Needs are looked at last, when it is known what the others will be.
    wanted = laid_over(config, changes)
    for name, feature in features.items():
        variant = feature["variants"].get(usual_variant(feature, version))
        if variant is not None and unmet_need(variant, theme, wanted, features):
            changes = laid_over(changes, changes_for(name, feature, chosen_variant(name, feature, config)))
    return changes


def without_switched_off(config, features):
    """`config` without the keys and gestures for actions only a feature
    that is off could carry out."""
    gone = set()
    for name, feature in features.items():
        variant = feature["variants"].get(chosen_variant(name, feature, config), {})
        if variant.get("off", False):
            gone.update(feature["brings"].get("actions", []))
    if not gone:
        return config
    return {
        **config,
        "shortcuts": {action: key for action, key in config.get("shortcuts", {}).items() if action not in gone},
        "gestures": {gesture: wish for gesture, wish in config.get("gestures", {}).items()
                     if not (isinstance(wish, str) and wish in gone)},
    }
