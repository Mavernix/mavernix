"""What the App Store offers: the apps a GitHub organisation publishes.

An app is a repository of the organisation that carries the app topic (both
come from the desktop config's [app_store]). Everything the store shows comes
from the repository's latest release:

    mavernix-app.toml     the listing: name, description, icon, screenshots,
                          and where the program is inside the bundle
    the files it names    the icon and screenshots
    NAME-x86_64.tar.gz    the bundle the store installs (for this machine's
                          processor, as `uname -m` names it)

Extensions (docs/extensions.md) are offered from one repository of the
organisation. Its latest release brings:

    extensions.toml       the list: a table for each extension (name, summary,
                          version, icon, ...), see read_extension_index()
    the files it names    the icons and screenshots
    NAME.tar.gz           each extension's folder, in a folder called NAME/

Apps can also come from one repository of the organisation (a monorepo), the
same way. Its latest release brings:

    apps.toml             the list: a table for each app, with what a
                          mavernix-app.toml says and a `version`; see
                          read_app_index()
    the files it names    the icons and screenshots
    NAME-x86_64.tar.gz    each app's bundle, as for an app of its own repository

How to publish an app is in docs/app-store.md.
"""

import platform
import re
import sys
import tomllib
from pathlib import Path

import web

LISTING_FILE = "mavernix-app.toml"

# What a listing must say, and what it may. Without an icon, the store shows
# the icon theme's plain program.
REQUIRED_KEYS = ("title", "summary", "command", "desktop_entry")
OPTIONAL_TEXT_KEYS = ("description", "category", "developer", "license", "icon", "icon_name")
# `icon_name` is a name in the icon theme (mavernix-textedit): the store and the
# installed app show the theme's icon of that name where the theme has one,
# and the listing's icon otherwise (bundles.py). `fallback_icon_names` are more
# names in the icon theme, tried in order where there is neither (a system icon
# for that kind of program: accessories-text-editor, utilities-terminal ...).
# An app made for a look may say which theme (or any of several) it needs; the
# store leaves it out while none of them is installed (app_store.py).


APP_INDEX_FILE = "apps.toml"
EXTENSION_INDEX_FILE = "extensions.toml"
EXTENSION_REQUIRED_KEYS = ("title", "summary", "version")
# An extension's name and version end up in file names, so they can't hold a
# slash or start with a dot.
SAFE_NAME = re.compile(r"[A-Za-z0-9][A-Za-z0-9_.-]*")


def bundle_name(app_name):
    return f"{app_name}-{platform.machine()}.tar.gz"


def extension_bundle_name(extension_name):
    # Extensions are QML and small programs, the same on every processor.
    return f"{extension_name}.tar.gz"


def read_listing(text, source):
    """The listing in `text` (a mavernix-app.toml), checked; `source` names it in problems."""
    try:
        listing = tomllib.loads(text)
    except tomllib.TOMLDecodeError as error:
        raise web.StoreProblem(f"{source} isn't valid TOML: {error}.") from error
    check_listing(listing, source)
    return listing


def check_listing(listing, source):
    """Raises a StoreProblem unless `listing` (a table) says what an app's listing must."""
    for key in REQUIRED_KEYS:
        if not isinstance(listing.get(key), str) or not listing[key].strip():
            raise web.StoreProblem(f"{source} needs a `{key}`.")
    for key in OPTIONAL_TEXT_KEYS:
        if not isinstance(listing.get(key, ""), str):
            raise web.StoreProblem(f"{source}: `{key}` has to be text.")
    screenshots = listing.get("screenshots", [])
    if not isinstance(screenshots, list) or not all(isinstance(name, str) for name in screenshots):
        raise web.StoreProblem(f"{source}: `screenshots` has to be a list of file names.")
    themes_needed(listing, source)
    fallback_icon_names(listing, source)
    if listing.get("icon_name") and not SAFE_NAME.fullmatch(listing["icon_name"]):
        raise web.StoreProblem(f"{source}: `icon_name` has to be letters, digits, . - and _.")
    # The program and its entry are opened inside the installed bundle, so
    # they may not point out of it.
    for key in ("command", "desktop_entry"):
        if Path(listing[key]).is_absolute() or ".." in Path(listing[key]).parts:
            raise web.StoreProblem(f"{source}: `{key}` has to be a path inside the bundle.")


