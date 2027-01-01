"""Populate <theme_output>/app-assets/ from an unpacked macOS installer root
and the theme's already-generated images/ directory.

Zero Apple assets are shipped in the Mavernix repository; every icon and
caption button placed into app-assets/ is derived directly from the user's
own macOS installer when the Theme Installer runs.
"""

from __future__ import annotations

import re
import shutil
import subprocess
import tempfile
from io import BytesIO
from pathlib import Path
from typing import Callable

from PIL import Image

ICNS_PNG_TYPES: dict[bytes, int] = {
    b"icp4": 16,
    b"icp5": 32,
    b"icp6": 64,
    b"ic07": 128,
    b"ic08": 256,
    b"ic09": 512,
    b"ic10": 1024,
    b"ic11": 32,
    b"ic12": 64,
    b"ic13": 256,
    b"ic14": 512,
}


def _extract_icns_from_bytes(data: bytes, wanted_size: int = 128) -> Image.Image | None:
    """Reads the closest PNG element >= wanted_size from raw .icns bytes."""
    best: bytes | None = None
    best_size = 0
    pos = 8
    while pos + 8 <= len(data):
        kind = data[pos:pos + 4]
        length = int.from_bytes(data[pos + 4:pos + 8], "big")
        if length < 8:
            break
        payload = data[pos + 8:pos + length]
        sz = ICNS_PNG_TYPES.get(kind, 0)
        if sz and payload.startswith(b"\x89PNG\r\n\x1a\n"):
            if sz >= wanted_size and (best is None or sz < best_size):
                best = payload
                best_size = sz
            elif best is None or sz > best_size:
                best = payload
                best_size = sz
        pos += length
    if best is not None:
        return Image.open(BytesIO(best)).convert("RGBA")
    return None


def _unwrap_icns_element(data: bytes, element_type: bytes) -> bytes | None:
    """Returns a nested .icns container (e.g. b'sbpp') as standalone .icns bytes."""
    pos = 8
    while pos + 8 <= len(data):
        kind = data[pos:pos + 4]
        length = int.from_bytes(data[pos + 4:pos + 8], "big")
        if length < 8:
            break
        if kind == element_type:
            content = data[pos + 8:pos + length]
            return b"icns" + (8 + len(content)).to_bytes(4, "big") + content
        pos += length
    return None


def extract_icns_image(icns_path: Path, wanted_size: int = 128) -> Image.Image | None:
    """Reads the closest PNG element >= wanted_size from an .icns file, falling
    back to `icns2png -x` for packed/JP2/older icon kinds used in Mojave."""
    if not icns_path.is_file():
        return None
    img = _extract_icns_from_bytes(icns_path.read_bytes(), wanted_size)
    if img is not None:
        return img
    if shutil.which("icns2png") is None:
        return None
    with tempfile.TemporaryDirectory() as td:
        subprocess.run(
            ["icns2png", "-x", "-o", td, str(icns_path)],
            capture_output=True, text=True,
        )
        candidates: list[tuple[int, Path]] = []
        for pic in Path(td).glob("*.png"):
            m = re.search(r"_(\d+)x(\d+)x32\.png$", pic.name)
            if m and m.group(1) == m.group(2):
                candidates.append((int(m.group(1)), pic))
        if not candidates:
            return None
        ge = [c for c in candidates if c[0] >= wanted_size]
        best = min(ge, key=lambda c: c[0]) if ge else max(candidates, key=lambda c: c[0])
        with Image.open(best[1]) as im:
            return im.convert("RGBA")

CORETYPES_RESOURCES = "System/Library/CoreServices/CoreTypes.bundle/Contents/Resources"

FOLDER_ICNS: dict[str, str] = {
    "applications": "ApplicationsFolderIcon.icns",
    "desktop": "DesktopFolderIcon.icns",
    "documents": "DocumentsFolderIcon.icns",
    "downloads": "DownloadsFolder.icns",
    "generic": "GenericFolderIcon.icns",
    "home": "HomeFolderIcon.icns",
    "library": "LibraryFolderIcon.icns",
    "movies": "MovieFolderIcon.icns",
    "music": "MusicFolderIcon.icns",
    "pictures": "PicturesFolderIcon.icns",
    "public": "PublicFolderIcon.icns",
    "sites": "SitesFolderIcon.icns",
    "utilities": "UtilitiesFolder.icns",
}

