#!/usr/bin/env python3
"""Makes the image decoder's test files (files/) and their vectors (vectors.txt), read by tests/contracts_test.cpp
(components/zilloscope_gfx/image_decoder.h), natively and in WebAssembly; and icons.txt, the icons read from images
(remote_icon.h): for the projects' icons, the arrays components/zilloscope/icons.py compiles in.

The files are written here, by a PNG writer, a GIF writer and a baseline JPEG writer of this script (every colour type
and bit depth, each filter, stored, fixed and dynamic blocks, split IDATs; palettes, transparency, interlacing,
disposals, LZW tables that fill up; JPEG sampling factors 4:4:4 to 4:1:1, 4:4:0 and mixed, gray, RGB, restarts, the
standard tables left out), and a few by Pillow (the project's icons among them, and JPEGs of its own encoder). The
pixels expected are the pictures the files were made from (or, for Pillow's files and every JPEG, Pillow's decoding of
them: libjpeg-turbo, at the scale the decoder picks), cropped to their centred square when asked, and resized by a
separate implementation of the decoder's box filter (below): the C++ is not consulted.

    python3 tests/image-decoding/make_vectors.py           # writes files/ and vectors.txt
    python3 tests/image-decoding/make_vectors.py --check   # exit 1 if they differ from what it would write

Pillow is needed for the files it writes and reads (ESPHome's Python has it).
"""
import argparse
import io
import math
import os
import random
import struct
import sys
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
TESTS = HERE.parent
ROOT = TESTS.parent

# ---------------------------------------------------------------------------------------------------------------------
# The expected pixels: a picture is a list of rows of (r, g, b, a), 8 bits each.


