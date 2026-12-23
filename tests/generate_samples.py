#!/usr/bin/env python3
"""
Synthetic MP3 fixture generator for MP3 Tag Reader and Editor.

Generates spec-compliant MPEG-1 Layer III audio frames wrapped in
ID3v1.1, ID3v2.2, ID3v2.3, or ID3v2.4 metadata containers (with optional
embedded PNG album artwork) for reproducible testing and demos.
"""

from __future__ import annotations

import os
import struct
import sys
import zlib


def encode_synchsafe(value: int) -> bytes:
    """Encode a 28-bit integer into a 4-byte ID3v2 synchsafe integer."""
    return bytes([
        (value >> 21) & 0x7F,
        (value >> 14) & 0x7F,
        (value >> 7) & 0x7F,
        value & 0x7F,
    ])


def make_tiny_png(width: int = 16, height: int = 16) -> bytes:
    """Build a genuine, valid RGBA PNG image using only Python stdlib."""
    def chunk(ctype: bytes, data: bytes) -> bytes:
        crc = zlib.crc32(ctype + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + ctype + data + struct.pack(">I", crc)

    raw_rows = bytearray()
    for y in range(height):
        raw_rows.append(0)  # Filter type 0 (None)
        for x in range(width):
            # Subtle indigo-to-cyan gradient
            r = (x * 16) & 0xFF
            g = (y * 16) & 0xFF
            b = 200
            a = 255
            raw_rows.extend((r, g, b, a))

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    idat = zlib.compress(bytes(raw_rows), level=9)
    return (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", ihdr)
        + chunk(b"IDAT", idat)
        + chunk(b"IEND", b"")
    )


def make_mpeg_audio_payload(num_frames: int = 4) -> bytes:
    """Create valid silent MPEG-1 Layer III 128 kbps / 44.1 kHz frames (417 B each)."""
    # Header: 0xFF 0xFB 0x90 0x00 => MPEG1, Layer III, no CRC, 128 kbps, 44.1 kHz, no padding
    frame_header = b"\xFF\xFB\x90\x00"
    frame_size = 417
    frame = frame_header + bytes((i % 251) for i in range(frame_size - 4))
    return frame * num_frames


def make_v23_frame(frame_id: str, payload: bytes, flags: bytes = b"\x00\x00") -> bytes:
    return frame_id.encode("ascii") + struct.pack(">I", len(payload)) + flags + payload


def make_v24_frame(frame_id: str, payload: bytes, flags: bytes = b"\x00\x00") -> bytes:
    return frame_id.encode("ascii") + encode_synchsafe(len(payload)) + flags + payload


def make_v22_frame(frame_id: str, payload: bytes) -> bytes:
    size = len(payload)
    size_bytes = bytes([(size >> 16) & 0xFF, (size >> 8) & 0xFF, size & 0xFF])
    return frame_id.encode("ascii") + size_bytes + payload


def build_apic_v23(image_bytes: bytes, mime: str = "image/png",
                   pic_type: int = 3, desc: str = "Front Cover") -> bytes:
    return (
        b"\x00"
        + mime.encode("ascii") + b"\x00"
        + bytes([pic_type])
        + desc.encode("latin-1") + b"\x00"
        + image_bytes
    )


def build_pic_v22(image_bytes: bytes, fmt: str = "PNG",
                  pic_type: int = 3, desc: str = "Cover") -> bytes:
    return (
        b"\x00"
        + fmt.encode("ascii")[:3]
        + bytes([pic_type])
        + desc.encode("latin-1") + b"\x00"
        + image_bytes
    )


def build_id3v23(frames: list[bytes], padding: int = 0) -> bytes:
    body = b"".join(frames) + (b"\x00" * padding)
    header = b"ID3\x03\x00\x00" + encode_synchsafe(len(body))
    return header + body


def build_id3v24(frames: list[bytes], with_footer: bool = False) -> bytes:
    body = b"".join(frames)
    flags = 0x10 if with_footer else 0x00
    sz = encode_synchsafe(len(body))
    header = bytes([ord("I"), ord("D"), ord("3"), 4, 0, flags]) + sz
    footer = (bytes([ord("3"), ord("D"), ord("I"), 4, 0, flags]) + sz) if with_footer else b""
    return header + body + footer


def build_id3v22(frames: list[bytes]) -> bytes:
    body = b"".join(frames)
    header = b"ID3\x02\x00\x00" + encode_synchsafe(len(body))
    return header + body


def build_id3v11(title: str, artist: str, album: str, year: str,
                 comment: str, track: int, genre: int) -> bytes:
    def pad(text: str, length: int) -> bytes:
        raw = text.encode("latin-1")[:length]
        return raw + b"\x00" * (length - len(raw))

    return (
        b"TAG"
        + pad(title, 30)
        + pad(artist, 30)
        + pad(album, 30)
        + pad(year, 4)
        + pad(comment, 28)
        + b"\x00"
        + bytes([track & 0xFF, genre & 0xFF])
    )


def generate_default_sample(output_path: str) -> None:
    """Create the repository demo file samples/sample.mp3."""
    png = make_tiny_png()
    frames = [
        make_v23_frame("TIT2", b"\x00Midnight Echo"),
        make_v23_frame("TPE1", b"\x00Nova Pulse"),
        make_v23_frame("TALB", b"\x00Digital Horizons"),
        make_v23_frame("TYER", b"\x002026"),
        make_v23_frame("TRCK", b"\x001/10"),
        make_v23_frame("TCON", b"\x00(52)"),  # Electronic
        make_v23_frame("COMM", b"\x00eng\x00Demo track for MP3 Tag Reader and Editor"),
        make_v23_frame("APIC", build_apic_v23(png, "image/png", 3, "Album Cover")),
    ]
    data = build_id3v23(frames, padding=32) + make_mpeg_audio_payload(4)
    os.makedirs(os.path.dirname(os.path.abspath(output_path)), exist_ok=True)
    with open(output_path, "wb") as fh:
        fh.write(data)


if __name__ == "__main__":
    dest = sys.argv[1] if len(sys.argv) > 1 else os.path.join("samples", "sample.mp3")
    generate_default_sample(dest)
    print(f"Generated sample MP3: {dest} ({os.path.getsize(dest)} bytes)")
