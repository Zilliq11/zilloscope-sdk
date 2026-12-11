"""The icons a display compiles in (the tiles mode's source `compiled`, its study's decision 26): an option of a type
names one by its file (icon(size) in its schema), <name>.gif or .png in the display's icons folder (zilloscope:
icons_dir:, by default ../../assets/icons from its YAML, i.e. projects/<name>/assets/icons/), at the size the type
draws it; the file is read with Pillow, checked, and turned into C++ arrays (icon.h): frames of indexed pixels over a
palette of RGB565 colours, index 0 transparent, each frame with its duration. The same source is compiled into the
device (the core's to_code) and into the simulator and the mirrors (tools/gen_config.py); its digest is part of the
fingerprint.

An icon's name in the C++ table: the name of its file without the extension (youtube_views_48.gif:
youtube_views_48); an icon kept on the display (storage, sd), named without an extension, is drawn at the view's size
under <name>_<size> (table_name).
"""
from dataclasses import dataclass
import functools
import hashlib
from pathlib import Path
import re

import esphome.config_validation as cv

DEFAULT_DIR = "../../assets/icons"
EXTENSIONS = (".gif", ".png")
MAX_FRAMES = 64
MAX_BYTES = 64 * 1024  # an icon's pixels, every frame: a 48 x 48 icon at 4 bits is 1152 bytes a frame
MIN_DURATION_MS = 10
DEFAULT_DURATION_MS = 100  # a GIF frame without a duration, as browsers show it
_NAME = re.compile(r"^[a-z0-9]+(?:_[a-z0-9]+)*$")
_FILE = re.compile(r"^[a-z0-9]+(?:_[a-z0-9]+)*\.(?:gif|png)$")


class IconFile(str):
    """An icon's name in the C++ table (its file's name without the extension) that remembers its file."""

    def __new__(cls, file):
        name = super().__new__(cls, file.rsplit(".", 1)[0])
        name.file = file
        return name


def is_file(value):
    """Whether an icon's name is a file's (with its extension) rather than the name of an icon the display keeps."""
    return bool(_FILE.match(value))


def icon_name(value):
    """An icon's name as the YAML gives it: the name of its file (youtube_views_48.gif, lower case, words joined by
    '_'), or the name of an icon the display keeps, without an extension (wifi_signal)."""
    name = cv.string_strict(value)
    if not (_FILE.match(name) or _NAME.match(name)):
        raise cv.Invalid(f"icon '{name}': the name of its file, in lower case, words joined by '_' "
                         "(youtube_views_48.gif or .png), or of an icon the display keeps (wifi_signal)")
    return name


def icon_file(value):
    """The name of an icon's file: <name>.gif or <name>.png."""
    name = cv.string_strict(value)
    if not _FILE.match(name):
        raise cv.Invalid(f"icon '{name}': the name of its file, in lower case, words joined by '_', with its "
                         "extension (youtube_views_48.gif or .png)")
    return name


def table_name(value, size):
    """The name in the C++ table of the icon the YAML names `value`, drawn at size x size: its file's name without
    the extension (an IconFile), or <name>_<size> for an icon the display keeps."""
    return IconFile(value) if is_file(value) else f"{value}_{size}"


def icon(size):
    """Validator of a type's option naming an icon drawn at size x size: the name of its file in the icons folder
    (the option's text is then its name in the C++ table, an IconFile). The file itself is read when the display's
    configuration is (used_icons, by the core's final validation)."""

    def validate(value):
        return IconFile(icon_file(value))

    validate.zs_icon = size
    return validate


@dataclass(frozen=True)
class IconData:
    """An icon read from its file, as the C++ gets it."""

    name: str        # its name in the C++ table: its file's name without the extension
    path: Path
    size: int
    bits: int        # 4 or 8
    palette: tuple   # RGB565 colours, palette[0] transparent
    frames: tuple    # ((pixels bytes, duration_ms), ...)

    def digest(self):
        data = hashlib.sha256()
        data.update(f"{self.name}\0{self.size}\0{self.bits}\0".encode())
        data.update(b"".join(c.to_bytes(2, "little") for c in self.palette))
        for pixels, duration in self.frames:
            data.update(duration.to_bytes(2, "little") + pixels)
        return data.hexdigest()


def rgb565(r, g, b):
    return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3


def icons_dir(block, config_path):
    """The folder of the display's icons: zilloscope: icons_dir:, relative to its YAML's folder."""
    return (Path(config_path).parent / block.get("icons_dir", DEFAULT_DIR)).resolve()


def find(folder, name):
    """The file of the icon `name` (its name in the C++ table) in folder, or None: the file it was named by when
    `name` is an IconFile, else <name>.gif or <name>.png."""
    files = [name.file] if isinstance(name, IconFile) else [f"{name}{extension}" for extension in EXTENSIONS]
    for file in files:
        path = Path(folder) / file
        if path.is_file():
            return path
    return None


