"""System package manager backends for the Mavernix App Store.

Detects available package managers on the host (Flatpak, Pacman, AUR via
paru/yay, APT, DNF), reads local AppStream catalogs so GUI apps are presented
with titles, categories, descriptions, icons, and screenshots, and handles
installing, updating, removing, and searching packages.
"""

import gzip
import json
import os
import re
import shutil
import subprocess
import urllib.error
import urllib.parse
import urllib.request
import xml.etree.ElementTree as ET
from pathlib import Path

import web

CATEGORY_MAP = {
    "Development": "Developer Tools",
    "IDE": "Developer Tools",
    "Debugger": "Developer Tools",
    "RevisionControl": "Developer Tools",
    "Graphics": "Graphics & Design",
    "2DGraphics": "Graphics & Design",
    "3DGraphics": "Graphics & Design",
    "Photography": "Graphics & Design",
    "VectorGraphics": "Graphics & Design",
    "RasterGraphics": "Graphics & Design",
    "AudioVideo": "Video & Audio",
    "Audio": "Video & Audio",
    "Video": "Video & Audio",
    "Music": "Video & Audio",
    "Player": "Video & Audio",
    "Recorder": "Video & Audio",
    "Game": "Games",
    "Office": "Productivity",
    "WordProcessor": "Productivity",
    "Spreadsheet": "Productivity",
    "Presentation": "Productivity",
    "Calendar": "Productivity",
    "Email": "Productivity",
    "Network": "Internet",
    "WebBrowser": "Internet",
    "InstantMessaging": "Internet",
    "FileTransfer": "Internet",
    "Education": "Education",
    "Science": "Education",
    "System": "Utilities",
    "Utility": "Utilities",
    "Settings": "Utilities",
    "TerminalEmulator": "Utilities",
    "FileManager": "Utilities",
}

TAG_RE = re.compile(r"<[^>]+>")


def detect_sources():
    """Returns ordered list of available package source ids on this machine."""
    sources = []
    if shutil.which("flatpak"):
        sources.append("flatpak")
    if shutil.which("pacman"):
        sources.append("pacman")
        if shutil.which("paru") or shutil.which("yay"):
            sources.append("aur")
    elif shutil.which("apt-get") and shutil.which("dpkg-query"):
        sources.append("apt")
    elif shutil.which("dnf") and shutil.which("rpm"):
        sources.append("dnf")
    return sources


def _aur_helper():
    for helper in ("paru", "yay"):
        if shutil.which(helper):
            return helper
    return ""


def _map_category(raw_categories):
    for cat in raw_categories:
        mapped = CATEGORY_MAP.get(cat)
        if mapped:
            return mapped
    return "Utilities"


def _clean_description(elem):
    if elem is None:
        return ""
    parts = []
    for child in elem:
        tag = child.tag.split("}")[-1]
        if tag == "p":
            txt = " ".join("".join(child.itertext()).split())
            if txt:
                parts.append(txt)
        elif tag in ("ul", "ol"):
            for li in child:
                txt = " ".join("".join(li.itertext()).split())
                if txt:
                    parts.append(f"- {txt}")
    if parts:
        return "\n\n".join(parts)
    return " ".join("".join(elem.itertext()).split())


def _run_lines(cmd, timeout=15):
    try:
        res = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)
        if res.returncode != 0:
            return []
        return [line for line in res.stdout.splitlines() if line.strip()]
    except (OSError, subprocess.SubprocessError):
        return []


def _find_cached_icon(icon_name, icon_roots):
    if not icon_name:
        return ""
    for root in icon_roots:
        for size in ("128x128", "64x64", "scalable", "48x48"):
            for ext in ("", ".png", ".svg"):
                candidate = root / size / f"{icon_name}{ext}"
                if candidate.is_file():
                    return str(candidate)
    return ""


