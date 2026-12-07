"""Decodes the asset catalogue (.car file) of the ProKit framework.

Usage:

    python carfile.py ROOT/System/Library/PrivateFrameworks/ProKit.framework/Versions/A/Resources/ProThemeBits.car \\
        WORK/artwork/prokit

Writes one PNG per picture in a folder per "look", plus index.json,
colors.json and gradients.json. ProThemeBits.car holds the dark artwork of
the professional programs; the dark theme is made from it. Numbers are big-endian in
the container and little-endian inside the records:

    BOM store            "BOMStore", a table of numbered blocks, and a table
                         of named blocks (CARHEADER, RENDITIONS, COLORS, ...)
    B-tree               each named tree holds (key block, value block)
                         pairs in a chain of leaf pages
    Rendition record     "ISKP" header with size, pixel format and the name
                         of the Photoshop file it came from, a list of tagged
                         values (slices, metrics), then the payload
    Payload              "MLEP": pixels, raw or run-length coded by row;
                         "DARG": a gradient given as numbers
"""

import argparse
import io
import json
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

from PIL import Image

import apple_lzfse

# --- BOM container -------------------------------------------------------------
# magic (8 bytes), version, block count, offset and length of the block
# table, offset and length of the named-block table. Big-endian.
BOM_HEADER = struct.Struct(">8sIIIIII")
BOM_MAGIC = b"BOMStore"

# A tree's header block: "tree", version, number of its first page, page
# size, number of entries, one flag byte.
TREE_HEADER = struct.Struct(">4sIIIIB")

# A tree page: is-leaf flag, entry count, next page, previous page. Each
# entry after it is (value block, key block). A page that is not a leaf
# leads to its first child through the value block of its first entry.
TREE_PAGE = struct.Struct(">HHII")
TREE_ENTRY = struct.Struct(">II")

# --- Rendition key ---------------------------------------------------------------
# Thirteen 16-bit numbers; only the first three and the last are understood.
KEY = struct.Struct("<13H")
KEY_LOOK, KEY_ELEMENT, KEY_PART, KEY_SCALE = 0, 1, 2, 12

# --- Rendition header ------------------------------------------------------------
#   magic "ISKP", version, flags, width, height, scale (always 0 here),
#   pixel format ("BGRA": "ARGB" kept as a little-endian number), colour
#   space, modification time, layout (u16), unused (u16), name of the source file (128 bytes, zero-padded),
#   length of the tagged values, unknown, unused, length of the payload.
RENDITION_HEADER = struct.Struct("<4sIIIII4sIIHH128sIIII")
RENDITION_MAGICS = (b"ISKP", b"ISTC")

# Tagged values between header and payload: tag, length, then the value.
TAGGED_VALUE = struct.Struct("<II")
TAG_SLICES = 1001         # count, then x, y, width, height of each slice
TAG_METRICS = 1003        # count, then the stretchable insets and the full size
TAG_INTERNAL_LINK = 1010  # 'KLNI' reference into a layout-1004 packed atlas

# --- Payloads --------------------------------------------------------------------
# Pixels start with magic, version, a kind number and the length of the rest.
# Gradients have no kind number: magic, version, length of the rest.
PIXELS_HEADER = struct.Struct("<4sIII")
GRADIENT_HEADER = struct.Struct("<4sII")
PIXELS_MAGIC = b"MLEP"
PIXELS_MAGIC_ALT = b"CELM"
PIXELS_MAGIC_LE = b"MLEC"
KCBC_MAGIC = b"KCBC"
RAWD_MAGIC = b"DWAR"
KLNI_MAGIC = b"KLNI"
GRADIENT_MAGIC = b"DARG"
PDF_MAGIC = b"PDF "
PIXELS_RAW = 0
PIXELS_ROW_CODED = 1
PIXELS_ZLIB = 2
PIXELS_LZVN = 3
PIXELS_LZFSE = 4
PIXELS_JPEG_OR_PNG = 6
PIXELS_ATE = 10

# A row-coded payload continues with: bytes per pixel, width, height, and
# for each row the offset of that row's data from the start of this part.
ROW_CODED_HEADER = struct.Struct("<III")

# Inside a row, a run is a 32-bit count followed by pixels. With the top bit
# set, one pixel follows, repeated that many times; otherwise that many pixels.
REPEAT_FLAG = 0x80000000