SIDEBAR_ICNS: dict[str, str] = {
    "airdrop": "SidebarAirDrop.icns",
    "applications": "SidebarApplicationsFolder.icns",
    "computer": "SidebariMac.icns",
    "desktop": "SidebarDesktopFolder.icns",
    "disc": "SidebarOpticalDisk.icns",
    "display": "SidebarDisplay.icns",
    "documents": "SidebarDocumentsFolder.icns",
    "downloads": "SidebarDownloadsFolder.icns",
    "eject": "EjectMediaIcon.icns",
    "folder": "SidebarGenericFolder.icns",
    "harddisk": "SidebarInternalDisk.icns",
    "home": "SidebarHomeFolder.icns",
    "movies": "SidebarMoviesFolder.icns",
    "music": "SidebarMusicFolder.icns",
    "network": "SidebarNetwork.icns",
    "phone": "SidebariPhone.icns",
    "pictures": "SidebarPicturesFolder.icns",
    "recents": "SidebarRecents.icns",
    "server": "SidebarNetwork.icns",
    "smartfolder": "SidebarSmartFolder.icns",
    "timemachine": "SidebarTimeMachine.icns",
    "trash": "SidebarTrash.icns",
    "utilities": "SidebarUtilitiesFolder.icns",
    "disk": "SidebarInternalDisk.icns",
    "externaldisk": "SidebarExternalDisk.icns",
}