def _preferred_langs():
    """Returns ordered preferred AppStream language codes from the process locale."""
    raw = (os.environ.get("LC_ALL") or os.environ.get("LC_MESSAGES") or os.environ.get("LANG") or "en").strip()
    raw = raw.split(".", 1)[0].split("@", 1)[0]
    if not raw or raw.upper() in ("C", "POSIX"):
        return ["en"]
    langs = [raw]
    base = raw.split("_", 1)[0]
    if base and base != raw:
        langs.append(base)
    if "en" not in langs:
        langs.append("en")
    return langs


_XML_LANG = "{http://www.w3.org/XML/1998/namespace}lang"


def _pick_localized(parent, tag, langs=None):
    """Picks the best matching child element for `tag` respecting xml:lang."""
    if parent is None:
        return None
    matches = parent.findall(tag)
    if not matches:
        return None
    if len(matches) == 1:
        return matches[0]
    preferred = langs if langs is not None else _preferred_langs()
    by_lang = {}
    untagged = None
    for el in matches:
        lang = el.attrib.get(_XML_LANG, "")
        if not lang:
            if untagged is None:
                untagged = el
        elif lang not in by_lang:
            by_lang[lang] = el
    for lang in preferred:
        if lang in by_lang:
            return by_lang[lang]
        # Match e.g. "en_US" against "en-US" or "en".
        dash = lang.replace("_", "-")
        if dash in by_lang:
            return by_lang[dash]
    # Untagged AppStream elements are always canonical English.
    if untagged is not None:
        return untagged
    return matches[0]


def _pick_text(parent, tag, langs=None):
    el = _pick_localized(parent, tag, langs)
    return (el.text or "").strip() if el is not None else ""


def _parse_appstream_file(xml_path, source, source_label, icon_roots, installed_map, updates_map, is_flatpak=False):
    apps = []
    langs = _preferred_langs()
    try:
        if str(xml_path).endswith(".gz"):
            with gzip.open(xml_path, "rb") as f:
                tree = ET.parse(f)
        else:
            tree = ET.parse(xml_path)
    except (OSError, ET.ParseError):
        return apps

    root = tree.getroot()
    origin = root.attrib.get("origin", source_label.lower())
    for comp in root.findall("component"):
        ctype = comp.attrib.get("type", "")
        if ctype not in ("desktop-application", "desktop"):
            continue
        cid = (comp.findtext("id") or "").strip()
        if not cid:
            continue
        clean_id = cid[:-8] if cid.endswith(".desktop") else cid

        pkg_id = ""
        branch = ""
        if is_flatpak:
            bundle = comp.find("bundle[@type='flatpak']")
            if bundle is not None and bundle.text:
                parts = bundle.text.strip().split("/")
                if len(parts) >= 2:
                    pkg_id = parts[1]
                    branch = parts[3] if len(parts) >= 4 else "stable"
            if not pkg_id:
                pkg_id = clean_id
        else:
            pkg_id = (comp.findtext("pkgname") or "").strip()
            if not pkg_id:
                continue

        title = _pick_text(comp, "name", langs) or clean_id
        summary = _pick_text(comp, "summary", langs)
        description = _clean_description(_pick_localized(comp, "description", langs))

        cats = [c.text.strip() for c in comp.findall("categories/category") if c.text]
        category = _map_category(cats)

        dev_parent = comp.find("developer")
        developer = _pick_text(dev_parent, "name", langs) if dev_parent is not None else ""
        if not developer:
            developer = _pick_text(comp, "developer_name", langs)
        license_str = (comp.findtext("project_license") or "").strip()

        icon_path = ""
        icon_name = ""
        for icon_el in comp.findall("icon"):
            itype = icon_el.attrib.get("type", "")
            val = (icon_el.text or "").strip()
            if not val:
                continue
            if itype == "cached" and not icon_path:
                icon_path = _find_cached_icon(val, icon_roots)
            elif itype == "stock" and not icon_name:
                icon_name = val
            elif itype == "local" and Path(val).is_file():
                icon_path = val

        if not icon_name:
            icon_name = clean_id if is_flatpak else pkg_id

        screenshots = []
        for img_el in comp.findall("screenshots/screenshot/image"):
            url = (img_el.text or "").strip()
            if url and url.startswith(("http://", "https://")) and url not in screenshots:
                screenshots.append(url)
                if len(screenshots) >= 5:
                    break

        version = ""
        released = ""
        whats_new = ""
        releases = comp.findall("releases/release")
        if releases:
            rel = releases[0]
            version = rel.attrib.get("version", "").strip()
            ts = rel.attrib.get("date", "").strip()
            if ts:
                released = ts[:10]
            whats_new = _clean_description(_pick_localized(rel, "description", langs))

        installed_ver = installed_map.get(pkg_id, "")
        update_ver = updates_map.get(pkg_id, "")
        if not version:
            version = update_ver or installed_ver or "latest"

        launch_cmd = ""
        if installed_ver:
            launch_cmd = f"flatpak run {pkg_id}" if is_flatpak else pkg_id

        apps.append({
            "name": f"{source}:{pkg_id}",
            "kind": "app",
            "source": source,
            "source_label": source_label,
            "package_id": pkg_id,
            "origin": origin,
            "branch": branch,
            "title": title,
            "summary": summary or title,
            "description": description or summary or title,
            "category": category,
            "developer": developer or source_label,
            "license": license_str,
            "version": update_ver or version,
            "installed_version": installed_ver,
            "installed_command": launch_cmd,
            "icon": icon_path,
            "icon_name": icon_name,
            "fallback_icon_names": [clean_id, pkg_id, "application-x-executable"],
            "screenshots": screenshots,
            "whats_new": whats_new,
            "released": released,
            "size": 0,
            "rating": 0.0,
        })
    return apps


