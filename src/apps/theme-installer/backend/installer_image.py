"""Reads the installer: finds its parts, checks them, and takes out
only the files the theme needs.

The installer comes as "Install OS X Mavericks.app", its InstallESD.dmg, or a
disk image of either. Inside are BaseSystem.dmg and Packages/NAME.pkg (xar
archives whose "Payload" is a bzip2-compressed cpio archive). 7-Zip reads the
whole of a disk image each time it opens one, so the parts are copied out
together, in one pass; each is then mined for the files in needed-files.txt
and deleted. Nothing from the installer is ever run.

The files taken are checked, not the parts around them: a part's bytes change
when it is signed anew, its files do not. A file the generators read by
position (DECODED_BY_POSITION) must be the one they were made for; any other
file may differ, and the theme is then made from what the installer has.
"""

import fnmatch
import hashlib
import lzma
import os
import re
import shutil
import subprocess
import threading
from dataclasses import dataclass
from pathlib import Path

# Sea Lion defaults (used when a look omits [parts] in look.toml).
PARTS = {
    "BaseSystem": "BaseSystem.dmg",
    "BaseSystemBinaries": "Packages/BaseSystemBinaries.pkg",
    "Essentials": "Packages/Essentials.pkg",
    "AdditionalEssentials": "Packages/AdditionalEssentials.pkg",
    "MediaFiles": "Packages/MediaFiles.pkg",
}

PART_ORDER = ["BaseSystem", "BaseSystemBinaries", "Essentials", "AdditionalEssentials", "MediaFiles"]

PBZX_MAGIC = b"pbzx"
XZ_MAGIC = b"\xfd7zXZ\x00"
BZIP2_MAGIC = b"BZh"
GZIP_MAGIC = b"\x1f\x8b"

# Files the decoders read by picture number or offset: in another version the
# same numbers would name other pictures.
DECODED_BY_POSITION = {
    "System/Library/PrivateFrameworks/CoreUI.framework/Versions/A/Resources/ArtFile.bin",
    "System/Library/PrivateFrameworks/CoreUI.framework/Versions/A/Resources/ArtFile200.bin",
    "System/Library/PrivateFrameworks/CoreUI.framework/Versions/A/Resources/SArtFile.bin",
    "System/Library/PrivateFrameworks/ProKit.framework/Versions/A/Resources/ProThemeBits.car",
    "Applications/iTunes.app/Contents/Resources/iTunes.rsrc",
    "Applications/iTunes.app/Contents/Resources/Images.rsrc",
    "Applications/iTunes.app/Contents/Resources/Images2.rsrc",
}


def look_parts(look):
    """Returns (parts_dict, part_order_list) for a look.toml table."""
    if look and "parts" in look:
        parts = dict(look["parts"])
        order = list(look.get("part_order", parts.keys()))
        return parts, order
    return dict(PARTS), list(PART_ORDER)


# 7-Zip's switch that leaves out alternate streams: otherwise it writes a
# file's HFS+ extended attributes after its bytes to a pipe, and the checksum fails.
WITHOUT_STREAMS = "-sns-"

# lbzip2 uses every core (the largest payload is 3.2 GB); bunzip2 is the fallback.
def payload_decompressor():
    if shutil.which("lbzip2"):
        return ["lbzip2", "--decompress", "--stdout"]
    return ["bunzip2"]


# How much is read at a time when copying or checking a part.
CHUNK_BYTES = 4 * 1024 * 1024

# 7-Zip's progress for copying files out of an image: first "N% Open" while it
# reads the whole image, then "N% ..." while it writes the files.
SEVEN_ZIP_PROGRESS = re.compile(rb"^\s*(\d+)%( Open)?")

# Share of copying the parts spent opening the image, by the bytes each
# reads: the image (5.3 GB) and then the parts (4.4 GB).
OPEN_SHARE = 0.55


class InstallerProblem(Exception):
    """Something the user has to be told, in words they can act on."""


@dataclass
class Member:
    """A file inside an archive, as 7-Zip lists it."""

    path: str
    size: int
    # The type 7-Zip has to be told to find it, where its own guess shows
    # another part of the disc (HYBRID_DISC_TYPE).
    archive_type: str | None = None