def fallback_icon_names(listing, source="the listing"):
    """The icon theme names `listing` falls back on (`fallback_icon_names`), in order."""
    names = listing.get("fallback_icon_names", [])
    if not isinstance(names, list) or not all(isinstance(name, str) and SAFE_NAME.fullmatch(name) for name in names):
        raise web.StoreProblem(f"{source}: `fallback_icon_names` has to be a list of icon names.")
    return names


def themes_needed(listing, source="the listing"):
    """The themes `listing` asks for (`requires_theme`, a name or a list of names;
    any one of them will do): a list, empty if it asks for none."""
    needed = listing.get("requires_theme", [])
    if isinstance(needed, str):
        needed = [needed]
    if not isinstance(needed, list) or not all(isinstance(name, str) and SAFE_NAME.fullmatch(name) for name in needed):
        raise web.StoreProblem(f"{source}: `requires_theme` has to be a theme's name, or a list of them.")
    return needed


def read_app_index(text, source):
    """{name: its entry} from the list in `text` (an apps.toml), checked. An
    entry that isn't usable is left out, with the reason on standard error."""
    try:
        index = tomllib.loads(text)
    except tomllib.TOMLDecodeError as error:
        raise web.StoreProblem(f"{source} isn't valid TOML: {error}.") from error

    entries = {}
    for name, entry in index.items():
        try:
            if not SAFE_NAME.fullmatch(name):
                raise web.StoreProblem("its name has to be letters, digits, - and _")
            if not isinstance(entry, dict):
                raise web.StoreProblem("it has to be a table")
            check_listing(entry, "it")
            if not isinstance(entry.get("version"), str) or not SAFE_NAME.fullmatch(entry["version"]):
                raise web.StoreProblem("it needs a `version` of letters, digits, . - and _")
        except web.StoreProblem as problem:
            print(f"app-store: leaving out the app {name}: {str(problem).rstrip('.')}.", file=sys.stderr)
            continue
        entries[name] = entry
    return entries


def read_extension_index(text, source):
    """{name: its entry} from the list in `text` (an extensions.toml), checked.
    An entry that isn't usable is left out, with the reason on standard error."""
    try:
        index = tomllib.loads(text)
    except tomllib.TOMLDecodeError as error:
        raise web.StoreProblem(f"{source} isn't valid TOML: {error}.") from error

    entries = {}
    for name, entry in index.items():
        try:
            if not SAFE_NAME.fullmatch(name):
                raise web.StoreProblem("its name has to be letters, digits, - and _")
            if not isinstance(entry, dict):
                raise web.StoreProblem("it has to be a table")
            for key in EXTENSION_REQUIRED_KEYS:
                if not isinstance(entry.get(key), str) or not entry[key].strip():
                    raise web.StoreProblem(f"it needs a `{key}`")
            if not SAFE_NAME.fullmatch(entry["version"]):
                raise web.StoreProblem("its `version` has to be letters, digits, . - and _")
            for key in OPTIONAL_TEXT_KEYS:
                if not isinstance(entry.get(key, ""), str):
                    raise web.StoreProblem(f"`{key}` has to be text")
            screenshots = entry.get("screenshots", [])
            if not isinstance(screenshots, list) or not all(isinstance(file, str) for file in screenshots):
                raise web.StoreProblem("`screenshots` has to be a list of file names")
        except web.StoreProblem as problem:
            print(f"app-store: leaving out the extension {name}: {problem}", file=sys.stderr)
            continue
        entries[name] = entry
    return entries