def _load_flatpak():
    installed = {}
    for line in _run_lines(["flatpak", "list", "--app", "--columns=application,version"]):
        parts = line.split("\t")
        if parts:
            installed[parts[0].strip()] = parts[1].strip() if len(parts) > 1 and parts[1].strip() else "installed"

    updates = {}
    for line in _run_lines(["flatpak", "remote-ls", "--updates", "--app", "--columns=application,version"], timeout=10):
        parts = line.split("\t")
        if parts:
            updates[parts[0].strip()] = parts[1].strip() if len(parts) > 1 and parts[1].strip() else "update"

    apps = []
    seen = set()
    appstream_dirs = [
        Path("/var/lib/flatpak/appstream"),
        Path.home() / ".local/share/flatpak/appstream",
    ]
    for base in appstream_dirs:
        if not base.is_dir():
            continue
        for xml_file in base.glob("*/*/active/appstream.xml.gz"):
            icon_root = xml_file.parent / "icons"
            icon_roots = [icon_root] if icon_root.is_dir() else []
            origin = xml_file.parents[2].name
            label = "Flathub" if origin == "flathub" else f"Flatpak ({origin})"
            for app in _parse_appstream_file(xml_file, "flatpak", label, icon_roots, installed, updates, is_flatpak=True):
                if app["package_id"] not in seen:
                    seen.add(app["package_id"])
                    app["origin"] = origin
                    apps.append(app)

    # Fallback if no AppStream cache exists yet: query remote-ls.
    if not apps:
        for line in _run_lines(["flatpak", "remote-ls", "--app", "--columns=application,name,description,version,origin"], timeout=20):
            parts = line.split("\t")
            if not parts:
                continue
            app_id = parts[0].strip()
            if not app_id or app_id in seen:
                continue
            seen.add(app_id)
            title = parts[1].strip() if len(parts) > 1 and parts[1].strip() else app_id
            summary = parts[2].strip() if len(parts) > 2 else ""
            ver = parts[3].strip() if len(parts) > 3 and parts[3].strip() else "latest"
            origin = parts[4].strip() if len(parts) > 4 and parts[4].strip() else "flathub"
            inst_ver = installed.get(app_id, "")
            apps.append({
                "name": f"flatpak:{app_id}",
                "kind": "app",
                "source": "flatpak",
                "source_label": "Flathub" if origin == "flathub" else origin,
                "package_id": app_id,
                "origin": origin,
                "branch": "",
                "title": title,
                "summary": summary or title,
                "description": summary or title,
                "category": "Utilities",
                "developer": origin,
                "license": "",
                "version": updates.get(app_id) or ver,
                "installed_version": inst_ver,
                "installed_command": f"flatpak run {app_id}" if inst_ver else "",
                "icon": "",
                "icon_name": app_id,
                "fallback_icon_names": [app_id, "application-x-executable"],
                "screenshots": [],
                "whats_new": "",
                "released": "",
                "size": 0,
                "rating": 0.0,
            })
    return apps