BYTES_PER_PIXEL = 4

# Output folder names, after the prefixes of each look's source file names.
LOOK_LABELS = {1: "look-1-PAA", 2: "look-2-DPA", 3: "look-3-GPA", 4: "look-4", 5: "look-5", 7: "look-7"}


def fail(message):
    sys.exit(f"carfile: {message}")


class BomStore:
    """Read access to the numbered and named blocks of a BOM file."""

    def __init__(self, data):
        self.data = data
        magic, _version, _count, table_offset, _table_length, names_offset, _names_length = (
            BOM_HEADER.unpack_from(data, 0)
        )
        if magic != BOM_MAGIC:
            fail(f"the file does not start with {BOM_MAGIC!r}; is it a .car file?")

        (block_count,) = struct.unpack_from(">I", data, table_offset)
        self.blocks = [
            struct.unpack_from(">II", data, table_offset + 4 + 8 * number)
            for number in range(block_count)
        ]

        self.named = {}
        (name_count,) = struct.unpack_from(">I", data, names_offset)
        position = names_offset + 4
        for _ in range(name_count):
            block_number, name_length = struct.unpack_from(">IB", data, position)
            name = data[position + 5:position + 5 + name_length].decode("ascii")
            self.named[name] = block_number
            position += 5 + name_length

    def block(self, number):
        offset, length = self.blocks[number]
        return self.data[offset:offset + length]

    def tree(self, name):
        """All (key, value) pairs of the named tree, in the file's order."""
        if name not in self.named:
            fail(f"the file has no tree named {name}")
        _magic, _version, first_page, _page_size, _count, _flag = TREE_HEADER.unpack_from(
            self.block(self.named[name])
        )

        # Go down the first children to the leftmost leaf page.
        page = self.block(first_page)
        while not TREE_PAGE.unpack_from(page)[0]:
            first_child, _ = TREE_ENTRY.unpack_from(page, TREE_PAGE.size)
            page = self.block(first_child)

        pairs = []
        while True:
            _is_leaf, entry_count, next_page, _previous = TREE_PAGE.unpack_from(page)
            for number in range(entry_count):
                value_block, key_block = TREE_ENTRY.unpack_from(
                    page, TREE_PAGE.size + number * TREE_ENTRY.size
                )
                pairs.append((self.block(key_block), self.block(value_block)))
            if next_page == 0:
                return pairs
            page = self.block(next_page)


def zero_terminated(raw):
    return raw.split(b"\0", 1)[0].decode("ascii", "replace")


def read_info_names(store, tree_name):
    """Element or part names: number -> (identifier, readable name).

    Each value is two lengths followed by the two strings.
    """
    names = {}
    for key, value in store.tree(tree_name):
        (number,) = struct.unpack_from("<I", key)
        identifier_length, label_length = struct.unpack_from("<II", value)
        identifier = value[8:8 + identifier_length].decode("ascii", "replace")
        label = value[8 + identifier_length:8 + identifier_length + label_length].decode("ascii", "replace")
        names[number] = (identifier, label)
    return names


def read_keyformat(store):
    """Returns (key_struct, slot_map, attr_to_slot) from KEYFORMAT if present."""
    default_slots = {"look": 0, "element": 1, "part": 2, "size": 3, "direction": 4,
                     "value": 6, "state": 10, "scale": 12}
    default_attrs = {tag: idx for idx, tag in enumerate(range(13))}
    if "KEYFORMAT" not in store.named:
        return KEY, default_slots, default_attrs
    raw = store.block(store.named["KEYFORMAT"])
    magic, _version, count = struct.unpack_from("<4sII", raw, 0)
    if magic not in (b"tmfk", b"kfmt") or count == 0:
        return KEY, default_slots, default_attrs
    attrs = struct.unpack_from(f"<{count}I", raw, 12)
    tag_names = {
        0: "look", 1: "element", 2: "part", 3: "size", 4: "direction",
        6: "value", 7: "appearance", 8: "dim1", 9: "dim2", 10: "state",
        12: "scale", 14: "presentation", 15: "appearance", 17: "idiom",
    }
    slots = {}
    attr_to_slot = {}
    for index, tag in enumerate(attrs):
        attr_to_slot[tag] = index
        if tag in tag_names and tag_names[tag] not in slots:
            slots[tag_names[tag]] = index
    return struct.Struct(f"<{count}H"), slots, attr_to_slot