# A Mac install disc may hold two volumes: one for PCs, which 7-Zip opens by
# itself, and the Mac's, a partition of an Apple partition map ("NAME.hfs").
HYBRID_DISC_TYPE = "apm"
# The disc's first block says how large its blocks are; the map is the next one.
DRIVER_MAP_SIGNATURE = b"ER"
PARTITION_MAP_SIGNATURE = b"PM"
MAC_PARTITION_SUFFIX = ".hfs"


def is_hybrid_disc(image):
    """Whether an image has an Apple partition map and an ISO 9660 volume."""
    with open(image, "rb") as file:
        if file.read(2) != DRIVER_MAP_SIGNATURE:
            return False
        file.seek(int.from_bytes(file.read(2), "big"))
        if file.read(2) != PARTITION_MAP_SIGNATURE:
            return False
        file.seek(16 * 2048 + 1)
        return file.read(5) == b"CD001"


def list_image(image):
    """Every file in an installer image; for a hybrid disc, also its Mac
    partitions, each as one file."""
    members = list_archive(image)
    if is_hybrid_disc(image):
        members += [Member(member.path, member.size, HYBRID_DISC_TYPE)
                    for member in list_archive(image, HYBRID_DISC_TYPE)
                    if member.path.endswith(MAC_PARTITION_SUFFIX)]
    return members


def list_archive(archive, archive_type=None):
    """Every file in an archive, with its size."""
    command = ["7z", "l", "-ba", "-slt", str(archive)]
    if archive_type:
        command.insert(2, f"-t{archive_type}")
    result = subprocess.run(command, capture_output=True, text=True, errors="surrogateescape")
    if result.returncode != 0:
        raise InstallerProblem(f"7-Zip cannot read {archive.name}: {result.stderr.strip() or 'unknown format'}")
    members, path, size = [], None, 0
    for line in result.stdout.split("\n") + [""]:
        if line.startswith("Path = "):
            path = line[len("Path = "):]
        elif line.startswith("Size = "):
            size = int(line[len("Size = "):] or 0)
        elif line == "" and path is not None:
            members.append(Member(path, size))
            path, size = None, 0
    return members


def needed_files(look_dir):
    """{part name: {path in the installed system: SHA-256}} from a look's needed-files.txt."""
    files = {}
    for line in (look_dir / "needed-files.txt").read_text().split("\n"):
        if line and not line.startswith("#"):
            part, checksum, path = line.split("\t", 2)
            files.setdefault(part, {})[path] = checksum
    return files


def file_checksum(path):
    digest = hashlib.sha256()
    with open(path, "rb") as file:
        for chunk in iter(lambda: file.read(CHUNK_BYTES), b""):
            digest.update(chunk)
    return digest.hexdigest()


def differing_files(files, root, source_name="the OS X 10.9.5 installer"):
    """The files of {path: SHA-256} under `root` whose content is not the
    expected one. Checksum "*" accepts any content. Refuses the installer
    if a DECODED_BY_POSITION file differs."""
    differing = [
        path for path, checksum in files.items()
        if checksum != "*" and ("*" not in path) and ("?" not in path) and file_checksum(root / path) != checksum
    ]
    decoded = [path for path in differing if path in DECODED_BY_POSITION]
    if decoded:
        raise InstallerProblem(
            f"This is not the installer this look is made from ({source_name}): "
            f"{Path(decoded[0]).name} differs from the one in that version.")
    return differing