def _load_distro_appstream(source, source_label, installed, updates):
    apps = []
    seen = set()
    xml_dirs = [
        Path("/usr/share/swcatalog/xml"),
        Path("/usr/share/app-info/xmls"),
        Path("/var/cache/swcatalog/xml"),
    ]
    icon_roots = [
        p for p in (
            Path("/usr/share/swcatalog/icons/archlinux"),
            Path("/usr/share/swcatalog/icons"),
            Path("/usr/share/app-info/icons"),
            Path("/usr/share/icons/hicolor"),
        ) if p.is_dir()
    ]
    # Include per-repo icon subfolders (e.g. /usr/share/swcatalog/icons/archlinux-extra/).
    sw_icons = Path("/usr/share/swcatalog/icons")
    if sw_icons.is_dir():
        for child in sw_icons.iterdir():
            if child.is_dir() and child not in icon_roots:
                icon_roots.append(child)

    for d in xml_dirs:
        if not d.is_dir():
            continue
        for xml_file in sorted(list(d.glob("*.xml.gz")) + list(d.glob("*.xml"))):
            for app in _parse_appstream_file(xml_file, source, source_label, icon_roots, installed, updates, is_flatpak=False):
                if app["package_id"] not in seen:
                    seen.add(app["package_id"])
                    apps.append(app)
    return apps


def _load_pacman():
    installed = {}
    for line in _run_lines(["pacman", "-Q"]):
        parts = line.split()
        if len(parts) >= 2:
            installed[parts[0]] = parts[1]

    foreign = set()
    for line in _run_lines(["pacman", "-Qm"]):
        parts = line.split()
        if parts:
            foreign.add(parts[0])

    updates = {}
    for line in _run_lines(["pacman", "-Qu"], timeout=10):
        parts = line.split()
        # Format: pkg oldver -> newver
        if len(parts) >= 4 and parts[2] == "->":
            updates[parts[0]] = parts[3]

    apps = _load_distro_appstream("pacman", "Arch", installed, updates)
    for app in apps:
        if app["package_id"] in foreign and app["installed_version"]:
            app["source"] = "aur"
            app["source_label"] = "AUR"
            app["name"] = f"aur:{app['package_id']}"
    return apps


def _load_apt():
    installed = {}
    for line in _run_lines(["dpkg-query", "-W", "-f=${Package}\t${Version}\n"]):
        parts = line.split("\t")
        if len(parts) >= 2:
            installed[parts[0]] = parts[1]
    updates = {}
    for line in _run_lines(["apt", "list", "--upgradable"], timeout=15):
        if "/" in line and "[upgradable" in line:
            pkg = line.split("/", 1)[0].strip()
            parts = line.split()
            if len(parts) >= 2:
                updates[pkg] = parts[1]
    return _load_distro_appstream("apt", "APT", installed, updates)


def _load_dnf():
    installed = {}
    for line in _run_lines(["rpm", "-qa", "--qf", "%{NAME}\t%{VERSION}-%{RELEASE}\n"]):
        parts = line.split("\t")
        if len(parts) >= 2:
            installed[parts[0]] = parts[1]
    updates = {}
    return _load_distro_appstream("dnf", "DNF", installed, updates)