def read_appearance_keys(store):
    """Named appearances in modern .car catalogues: {id: name}."""
    if "APPEARANCEKEYS" not in store.named:
        return {}
    names = {}
    for key, value in store.tree("APPEARANCEKEYS"):
        if len(value) >= 2:
            (num,) = struct.unpack_from("<H", value)
            names[num] = zero_terminated(key)
    return names


def read_colours(store):
    """Named colours of each look: {look: {name: "#rrggbbaa"}}."""
    if "COLORS" not in store.named:
        return {}
    colours = {}
    for key, value in store.tree("COLORS"):
        (look,) = struct.unpack_from("<I", key)
        name = zero_terminated(key[4:])
        if len(value) >= 12:
            blue, green, red, alpha = value[8:12]
        elif len(value) >= 4:
            blue, green, red, alpha = value[-4:]
        else:
            continue
        colours.setdefault(look, {})[name] = f"#{red:02x}{green:02x}{blue:02x}{alpha:02x}"
    return colours


def read_tagged_values(record, start, length):
    """The slices, metrics and atlas links between header and payload."""
    values = {}
    position = start
    while position + TAGGED_VALUE.size <= start + length:
        tag, value_length = TAGGED_VALUE.unpack_from(record, position)
        data_pos = position + TAGGED_VALUE.size
        if tag == TAG_SLICES:
            numbers = list(struct.unpack_from(f"<{value_length // 4}I", record, data_pos))
            slice_count = numbers[0]
            values["slices"] = [numbers[1 + 4 * n:5 + 4 * n] for n in range(slice_count)]
        elif tag == TAG_METRICS:
            values["metrics"] = list(struct.unpack_from(f"<{value_length // 4}I", record, data_pos))
        elif tag == TAG_INTERNAL_LINK and value_length >= 30:
            body = record[data_pos:data_pos + value_length]
            if body[:4] == KLNI_MAGIC:
                _lm, _lver, rx, ry, rw, rh, _ll, kbl = struct.unpack_from("<4s5IHH", body, 0)
                pairs = []
                kp = 30
                while kp + 4 <= min(len(body), 30 + kbl):
                    attr, val = struct.unpack_from("<HH", body, kp)
                    if attr == 0 and val == 0:
                        break
                    pairs.append((attr, val))
                    kp += 4
                values["internal_link"] = {"rect": (rx, ry, rw, rh), "attrs": pairs}
        position += TAGGED_VALUE.size + value_length
    return values


def decode_row_coded(payload, width, height):
    """Undoes ProKit's per-row run-length coding. Returns ARGB bytes."""
    bytes_per_pixel, coded_width, coded_height = ROW_CODED_HEADER.unpack_from(payload)
    if (bytes_per_pixel, coded_width, coded_height) != (BYTES_PER_PIXEL, width, height):
        fail(
            f"row-coded picture says {coded_width}x{coded_height} at {bytes_per_pixel} bytes "
            f"a pixel, its header {width}x{height} at {BYTES_PER_PIXEL}"
        )
    row_offsets = struct.unpack_from(f"<{height}I", payload, ROW_CODED_HEADER.size)

    pixels = bytearray()
    for row, offset in enumerate(row_offsets):
        filled = 0
        position = offset
        while filled < width:
            (count,) = struct.unpack_from("<I", payload, position)
            position += 4
            if count & REPEAT_FLAG:
                count &= ~REPEAT_FLAG
                pixels += payload[position:position + BYTES_PER_PIXEL] * count
                position += BYTES_PER_PIXEL
            else:
                pixels += payload[position:position + count * BYTES_PER_PIXEL]
                position += count * BYTES_PER_PIXEL
            filled += count
        if filled != width:
            fail(f"row {row} of a picture holds {filled} pixels, not {width}")
    return bytes(pixels)