def resize(picture, ow, oh):
    """The decoder's box filter, written plainly: each output pixel averages the source's area it covers, weighted by
    area and opacity; opaque from an average opacity of 128; RGB565 by truncation."""
    sh, sw = len(picture), len(picture[0])
    out = []
    for oy in range(oh):
        row = []
        y0, y1 = oy * sh, (oy + 1) * sh  # on a scale where a source row spans oh, an output row sh
        for ox in range(ow):
            x0, x1 = ox * sw, (ox + 1) * sw
            sums = [0, 0, 0, 0]
            for sy in range(y0 // oh, min(sh, (y1 + oh - 1) // oh)):
                wy = min(y1, (sy + 1) * oh) - max(y0, sy * oh)
                if wy <= 0:
                    continue
                for sx in range(x0 // ow, min(sw, (x1 + ow - 1) // ow)):
                    wx = min(x1, (sx + 1) * ow) - max(x0, sx * ow)
                    if wx <= 0:
                        continue
                    r, g, b, a = picture[sy][sx]
                    w = wx * wy * a
                    sums[0] += r * w
                    sums[1] += g * w
                    sums[2] += b * w
                    sums[3] += w
            whole = sw * sh
            alpha = (sums[3] + whole // 2) // whole
            if alpha >= 128:
                r, g, b = ((s + sums[3] // 2) // sums[3] for s in sums[:3])
                row.append(((r >> 3) << 11 | (g >> 2) << 5 | b >> 3, 1))
            else:
                row.append((0, 0))
        out.append(row)
    return out


def crc_of(pixels):
    data = bytearray()
    for row in pixels:
        for color, opaque in row:
            data += struct.pack("<HB", color, opaque)
    return zlib.crc32(bytes(data)) & 0xFFFFFFFF


# ---------------------------------------------------------------------------------------------------------------------
# PNG


def chunk(kind, body):
    return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)


def pack_row(samples, depth):
    """A row of samples (ints) at a bit depth, as PNG lays them out."""
    if depth == 16:
        return b"".join(struct.pack(">H", s) for s in samples)
    if depth == 8:
        return bytes(samples)
    out, bits, held = bytearray(), 0, 0
    for s in samples:
        bits = bits << depth | s
        held += depth
        if held == 8:
            out.append(bits)
            bits, held = 0, 0
    if held:
        out.append(bits << (8 - held))
    return bytes(out)


def filter_row(kind, row, previous, bpp):
    out = bytearray()
    for i, x in enumerate(row):
        a = row[i - bpp] if i >= bpp else 0
        b = previous[i]
        c = previous[i - bpp] if i >= bpp else 0
        if kind == 0:
            pred = 0
        elif kind == 1:
            pred = a
        elif kind == 2:
            pred = b
        elif kind == 3:
            pred = (a + b) // 2
        else:
            p = a + b - c
            pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
            pred = a if pa <= pb and pa <= pc else b if pb <= pc else c
        out.append((x - pred) & 0xFF)
    return bytes([kind]) + bytes(out)


CHANNELS = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}


def png(width, height, color_type, depth, samples, palette=None, trns=None, level=9, strategy=None, split=None,
        extra=(), interlace=0, filters=None):
    """samples: rows of flat sample lists (channels per pixel). Filters: one per row, cycling 0..4 by default."""
    channels = CHANNELS[color_type]
    bpp = max(1, channels * depth // 8)
    raw, previous = bytearray(), bytes(len(pack_row(samples[0], depth)))
    for y, row in enumerate(samples):
        packed = pack_row(row, depth)
        kind = (filters[y % len(filters)] if filters else y % 5)
        raw += filter_row(kind, packed, previous, bpp)
        previous = packed
    if strategy is not None:
        compressor = zlib.compressobj(level, zlib.DEFLATED, 15, 9, strategy)
    else:
        compressor = zlib.compressobj(level)
    stream = compressor.compress(bytes(raw)) + compressor.flush()
    out = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, depth, color_type, 0, 0,
                                                             interlace))
    for kind, body in extra:
        out += chunk(kind, body)
    if palette is not None:
        out += chunk(b"PLTE", bytes(c for rgb in palette for c in rgb))
    if trns is not None:
        out += chunk(b"tRNS", trns)
    pieces = [stream] if not split else [stream[i:i + split] for i in range(0, len(stream), split)]
    for piece in pieces:
        out += chunk(b"IDAT", piece)
    return out + chunk(b"IEND", b"")


def eight(value, depth):
    return {1: value * 255, 2: value * 85, 4: value * 17, 8: value, 16: value >> 8}[depth]


def png_picture(color_type, depth, samples, palette=None, alphas=None, key=None):
    """The RGBA picture a PNG's samples mean (the decoder's rules, header comment of image_decoder.h)."""
    channels = CHANNELS[color_type]
    picture = []
    for row in samples:
        out = []
        for x in range(len(row) // channels):
            s = row[x * channels:(x + 1) * channels]
            if color_type == 0:
                g = eight(s[0], depth)
                out.append((g, g, g, 0 if key is not None and s[0] == key[0] else 255))
            elif color_type == 2:
                r, g, b = (eight(v, depth) for v in s)
                out.append((r, g, b, 0 if key is not None and tuple(s) == tuple(key) else 255))
            elif color_type == 3:
                r, g, b = palette[s[0]] if s[0] < len(palette) else (0, 0, 0)
                out.append((r, g, b, alphas[s[0]] if alphas is not None and s[0] < len(alphas) else 255))
            elif color_type == 4:
                g = eight(s[0], depth)
                out.append((g, g, g, eight(s[1], depth)))
            else:
                out.append(tuple(eight(v, depth) for v in s))
        picture.append(out)
    return picture


# ---------------------------------------------------------------------------------------------------------------------
# GIF


def lzw(indices, min_size, deferred=False):
    """GIF's LZW, codes of growing size; a clear code when the table is full (or none: deferred, the table frozen)."""
    clear, end = 1 << min_size, (1 << min_size) + 1
    out, bits, held = bytearray(), 0, 0
    size = min_size + 1

    def emit(code):
        nonlocal bits, held
        bits |= code << held
        held += size
        while held >= 8:
            out.append(bits & 0xFF)
            bits >>= 8
            held -= 8

    def reset():
        return {(i,): i for i in range(clear)}, clear + 2

    table, following = reset()
    emit(clear)
    current = ()
    for index in indices:
        candidate = current + (index,)
        if candidate in table:
            current = candidate
            continue
        emit(table[current])
        if following < 4096:
            table[candidate] = following
            following += 1
            if following > (1 << size) and size < 12:
                size += 1
        elif not deferred:
            emit(clear)
            size = min_size + 1
            table, following = reset()
        current = (index,)
    if current:
        emit(table[current])
    emit(end)
    if held:
        out.append(bits & 0xFF)
    return bytes(out)


def sub_blocks(data):
    out = bytearray()
    for i in range(0, len(data), 255):
        piece = data[i:i + 255]
        out += bytes([len(piece)]) + piece
    return bytes(out) + b"\x00"


def table_bits(palette):
    n = 1
    while (2 << (n - 1)) < len(palette):
        n += 1
    return n - 1  # the size field: 2 << field entries


def padded(palette):
    field = table_bits(palette)
    return bytes(c for rgb in palette for c in rgb) + bytes(3 * ((2 << field) - len(palette))), field


def gif(width, height, palette, frames, deferred=False, version=b"GIF89a"):
    """frames: dicts with rect (left, top, w, h), indices (row by row, as shown), and optional palette (local),
    transparent, disposal, delay, interlace, min_size."""
    out = bytearray(version + struct.pack("<HH", width, height))
    if palette is not None:
        table, field = padded(palette)
        out += bytes([0x80 | (field << 4) | field, 0, 0]) + table
    else:
        out += bytes([0, 0, 0])
    out += b"\x21\xff\x0bNETSCAPE2.0\x03\x01\x00\x00\x00"  # loop forever: an extension to skip
    out += b"\x21\xfe" + sub_blocks(b"made by make_vectors.py")  # a comment, too
    for frame in frames:
        left, top, w, h = frame["rect"]
        transparent = frame.get("transparent")
        packed = (frame.get("disposal", 0) << 2) | (1 if transparent is not None else 0)
        out += b"\x21\xf9\x04" + struct.pack("<BHB", packed, frame.get("delay", 10), transparent or 0) + b"\x00"
        local = frame.get("palette")
        flags = 0x40 if frame.get("interlace") else 0
        table = b""
        if local is not None:
            table, field = padded(local)
            flags |= 0x80 | field
        out += b"\x2c" + struct.pack("<HHHHB", left, top, w, h, flags) + table
        rows = [frame["indices"][y * w:(y + 1) * w] for y in range(h)]
        if frame.get("interlace"):
            order = list(range(0, h, 8)) + list(range(4, h, 8)) + list(range(2, h, 4)) + list(range(1, h, 2))
            rows = [rows[y] for y in order]
        min_size = frame.get("min_size", max(2, table_bits(local or palette) + 1))
        out += bytes([min_size]) + sub_blocks(lzw([i for row in rows for i in row], min_size, deferred))
    return bytes(out) + b"\x3b"


def gif_pictures(width, height, palette, frames):
    """The pictures a GIF shows, frame by frame (the decoder's rules: disposal 2 back to transparent, 3 to before)."""
    screen = [[(0, 0, 0, 0)] * width for _ in range(height)]
    pictures, durations = [], []
    dispose, saved, last_rect = 0, None, None
    for frame in frames:
        if dispose == 2:
            left, top, w, h = last_rect
            for y in range(top, min(height, top + h)):
                for x in range(left, min(width, left + w)):
                    screen[y][x] = (0, 0, 0, 0)
        elif dispose == 3 and saved is not None:
            screen = [row[:] for row in saved]
        disposal = frame.get("disposal", 0)
        if disposal == 3:
            saved = [row[:] for row in screen]
        left, top, w, h = frame["rect"]
        table = frame.get("palette") or palette
        for y in range(h):
            for x in range(w):
                i = frame["indices"][y * w + x]
                if i == frame.get("transparent") or left + x >= width or top + y >= height:
                    continue
                screen[top + y][left + x] = (*table[i], 255) if i < len(table) else (0, 0, 0, 255)
        pictures.append([row[:] for row in screen])
        delay = frame.get("delay", 10)
        durations.append(max(10, 100 if delay == 0 else delay * 10))
        dispose, last_rect = disposal, frame["rect"]
    return pictures, durations


def pillow_pictures(data):
    """Pillow's decoding: its frames in RGBA and their durations (as icons.py reads them)."""
    from PIL import Image, ImageSequence
    image = Image.open(io.BytesIO(data))
    pictures, durations = [], []
    for frame in ImageSequence.Iterator(image):
        rgba = frame.convert("RGBA")
        w, h = rgba.size
        raw = rgba.tobytes()
        flat = [tuple(raw[i:i + 4]) for i in range(0, len(raw), 4)]
        pictures.append([flat[y * w:(y + 1) * w] for y in range(h)])
        durations.append(max(10, int(frame.info.get("duration") or 100)))
    return pictures, durations


# ---------------------------------------------------------------------------------------------------------------------
# JPEG: files written here by a small baseline encoder (an integer DCT, the standard's tables; any sampling factors,
# component ids, restart interval, with or without its Huffman tables), and a few by Pillow. The pixels expected are
# Pillow's decoding (libjpeg-turbo) at the scale the decoder picks, cropped, then resized by the box filter above.

ZIGZAG = [0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14,
          21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60,
          61, 54, 47, 55, 62, 63]
# The standard's example quantization tables (K.1, K.2), in natural order.
LUMA_Q = [16, 11, 10, 16, 24, 40, 51, 61, 12, 12, 14, 19, 26, 58, 60, 55, 14, 13, 16, 24, 40, 57, 69, 56, 14, 17, 22, 29,
          51, 87, 80, 62, 18, 22, 37, 56, 68, 109, 103, 77, 24, 35, 55, 64, 81, 104, 113, 92, 49, 64, 78, 87, 103, 121,
          120, 101, 72, 92, 95, 98, 112, 100, 103, 99]
CHROMA_Q = [17, 18, 24, 47, 99, 99, 99, 99, 18, 21, 26, 66, 99, 99, 99, 99, 24, 26, 56, 99, 99, 99, 99, 99, 47, 66, 99, 99,
            99, 99, 99, 99] + [99] * 32
# The standard's Huffman tables (K.3): the counts of codes of each length, then the symbols.
STD_DC = [([0, 1, 5, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0], list(range(12))),
          ([0, 3, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0], list(range(12)))]


STD_AC = [
    ([0, 2, 1, 3, 3, 2, 4, 3, 5, 5, 4, 4, 0, 0, 1, 0x7D], bytes.fromhex(
        "01020300041105122131410613516107227114328191a1082342b1c11552d1f02433627282090a161718191a25262728292a3435"
        "363738393a434445464748494a535455565758595a636465666768696a737475767778797a838485868788898a92939495969798"
        "999aa2a3a4a5a6a7a8a9aab2b3b4b5b6b7b8b9bac2c3c4c5c6c7c8c9cad2d3d4d5d6d7d8d9dae1e2e3e4e5e6e7e8e9eaf1f2f3f4"
        "f5f6f7f8f9fa")),
    ([0, 2, 1, 2, 4, 4, 3, 4, 7, 5, 4, 4, 0, 1, 2, 0x77], bytes.fromhex(
        "000102031104052131061241510761711322328108144291a1b1c109233352f0156272d10a162434e125f11718191a262728292a"
        "35363738393a434445464748494a535455565758595a636465666768696a737475767778797a82838485868788898a9293949596"
        "9798999aa2a3a4a5a6a7a8a9aab2b3b4b5b6b7b8b9bac2c3c4c5c6c7c8c9cad2d3d4d5d6d7d8d9dae2e3e4e5e6e7e8e9eaf2f3f4"
        "f5f6f7f8f9fa")),
]


def huffman_codes(counts, symbols):
    codes, code, k = {}, 0, 0
    for length in range(1, 17):
        for _ in range(counts[length - 1]):
            codes[symbols[k]] = (code, length)
            code += 1
            k += 1
        code <<= 1
    return codes


# The DCT's basis, 2^12 * c(u) / 2 * cos((2x + 1) u pi / 16): the forward DCT in integers.
BASIS = [[round(4096 * (math.sqrt(0.5) if u == 0 else 1) / 2 * math.cos((2 * x + 1) * u * math.pi / 16))
          for x in range(8)] for u in range(8)]


def fdct_quantized(block, quant):
    """A block of 64 samples (0..255), row by row: its coefficients quantized, rounded half away from zero."""
    rows = [[sum(BASIS[u][x] * (block[y * 8 + x] - 128) for x in range(8)) for u in range(8)] for y in range(8)]
    out = [0] * 64
    for v in range(8):
        for u in range(8):
            f = sum(BASIS[v][y] * rows[y][u] for y in range(8))
            den = quant[v * 8 + u] << 24
            q = (abs(f) + den // 2) // den
            out[v * 8 + u] = q if f >= 0 else -q
    return out


class BitWriter:
    def __init__(self):
        self.out, self.bits, self.held = bytearray(), 0, 0

    def put(self, value, length):
        self.bits = self.bits << length | (value & ((1 << length) - 1))
        self.held += length
        while self.held >= 8:
            self.held -= 8
            byte = (self.bits >> self.held) & 0xFF
            self.out.append(byte)
            if byte == 0xFF:
                self.out.append(0)
        self.bits &= (1 << self.held) - 1

    def flush(self):
        if self.held:
            self.put((1 << (8 - self.held)) - 1, 8 - self.held)


def scaled_quant(base, quality):
    scale = 5000 // quality if quality < 50 else 200 - 2 * quality
    return [min(255, max(1, (q * scale + 50) // 100)) for q in base]


def segment(code, body):
    return bytes((0xFF, code)) + struct.pack(">H", len(body) + 2) + body


def encode_jpeg(picture, sampling=((2, 2), (1, 1), (1, 1)), ids=(1, 2, 3), space="ycc", quality=85, restart=0,
                tables=True, jfif=True, adobe=None):
    """A baseline JPEG of `picture` (rows of (r, g, b)): `space` "ycc", "rgb" (no conversion) or "gray" (one component,
    sampling[0] its factors); the standard's Huffman tables, written or not (`tables`)."""
    height, width = len(picture), len(picture[0])
    if space == "gray":
        planes = [[[(19595 * r + 38470 * g + 7471 * b + 32768) >> 16 for r, g, b in row] for row in picture]]
        sampling = sampling[:1]
    elif space == "rgb":
        planes = [[[p[c] for p in row] for row in picture] for c in range(3)]
    else:
        def clamp(v):
            return max(0, min(255, v))
        planes = [[[clamp((19595 * r + 38470 * g + 7471 * b + 32768) >> 16) for r, g, b in row] for row in picture],
                  [[clamp(((-11059 * r - 21709 * g + 32768 * b + 32768) >> 16) + 128) for r, g, b in row]
                   for row in picture],
                  [[clamp(((32768 * r - 27439 * g - 5329 * b + 32768) >> 16) + 128) for r, g, b in row]
                   for row in picture]]
    count = len(planes)
    max_h = max(h for h, _ in sampling)
    max_v = max(v for _, v in sampling)
    if count == 1:
        mcus_x, mcus_y = -(-width // 8), -(-height // 8)
    else:
        mcus_x, mcus_y = -(-width // (8 * max_h)), -(-height // (8 * max_v))
    quants = [scaled_quant(LUMA_Q, quality), scaled_quant(CHROMA_Q, quality)]
    blocks = []  # each component's blocks, [row][column] of 64 coefficients
    for c, plane in enumerate(planes):
        h, v = sampling[c]
        rx, ry = (1, 1) if count == 1 else (max_h // h, max_v // v)
        cw, ch = -(-width * h // max_h) if count > 1 else width, -(-height * v // max_v) if count > 1 else height
        sub = []
        for j in range(ch):
            row = []
            for i in range(cw):
                total = n = 0
                for y in range(j * ry, min(height, (j + 1) * ry)):
                    for x in range(i * rx, min(width, (i + 1) * rx)):
                        total += plane[y][x]
                        n += 1
                row.append((total + n // 2) // n)
            sub.append(row)
        bw = mcus_x * (h if count > 1 else 1) * 8
        bh = mcus_y * (v if count > 1 else 1) * 8
        padded = [[sub[min(y, ch - 1)][min(x, cw - 1)] for x in range(bw)] for y in range(bh)]
        quant = quants[0 if c == 0 else 1]
        blocks.append([[fdct_quantized([padded[by * 8 + y][bx * 8 + x] for y in range(8) for x in range(8)], quant)
                        for bx in range(bw // 8)] for by in range(bh // 8)])
    dc_codes = [huffman_codes(*STD_DC[k]) for k in range(2)]
    ac_codes = [huffman_codes(*STD_AC[k]) for k in range(2)]
    writer = BitWriter()
    predictors = [0] * count

    def put_block(c, coefficients):
        table = 0 if c == 0 else 1
        natural = [coefficients[z] for z in ZIGZAG]
        diff = natural[0] - predictors[c]
        predictors[c] = natural[0]
        size = abs(diff).bit_length()
        writer.put(*dc_codes[table][size])
        if size:
            writer.put(diff if diff > 0 else diff + (1 << size) - 1, size)
        run = 0
        for value in natural[1:]:
            if value == 0:
                run += 1
                continue
            while run > 15:
                writer.put(*ac_codes[table][0xF0])
                run -= 16
            size = abs(value).bit_length()
            writer.put(*ac_codes[table][run << 4 | size])
            writer.put(value if value > 0 else value + (1 << size) - 1, size)
            run = 0
        if run:
            writer.put(*ac_codes[table][0x00])

    mcu, marker = 0, 0
    for my in range(mcus_y):
        for mx in range(mcus_x):
            if restart and mcu and mcu % restart == 0:
                writer.flush()
                writer.out += bytes((0xFF, 0xD0 + marker))
                marker = (marker + 1) % 8
                predictors = [0] * count
            mcu += 1
            for c in range(count):
                h, v = sampling[c] if count > 1 else (1, 1)
                for by in range(v):
                    for bx in range(h):
                        put_block(c, blocks[c][my * v + by][mx * h + bx])
    writer.flush()
    out = b"\xff\xd8"
    if jfif:
        out += segment(0xE0, b"JFIF\x00\x01\x01\x00\x00\x01\x00\x01\x00\x00")
    if adobe is not None:
        out += segment(0xEE, b"Adobe\x00\x64\x00\x00\x00\x00" + bytes((adobe,)))
    for k in range(min(2, count)):
        out += segment(0xDB, bytes((k,)) + bytes(quants[k][z] for z in ZIGZAG))
    frame = struct.pack(">BHHB", 8, height, width, count)
    for c in range(count):
        h, v = sampling[c]
        frame += bytes((ids[c], h << 4 | v, 0 if c == 0 else 1))
    out += segment(0xC0, frame)
    if tables:
        for k in range(min(2, count)):
            out += segment(0xC4, bytes((k,)) + bytes(STD_DC[k][0]) + bytes(STD_DC[k][1]))
            out += segment(0xC4, bytes((0x10 | k,)) + bytes(STD_AC[k][0]) + bytes(STD_AC[k][1]))
    if restart:
        out += segment(0xDD, struct.pack(">H", restart))
    scan = bytes((count,)) + b"".join(bytes((ids[c], 0 if c == 0 else 0x11)) for c in range(count)) + b"\x00\x3f\x00"
    return out + segment(0xDA, scan) + bytes(writer.out) + b"\xff\xd9"


def scene(width, height, bars=0):
    """A picture to encode: gradients, discs, sharp edges and fine stripes (chroma included); `bars` black rows above
    and below (a letterboxed thumbnail)."""
    rows = []
    for y in range(height):
        row = []
        for x in range(width):
            if y < bars or y >= height - bars:
                row.append((0, 0, 0))
                continue
            r, g, b = (x * 255 // max(1, width - 1), y * 255 // max(1, height - 1), (x * y * 7) & 255)
            if (x - width // 3) ** 2 + (y - height // 2) ** 2 < (min(width, height) // 4) ** 2:
                r, g, b = 230, 40, 60
            elif (x - 2 * width // 3) ** 2 + (y - height // 3) ** 2 < (min(width, height) // 5) ** 2:
                r, g, b = 30, 90, 240
            elif x > width * 3 // 4 and y > height * 2 // 3:
                r, g, b = (250, 250, 20) if (x + y) % 2 else (20, 160, 40)
            row.append((r, g, b))
        rows.append(row)
    return rows


def pillow_image(picture):
    from PIL import Image
    height, width = len(picture), len(picture[0])
    image = Image.new("RGB", (width, height))
    image.putdata([p for row in picture for p in row])
    return image


def pillow_jpeg(picture, mode="RGB", **options):
    buffer = io.BytesIO()
    pillow_image(picture).convert(mode).save(buffer, "JPEG", **options)
    return buffer.getvalue()


def centre_square(picture):
    height, width = len(picture), len(picture[0])
    side = min(width, height)
    x0, y0 = (width - side) // 2, (height - side) // 2
    return [row[x0:x0 + side] for row in picture[y0:y0 + side]]


def jpeg_scale(sw, sh, ow, oh, square):
    """The decoder's choice: the smallest scale (1/8, 1/4, 1/2) whose picture, cropped, is still at least the output."""
    def window(w, h):
        return (min(w, h), min(w, h)) if square else (w, h)
    ww, wh = window(sw, sh)
    ow, oh = ow or ww, oh or wh
    for scale in (8, 4, 2):
        cw, ch = window(-(-sw // scale), -(-sh // scale))
        if cw >= ow and ch >= oh:
            return scale, ow, oh
    return 1, ow, oh


def jpeg_picture(data, scale):
    """Pillow's decoding at 1/scale (its draft mode keeps libjpeg-turbo's fancy upsampling and islow DCT), opaque."""
    from PIL import Image
    image = Image.open(io.BytesIO(data))
    width, height = image.size
    if scale > 1:
        image.draft(image.mode, (width // scale, height // scale))
        assert image.size == (-(-width // scale), -(-height // scale)), (image.size, scale)
    rgb = image.convert("RGB")
    raw = rgb.tobytes()
    w, h = rgb.size
    return [[tuple(raw[(y * w + x) * 3:(y * w + x) * 3 + 3]) + (255,) for x in range(w)] for y in range(h)]


def jpeg_cases():
    """(file name, bytes, [(out width, out height, square)...]) and the refusals (file name, bytes, result)."""
    good, bad = [], []
    odd = ((0, 0, False), (23, 18, False), (12, 9, False), (6, 5, False), (35, 35, True), (17, 17, True),
           (9, 9, True))
    picture = scene(45, 35)
    for name, sampling in (("enc_420", ((2, 2), (1, 1), (1, 1))), ("enc_422", ((2, 1), (1, 1), (1, 1))),
                           ("enc_440", ((1, 2), (1, 1), (1, 1))), ("enc_411", ((4, 1), (1, 1), (1, 1))),
                           ("enc_444", ((1, 1), (1, 1), (1, 1))), ("enc_mixed", ((2, 2), (1, 2), (1, 2)))):
        good.append((f"{name}.jpg", encode_jpeg(picture, sampling), odd))
    small = scene(21, 13)
    good.append(("enc_rgb_ids.jpg", encode_jpeg(small, ((1, 1),) * 3, ids=(82, 71, 66), space="rgb", jfif=False),
                 ((0, 0, False), (3, 2, False))))
    good.append(("enc_adobe_ycc.jpg", encode_jpeg(small, ((1, 1),) * 3, ids=(82, 71, 66), jfif=False, adobe=1),
                 ((0, 0, False), (11, 7, False))))
    good.append(("enc_adobe_rgb.jpg", encode_jpeg(small, ((1, 1),) * 3, space="rgb", jfif=False, adobe=0),
                 ((0, 0, False), (6, 4, False))))
    good.append(("enc_gray22.jpg", encode_jpeg(scene(30, 19), ((2, 2),), space="gray", quality=70),
                 ((0, 0, False), (15, 10, False), (4, 3, False), (19, 19, True))))
    good.append(("enc_restart.jpg", encode_jpeg(scene(50, 40), restart=2), ((0, 0, False), (7, 5, False))))
    good.append(("enc_no_tables.jpg", encode_jpeg(scene(32, 24), tables=False), ((0, 0, False), (8, 6, False))))
    good.append(("enc_tiny.jpg", encode_jpeg(scene(3, 5)), ((0, 0, False),)))
    good.append(("enc_thumbnail.jpg", encode_jpeg(scene(160, 120, bars=15), quality=75),
                 ((48, 48, True), (12, 12, True), (0, 0, True), (40, 30, False))))
    wide = scene(64, 48)
    good.append(("pillow_420.jpg", pillow_jpeg(wide, quality=90),
                 ((0, 0, False), (32, 24, False), (16, 12, False), (8, 6, False), (48, 48, True), (100, 70, False))))
    good.append(("pillow_422.jpg", pillow_jpeg(scene(37, 29), quality=80, subsampling=1),
                 ((0, 0, False), (19, 15, False), (10, 8, False), (5, 4, False))))
    good.append(("pillow_444_optimized.jpg", pillow_jpeg(scene(40, 40), quality=95, subsampling=0, optimize=True),
                 ((0, 0, False), (10, 10, False), (5, 5, False))))
    good.append(("pillow_keep_rgb.jpg", pillow_jpeg(scene(24, 16), quality=90, subsampling=0, keep_rgb=True),
                 ((0, 0, False), (6, 4, False))))
    good.append(("pillow_restart.jpg", pillow_jpeg(scene(48, 32), quality=80, restart_marker_rows=1),
                 ((0, 0, False), (6, 4, False))))
    good.append(("pillow_gray.jpg", pillow_jpeg(scene(33, 21), mode="L", quality=80),
                 ((0, 0, False), (17, 11, False), (9, 6, False), (5, 3, False))))

    base = encode_jpeg(scene(16, 16))
    sof = base.index(b"\xff\xc0")
    bad.append(("progressive.jpg", pillow_jpeg(wide, progressive=True), "unsupported"))
    bad.append(("cmyk.jpg", pillow_jpeg(scene(16, 16), mode="CMYK"), "unsupported"))
    bad.append(("arithmetic.jpg", base[:sof + 1] + b"\xc9" + base[sof + 2:], "unsupported"))
    bad.append(("twelve_bits.jpg", base[:sof + 4] + b"\x0c" + base[sof + 5:], "unsupported"))
    bad.append(("dnl_height.jpg", base[:sof + 5] + b"\x00\x00" + base[sof + 7:], "unsupported"))
    bad.append(("too_large.jpg", base[:sof + 5] + struct.pack(">H", 5000) + base[sof + 7:], "too_large"))
    bad.append(("truncated.jpg", base[:len(base) * 3 // 5], "truncated"))
    bad.append(("no_frame.jpg", b"\xff\xd8\xff\xd9", "corrupt"))
    bad.append(("bad_table.jpg", base[:sof] + segment(0xC4, bytes((0x02, 3)) + bytes(15) + b"\x00\x01\x02") +
                base[sof:], "corrupt"))  # three codes of one bit
    return good, bad


# ---------------------------------------------------------------------------------------------------------------------
# The cases


def noise(rng, w, h, channels, top):
    return [[rng.randrange(top + 1) for _ in range(w * channels)] for _ in range(h)]


def cases():
    """(file name, bytes, pictures, durations, [(ow, oh[, "square"])...]) and (file name, bytes, result) for the
    refusals."""
    rng = random.Random(1210)
    good, bad = [], []

    def add_png(name, w, h, color_type, depth, samples, palette=None, alphas=None, key=None, sizes=((0, 0),), **kw):
        trns = None
        if alphas is not None:
            trns = bytes(alphas)
        elif key is not None:
            trns = b"".join(struct.pack(">H", k) for k in key)
        data = png(w, h, color_type, depth, samples, palette=palette, trns=trns, **kw)
        good.append((name, data, [png_picture(color_type, depth, samples, palette, alphas, key)], [0], sizes))
        return data

    # Every colour type and depth, the five filters in turn.
    for depth in (1, 2, 4, 8, 16):
        top = (1 << depth) - 1
        add_png(f"gray{depth}.png", 13, 7, 0, depth, noise(rng, 13, 7, 1, top))
    add_png("gray16_key.png", 7, 7, 0, 16, [[(x * 9000 + y) % 65536 if (x + y) % 3 else 1234 for x in range(7)]
                                            for y in range(7)], key=(1234,))
    add_png("gray4_key.png", 9, 6, 0, 4, noise(rng, 9, 6, 1, 15), key=(5,))
    add_png("rgb8.png", 13, 9, 2, 8, noise(rng, 13, 9, 3, 255))
    rgb_key = noise(rng, 11, 6, 3, 3)  # few values: the key meets some pixels
    add_png("rgb8_key.png", 11, 6, 2, 8, rgb_key, key=(1, 2, 3))
    add_png("rgb16.png", 5, 6, 2, 16, noise(rng, 5, 6, 3, 65535))
    for depth in (1, 2, 4, 8):
        colors = 1 << depth if depth < 8 else 200
        palette = [(rng.randrange(256), rng.randrange(256), rng.randrange(256)) for _ in range(colors)]
        alphas = [rng.choice((0, 64, 127, 128, 200, 255)) for _ in range(colors // 2 + 1)]
        add_png(f"palette{depth}.png", 10, 5, 3, depth, noise(rng, 10, 5, 1, colors - 1), palette=palette,
                alphas=alphas)
    add_png("palette8_beyond.png", 4, 2, 3, 8, [[0, 1, 2, 3], [3, 2, 1, 0]], palette=[(10, 20, 30), (200, 100, 50)])
    add_png("gray_alpha8.png", 9, 9, 4, 8, noise(rng, 9, 9, 2, 255))
    add_png("gray_alpha16.png", 4, 5, 4, 16, noise(rng, 4, 5, 2, 65535))
    add_png("rgba8.png", 16, 16, 6, 8, noise(rng, 16, 16, 4, 255))
    add_png("rgba16.png", 6, 4, 6, 16, noise(rng, 6, 4, 4, 65535))
    # The compression: stored, fixed and dynamic blocks; IDATs of 7 bytes; ancillary chunks to skip; long copies.
    smooth = [[(x * 4 + y) & 255 for x in range(64) for _ in range(3)] for y in range(40)]
    add_png("stored.png", 64, 40, 2, 8, smooth, level=0)
    add_png("fixed.png", 64, 40, 2, 8, smooth, strategy=zlib.Z_FIXED)
    add_png("split.png", 64, 40, 2, 8, smooth, split=7,
            extra=((b"gAMA", struct.pack(">I", 45455)), (b"tEXt", b"Comment\x00ignored")))
    # Random rows, each again 25 rows below: copies from 30 025 bytes back, near the end of the 32 KB window.
    pattern = noise(rng, 400, 25, 3, 255)
    pattern += [row[:] for row in pattern] + [row[:] for row in pattern[:10]]
    add_png("window.png", 400, 60, 2, 8, pattern, filters=(0,))
    # Resizing: down by non-integer ratios, up, to one pixel, a changed aspect.
    photo = [[v for x in range(64) for v in ((x * 4) & 255, (y * 6) & 255, (x * y) & 255,
                                             255 if (x // 8 + y // 8) % 3 else (x * 9) & 255)] for y in range(40)]
    add_png("photo.png", 64, 40, 6, 8, photo, sizes=((0, 0), (48, 48), (17, 11), (128, 80), (1, 1), (3, 64),
                                                  (0, 0, "square"), (16, 16, "square")))

    # GIFs written here.
    pal4 = [(255, 0, 0), (0, 200, 0), (0, 0, 255), (250, 250, 250)]
    still = [(x + y) % 4 for y in range(8) for x in range(8)]
    data = gif(8, 8, pal4, [{"rect": (0, 0, 8, 8), "indices": still}])
    pictures, durations = gif_pictures(8, 8, pal4, [{"rect": (0, 0, 8, 8), "indices": still}])
    good.append(("still.gif", data, pictures, durations, ((0, 0), (5, 5), (16, 16))))
    local = [(10, 10, 10), (240, 200, 0), (0, 160, 255), (255, 0, 255), (90, 90, 90), (1, 2, 3), (7, 7, 7),
             (200, 30, 60)]
    frames = [
        {"rect": (0, 0, 12, 10), "indices": [(x * y) % 4 for y in range(10) for x in range(12)], "delay": 0},
        {"rect": (3, 2, 5, 4), "indices": [(x + 2 * y) % 8 for y in range(4) for x in range(5)], "palette": local,
         "transparent": 1, "disposal": 2, "delay": 1},
        {"rect": (1, 1, 6, 6), "indices": [(x ^ y) % 4 for y in range(6) for x in range(6)], "transparent": 0,
         "disposal": 3, "delay": 25},
        {"rect": (8, 5, 6, 6), "indices": [3] * 36, "disposal": 1, "delay": 7},  # beyond the screen: clipped
        {"rect": (0, 0, 2, 2), "indices": [2, 2, 2, 2], "delay": 300},
    ]
    data = gif(12, 10, pal4, frames)
    pictures, durations = gif_pictures(12, 10, pal4, frames)
    good.append(("disposal.gif", data, pictures, durations, ((0, 0), (6, 5), (25, 21), (5, 5, "square"))))
    tall = [{"rect": (0, 0, 16, 19), "indices": [(x // 4 + y) % 4 for y in range(19) for x in range(16)],
             "interlace": True}]
    pictures, durations = gif_pictures(16, 19, pal4, tall)
    good.append(("interlaced.gif", gif(16, 19, pal4, tall), pictures, durations, ((0, 0),)))
    pal256 = [(rng.randrange(256), rng.randrange(256), rng.randrange(256)) for _ in range(256)]
    big = [{"rect": (0, 0, 96, 80), "indices": [rng.randrange(256) for _ in range(96 * 80)]}]
    pictures, durations = gif_pictures(96, 80, pal256, big)
    good.append(("full_table.gif", gif(96, 80, pal256, big), pictures, durations, ((0, 0), (48, 40))))
    good.append(("deferred_clear.gif", gif(96, 80, pal256, big, deferred=True), pictures, durations, ((0, 0),)))
    two = [{"rect": (0, 0, 7, 3), "indices": [x % 2 for x in range(21)], "min_size": 2}]
    pictures, durations = gif_pictures(7, 3, [(0, 0, 0), (255, 255, 255)], two)
    good.append(("two_colors.gif", gif(7, 3, [(0, 0, 0), (255, 255, 255)], two, version=b"GIF87a"), pictures,
                 durations, ((0, 0),)))

    # GIFs written by Pillow: the project's icons (the same files the firmware compiles in), and an animation of its.
    for path in sorted((ROOT / "projects").glob("*/assets/icons/*.gif")):
        data = path.read_bytes()
        pictures, durations = pillow_pictures(data)
        good.append((Path(os.path.relpath(path, TESTS)).as_posix(), data, pictures, durations, ((0, 0),)))
    from PIL import Image
    images = []
    for k in range(4):
        image = Image.new("RGBA", (20, 14), (0, 0, 0, 0))
        for y in range(14):
            for x in range(20):
                if (x - 2 * k - 4) ** 2 + (y - 7) ** 2 < 20:
                    image.putpixel((x, y), (255, 60 * k, 255 - 60 * k, 255))
        images.append(image)
    buffer = io.BytesIO()
    images[0].save(buffer, "GIF", save_all=True, append_images=images[1:], duration=[50, 80, 120, 0], loop=0,
                   disposal=2, transparency=0)
    pictures, durations = pillow_pictures(buffer.getvalue())
    good.append(("pillow.gif", buffer.getvalue(), pictures, durations, ((0, 0), (10, 7))))

    # Refusals.
    rgba = png(4, 4, 6, 8, noise(rng, 4, 4, 4, 255))
    bad.append(("not_an_image.bin", b"hello, not an image", "not_an_image"))
    bad.append(("empty.bin", b"", "not_an_image"))
    bad.append(("truncated.png", rgba[:len(rgba) - 30], "truncated"))
    flipped = bytearray(rgba)
    flipped[45] ^= 0x10  # in the IDAT: its CRC no longer holds
    bad.append(("bad_crc.png", bytes(flipped), "corrupt"))
    stream = zlib.compress(b"\x00" + bytes(16) + b"\x00" + bytes(16) + b"\x00" + bytes(16) + b"\x00" + bytes(16))
    stream = stream[:-4] + bytes((stream[-4] ^ 1,)) + stream[-3:]
    bad.append(("bad_adler.png", b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 4, 4, 8, 6, 0, 0, 0)) +
                chunk(b"IDAT", stream) + chunk(b"IEND", b""), "corrupt"))
    raw = zlib.compress(b"\x07\x01\x02\x03\x04\x00\x05\x06\x07\x08")  # filter 7: none such
    bad.append(("bad_filter.png", b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 4, 2, 8, 0, 0, 0, 0)) +
                chunk(b"IDAT", raw) + chunk(b"IEND", b""), "corrupt"))
    bad.append(("interlaced.png", png(4, 4, 6, 8, noise(rng, 4, 4, 4, 255), interlace=1), "unsupported"))
    bad.append(("critical.png", png(4, 4, 6, 8, noise(rng, 4, 4, 4, 255), extra=((b"ABCD", b"x"),)), "unsupported"))
    bad.append(("too_large.png", b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 5000, 2, 8, 0, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(b"")) + chunk(b"IEND", b""), "too_large"))
    bad.append(("bad_depth.png", b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 2, 2, 4, 2, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(bytes(9))) + chunk(b"IEND", b""), "corrupt"))
    bad.append(("short_rows.png", b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 4, 4, 8, 0, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(bytes(10))) + chunk(b"IEND", b""), "truncated"))
    bad.append(("long_rows.png", b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 2, 2, 8, 0, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(bytes(9))) + chunk(b"IEND", b""), "corrupt"))
    animated = gif(12, 10, pal4, frames)
    bad.append(("truncated.gif", animated[:len(animated) // 2], "truncated"))
    bad.append(("empty_screen.gif", b"GIF89a" + struct.pack("<HH", 0, 5) + bytes(3) + b"\x3b", "corrupt"))
    bad.append(("too_large.gif", b"GIF89a" + struct.pack("<HH", 600, 600) + bytes(3) + b"\x3b", "too_large"))
    bad.append(("no_frame.gif", b"GIF89a" + struct.pack("<HH", 4, 4) + bytes(3) + b"\x3b", "corrupt"))
    # A code beyond the next free one: 3 bits each, clear (4), 0, then 7 while the next free code is 6.
    bits = 4 | 0 << 3 | 7 << 6
    bad.append(("bad_code.gif", b"GIF89a" + struct.pack("<HH", 4, 1) + b"\x80\x00\x00" + bytes(6) +
                b"\x2c" + struct.pack("<HHHHB", 0, 0, 4, 1, 0) + b"\x02\x02" + struct.pack("<H", bits) + b"\x00\x3b",
                "corrupt"))
    return good, bad


def icon_arrays_crc(bits, palette, frames):
    """CRC-32 of an icon's arrays: its bits, its palette (2 bytes each), each frame's offset (4) and duration (2), its
    pixels; little-endian."""
    data = bytearray([bits])
    for color in palette:
        data += struct.pack("<H", color)
    offset = 0
    for pixels, duration in frames:
        data += struct.pack("<IH", offset, duration)
        offset += len(pixels)
    for pixels, _ in frames:
        data += pixels
    return zlib.crc32(bytes(data)) & 0xFFFFFFFF


def icon_arrays(pictures, durations, size):
    """icons.py's rules on pictures already at the icon's size, plus the nearest colour past 254 (remote_icon.h)."""
    palette, index, indexed = [0], {}, []
    for picture, duration in zip(pictures, durations):
        pixels = []
        for row in resize(picture, size, size):
            for color, opaque in row:
                if not opaque:
                    pixels.append(0)
                    continue
                if color not in index:
                    if len(palette) < 255:
                        index[color] = len(palette)
                        palette.append(color)
                    else:
                        def expand(c):
                            return ((c >> 11 & 31) << 3 | (c >> 13 & 7), (c >> 5 & 63) << 2 | (c >> 9 & 3),
                                    (c & 31) << 3 | (c >> 2 & 7))
                        want = expand(color)
                        distances = [sum((a - b) ** 2 for a, b in zip(want, expand(p))) for p in palette[1:]]
                        index[color] = 1 + distances.index(min(distances))
                pixels.append(index[color])
        indexed.append((pixels, max(10, duration)))
    bits = 4 if len(palette) <= 16 else 8
    frames = []
    for pixels, duration in indexed:
        if bits == 8:
            frames.append((bytes(pixels), duration))
        else:
            out = bytearray()
            for y in range(size):
                row = pixels[y * size:(y + 1) * size]
                for x in range(0, size, 2):
                    out.append(row[x] << 4 | (row[x + 1] if x + 1 < size else 0))
            frames.append((bytes(out), duration))
    return bits, palette, frames


def icon_lines(good):
    """icons.txt: <file> <size> ok <bits> <palette entries> <frames> <crc32>, or <file> <size> <result>."""
    sys.path.insert(0, str(ROOT / "components" / "zilloscope"))
    import icons  # the compiled icons' own code: the arrays the firmware gets
    lines = [
        "# Icons read from an image (components/zilloscope_gfx/remote_icon.h), checked by tests/contracts_test.cpp",
        "# natively and in WebAssembly. Written by make_vectors.py: for the projects' icons, the arrays",
        "# components/zilloscope/icons.py compiles in (the same file must give the same icon); the others by its rules.",
        "# CRC-32 of the arrays: bits (1 byte), palette (2 bytes each), each frame's offset (4) and duration (2),",
        "# then the pixels; little-endian.",
        "#",
        "#   <file, from tests/> <size> ok <bits> <palette entries> <frames> <crc32>",
        "#   <file, from tests/> <size> <result>",
        "",
    ]
    for path in sorted((ROOT / "projects").glob("*/assets/icons/*.gif")):
        name, size = path.stem.rsplit("_", 1)
        data = icons._load(path, 0, 0, path.stem, int(size))
        crc = icon_arrays_crc(data.bits, data.palette, data.frames)
        lines.append(f"{os.path.relpath(path, TESTS)} {size} ok {data.bits} {len(data.palette)} {len(data.frames)} "
                     f"{crc:08x}")
    by_name = {name: (pictures, durations) for name, _, pictures, durations, _ in good}
    for name, size in (("pillow.gif", 16), ("disposal.gif", 8), ("still.gif", 8), ("full_table.gif", 48),
                       ("photo.png", 32), ("rgba8.png", 16)):
        pictures, durations = by_name[name]
        bits, palette, frames = icon_arrays(pictures, durations, size)
        crc = icon_arrays_crc(bits, palette, frames)
        lines.append(f"image-decoding/files/{name} {size} ok {bits} {len(palette)} {len(frames)} {crc:08x}")
    lines.append("image-decoding/files/truncated.gif 8 truncated")
    lines.append("image-decoding/files/many_frames.gif 4 too_large")
    lines.append("image-decoding/files/big_icon.png 400 too_large")
    return "\n".join(lines) + "\n"


def build():
    good, bad = cases()
    files = {}
    lines = [
        "# The image decoder (components/zilloscope_gfx/image_decoder.h), checked by tests/contracts_test.cpp natively",
        "# and in WebAssembly. Written by make_vectors.py (next to this file): the files and the pixels expected, from",
        "# the pictures they were made from (or Pillow's decoding, for the files Pillow wrote), resized by its own box",
        "# filter. CRC-32 of each frame: for each pixel, row by row, its RGB565 colour (2 bytes, little-endian) and its",
        "# opacity (1 byte; a transparent pixel's colour 0).",
        "#",
        "# A JPEG's pixels are Pillow's (libjpeg-turbo) at the scale the decoder picks (1/8, 1/4, 1/2, 1), then resized.",
        "# \"square\": the source's centred square only (ImageCrop::CENTER_SQUARE).",
        "#",
        "#   <file, from tests/> <width> <height> [square] ok <out width> <out height> <frames> <duration_ms>:<crc32>...",
        "#   <file, from tests/> 0 0 <result>",
        "",
    ]
    for name, data, pictures, durations, sizes in good:
        path = name if "/" in name else f"image-decoding/files/{name}"
        if "/" not in name:
            files[name] = data
        for ow, oh, *crop in sizes:
            shown = [centre_square(p) for p in pictures] if crop else pictures
            sh, sw = len(shown[0]), len(shown[0][0])
            w, h = ow or sw, oh or sh
            frames = " ".join(f"{d}:{crc_of(resize(p, w, h)):08x}" for p, d in zip(shown, durations))
            lines.append(f"{path} {ow} {oh}{' square' if crop else ''} ok {w} {h} {len(pictures)} {frames}")
    jpegs, jpeg_bad = jpeg_cases()
    for name, data, decodes in jpegs:
        files[name] = data
        from PIL import Image
        sw, sh = Image.open(io.BytesIO(data)).size
        for ow, oh, square in decodes:
            scale, w, h = jpeg_scale(sw, sh, ow, oh, square)
            picture = jpeg_picture(data, scale)
            if square:
                picture = centre_square(picture)
            crop = " square" if square else ""
            lines.append(f"image-decoding/files/{name} {ow} {oh}{crop} ok {w} {h} 1 0:{crc_of(resize(picture, w, h)):08x}")
    for name, data, result in bad + jpeg_bad:
        files[name] = data
        lines.append(f"image-decoding/files/{name} 0 0 {result}")
    # For the icons: a GIF of 65 frames, beyond kMaxIconFrames; a picture too big for 64 KB of pixels at 400 x 400 (4 colours: 4 bits a pixel).
    blink = [{"rect": (0, 0, 4, 4), "indices": [k % 4] * 16, "delay": 2} for k in range(65)]
    files["many_frames.gif"] = gif(4, 4, [(255, 0, 0), (0, 255, 0), (0, 0, 255), (255, 255, 255)], blink)
    files["big_icon.png"] = png(2, 2, 6, 8, [[255, 0, 0, 255, 0, 255, 0, 255], [0, 0, 255, 255, 9, 9, 9, 255]])
    return files, "\n".join(lines) + "\n", icon_lines(good)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--check", action="store_true", help="compare with the files on disk, write nothing")
    args = parser.parse_args()
    files, vectors, icon_vectors = build()
    folder = HERE / "files"
    if args.check:
        differ = [name for name, data in files.items() if not (folder / name).is_file()
                  or (folder / name).read_bytes() != data]
        if (HERE / "vectors.txt").read_text() != vectors:
            differ.append("vectors.txt")
        if (HERE / "icons.txt").read_text() != icon_vectors:
            differ.append("icons.txt")
        if differ:
            print("differ: " + ", ".join(differ))
            return 1
        print(f"{len(files)} files and vectors.txt as written")
        return 0
    folder.mkdir(exist_ok=True)
    for old in folder.iterdir():
        if old.name not in files:
            old.unlink()
    for name, data in files.items():
        (folder / name).write_bytes(data)
    (HERE / "vectors.txt").write_text(vectors)
    (HERE / "icons.txt").write_text(icon_vectors)
    print(f"{len(files)} files, {vectors.count(' ok ')} decodings, {vectors.count(' 0 0 ') - vectors.count(' 0 0 ok ')} refusals")
    return 0


if __name__ == "__main__":
    sys.exit(main())