def load_system_catalog():
    """Loads GUI applications from all detected package sources on this host."""
    sources = detect_sources()
    apps = []
    if "flatpak" in sources:
        apps.extend(_load_flatpak())
    if "pacman" in sources:
        apps.extend(_load_pacman())
    elif "apt" in sources:
        apps.extend(_load_apt())
    elif "dnf" in sources:
        apps.extend(_load_dnf())
    return apps


def search_aur(query, limit=25):
    """Searches the AUR RPC v5 API for packages matching `query`."""
    q = query.strip()
    if len(q) < 2 or not _aur_helper():
        return []
    installed = {}
    for line in _run_lines(["pacman", "-Qm"]):
        parts = line.split()
        if len(parts) >= 2:
            installed[parts[0]] = parts[1]

    url = f"https://aur.archlinux.org/rpc/v5/search/{urllib.parse.quote(q)}"
    try:
        req = urllib.request.Request(url, headers={"User-Agent": "mavernix-app-store"})
        with urllib.request.urlopen(req, timeout=8) as resp:
            data = json.loads(resp.read().decode("utf-8"))
    except (OSError, ValueError, urllib.error.URLError):
        return []

    results = data.get("results", [])
    results.sort(key=lambda r: float(r.get("Popularity", 0.0)), reverse=True)
    out = []
    for item in results[:limit]:
        pkg = item.get("Name", "")
        if not pkg:
            continue
        ver = item.get("Version", "latest")
        votes = int(item.get("NumVotes", 0))
        rating = min(5.0, round(3.0 + min(2.0, votes / 50.0), 1)) if votes > 0 else 0.0
        inst_ver = installed.get(pkg, "")
        out.append({
            "name": f"aur:{pkg}",
            "kind": "app",
            "source": "aur",
            "source_label": "AUR",
            "package_id": pkg,
            "origin": "aur",
            "branch": "",
            "title": pkg,
            "summary": item.get("Description") or pkg,
            "description": item.get("Description") or pkg,
            "category": "Utilities",
            "developer": item.get("Maintainer") or "AUR",
            "license": "",
            "version": ver,
            "installed_version": inst_ver,
            "installed_command": pkg if inst_ver else "",
            "icon": "",
            "icon_name": pkg,
            "fallback_icon_names": [pkg, "system-software-install", "application-x-executable"],
            "screenshots": [],
            "whats_new": "",
            "released": "",
            "size": 0,
            "rating": rating,
        })
    return out


def _run_with_progress(cmd, step_name, on_progress):
    import sys
    print(f"app-store: running {' '.join(cmd)}", file=sys.stderr, flush=True)
    on_progress(step_name, 0.1)
    proc = subprocess.Popen(
        cmd,
        stdin=subprocess.DEVNULL,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        bufsize=1,
    )
    pct_re = re.compile(r"(\d{1,3})%")
    tail = []
    last_frac = 0.1
    assert proc.stdout is not None
    for line in proc.stdout:
        stripped = line.strip()
        if stripped:
            tail.append(stripped)
            if len(tail) > 20:
                tail.pop(0)
        m = pct_re.search(line)
        if m:
            frac = max(last_frac, min(0.95, int(m.group(1)) / 100.0))
            last_frac = frac
            on_progress(step_name, frac)
    rc = proc.wait()
    if rc != 0:
        detail = tail[-1] if tail else f"command exited with {rc}"
        raise web.StoreProblem(detail)
    on_progress(step_name, 1.0)


