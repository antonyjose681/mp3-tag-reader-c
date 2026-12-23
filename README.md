# MP3 Tag Reader and Editor

[![CI](https://github.com/antonyjose681/mp3-tag-reader-c/actions/workflows/ci.yml/badge.svg)](https://github.com/antonyjose681/mp3-tag-reader-c/actions/workflows/ci.yml)
[![C11](https://img.shields.io/badge/C-11-blue.svg)](https://en.cppreference.com/w/c/11)
[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)
[![Build: Make & CMake](https://img.shields.io/badge/Build-Make%20%7C%20CMake-informational.svg)](CMakeLists.txt)
[![Zero Dependencies](https://img.shields.io/badge/Dependencies-None-brightgreen.svg)](#quick-start)

A fast, zero-dependency, cross-platform **C11** command-line utility for inspecting, editing, deleting, and extracting embedded album artwork from MP3 ID3 metadata tags (**ID3v1**, **ID3v1.1**, **ID3v2.2**, **ID3v2.3**, and **ID3v2.4**).

---

## Features

- **Full ID3 Version Support**: Reads ID3v1, ID3v1.1, ID3v2.2, ID3v2.3, and ID3v2.4 tags (including synchsafe integers, extended headers, unsynchronisation, and v2.4 footers).
- **Rich Text Encoding Support**: Decodes ISO-8859-1, UTF-8, UTF-16 (LE/BE with BOM), and UTF-16BE without BOM — and automatically encodes non-ASCII edits as UTF-16LE (ID3v2.3) or UTF-8 (ID3v2.4).
- **Order-Independent Frame Parsing**: Handles ID3v2 frames in any order, expands numeric ID3v1/Winamp genre codes (e.g. `(52)` -> `Electronic`), and properly parses structured `COMM` frames (language + description + comment).
- **Embedded Album Art Inspection & Extraction**: Displays MIME type, picture type, description, and size for `APIC`/`PIC` frames, and extracts cover artwork directly to disk (`-x`).
- **Safe Atomic Editing**: Updates existing frames, inserts missing frames, supports batch multi-tag edits in a single command, upgrades ID3v2.2 -> ID3v2.3 or promotes ID3v1-only files on edit, recalculates exact synchsafe header sizes, and preserves MP3 audio data verbatim via atomic file replacement.
- **Selective & Full Tag Deletion**: Remove an individual tag or album art (`-d`) or strip all ID3v2 and ID3v1 metadata (`-D`).
- **Portable & Sanitizer-Verified**: Pure ISO C11 (`-Wall -Wextra -Wpedantic -Werror`), cross-platform (Linux, macOS, Windows), verified leak-free with AddressSanitizer and UndefinedBehaviorSanitizer.

---

## Quick Start

### Build with Make (Linux / macOS / WSL / MinGW)

```bash
make
./mp3_tag_reader -v samples/sample.mp3
```

### Build with CMake (Linux / macOS / Windows MSVC)

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

---

## CLI Usage

```text
Usage:
  View tags       : ./mp3_tag_reader -v <file.mp3>
  Edit tag(s)     : ./mp3_tag_reader -e <file.mp3> <modifier> "<value>" [<modifier> "<value>" ...]
                    ./mp3_tag_reader -e <modifier> "<value>" <file.mp3>
  Delete one tag  : ./mp3_tag_reader -d <file.mp3> <modifier>
                    ./mp3_tag_reader -d <modifier> <file.mp3>
  Delete all tags : ./mp3_tag_reader -D <file.mp3>
  Extract art     : ./mp3_tag_reader -x <file.mp3> [output_image]
  Show version    : ./mp3_tag_reader -V | --version
  Show help       : ./mp3_tag_reader -h | --help
```

### Tag Modifiers

| Short Flag | Long Flag | Frame ID | Description |
| :--- | :--- | :--- | :--- |
| `-t` | `--title` | `TIT2` | Track title |
| `-a` | `--artist` | `TPE1` | Lead artist / performer |
| `-A` | `--album` | `TALB` | Album title |
| `-y` | `--year` | `TYER` / `TDRC` | Release year |
| `-T` | `--track` | `TRCK` | Track number (e.g. `1/10`) |
| `-g`, `-G` | `--genre` | `TCON` | Genre / content type |
| `-c` | `--comment` | `COMM` | Comment text |
| `-C` | `--composer` | `TCOM` | Composer |
| `-p` | `--art` | `APIC` | Embedded album artwork (for `-d` deletion) |

### Examples

```bash
# View all metadata and embedded artwork details
./mp3_tag_reader -v samples/sample.mp3

# Edit a single tag (either argument order works)
./mp3_tag_reader -e samples/sample.mp3 -t "Midnight Horizon"
./mp3_tag_reader -e -y "2026" samples/sample.mp3

# Update multiple tags in a single atomic rewrite
./mp3_tag_reader -e samples/sample.mp3 -t "Starlight" -a "Nova Pulse" -A "Solstice" -T "2/10"

# Extract embedded cover art (auto-names samples/sample_cover.png if output is omitted)
./mp3_tag_reader -x samples/sample.mp3 cover.png

# Delete a single tag or embedded cover art
./mp3_tag_reader -d samples/sample.mp3 -c
./mp3_tag_reader -d samples/sample.mp3 --art

# Strip all ID3v2 and ID3v1 tags while keeping raw MPEG audio intact
./mp3_tag_reader -D samples/sample.mp3
```

### Sample Output

```text
--------------------------------------------------
MP3 Tag Reader and Editor (v2.0.0)
File         : samples/sample.mp3
--------------------------------------------------
Version ID   : ID3v2.3.0 (Tag Size: 593 bytes)
--------------------------------------------------
Title        : Midnight Echo
Artist       : Nova Pulse
Album        : Digital Horizons
Year         : 2026
Track        : 1/10
Genre        : Electronic
Comment      : Demo track for MP3 Tag Reader and Editor
--------------------------------------------------
Album Art #1 : Cover (front) | MIME: image/png | Size: 355 bytes (0.3 KB)
  Description: Album Cover
--------------------------------------------------
```

---

## Project Structure

```text
MP3-Tag-Reader-and-Editor/
├── .github/workflows/ci.yml   # GitHub Actions CI (Linux ASan/UBSan + macOS + Windows CMake)
├── docs/
│   ├── LAYMAN_GUIDE.md        # Plain-English guide for non-technical readers
│   └── mp3-tag-reader.pdf     # Requirements & design specification document
├── include/
│   ├── id3.h                  # Core ID3 constants, structs, decoders & binary helpers
│   ├── view.h                 # Tag viewing & album artwork extraction interface
│   └── edit.h                 # Tag editing, single deletion & full strip interface
├── src/
│   ├── id3.c                  # Synchsafe/endian utilities, UTF-16/UTF-8/Latin-1 decoders, frame parser
│   ├── view.c                 # ID3v1/v2.2/v2.3/v2.4 metadata printer & APIC/PIC extractor
│   ├── edit.c                 # Atomic binary rewriter, upsert/delete/strip engine
│   └── main.c                 # CLI argument parser & command dispatcher
├── samples/
│   └── sample.mp3             # Self-contained synthetic MP3 demo with ID3v2.3 tags & PNG cover art
├── tests/
│   ├── generate_samples.py    # Reproducible synthetic MP3 fixture generator
│   └── run_tests.py           # End-to-end automated test suite (binary & CLI verification)
├── CMakeLists.txt             # Cross-platform CMake build + CTest integration
├── Makefile                   # GNU Make build (all, debug, asan, sample, test, install, clean)
├── CONTRIBUTING.md            # Contribution & coding guidelines
└── LICENSE                    # MIT License
```

---

## Testing & Verification

Run the full automated test suite (11 end-to-end test scenarios verifying ID3v1.1, ID3v2.2, ID3v2.3, ID3v2.4, UTF-16/UTF-8 round-tripping, artwork extraction, single/full tag deletion, error handling, and byte-for-byte audio preservation):

```bash
# Release build + tests
make test

# AddressSanitizer + UndefinedBehaviorSanitizer build + tests
make asan && make test
```

Regenerate the demo MP3 file at any time:

```bash
make sample
```

---

## References

- [Plain-English Guide (Layman's Document)](docs/LAYMAN_GUIDE.md)
- [Requirements & Design Specification](docs/mp3-tag-reader.pdf)
- [ID3v2.3.0 Informal Standard](https://id3.org/id3v2.3.0)
- [ID3v2.4.0 Structure & Native Frames](https://id3.org/id3v2.4.0-structure)

---

## License

This project is licensed under the [MIT License](LICENSE).