def find_installer(source, work, report, known_listing=None, look=None):
    """Where the installer's parts are: (archives_by_part, parts_by_name) -> wait:
    returns (main_archive, parts_dict) where each value is (archive_path, Member) or Member.
    For compatibility, if all parts share one archive returns (archive, {part: Member}),
    or if BaseSystem sits beside InstallESD returns (inner_archive, {part: (src_archive, Member)})."""
    expected_parts, _order = look_parts(look)
    source = Path(source)
    wrapped = (look or {}).get("wrapped_in", "InstallESD.dmg")
    inside_app_rel = (look or {}).get("inside_program", "Contents/SharedSupport/InstallESD.dmg")

    if source.is_dir():
        inside_app = source / inside_app_rel
        if not inside_app.is_file():
            raise InstallerProblem(f"{source.name} is a folder, but lacks {inside_app_rel}.")
        # Remember shared support folder in case BaseSystem.dmg sits alongside InstallESD.dmg.
        outer_shared = inside_app.parent
        source = inside_app
    else:
        outer_shared = None

    members = known_listing(source) if known_listing else None
    if members is None:
        members = list_image(source)
    parts = match_parts(members, expected_parts)
    if parts:
        return source, parts

    if outer_shared is not None and "BaseSystem" in expected_parts and (outer_shared / "BaseSystem.dmg").is_file():
        pkg_parts = {k: v for k, v in expected_parts.items() if k != "BaseSystem"}
        found_pkgs = match_parts(members, pkg_parts)
        if found_pkgs:
            base_dmg = outer_shared / "BaseSystem.dmg"
            found_pkgs["BaseSystem"] = (base_dmg, Member("BaseSystem.dmg", base_dmg.stat().st_size))
            return source, {k: (v if isinstance(v, tuple) else (source, v)) for k, v in found_pkgs.items()}

    nested = [member for member in members if member.path == wrapped or member.path.endswith("/" + wrapped)]
    if not nested:
        look_label = (look or {}).get("source", "OS X 10.9")
        raise InstallerProblem(f"{source.name} does not contain {look_label}: "
                               "required installer parts are missing.")
    report.detail("The installer is wrapped in another image; taking it out first.")
    inner = copy_member(source, nested[0], work / Path(wrapped).name, report)
    inner_members = list_archive(inner)
    parts = match_parts(inner_members, expected_parts)
    if parts:
        return inner, parts

    # Some 10.14+ ISOs put BaseSystem.dmg beside InstallESD.dmg inside SharedSupport/.
    if "BaseSystem" in expected_parts:
        base_candidates = [m for m in members if m.path == "BaseSystem.dmg" or m.path.endswith("/BaseSystem.dmg")]
        pkg_parts = {k: v for k, v in expected_parts.items() if k != "BaseSystem"}
        found_pkgs = match_parts(inner_members, pkg_parts)
        if base_candidates and found_pkgs:
            base_copy = copy_member(source, base_candidates[0], work / "BaseSystem.dmg", report)
            result = {k: (inner, v) for k, v in found_pkgs.items()}
            result["BaseSystem"] = (base_copy, Member("BaseSystem.dmg", base_copy.stat().st_size))
            return inner, result

    raise InstallerProblem(f"The {Path(wrapped).name} inside the image does not contain the installer's parts.")


def match_parts(members, expected_parts=None):
    """{part name: Member} for every part found, or {} if any is missing."""
    wanted = expected_parts or PARTS
    found = {}
    for name, suffix in wanted.items():
        for member in members:
            if member.path == suffix or member.path.endswith("/" + suffix):
                found[name] = member
                break
    return found if len(found) == len(wanted) else {}