def install_system_package(name, on_progress, origin="flathub"):
    source, _, pkg_id = name.partition(":")
    if not pkg_id:
        raise web.StoreProblem(f"Invalid system package identifier: {name}")

    if source == "flatpak":
        cmd = ["flatpak", "install", "-y", "--noninteractive"]
        if origin:
            cmd.append(origin)
        cmd.append(pkg_id)
        _run_with_progress(cmd, "installing", on_progress)
    elif source == "pacman":
        _run_with_progress(["pkexec", "pacman", "-S", "--noconfirm", "--needed", pkg_id], "installing", on_progress)
    elif source == "aur":
        helper = _aur_helper()
        if not helper:
            raise web.StoreProblem("No AUR helper (paru or yay) is installed.")
        _run_with_progress([helper, "--sudo", "pkexec", "-S", "--noconfirm", pkg_id], "installing", on_progress)
    elif source == "apt":
        _run_with_progress(["pkexec", "apt-get", "install", "-y", pkg_id], "installing", on_progress)
    elif source == "dnf":
        _run_with_progress(["pkexec", "dnf", "install", "-y", pkg_id], "installing", on_progress)
    else:
        raise web.StoreProblem(f"Unsupported package source: {source}")


def update_system_package(name, on_progress, origin="flathub"):
    """Updates a single system package cleanly."""
    source, _, pkg_id = name.partition(":")
    if not pkg_id:
        raise web.StoreProblem(f"Invalid system package identifier: {name}")

    if source == "flatpak":
        _run_with_progress(["flatpak", "update", "-y", "--noninteractive", pkg_id], "installing", on_progress)
    elif source == "pacman":
        # Avoid partial upgrades on Arch: sync and upgrade cleanly via pacman -Syu.
        _run_with_progress(["pkexec", "pacman", "-Syu", "--noconfirm"], "installing", on_progress)
    elif source == "aur":
        helper = _aur_helper()
        if not helper:
            raise web.StoreProblem("No AUR helper (paru or yay) is installed.")
        _run_with_progress([helper, "--sudo", "pkexec", "-Syu", "--noconfirm", pkg_id], "installing", on_progress)
    elif source == "apt":
        _run_with_progress(["pkexec", "apt-get", "install", "--only-upgrade", "-y", pkg_id], "installing", on_progress)
    elif source == "dnf":
        _run_with_progress(["pkexec", "dnf", "upgrade", "-y", pkg_id], "installing", on_progress)
    else:
        raise web.StoreProblem(f"Unsupported package source: {source}")


def update_all_system(names, on_progress):
    """Updates all pending system packages in a single command per backend."""
    sources = {n.partition(":")[0] for n in names if ":" in n}
    if not sources:
        return
    steps = []
    if "flatpak" in sources:
        steps.append(["flatpak", "update", "-y", "--noninteractive"])
    if "aur" in sources:
        helper = _aur_helper()
        if helper:
            steps.append([helper, "--sudo", "pkexec", "-Syu", "--noconfirm"])
        elif "pacman" in sources:
            steps.append(["pkexec", "pacman", "-Syu", "--noconfirm"])
    elif "pacman" in sources:
        steps.append(["pkexec", "pacman", "-Syu", "--noconfirm"])
    if "apt" in sources:
        steps.append(["pkexec", "apt-get", "upgrade", "-y"])
    if "dnf" in sources:
        steps.append(["pkexec", "dnf", "upgrade", "-y"])

    if not steps:
        raise web.StoreProblem("No supported package manager found for updates.")
    count = len(steps)
    for i, cmd in enumerate(steps):
        def scaled(step, frac, idx=i):
            on_progress(step, (idx + frac) / count)
        _run_with_progress(cmd, "installing", scaled)


def remove_system_package(name, on_progress):
    source, _, pkg_id = name.partition(":")
    if not pkg_id:
        raise web.StoreProblem(f"Invalid system package identifier: {name}")

    if source == "flatpak":
        _run_with_progress(["flatpak", "uninstall", "-y", "--noninteractive", pkg_id], "installing", on_progress)
    elif source in ("pacman", "aur"):
        _run_with_progress(["pkexec", "pacman", "-Rns", "--noconfirm", pkg_id], "installing", on_progress)
    elif source == "apt":
        _run_with_progress(["pkexec", "apt-get", "remove", "-y", pkg_id], "installing", on_progress)
    elif source == "dnf":
        _run_with_progress(["pkexec", "dnf", "remove", "-y", pkg_id], "installing", on_progress)
    else:
        raise web.StoreProblem(f"Unsupported package source: {source}")