def load(folder, name, size):
    """The IconData of the icon `name` (its name in the C++ table, an IconFile from the YAML); cv.Invalid when its
    file is missing or refused."""
    path = find(folder, name)
    if path is None:
        files = name.file if isinstance(name, IconFile) else f"{name}.gif or {name}.png"
        raise cv.Invalid(f"icon '{name}': no file {files} in {folder}")
    stat = path.stat()
    return _load(path, stat.st_mtime_ns, stat.st_size, str(name), size)


@functools.lru_cache(maxsize=None)
def _load(path, _mtime, _length, name, size):
    from PIL import Image, ImageSequence

    try:
        image = Image.open(path)
    except OSError as error:
        raise cv.Invalid(f"icon '{name}': {path.name} cannot be read ({error})") from error
    with image:
        if image.size != (size, size):
            raise cv.Invalid(f"icon '{name}': {path.name} is {image.size[0]} x {image.size[1]}, the type draws it "
                             f"at {size} x {size}")
        frames = []
        for frame in ImageSequence.Iterator(image):
            duration = int(frame.info.get("duration") or DEFAULT_DURATION_MS)
            frames.append((frame.convert("RGBA").tobytes(), max(MIN_DURATION_MS, duration)))
    if len(frames) > MAX_FRAMES:
        raise cv.Invalid(f"icon '{name}': {len(frames)} frames, {MAX_FRAMES} at most")
    # The palette: index 0 transparent, then the colours in the order they first appear (the same file, the same
    # arrays). A pixel is transparent below half its opacity.
    palette, index = [0], {}
    indexed = []
    for rgba, duration in frames:
        pixels = []
        for i in range(0, len(rgba), 4):
            r, g, b, a = rgba[i:i + 4]
            if a < 128:
                pixels.append(0)
                continue
            color = rgb565(r, g, b)
            if color not in index:
                index[color] = len(palette)
                palette.append(color)
            pixels.append(index[color])
        indexed.append((pixels, duration))
    if len(palette) > 256:
        raise cv.Invalid(f"icon '{name}': {len(palette) - 1} colours, 255 at most")
    bits = 4 if len(palette) <= 16 else 8
    packed = tuple((_pack(pixels, size, bits), duration) for pixels, duration in indexed)
    total = sum(len(pixels) for pixels, _ in packed)
    if total > MAX_BYTES:
        raise cv.Invalid(f"icon '{name}': {total} bytes of pixels, {MAX_BYTES} at most (fewer frames or colours)")
    return IconData(name, path, size, bits, tuple(palette), packed)


def _pack(pixels, size, bits):
    if bits == 8:
        return bytes(pixels)
    out = bytearray()
    for y in range(size):
        row = pixels[y * size:(y + 1) * size]
        for x in range(0, size, 2):
            out.append(row[x] << 4 | (row[x + 1] if x + 1 < size else 0))
    return bytes(out)


def digest(icons):
    """Of every icon a display compiles in, for its fingerprint."""
    return hashlib.sha256("".join(icon.digest() for icon in icons).encode()).hexdigest()[:16]


def source(icons):
    """C++ of the icons and of zilloscope_icons::register_icons(Registry &): the same text for the device (a global of
    its main.cpp) and for the simulator and the mirrors (zilloscope_config.h)."""
    lines = ["// The icons the display's YAML uses (components/zilloscope/icons.py, icon.h).",
             "namespace zilloscope_icons {"]
    names = []
    for number, icon in enumerate(icons):
        pixels = b"".join(data for data, _ in icon.frames)
        offsets, offset = [], 0
        for data, duration in icon.frames:
            offsets.append((offset, duration))
            offset += len(data)
        lines.append(f"// {icon.name}: {icon.path.name}, {len(icon.frames)} frame(s), {len(icon.palette) - 1} colour(s)")
        lines.append(f"static const uint16_t kPalette{number}[] = {{{', '.join(f'0x{c:04X}' for c in icon.palette)}}};")
        lines.append(f"static const zilloscope::IconFrame kFrames{number}[] = "
                     f"{{{', '.join(f'{{{o}, {d}}}' for o, d in offsets)}}};")
        lines.append(f"static const uint8_t kPixels{number}[] = {{")
        for start in range(0, len(pixels), 24):
            lines.append("    " + ", ".join(f"0x{b:02X}" for b in pixels[start:start + 24]) + ",")
        lines.append("};")
        lines.append(f"static const zilloscope::Icon kIcon{number} = {{\"{icon.name}\", {icon.size}, {icon.size}, "
                     f"{icon.bits}, {len(icon.palette)}, kPalette{number}, {len(icon.frames)}, kFrames{number}, "
                     f"kPixels{number}}};")
        names.append(f"kIcon{number}")
    lines.append("inline void register_icons(zilloscope::Registry &registry) {")
    lines += [f"  registry.icons().add(&{name});" for name in names]
    lines.append("}")
    lines.append("}  // namespace zilloscope_icons")
    return "\n".join(lines) + "\n"