def latest_release_of_repository(organisation, repository_name):
    """The latest release of the organisation's repository `repository_name`,
    or None if it has none yet. A repository that isn't there is a StoreProblem."""
    repository = f"{organisation}/{repository_name}"
    try:
        return web.get_json(f"repos/{repository}/releases/latest")
    except web.StoreProblem as problem:
        if problem.status != 404:
            raise
        # A 404 also answers for a repository that isn't there (a misspelt
        # name, or a private one), which the store shouldn't pass over quietly.
        listed = web.get_json(f"orgs/{organisation}/repos?per_page=100")
        if repository_name not in {listed_repository["name"] for listed_repository in listed}:
            raise web.StoreProblem(f"{organisation} has no repository called {repository_name}.") from problem
        return None


def find_extensions(organisation, repository_name):
    """Every extension the organisation's extensions repository offers, sorted
    by title, in the shape of find_apps()' apps (with "kind" set to
    "extension", and no command or desktop entry). There are none if the
    repository has no release yet. An extension the release can't back up is left out, with
    the reason on standard error."""
    return find_in_repository(organisation, repository_name, "extension", EXTENSION_INDEX_FILE,
                              read_extension_index, extension_bundle_name)


def find_apps_in_repository(organisation, repository_name):
    """Every app the organisation's apps repository (one repository for many
    apps) offers, sorted by title, as find_apps() gives them. There are none
    if the repository has no release yet; an app the release can't back up is
    left out, with the reason on standard error."""
    return find_in_repository(organisation, repository_name, "app", APP_INDEX_FILE,
                              read_app_index, bundle_name)


def find_in_repository(organisation, repository_name, kind, index_file_name, read_index, bundle_file_name):
    """What the latest release of the organisation's repository `repository_name`
    lists, in `index_file_name`, as things of `kind` ("app" or "extension")."""
    repository = f"{organisation}/{repository_name}"
    release = latest_release_of_repository(organisation, repository_name)
    if release is None:
        return []
    tag = release.get("tag_name")
    if not tag:
        raise web.StoreProblem(f"The latest release of {repository_name} has no tag.")
    assets = {asset["name"]: asset for asset in release.get("assets", [])}

    # The list and the pictures are kept per release: a new release fetches them anew.
    # (Extensions have always been kept in "extensions".)
    kept_in = "extensions" if kind == "extension" else f"apps-from-{web.safe_file_name(repository_name)}"
    files = web.cache_folder() / kept_in / web.safe_file_name(tag)
    index_file = fetch_release_file(assets, tag, files, index_file_name)
    index = read_index(index_file.read_text(), f"{repository_name}'s {index_file_name}")

    found = []
    for name, entry in index.items():
        try:
            bundle = assets.get(bundle_file_name(name))
            if bundle is None:
                raise web.StoreProblem(f"its release {tag} has no {bundle_file_name(name)}")
            found.append({
                "kind": kind,
                "name": name,
                "title": entry["title"],
                "summary": entry["summary"],
                "description": entry.get("description", "").strip(),
                "category": entry.get("category", ""),
                "developer": entry.get("developer", organisation),
                "license": entry.get("license", ""),
                "icon": fetch_icon(assets, tag, files, entry.get("icon", ""), f"the {kind} {name}"),
                "icon_name": entry.get("icon_name", ""),
                "fallback_icon_names": fallback_icon_names(entry),
                "screenshots": [str(fetch_release_file(assets, tag, files, file_name))
                                for file_name in entry.get("screenshots", [])],
                "command": entry.get("command", ""),
                "desktop_entry": entry.get("desktop_entry", ""),
                "requires_theme": themes_needed(entry),
                "version": entry["version"],
                "repository": f"https://github.com/{repository}",
                **release_details(release, bundle),
            })
        except (web.StoreProblem, KeyError, TypeError, ValueError, OSError) as problem:
            print(f"app-store: leaving out the {kind} {name}: {problem}", file=sys.stderr)
    return sorted(found, key=lambda item: item["title"].lower())