def _tint_dark_glyph(src: Path, dst: Path) -> None:
    """Writes a light-tinted copy of a monochrome dark glyph for dark titlebars."""
    img = Image.open(src).convert("RGBA")
    px = img.load()
    for y in range(img.height):
        for x in range(img.width):
            r, g, b, a = px[x, y]
            if a == 0:
                continue
            lum = (r * 299 + g * 587 + b * 114) // 1000
            if lum > 200:
                px[x, y] = (0, 0, 0, a * 3 // 5)
            else:
                px[x, y] = (196, 196, 196, a)
    img.save(dst, "PNG")


def _copy_caption_buttons(images_dir: Path, app_assets: Path, is_dark: bool) -> int:
    """Copies generated traffic-light and fullscreen PNGs into app-assets/{aqua,finder,messages}/caption/."""
    count = 0
    patterns = ("close-*.png", "minimize-*.png", "maximize-*.png", "fullscreen-*.png")
    sources: list[Path] = []
    for pat in patterns:
        sources.extend(sorted(images_dir.glob(pat)))
    if not sources:
        return 0
    fs_1x = images_dir / "fullscreen-normal.png"
    fs_2x = images_dir / "fullscreen-normal@2x.png"
    for target in ("aqua", "finder", "messages"):
        dest = app_assets / target / "caption"
        dest.mkdir(parents=True, exist_ok=True)
        dest_dark = dest / "dark"
        if is_dark or fs_1x.is_file() or fs_2x.is_file():
            dest_dark.mkdir(parents=True, exist_ok=True)
        for src in sources:
            shutil.copy2(src, dest / src.name)
            count += 1
            if is_dark:
                shutil.copy2(src, dest_dark / src.name)
                count += 1
        for src, alias in ((fs_1x, "fullscreen.png"), (fs_2x, "fullscreen@2x.png")):
            if src.is_file():
                shutil.copy2(src, dest / alias)
                count += 1
                _tint_dark_glyph(src, dest_dark / alias)
                count += 1
    return count


def _extract_folder_icons(
    root: Path,
    app_assets: Path,
    prefix: str,
    extract_icns_fn: Callable[[Path, int], Image.Image | None],
) -> int:
    """Extracts Finder folder icons (1x 128px + @2x 256px) from CoreTypes.bundle."""
    count = 0
    core_dir = root / CORETYPES_RESOURCES
    if not core_dir.is_dir():
        return 0
    dest = app_assets / "finder" / "art"
    dest.mkdir(parents=True, exist_ok=True)
    for name, icns_name in FOLDER_ICNS.items():
        icns = core_dir / icns_name
        if not icns.is_file():
            continue
        img2 = extract_icns_fn(icns, 256)
        if img2 is None:
            continue
        if img2.size != (256, 256):
            img2 = img2.resize((256, 256), Image.LANCZOS)
        img1 = img2.resize((128, 128), Image.LANCZOS)
        # Finder maps Sea Lion (design=1) to "mav-folder-*" and Snow Leopard
        # (design=0) to "sl-folder-*"; write both when building Sea Lion.
        prefixes = ("sl", "mav") if prefix == "sl" else (prefix,)
        for p in prefixes:
            img1.save(dest / f"{p}-folder-{name}.png", "PNG")
            img2.save(dest / f"{p}-folder-{name}@2x.png", "PNG")
            count += 2
    return count


def _center_in_canvas(img: Image.Image, canvas_size: int) -> Image.Image:
    """Centers `img` on a transparent square canvas, scaling down only if larger."""
    out = Image.new("RGBA", (canvas_size, canvas_size), (0, 0, 0, 0))
    work = img.copy()
    if work.width > canvas_size or work.height > canvas_size:
        work.thumbnail((canvas_size, canvas_size), Image.LANCZOS)
    x = (canvas_size - work.width) // 2
    y = (canvas_size - work.height) // 2
    out.paste(work, (x, y), work)
    return out


def _extract_sidebar_icons(
    root: Path,
    app_assets: Path,
    prefix: str,
    extract_icns_fn: Callable[[Path, int], Image.Image | None],
) -> int:
    """Extracts Finder sidebar glyphs (1x 16px + @2x 32px) from CoreTypes.bundle.

    On Mavericks/Sea Lion (`prefix == "sl"`), each Sidebar*.icns stores a black
    template at the top level and the real blue-grey engraved Finder set inside
    a nested `sbpp` element. Unwrapping `sbpp` and preserving its native padding
    matches real Mavericks instead of stretching black glyphs edge-to-edge.
    """
    count = 0
    core_dir = root / CORETYPES_RESOURCES
    if not core_dir.is_dir():
        return 0
    dest = app_assets / "finder" / "sidebar"
    dest.mkdir(parents=True, exist_ok=True)
    for name, icns_name in SIDEBAR_ICNS.items():
        icns = core_dir / icns_name
        if not icns.is_file() and name == "applications":
            alt = core_dir / "SidebarAppsFolder.icns"
            if alt.is_file():
                icns = alt
        if not icns.is_file():
            continue
        img1: Image.Image | None = None
        img2: Image.Image | None = None
        raw = icns.read_bytes()
        sbpp = _unwrap_icns_element(raw, b"sbpp")
        if prefix == "sl" and sbpp is not None:
            got2 = _extract_icns_from_bytes(sbpp, 32)
            got1 = _extract_icns_from_bytes(sbpp, 16)
            if got2 is not None:
                img2 = _center_in_canvas(got2, 32)
                img1 = _center_in_canvas(got1, 16) if got1 is not None else img2.resize((16, 16), Image.LANCZOS)
        if img2 is None:
            got2 = extract_icns_fn(icns, 32)
            if got2 is None and sbpp is not None:
                # Some macOS versions store Sidebar*.icns artwork only inside nested sbpp.
                got2 = _extract_icns_from_bytes(sbpp, 32)
                if got2 is None and shutil.which("icns2png"):
                    with tempfile.TemporaryDirectory() as td:
                        tmp_icns = Path(td) / "sbpp.icns"
                        tmp_icns.write_bytes(sbpp)
                        got2 = extract_icns_fn(tmp_icns, 32)
            if got2 is None:
                continue
            if got2.size != (32, 32):
                got2 = got2.resize((32, 32), Image.LANCZOS)
            img2 = got2
            img1 = got2.resize((16, 16), Image.LANCZOS)
        # Write both unprefixed (Sea Lion / fallback) and moj-prefixed (Mojave)
        out_name = f"{prefix}-{name}" if prefix == "moj" else name
        img1.save(dest / f"{out_name}.png", "PNG")
        img2.save(dest / f"{out_name}@2x.png", "PNG")
        count += 2
        if prefix == "moj" and not (dest / f"{name}.png").exists():
            img1.save(dest / f"{name}.png", "PNG")
            img2.save(dest / f"{name}@2x.png", "PNG")
            count += 2
    return count


def _mirror_generated_app_art(images_dir: Path, app_assets: Path) -> int:
    """Copies toolbar/app PNGs extracted under images/apps/ into the exact
    app-assets/ subdirectories that Aqua, Finder, Mail, Notes, iCal, and iTunes read.
    """
    apps_dir = images_dir / "apps"
    if not apps_dir.is_dir():
        return 0
    count = 0
    aqua_art = app_assets / "aqua" / "art"
    aqua_art.mkdir(parents=True, exist_ok=True)

    # Top-level PNGs (if any) go into aqua/art/.
    for src in sorted(apps_dir.glob("*.png")):
        shutil.copy2(src, aqua_art / src.name)
        count += 1

    # Subdirectories map to each app's expected Theme::assetPath() folder.
    direct_subdirs = {"mail": "mail", "ical": "ical", "itunes": "itunes", "music": "itunes"}
    for subdir in sorted(p for p in apps_dir.iterdir() if p.is_dir()):
        if subdir.name in direct_subdirs:
            target_name = direct_subdirs[subdir.name]
            dest = app_assets / target_name
            dest.mkdir(parents=True, exist_ok=True)
            for src in sorted(subdir.glob("*.png")):
                shutil.copy2(src, dest / src.name)
                count += 1
            # iTunes Display.cpp loads "itunes/moj-<name>.png" and sets DPR=2,
            # so promote "@2x.png" files to the unsuffixed filename.
            if target_name == "itunes":
                for src in sorted(subdir.glob("moj-*@2x.png")):
                    base = src.name.replace("@2x.png", ".png")
                    shutil.copy2(src, dest / base)
                    count += 1
            continue

        # activity-monitor, font-book, preview, notes, textedit -> aqua/art/
        for src in sorted(subdir.glob("*.png")):
            shutil.copy2(src, aqua_art / src.name)
            count += 1
            # TextEdit's Ruler.cpp asks for "mav-align-*" / "mav-list" while
            # make_theme.py writes "align-*" / "list".
            if subdir.name == "textedit" and not src.name.startswith("mav-"):
                shutil.copy2(src, aqua_art / f"mav-{src.name}")
                count += 1
            # NotesApp.cpp reads ml-leather / ml-torn from app-assets/notes/.
            if subdir.name == "notes" and src.name.startswith("ml-"):
                notes_dest = app_assets / "notes"
                notes_dest.mkdir(parents=True, exist_ok=True)
                shutil.copy2(src, notes_dest / src.name)
                count += 1
    return count


def _extract_classic_linen(root: Path, images_dir: Path, app_assets: Path) -> int:
    """Copies Mountain Lion / Sea Lion linen background tiles into classic-images/
    when present in the unpacked installer or generated images/.
    """
    dest = app_assets / "classic-images"
    candidates = [
        ("linen.png", [
            root / "System/Library/CoreServices/NotificationCenter.app/Contents/Resources/linen.png",
            root / "System/Library/CoreServices/NotificationCenter.app/Contents/Resources/linen.tiff",
            images_dir / "app_grid" / "folder-tile.png",
        ]),
        ("linen@2x.png", [
            root / "System/Library/CoreServices/NotificationCenter.app/Contents/Resources/linen@2x.png",
            images_dir / "app_grid" / "folder-tile@2x.png",
        ]),
        ("list-linen.png", [
            root / "System/Library/CoreServices/NotificationCenter.app/Contents/Resources/linen.png",
            images_dir / "app_grid" / "folder-tile.png",
        ]),
    ]
    count = 0
    for out_name, srcs in candidates:
        target = dest / out_name
        if target.exists():
            continue
        for src in srcs:
            if not src.is_file():
                continue
            dest.mkdir(parents=True, exist_ok=True)
            if src.suffix.lower() == ".tiff":
                Image.open(src).convert("RGBA").save(target, "PNG")
            else:
                shutil.copy2(src, target)
            count += 1
            break
    return count


def populate_app_assets(
    root: Path,
    images_dir: Path,
    output_dir: Path,
    *,
    design_prefix: str,
    is_dark: bool,
    extract_icns_fn: Callable[[Path, int], Image.Image | None] | None = None,
) -> int:
    """Populates <output_dir>/app-assets/ directly from the unpacked installer root
    and already-generated theme images/. Returns the total number of files written.
    """
    if extract_icns_fn is None:
        extract_icns_fn = extract_icns_image
    app_assets = output_dir / "app-assets"
    app_assets.mkdir(parents=True, exist_ok=True)
    total = 0
    total += _copy_caption_buttons(images_dir, app_assets, is_dark)
    total += _extract_folder_icons(root, app_assets, design_prefix, extract_icns_fn)
    total += _extract_sidebar_icons(root, app_assets, design_prefix, extract_icns_fn)
    total += _mirror_generated_app_art(images_dir, app_assets)
    if design_prefix == "sl":
        total += _extract_classic_linen(root, images_dir, app_assets)
    return total
