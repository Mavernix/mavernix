"""The App Store's back end, run by the window (store.cpp) once for each thing it does:

    app_store.py catalog ORGANISATION TOPIC [EXTENSIONS_REPOSITORY [APPS_REPOSITORY]]
    app_store.py install ORGANISATION TOPIC NAME [EXTENSIONS_REPOSITORY [APPS_REPOSITORY]]
    app_store.py remove NAME

It reports on standard output, one JSON object per line:

    {"event": "catalog", "apps": [...],       every app and extension offered ("kind" says which),
                                              see catalog.py; each also has
     "problem": "..."}                        "installed_version" and "installed_command"
                                              ("" when it isn't installed). When GitHub can't
                                              be asked, `problem` says why, and the apps are
                                              only the installed ones; otherwise it is "".
    {"event": "progress", "step": "downloading" or "installing", "fraction": 0.42}
    {"event": "done"}                         install or remove worked
    {"event": "failed", "message": "..."}     what went wrong, for the user to read

Anything else it has to say goes to standard error, which the window logs.
"""

import json
import sys
import time

import bundles
import catalog
import pkg_sources
import web

# The window redraws its progress bar at most this often.
PROGRESS_INTERVAL_SECONDS = 0.1


def report(event, **details):
    print(json.dumps({"event": event, **details}), flush=True)


def find_everything(organisation, topic, extensions_repository="", apps_repository=""):
    """(the apps, then the extensions, that the organisation offers; why some
    couldn't be read, or ""). The apps are those of repositories of their own,
    then those of `apps_repository`. Things of one name can't all be
    installed: the first is the one kept (an app of its own repository, then
    one of the apps repository, then an extension). Without a repository for
    extensions or for apps, there are none of them."""
    offered = catalog.find_apps(organisation, topic)
    problems = []
    # The apps of their own repositories still show when the rest can't be read.
    for kind, repository, find in (("apps", apps_repository, catalog.find_apps_in_repository),
                                   ("extensions", extensions_repository, catalog.find_extensions)):
        if not repository:
            continue
        try:
            found = find(organisation, repository)
        except web.StoreProblem as problem:
            problems.append(f"The {kind} couldn't be read: {problem}")
            continue
        taken = {item["name"] for item in offered}
        offered = offered + [item for item in found if item["name"] not in taken]
    return offered, " ".join(problems)


def without_missing_themes(apps):
    """(`apps` less those that ask for a theme (`requires_theme`) none of which
    is installed, {the name of each one left out: the themes it asks for}).
    An app that is installed stays in the store either way: it can still be
    opened and removed."""
    kept, left_out = [], {}
    for app in apps:
        needed = app.get("requires_theme", [])
        if needed and not any(bundles.theme_installed(name) for name in needed):
            left_out[app["name"]] = needed
        else:
            kept.append(app)
    return kept, left_out


def apps_with_installed_versions(apps):
    """`apps` (from the catalog), with what is installed added to them."""
    installed = {"app": bundles.installed_apps(), "extension": bundles.installed_extensions()}
    # An installed app or extension that is no longer offered still shows, as
    # its listing was when it was installed, so it can be opened and removed.
    # Names are shared by both kinds: an extension whose name an offered app
    # has taken stays hidden (and installed) rather than show up twice.
    offered = {app["name"] for app in apps}
    for records in installed.values():
        apps += [{**record["listing"], "icon": bundles.installed_icon(record["listing"])}
                 for name, record in records.items() if name not in offered]
        offered |= set(records)
    apps.sort(key=lambda app: app["title"].lower())
    for app in apps:
        app.setdefault("source", "mavernix")
        app.setdefault("source_label", "Mavernix")
        app.setdefault("rating", 0.0)
        record = installed[app["kind"]].get(app["name"])
        app["installed_version"] = record["version"] if record else ""
        app["installed_command"] = bundles.installed_command(app["name"], record) if record and app["kind"] == "app" else ""
    return apps


def install(organisation, topic, name, extensions_repository="", apps_repository=""):
    last_report = 0.0

    def on_progress(step, fraction):
        nonlocal last_report
        now = time.monotonic()
        if step != "downloading" or now - last_report >= PROGRESS_INTERVAL_SECONDS:
            report("progress", step=step, fraction=round(min(fraction, 1.0), 3))
            last_report = now

    if ":" in name:
        pkg_sources.install_system_package(name, on_progress)
        return

    offered, problem = find_everything(organisation, topic, extensions_repository, apps_repository)
    offered, left_out = without_missing_themes(offered)
    apps = {app["name"]: app for app in offered}
    if name in left_out:
        raise web.StoreProblem(f"{name} needs the {' or '.join(left_out[name])} theme, which isn't installed.")
    if name not in apps:
        # Better the reason something wasn't read than "not offered".
        raise web.StoreProblem(problem or f"{name} isn't offered in the App Store (anymore).")

    bundles.install(apps[name], on_progress)


def main(arguments):
    include_system = "--system" in arguments
    args = [arg for arg in arguments if arg != "--system"]
    command, *rest = args or [""]
    if command == "update_all":
        last_report = 0.0

        def on_progress(step, fraction):
            nonlocal last_report
            now = time.monotonic()
            if step != "downloading" or now - last_report >= PROGRESS_INTERVAL_SECONDS:
                report("progress", step=step, fraction=round(min(fraction, 1.0), 3))
                last_report = now

        pkg_sources.update_all_system(rest, on_progress)
        report("done")
    elif command == "update" and len(rest) == 1:
        last_report = 0.0

        def on_progress(step, fraction):
            nonlocal last_report
            now = time.monotonic()
            if step != "downloading" or now - last_report >= PROGRESS_INTERVAL_SECONDS:
                report("progress", step=step, fraction=round(min(fraction, 1.0), 3))
                last_report = now

        pkg_sources.update_system_package(rest[0], on_progress)
        report("done")
    elif command == "catalog" and len(rest) in (2, 3, 4):
        # Without GitHub (offline, or past its limit) the installed apps still
        # show, so they can be opened and removed.
        try:
            offered, problem = find_everything(*rest)
        except web.StoreProblem as error:
            offered, problem = [], str(error)
        offered, left_out = without_missing_themes(offered)
        for name, needed in left_out.items():
            print(f"app-store: leaving out {name} until the theme {' or '.join(needed)} is installed", file=sys.stderr)
        combined = apps_with_installed_versions(offered)
        if include_system:
            combined.extend(pkg_sources.load_system_catalog())
            combined.sort(key=lambda app: app["title"].lower())
        report("catalog", apps=combined, problem=problem)
    elif command == "install" and len(rest) in (3, 4, 5):
        install(*rest)
        report("done")
    elif command == "remove" and len(rest) == 1:
        if ":" in rest[0]:
            pkg_sources.remove_system_package(rest[0], lambda step, frac: report("progress", step=step, fraction=round(frac, 3)))
        else:
            bundles.remove(*rest)
        report("done")
    elif command == "search" and len(rest) == 1:
        report("search", apps=pkg_sources.search_aur(rest[0]))
    else:
        print(__doc__, file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv[1:]))
    except web.StoreProblem as problem:
        report("failed", message=str(problem))
        sys.exit(1)
