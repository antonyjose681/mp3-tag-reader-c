#!/usr/bin/env python3
"""
End-to-end automated test suite for MP3 Tag Reader and Editor.

Usage:
    python3 tests/run_tests.py ./mp3_tag_reader
"""

from __future__ import annotations

import os
import shutil
import subprocess
import sys
import tempfile

# Allow importing sibling generator module
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import generate_samples as gen  # noqa: E402


def decode_synchsafe(raw: bytes) -> int:
    assert len(raw) == 4
    assert all((b & 0x80) == 0 for b in raw), f"Invalid synchsafe bytes: {raw.hex()}"
    return ((raw[0] & 0x7F) << 21) | ((raw[1] & 0x7F) << 14) | ((raw[2] & 0x7F) << 7) | (raw[3] & 0x7F)


def run_cli(binary: str, args: list[str]) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [binary, *args],
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        check=False,
    )


def extract_audio_from_v2(path: str) -> tuple[int, int, bytes]:
    with open(path, "rb") as fh:
        data = fh.read()
    assert data[:3] == b"ID3", "Expected ID3v2 header"
    major = data[3]
    flags = data[5]
    tag_size = decode_synchsafe(data[6:10])
    footer = 10 if (major == 4 and (flags & 0x10)) else 0
    return major, tag_size, data[10 + tag_size + footer :]


def assert_no_temp_files(directory: str) -> None:
    leftovers = [f for f in os.listdir(directory) if f.endswith(".id3tmp")]
    assert not leftovers, f"Leftover temp files found: {leftovers}"