def to_picture(raw_bytes, width, height, pixel_format, bgr_order=False):
    # Support BGRA (4 bpp) and GA8 (2 bpp gray+alpha).
    if pixel_format in (b"GA8 ", b" 8AG"):
        expected = width * height * 2
        if len(raw_bytes) < expected:
            return None
        # GA8 / " 8AG" stores premultiplied luminance + alpha (like BGRa).
        return Image.frombytes("La", (width, height), raw_bytes[:expected]).convert("LA").convert("RGBA")
    expected = width * height * BYTES_PER_PIXEL
    if len(raw_bytes) < expected:
        return None
    if bgr_order:
        return Image.frombytes("RGBa", (width, height), raw_bytes[:expected], "raw", "BGRa").convert("RGBA")
    in_order = Image.frombytes("RGBA", (width, height), raw_bytes[:expected], "raw", "ARGB")
    return Image.frombytes("RGBa", (width, height), in_order.tobytes()).convert("RGBA")


def decode_compressed_pixels(kind, rest):
    """Decompresses modern CoreUI pixel payloads (zlib, LZVN, LZFSE)."""
    if kind == PIXELS_ZLIB:
        return zlib.decompress(rest)
    if kind == PIXELS_LZVN:
        if rest.startswith((apple_lzfse.BVX_RAW, apple_lzfse.BVX_LZVN, apple_lzfse.BVX1, apple_lzfse.BVX2)):
            return apple_lzfse.decode(rest)
        return apple_lzfse.decode_lzvn(rest)
    if kind in (PIXELS_LZFSE, PIXELS_ATE):
        return apple_lzfse.decode(rest)
    return None


def decode_mlec_pixels(payload, width, height, pixel_format):
    """Decodes modern CoreUI MLEC (KCBC-chunked or direct LZFSE/LZVN/zlib) pixels."""
    _magic, _ver, kind, _extra = PIXELS_HEADER.unpack_from(payload, 0)
    bpp = 2 if pixel_format in (b"GA8 ", b" 8AG") else BYTES_PER_PIXEL
    body = payload[PIXELS_HEADER.size:]
    if body.startswith(KCBC_MAGIC):
        pos = 0
        raw = bytearray()
        while pos + 20 <= len(body) and body[pos:pos + 4] == KCBC_MAGIC:
            _cm, _c0, _c1, rows, clen = struct.unpack_from("<4sIIII", body, pos)
            pos += 20
            chunk = body[pos:pos + clen]
            pos += clen
            if chunk.startswith(b"bvx"):
                dec = apple_lzfse.decode(chunk)
            elif kind == PIXELS_ZLIB:
                dec = zlib.decompress(chunk)
            else:
                dec = chunk
            stride = len(dec) // rows if rows else width * bpp
            for r in range(rows):
                raw.extend(dec[r * stride:r * stride + width * bpp])
        return to_picture(bytes(raw), width, height, pixel_format, bgr_order=True)

    if body.startswith((b"\x89PNG\r\n\x1a\n", b"\xff\xd8\xff")) or kind == PIXELS_JPEG_OR_PNG:
        return Image.open(io.BytesIO(body)).convert("RGBA")

    dec = decode_compressed_pixels(kind, body) if kind != PIXELS_RAW else body
    if dec is None:
        return None
    if height > 0 and len(dec) > width * height * bpp:
        stride = len(dec) // height
        trimmed = bytearray()
        for r in range(height):
            trimmed.extend(dec[r * stride:r * stride + width * bpp])
        dec = bytes(trimmed)
    return to_picture(dec, width, height, pixel_format, bgr_order=True)


def render_pdf_bytes(pdf_bytes, scale_hint=1):
    """Renders an embedded CoreUI PDF payload with pdftocairo."""
    if shutil.which("pdftocairo") is None or b"%PDF-" not in pdf_bytes[:32]:
        return None
    pdf_bytes = pdf_bytes[pdf_bytes.find(b"%PDF-"):]
    with tempfile.TemporaryDirectory() as tmp:
        pdf_file = Path(tmp) / "vec.pdf"
        pdf_file.write_bytes(pdf_bytes)
        dpi = 72 * max(1, scale_hint)
        out_prefix = Path(tmp) / "out"
        res = subprocess.run(
            ["pdftocairo", "-png", "-singlefile", "-transp", "-r", str(dpi), str(pdf_file), str(out_prefix)],
            capture_output=True,
        )
        png_out = Path(tmp) / "out.png"
        if res.returncode == 0 and png_out.is_file():
            return Image.open(png_out).convert("RGBA")
    return None