def copy_member(archive, member, destination, report):
    """Copies one file out of an archive, reporting how far it has come."""
    destination.parent.mkdir(parents=True, exist_ok=True)
    free = shutil.disk_usage(destination.parent).free
    if free < member.size:
        raise InstallerProblem(f"The import needs {member.size / 1e9:.1f} GB free in {destination.parent} "
                               f"to take {Path(member.path).name} out, and there are {free / 1e9:.1f} GB.")
    type_switch = [f"-t{member.archive_type}"] if member.archive_type else []
    with open(destination, "wb") as output:
        reader = subprocess.Popen(["7z", "x", *type_switch, WITHOUT_STREAMS, "-so", str(archive), member.path],
                                  stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        copied = 0
        for chunk in iter(lambda: reader.stdout.read(CHUNK_BYTES), b""):
            output.write(chunk)
            copied += len(chunk)
            report.fraction(copied / max(member.size, 1))
        errors = reader.stderr.read().decode(errors="replace")
        if reader.wait() != 0:
            raise InstallerProblem(f"{archive.name} is damaged or incomplete: 7-Zip could not copy {member.path} "
                               f"out of it ({errors.strip()}). Download the installer again.")
    return destination


def copy_members(archive, members, destination, report):
    """Copies files out of an archive in one pass into `destination`, by their
    paths in it; returns {member path: copied file}."""
    destination.mkdir(parents=True, exist_ok=True)
    reader = subprocess.Popen(
        ["7z", "x", "-y", WITHOUT_STREAMS, "-bsp1", "-bso0", "-bse2", f"-o{destination}", str(archive),
         *[member.path for member in members]],
        stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    errors = []
    reading_errors = threading.Thread(target=lambda: errors.append(reader.stderr.read()))
    reading_errors.start()

    # The progress line is rewritten in place with backspaces.
    unread = b""
    while chunk := os.read(reader.stdout.fileno(), 4096):
        *pieces, unread = re.split(rb"[\b\r\n]+", unread + chunk)
        for piece in pieces:
            found = SEVEN_ZIP_PROGRESS.match(piece)
            if not found:
                continue
            fraction = int(found.group(1)) / 100
            report.fraction(fraction * OPEN_SHARE if found.group(2) else OPEN_SHARE + fraction * (1 - OPEN_SHARE))
    reading_errors.join()
    message = b"".join(errors).decode(errors="replace").strip()
    if reader.wait() != 0:
        raise InstallerProblem(f"{archive.name} is damaged or incomplete: 7-Zip could not copy the installer's "
                               f"parts out of it ({message or 'no reason given'}). Download the installer again.")

    copied = {}
    for member in members:
        path = destination / member.path
        if not path.is_file() or path.stat().st_size != member.size:
            raise InstallerProblem(f"{archive.name} is damaged or incomplete: {member.path} did not come out whole. "
                                   "Download the installer again.")
        copied[member.path] = path
    return copied


def _is_pattern(path):
    return "*" in path or "?" in path or "[" in path


def take_files_from_base_system(image, paths, root, report):
    """Copies the listed files (or glob patterns) out of BaseSystem.dmg into root."""
    members = list_archive(image)
    by_installed_path = {}
    for member in members:
        # Paths start with the volume's name ("OS X Base System/...").
        _volume, _, installed_path = member.path.partition("/")
        by_installed_path[installed_path] = member.path

    resolved = []
    missing = []
    for pattern in paths:
        if _is_pattern(pattern):
            matches = [p for p in by_installed_path if fnmatch.fnmatch(p, pattern)]
            resolved.extend(matches)
        elif pattern in by_installed_path:
            resolved.append(pattern)
        else:
            missing.append(pattern)
    if missing:
        raise InstallerProblem(f"BaseSystem.dmg lacks files the theme needs, such as {missing[0]}.")
    if not resolved:
        report.fraction(1)
        return

    extract_to = root.parent / "base-system"
    list_file = root.parent / "base-system-files.txt"
    list_file.write_text("\n".join(by_installed_path[path] for path in resolved) + "\n")
    result = subprocess.run(["7z", "x", "-y", WITHOUT_STREAMS, f"-o{extract_to}", str(image), f"@{list_file}"],
                            capture_output=True, text=True)
    if result.returncode != 0:
        raise InstallerProblem(f"BaseSystem.dmg is damaged or incomplete: 7-Zip could not take files out of it "
                               f"({result.stderr.strip()}). Download the installer again.")
    for number, path in enumerate(resolved, start=1):
        source = extract_to / by_installed_path[path]
        target = root / path
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.move(source, target)
        report.fraction(number / len(resolved))
    shutil.rmtree(extract_to)
    list_file.unlink()


def _stream_pbzx(first_bytes, stdout_pipe, dest_stream, total_size, report):
    """Streams an Apple pbzx payload (mixed raw + XZ chunks) into dest_stream."""
    buf = bytearray(first_bytes)

    def read_exact(n):
        while len(buf) < n:
            chunk = stdout_pipe.read(max(CHUNK_BYTES, n - len(buf)))
            if not chunk:
                return None
            buf.extend(chunk)
        out = bytes(buf[:n])
        del buf[:n]
        return out

    header = read_exact(12)  # 4-byte "pbzx" + 8-byte flags/chunk_size
    if header is None or header[:4] != PBZX_MAGIC:
        raise InstallerProblem("Invalid pbzx header in package Payload.")
    passed = len(header)
    while True:
        chunk_hdr = read_exact(16)  # 8-byte flags + 8-byte compressed length
        if chunk_hdr is None:
            break
        passed += 16
        comp_len = int.from_bytes(chunk_hdr[8:16], "big")
        if comp_len == 0:
            break
        data = read_exact(comp_len)
        if data is None:
            raise InstallerProblem("Truncated pbzx chunk in package Payload.")
        passed += comp_len
        try:
            out_bytes = lzma.decompress(data) if data.startswith(XZ_MAGIC) else data
        except lzma.LZMAError as error:
            raise InstallerProblem(f"Corrupt pbzx LZMA chunk in package Payload: {error}") from error
        try:
            dest_stream.write(out_bytes)
        except BrokenPipeError:
            break
        report.fraction(passed / max(total_size, 1))


def take_files_from_package(package, paths, root, report):
    """Copies the listed files (supporting globs) out of a package's payload into root.

    Supports bzip2 (10.9), pbzx/xz (10.10-10.14+), xz, and gzip payloads streamed
    directly into cpio without writing the full payload to disk.
    """
    payload = next((member for member in list_archive(package, "xar") if member.path == "Payload"), None)
    if payload is None:
        raise InstallerProblem(f"{package.name} has no payload.")

    read_payload = subprocess.Popen(["7z", "x", "-txar", WITHOUT_STREAMS, "-so", str(package), "Payload"],
                                    stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    first_bytes = read_payload.stdout.read(6)
    patterns = []
    for path in paths:
        patterns.append(f"./{path}")
        patterns.append(path)
    unpack_args = ["cpio", "--extract", "--make-directories", "--no-absolute-filenames", "--quiet", *patterns]

    if first_bytes.startswith(PBZX_MAGIC):
        unpack = subprocess.Popen(unpack_args, stdin=subprocess.PIPE, cwd=root, stderr=subprocess.PIPE)
        stream_error = []

        def feed_pbzx():
            try:
                _stream_pbzx(first_bytes, read_payload.stdout, unpack.stdin, payload.size, report)
            except InstallerProblem as problem:
                stream_error.append(problem)
            finally:
                try:
                    unpack.stdin.close()
                except OSError:
                    pass
                read_payload.stdout.close()

        passing = threading.Thread(target=feed_pbzx)
        passing.start()
        cpio_messages = unpack.stderr.read().decode(errors="replace")
        passing.join()
        unpack.wait()
        if read_payload.poll() is None:
            read_payload.terminate()
        read_payload.wait()
        if stream_error:
            raise stream_error[0]
        if unpack.returncode != 0:
            raise InstallerProblem(f"{package.name} could not extract files via cpio: {cpio_messages.strip()}")
    else:
        if first_bytes.startswith(XZ_MAGIC):
            cmd = ["xz", "-dc"]
        elif first_bytes.startswith(GZIP_MAGIC):
            cmd = ["gzip", "-dc"]
        else:
            cmd = payload_decompressor()

        decompress = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        unpack = subprocess.Popen(unpack_args, stdin=decompress.stdout, cwd=root, stderr=subprocess.PIPE)
        decompress.stdout.close()

        def pass_payload_on():
            passed = len(first_bytes)
            if first_bytes:
                decompress.stdin.write(first_bytes)
            for chunk in iter(lambda: read_payload.stdout.read(CHUNK_BYTES), b""):
                decompress.stdin.write(chunk)
                passed += len(chunk)
                report.fraction(passed / max(payload.size, 1))
            decompress.stdin.close()

        passing = threading.Thread(target=pass_payload_on)
        passing.start()
        cpio_messages = unpack.communicate()[1].decode(errors="replace")
        passing.join()
        read_payload.wait()
        if decompress.wait() != 0:
            raise InstallerProblem(f"{package.name} is damaged or incomplete: its contents did not decompress "
                                   "cleanly. Download the installer again.")

    missing = [path for path in paths if not _is_pattern(path) and not (root / path).exists()]
    if missing:
        raise InstallerProblem(f"{package.name} lacks files the theme needs, such as {missing[0]}. "
                               f"{cpio_messages.strip()}")