def run_all_tests(binary: str) -> int:
    passed = 0
    failed = 0
    audio = gen.make_mpeg_audio_payload(4)
    png = gen.make_tiny_png(16, 16)

    def test(name: str, fn) -> None:
        nonlocal passed, failed
        try:
            fn()
            print(f"  [PASS] {name}")
            passed += 1
        except AssertionError as exc:
            print(f"  [FAIL] {name}: {exc}")
            failed += 1
        except Exception as exc:  # pragma: no cover
            print(f"  [ERROR] {name}: {exc}")
            failed += 1

    with tempfile.TemporaryDirectory(prefix="mp3_tag_tests_") as tmpdir:

        def t_help_and_version() -> None:
            r1 = run_cli(binary, ["-h"])
            assert r1.returncode == 0 and "Usage:" in r1.stdout
            r2 = run_cli(binary, ["--help"])
            assert r2.returncode == 0 and "Tag Modifiers:" in r2.stdout
            r3 = run_cli(binary, ["-V"])
            assert r3.returncode == 0 and "mp3_tag_reader v" in r3.stdout

        def t_view_v23_reordered_utf16_genre_art() -> None:
            p = os.path.join(tmpdir, "v23_complex.mp3")
            # Intentionally non-standard frame order + UTF-16LE + UTF-16BE + numeric genre + APIC
            title_u16le = b"\x01\xFF\xFE" + "Starlight Café".encode("utf-16-le")
            artist_u16be = b"\x02" + "Luna Echo".encode("utf-16-be")
            frames = [
                gen.make_v23_frame("COMM", b"\x00eng\x00desc\x00Recorded live in studio"),
                gen.make_v23_frame("TCON", b"\x00(24)"),  # Soundtrack
                gen.make_v23_frame("APIC", gen.build_apic_v23(png, "image/png", 3, "Main Cover")),
                gen.make_v23_frame("TPE1", artist_u16be),
                gen.make_v23_frame("TRCK", b"\x007/12"),
                gen.make_v23_frame("TYER", b"\x002025"),
                gen.make_v23_frame("TALB", b"\x00Neon Nights"),
                gen.make_v23_frame("TIT2", title_u16le),
            ]
            with open(p, "wb") as fh:
                fh.write(gen.build_id3v23(frames, padding=16) + audio)

            r = run_cli(binary, ["-v", p])
            assert r.returncode == 0, r.stderr
            assert "ID3v2.3.0" in r.stdout
            assert "Starlight Café" in r.stdout
            assert "Luna Echo" in r.stdout
            assert "Neon Nights" in r.stdout
            assert "2025" in r.stdout
            assert "7/12" in r.stdout
            assert "Soundtrack" in r.stdout
            assert "Recorded live in studio" in r.stdout
            assert "Cover (front)" in r.stdout and "image/png" in r.stdout
            assert f"{len(png)} bytes" in r.stdout

        def t_view_and_edit_v24_synchsafe_unicode() -> None:
            p = os.path.join(tmpdir, "v24.mp3")
            frames = [
                gen.make_v24_frame("TIT2", b"\x03" + "Über Drift".encode("utf-8")),
                gen.make_v24_frame("TPE1", b"\x03Synthwave Lab"),
                gen.make_v24_frame("TDRC", b"\x032024"),
                gen.make_v24_frame("TCON", b"\x0317"),  # Rock
            ]
            with open(p, "wb") as fh:
                fh.write(gen.build_id3v24(frames, with_footer=True) + audio)

            rv = run_cli(binary, ["-v", p])
            assert rv.returncode == 0, rv.stderr
            assert "ID3v2.4.0" in rv.stdout
            assert "Über Drift" in rv.stdout
            assert "2024" in rv.stdout
            assert "Rock" in rv.stdout

            # Edit year (TDRC), title (UTF-8), and insert missing comment in ID3v2.4
            re_res = run_cli(binary, ["-e", p, "-t", "Café Noir", "-y", "2026", "-c", "Remastered"])
            assert re_res.returncode == 0, re_res.stderr
            assert "ID3v2.4.0" in re_res.stdout
            assert "Café Noir" in re_res.stdout
            assert "2026" in re_res.stdout
            assert "Remastered" in re_res.stdout

            major, _, after_audio = extract_audio_from_v2(p)
            assert major == 4
            assert after_audio == audio, "Audio bytes mutated after ID3v2.4 edit!"
            assert_no_temp_files(tmpdir)

        def t_view_and_upgrade_v22() -> None:
            p = os.path.join(tmpdir, "v22.mp3")
            frames = [
                gen.make_v22_frame("TT2", b"\x00Retro Signal"),
                gen.make_v22_frame("TP1", b"\x00Analog Band"),
                gen.make_v22_frame("TYE", b"\x001999"),
                gen.make_v22_frame("PIC", gen.build_pic_v22(png, "PNG", 3, "Vintage")),
            ]
            with open(p, "wb") as fh:
                fh.write(gen.build_id3v22(frames) + audio)

            rv = run_cli(binary, ["-v", p])
            assert rv.returncode == 0, rv.stderr
            assert "ID3v2.2.0" in rv.stdout
            assert "Retro Signal" in rv.stdout
            assert "image/png" in rv.stdout

            # Editing v2.2 upgrades cleanly to v2.3 while preserving artwork & audio
            re_res = run_cli(binary, ["-e", "-t", "Modern Signal", p])
            assert re_res.returncode == 0, re_res.stderr
            assert "ID3v2.3.0" in re_res.stdout
            assert "Modern Signal" in re_res.stdout
            assert "Analog Band" in re_res.stdout
            assert "image/png" in re_res.stdout

            _, _, after_audio = extract_audio_from_v2(p)
            assert after_audio == audio

        def t_view_and_edit_v11() -> None:
            p = os.path.join(tmpdir, "v11_only.mp3")
            v1 = gen.build_id3v11("Old Classic", "Vinyl Artist", "Greatest Hits", "1988", "Mono mix", 5, 17)
            with open(p, "wb") as fh:
                fh.write(audio + v1)

            rv = run_cli(binary, ["-v", p])
            assert rv.returncode == 0, rv.stderr
            assert "ID3v1.1" in rv.stdout
            assert "Old Classic" in rv.stdout
            assert "Track" in rv.stdout and "5" in rv.stdout
            assert "Rock" in rv.stdout

            # Editing ID3v1-only MP3 seeds ID3v2.3 tag with existing fields + new edit
            re_res = run_cli(binary, ["-e", p, "-t", "Remastered Classic"])
            assert re_res.returncode == 0, re_res.stderr
            assert "ID3v2.3.0" in re_res.stdout
            assert "Remastered Classic" in re_res.stdout
            assert "Vinyl Artist" in re_res.stdout

        def t_edit_both_cli_orders_grow_shrink_and_unicode_v23() -> None:
            p = os.path.join(tmpdir, "edit_orders.mp3")
            gen.generate_default_sample(p)

            # Order 1: -e <modifier> <value> <file> (growing value significantly)
            long_title = "A Much Longer Symphonic Title Than Before With Extended Words"
            r1 = run_cli(binary, ["-e", "-t", long_title, p])
            assert r1.returncode == 0, r1.stderr
            assert long_title in r1.stdout
            _, _, a1 = extract_audio_from_v2(p)
            assert a1 == audio

            # Order 2: -e <file> <mod1> <val1> <mod2> <val2> ... (shrinking + inserting + Unicode in v2.3)
            r2 = run_cli(binary, [
                "-e", p,
                "-t", "Hi",
                "-a", "Björk",
                "-A", "Solstice",
                "-y", "2027",
                "-T", "3/9",
                "-G", "Ambient",
                "-c", "Crisp audio",
                "-C", "Jane Doe",
            ])
            assert r2.returncode == 0, r2.stderr
            for expected in ("Hi", "Björk", "Solstice", "2027", "3/9", "Ambient", "Crisp audio", "Jane Doe"):
                assert expected in r2.stdout, f"Missing '{expected}' in output:\n{r2.stdout}"
            _, _, a2 = extract_audio_from_v2(p)
            assert a2 == audio
            assert_no_temp_files(tmpdir)

        def t_extract_album_art_explicit_and_auto() -> None:
            p = os.path.join(tmpdir, "art_song.mp3")
            gen.generate_default_sample(p)

            explicit_out = os.path.join(tmpdir, "extracted.png")
            r1 = run_cli(binary, ["-x", p, explicit_out])
            assert r1.returncode == 0, r1.stderr
            with open(explicit_out, "rb") as fh:
                assert fh.read() == png, "Extracted PNG does not match embedded artwork!"

            # Auto-derived output path: art_song_cover.png
            r2 = run_cli(binary, ["-x", p])
            assert r2.returncode == 0, r2.stderr
            auto_out = os.path.join(tmpdir, "art_song_cover.png")
            assert os.path.exists(auto_out), "Auto-derived cover image not created"
            with open(auto_out, "rb") as fh:
                assert fh.read() == png

        def t_delete_single_tag_and_art() -> None:
            p = os.path.join(tmpdir, "delete_one.mp3")
            gen.generate_default_sample(p)

            # Delete comment (-d <mod> <file>)
            r1 = run_cli(binary, ["-d", "-c", p])
            assert r1.returncode == 0, r1.stderr
            rv1 = run_cli(binary, ["-v", p])
            assert "Comment" not in rv1.stdout
            assert "Midnight Echo" in rv1.stdout

            # Delete album art (-d <file> --art)
            r2 = run_cli(binary, ["-d", p, "--art"])
            assert r2.returncode == 0, r2.stderr
            rv2 = run_cli(binary, ["-v", p])
            assert "Album Art" not in rv2.stdout

            # Deleting already-removed tag fails gracefully
            r3 = run_cli(binary, ["-d", p, "-c"])
            assert r3.returncode != 0

            _, _, after_audio = extract_audio_from_v2(p)
            assert after_audio == audio
            assert_no_temp_files(tmpdir)

        def t_delete_all_tags_v2_and_v1() -> None:
            p = os.path.join(tmpdir, "delete_all.mp3")
            v2 = gen.build_id3v23([gen.make_v23_frame("TIT2", b"\x00Temporary")])
            v1 = gen.build_id3v11("Temporary", "Artist", "Album", "2026", "Note", 1, 13)
            with open(p, "wb") as fh:
                fh.write(v2 + audio + v1)

            r = run_cli(binary, ["-D", p])
            assert r.returncode == 0, r.stderr

            with open(p, "rb") as fh:
                stripped = fh.read()
            assert stripped == audio, "Delete-all did not leave exact raw audio payload!"

            # Viewing stripped file reports no ID3 tags
            rv = run_cli(binary, ["-v", p])
            assert rv.returncode != 0
            assert "No ID3 tag found" in rv.stderr

            # Editing raw tagless MP3 creates fresh ID3v2.3 tag cleanly
            re_res = run_cli(binary, ["-e", p, "-t", "Reborn Track"])
            assert re_res.returncode == 0, re_res.stderr
            assert "Reborn Track" in re_res.stdout
            _, _, after_audio = extract_audio_from_v2(p)
            assert after_audio == audio

        def t_error_handling() -> None:
            # Missing arguments
            assert run_cli(binary, []).returncode != 0
            # Unknown flag
            assert run_cli(binary, ["--bogus"]).returncode != 0
            # Nonexistent file
            assert run_cli(binary, ["-v", os.path.join(tmpdir, "missing.mp3")]).returncode != 0
            # Invalid non-MP3 file
            bad = os.path.join(tmpdir, "not_audio.txt")
            with open(bad, "w", encoding="utf-8") as fh:
                fh.write("Just plain text, not an MP3 file at all.")
            assert run_cli(binary, ["-v", bad]).returncode != 0
            assert run_cli(binary, ["-e", bad, "-t", "Nope"]).returncode != 0
            assert run_cli(binary, ["-D", bad]).returncode != 0
            # Extract art when none exists
            no_art = os.path.join(tmpdir, "no_art.mp3")
            with open(no_art, "wb") as fh:
                fh.write(gen.build_id3v23([gen.make_v23_frame("TIT2", b"\x00No Art")]) + audio)
            assert run_cli(binary, ["-x", no_art]).returncode != 0
            assert_no_temp_files(tmpdir)

        def t_repo_sample_smoke() -> None:
            sample = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                                  "samples", "sample.mp3")
            if os.path.exists(sample):
                copy = os.path.join(tmpdir, "sample_copy.mp3")
                shutil.copy2(sample, copy)
                r = run_cli(binary, ["-v", copy])
                assert r.returncode == 0, r.stderr
                assert "Midnight Echo" in r.stdout

        tests = [
            ("Help & version flags", t_help_and_version),
            ("View ID3v2.3 (reordered frames, UTF-16LE/BE, genre code, APIC)", t_view_v23_reordered_utf16_genre_art),
            ("View & edit ID3v2.4 (synchsafe sizes, UTF-8, TDRC, footer)", t_view_and_edit_v24_synchsafe_unicode),
            ("View & upgrade ID3v2.2 (3-char frames & PIC -> APIC)", t_view_and_upgrade_v22),
            ("View & promote ID3v1.1 fallback tag", t_view_and_edit_v11),
            ("Edit tags (both CLI orders, grow/shrink, batch, UTF-16LE v2.3)", t_edit_both_cli_orders_grow_shrink_and_unicode_v23),
            ("Extract embedded album artwork (explicit & auto path)", t_extract_album_art_explicit_and_auto),
            ("Delete individual tag & album art", t_delete_single_tag_and_art),
            ("Delete all ID3v2 + ID3v1 tags & re-tag raw MP3", t_delete_all_tags_v2_and_v1),
            ("Error handling & temp-file cleanup", t_error_handling),
            ("Repository sample MP3 smoke test", t_repo_sample_smoke),
        ]

        print(f"Running {len(tests)} end-to-end tests against {binary}...")
        for name, fn in tests:
            test(name, fn)

    print(f"\nSummary: {passed} passed, {failed} failed.")
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("Usage: python3 tests/run_tests.py <path-to-mp3_tag_reader>", file=sys.stderr)
        sys.exit(2)
    sys.exit(run_all_tests(sys.argv[1]))