def read_rendition(record, scale_hint=1):
    """One rendition. Returns (description, picture or None, gradient or None)."""
    (
        magic, _version, _flags, width, height, _scale, pixel_format, colour_space,
        _modified, layout, _unused, raw_name, tagged_length, _unknown, _zero, payload_length,
    ) = RENDITION_HEADER.unpack_from(record)
    if magic not in RENDITION_MAGICS:
        fail(f"a rendition starts with {magic!r}, not one of {RENDITION_MAGICS!r}")

    description = {
        "source_name": zero_terminated(raw_name),
        "width": width,
        "height": height,
        "pixel_format": pixel_format.decode("ascii", "replace"),
        "colour_space": colour_space,
        "layout": layout,
        **read_tagged_values(record, RENDITION_HEADER.size, tagged_length),
    }

    payload_start = RENDITION_HEADER.size + tagged_length
    payload = record[payload_start:payload_start + payload_length]
    payload_magic = payload[:4]

    if payload_magic == GRADIENT_MAGIC:
        _magic, _version, rest_length = GRADIENT_HEADER.unpack_from(payload, 0)
        rest = payload[GRADIENT_HEADER.size:GRADIENT_HEADER.size + rest_length]
        gradient = {
            "type": rest[:4][::-1].decode("ascii", "replace"),
            "numbers": list(struct.unpack_from("<II", rest, 4)),
            "floats": [round(x, 6) for x in struct.unpack_from(f"<{(len(rest) - 12) // 8}d", rest, 12)],
        }
        description["kind"] = "gradient"
        return description, None, gradient

    if payload_magic in (PDF_MAGIC, RAWD_MAGIC) or payload[:5] == b"%PDF-":
        if b"%PDF-" in payload[:32]:
            pic = render_pdf_bytes(payload, scale_hint=scale_hint)
            if pic is not None:
                description["kind"] = "pdf"
                return description, pic, None
            description["kind"] = "pdf-skipped"
            return description, None, None
        description["kind"] = f"raw:{payload_magic!r}"
        return description, None, None

    if payload_magic == PIXELS_MAGIC_LE:
        if width == 0 or height == 0:
            description["kind"] = "empty"
            return description, None, None
        try:
            pic = decode_mlec_pixels(payload, width, height, pixel_format)
        except (zlib.error, apple_lzfse.LzfseError, OSError):
            description["kind"] = "corrupt:mlec"
            return description, None, None
        if pic is None:
            description["kind"] = "empty"
            return description, None, None
        description["kind"] = "pixels"
        return description, pic, None

    if payload_magic not in (PIXELS_MAGIC, PIXELS_MAGIC_ALT):
        description["kind"] = f"other:{payload_magic!r}"
        return description, None, None
    _magic, _version, kind, rest_length = PIXELS_HEADER.unpack_from(payload, 0)
    rest = payload[PIXELS_HEADER.size:PIXELS_HEADER.size + rest_length]
    if width == 0 or height == 0:
        description["kind"] = "empty"
        return description, None, None

    if rest.startswith((b"\x89PNG\r\n\x1a\n", b"\xff\xd8\xff")) or kind == PIXELS_JPEG_OR_PNG:
        try:
            pic = Image.open(io.BytesIO(rest)).convert("RGBA")
            description["kind"] = "pixels"
            return description, pic, None
        except OSError:
            pass

    if kind == PIXELS_RAW:
        raw_pixels = rest
    elif kind == PIXELS_ROW_CODED:
        raw_pixels = decode_row_coded(rest, width, height)
    elif kind in (PIXELS_ZLIB, PIXELS_LZVN, PIXELS_LZFSE):
        try:
            raw_pixels = decode_compressed_pixels(kind, rest)
        except (zlib.error, apple_lzfse.LzfseError):
            description["kind"] = f"corrupt:{kind}"
            return description, None, None
    else:
        description["kind"] = f"unknown:{kind}"
        return description, None, None

    pic = to_picture(raw_pixels, width, height, pixel_format, bgr_order=(payload_magic == PIXELS_MAGIC_ALT))
    if pic is None:
        description["kind"] = "empty"
        return description, None, None
    description["kind"] = "pixels"
    return description, pic, None