def find_apps(organisation, topic):
    """Every app the organisation offers, sorted by title. Repositories whose
    release can't be used are left out, with the reason on standard error."""
    repositories = web.get_json(f"orgs/{organisation}/repos?per_page=100")
    apps = []
    for repository in repositories:
        if topic not in repository.get("topics", []) or repository.get("archived"):
            continue
        try:
            apps.append(describe_app(repository))
        # One release that isn't what the store expects (a key GitHub left
        # out, a listing that isn't UTF-8) leaves out that app, not the store.
        except (web.StoreProblem, KeyError, TypeError, ValueError, OSError) as problem:
            print(f"app-store: leaving out {repository['name']}: {problem}", file=sys.stderr)
    return sorted(apps, key=lambda app: app["title"].lower())


def fetch_release_file(assets, tag, folder, file_name):
    """The file `file_name` of a release (`assets` by name, `tag` for the words
    of a problem), kept in `folder`; fetched if it isn't there yet."""
    if file_name not in assets:
        raise web.StoreProblem(f"release {tag} has no {file_name}")
    kept = folder / file_name
    if not kept.is_file():
        web.download(assets[file_name]["browser_download_url"], kept)
    return kept


def fetch_icon(assets, tag, folder, file_name, source):
    """Like fetch_release_file(), for an icon the store can do without: "" if
    `file_name` is empty or can't be fetched (the reason on standard error,
    naming `source`), and the store shows a plain one."""
    if not file_name:
        return ""
    try:
        return str(fetch_release_file(assets, tag, folder, file_name))
    except (web.StoreProblem, OSError) as problem:
        print(f"app-store: {source} gets a plain icon: {problem}", file=sys.stderr)
        return ""


def release_details(release, bundle):
    """What a listing says of its release and of `bundle`, the asset that gets installed."""
    return {
        "released": release.get("published_at", "")[:10],
        "whats_new": (release.get("body") or "").strip(),
        "bundle_url": bundle["browser_download_url"],
        "bundle_size": bundle["size"],
        # GitHub gives each file's checksum as "sha256:…"; without one, the
        # bundle can't be checked, and installing it is refused (bundles.py).
        "bundle_sha256": (bundle.get("digest") or "").removeprefix("sha256:"),
    }


def describe_app(repository):
    """What the store shows of one repository: its listing, and what its latest release brings."""
    name = repository["name"]
    try:
        release = web.get_json(f"repos/{repository['full_name']}/releases/latest")
    except web.StoreProblem as problem:
        raise web.StoreProblem(f"it has no release yet ({problem})") from problem
    assets = {asset["name"]: asset for asset in release.get("assets", [])}
    tag = release["tag_name"]
    version = tag.removeprefix("v")

    # The listing and its pictures are kept per version: a new release fetches them anew.
    files = web.cache_folder() / "apps" / name / web.safe_file_name(version)

    def release_file(file_name):
        return fetch_release_file(assets, tag, files, file_name)

    listing = read_listing(release_file(LISTING_FILE).read_text(), f"{name}'s {LISTING_FILE}")
    bundle = assets.get(bundle_name(name))
    if bundle is None:
        raise web.StoreProblem(f"its release {tag} has no {bundle_name(name)}")

    return {
        "kind": "app",
        "name": name,
        "title": listing["title"],
        "summary": listing["summary"],
        "description": listing.get("description", "").strip(),
        "category": listing.get("category", ""),
        "developer": listing.get("developer", repository["owner"]["login"]),
        "license": listing.get("license", ""),
        "icon": fetch_icon(assets, tag, files, listing.get("icon", ""), name),
        "icon_name": listing.get("icon_name", ""),
        "fallback_icon_names": fallback_icon_names(listing),
        "screenshots": [str(release_file(file_name)) for file_name in listing.get("screenshots", [])],
        "command": listing["command"],
        "desktop_entry": listing["desktop_entry"],
        "requires_theme": themes_needed(listing),
        "version": version,
        "repository": repository["html_url"],
        **release_details(release, bundle),
    }