def decode(car_path, output_dir):
    store = BomStore(car_path.read_bytes())
    elements = read_info_names(store, "ELEMENT_INFO") if "ELEMENT_INFO" in store.named else {}
    parts = read_info_names(store, "PART_INFO") if "PART_INFO" in store.named else {}
    key_struct, slots, attr_to_slot = read_keyformat(store)
    appearances = read_appearance_keys(store)

    output_dir.mkdir(parents=True, exist_ok=True)
    decoded_records = []
    atlases = {}

    # Pass 1: decode renditions and cache layout-1004 packed atlases.
    for key, record in store.tree("RENDITIONS"):
        if len(key) < key_struct.size:
            continue
        numbers = list(key_struct.unpack_from(key))
        description, picture, gradient = read_rendition(
            record, scale_hint=(numbers[slots["scale"]] if "scale" in slots else 1) or 1
        )
        if description["layout"] == 1004 and picture is not None:
            atlases[tuple(numbers)] = picture
        decoded_records.append((numbers, description, picture, gradient))

    index = []
    gradients = []
    count_in_source = {}
    key_len = len(next((n for n, *_ in decoded_records), []))

    # Pass 2: resolve InternalLink crops against packed atlases and save PNGs.
    for numbers, description, picture, gradient in decoded_records:
        look = numbers[slots["look"]] if "look" in slots else 0
        scale = numbers[slots["scale"]] if "scale" in slots else 1
        appearance_id = numbers[slots["appearance"]] if "appearance" in slots else 0
        elem_id = numbers[slots["element"]] if "element" in slots else 0
        part_id = numbers[slots["part"]] if "part" in slots else 0

        if picture is None and "internal_link" in description:
            link = description.pop("internal_link")
            target = [0] * key_len
            for attr, val in link["attrs"]:
                if attr in attr_to_slot:
                    target[attr_to_slot[attr]] = val
            atlas = atlases.get(tuple(target))
            if atlas is not None:
                rx, ry, rw, rh = link["rect"]
                top = atlas.height - ry - rh
                if 0 <= rx and 0 <= top and rx + rw <= atlas.width and top + rh <= atlas.height:
                    picture = atlas.crop((rx, top, rx + rw, top + rh))
                    description["kind"] = "linked"

        entry = {
            "key": numbers,
            "look": look,
            "appearance": appearances.get(appearance_id, ""),
            "scale": scale,
            "state": numbers[slots["state"]] if "state" in slots else 0,
            "value": numbers[slots["value"]] if "value" in slots else 0,
            "dim1": numbers[slots["dim1"]] if "dim1" in slots else 0,
            "presentation": numbers[slots["presentation"]] if "presentation" in slots else 0,
            "element": elements.get(elem_id, ("", ""))[1],
            "part": parts.get(part_id, ("", ""))[1],
            **description,
        }

        if picture is not None and description["layout"] != 1004:
            stem = Path(description["source_name"] or "asset").stem
            number = count_in_source.get((look, stem), 0)
            count_in_source[(look, stem)] = number + 1
            suffix = "@2x" if scale == 2 else ""
            folder = output_dir / LOOK_LABELS.get(look, f"look-{look}")
            folder.mkdir(exist_ok=True)
            file_name = f"{stem}-{number:03d}{suffix}.png"
            picture.save(folder / file_name)
            entry["file"] = f"{folder.name}/{file_name}"
        if gradient is not None:
            gradients.append({"key": numbers, "look": look, "source_name": description["source_name"], **gradient})
        index.append(entry)

    (output_dir / "index.json").write_text(json.dumps(
        {
            "source": car_path.name,
            "appearances": appearances,
            "elements": {number: names for number, names in elements.items()},
            "parts": {number: names for number, names in parts.items()},
            "renditions": index,
        },
        indent=1,
    ))
    (output_dir / "colors.json").write_text(json.dumps(read_colours(store), indent=1, sort_keys=True))
    (output_dir / "gradients.json").write_text(json.dumps(gradients, indent=1))
    return len(index)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("car_file", type=Path, help="path to a .car file such as ProThemeBits.car")
    parser.add_argument("output_dir", type=Path, help="folder for the PNGs and the JSON files")
    arguments = parser.parse_args()
    if not arguments.car_file.is_file():
        fail(f"{arguments.car_file} is not a file")
    count = decode(arguments.car_file, arguments.output_dir)
    print(f"carfile: {count} renditions from {arguments.car_file.name} into {arguments.output_dir}")


if __name__ == "__main__":
    main()
