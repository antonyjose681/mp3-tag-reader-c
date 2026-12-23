# Plain-English Guide to MP3 Tag Reader and Editor

> **Who is this guide for?**
> Anyone — students, reviewers, teammates, or curious readers — who wants to understand what this project does, why it exists, and how it works **without needing a programming background**.

---

## 1. What Is This Project? (The 30-Second Version)

Think of an **MP3 song file** like a **mailed parcel**:

- Inside the box is the **actual music** (the sound you hear when you press Play).
- Stuck to the outside of the box is a **label** containing details about the song: its **Title**, **Artist**, **Album**, **Release Year**, **Track Number**, **Genre**, **Comments**, and even a tiny **Album Cover picture**.

In the audio world, that label is called an **ID3 Tag**.

**MP3 Tag Reader and Editor** is a lightweight computer tool that lets you:
1. **Read** the label on any MP3 file.
2. **Fix or update** any detail on the label (like renaming `"Track01"` to `"Midnight Echo"`).
3. **Pull out** the album cover image and save it as a normal picture file.
4. **Erase** a single unwanted detail — or peel the entire label off — **without ever touching or damaging the music itself**.

---

## 2. Why Is This Useful?

Have you ever opened a music player and seen songs listed like this?

- `Unknown Artist - Audio_04_final.mp3`
- Wrong release year, missing album name, or annoying website links stuffed into the comments
- Missing cover picture, or a great album cover trapped inside an MP3 that you want to save

This tool fixes all of those problems directly from your computer's command line — instantly, offline, and without needing heavy paid software or an internet connection.

---

## 3. What Does an MP3 File Look Like Inside?

Even though an MP3 looks like a single file on your computer, it actually has up to three sections laid out in a row:

```text
+-------------------------------------------------------------------+
|  1. Modern Label (ID3v2)   [Optional, at the very beginning]      |
|     - Song Title, Artist, Album, Year, Track, Genre, Comment      |
|     - Embedded Album Cover Picture (PNG / JPEG)                   |
+-------------------------------------------------------------------+
|  2. The Actual Music (MPEG Audio)                                 |
|     - The sound waves your music player plays                     |
|     - NEVER altered by this tool!                                 |
+-------------------------------------------------------------------+
|  3. Classic Label (ID3v1)  [Optional, tiny 128-byte note at end]  |
|     - Older 1990s-style short summary of Title/Artist/Album       |
+-------------------------------------------------------------------+
```

Over the decades, the label format evolved through several versions (**ID3v1**, **ID3v1.1**, **ID3v2.2**, **ID3v2.3**, and **ID3v2.4**). Many simple programs only understand one version and crash on the others. **This tool understands all five.**

---

## 4. What Can You Do With It?

Here are the 5 everyday actions the program supports:

| Action | Everyday Meaning | Command Example |
| :--- | :--- | :--- |
| **View** (`-v`) | Read everything written on the song's label (and check if it has cover art). | `./mp3_tag_reader -v song.mp3` |
| **Edit** (`-e`) | Change one or several details (Title, Artist, Album, Year, Track, Genre, Comment, Composer). | `./mp3_tag_reader -e song.mp3 -t "New Title" -a "Artist"` |
| **Extract Art** (`-x`) | Copy the embedded album cover out of the song into a standalone `.png` or `.jpg` image. | `./mp3_tag_reader -x song.mp3 cover.png` |
| **Delete One Tag** (`-d`) | Erase just one field (for example, delete a messy comment or remove the cover picture). | `./mp3_tag_reader -d song.mp3 -c` |
| **Delete All Tags** (`-D`) | Strip away all labels completely, leaving only pure, untouched audio. | `./mp3_tag_reader -D song.mp3` |

---

## 5. How Does It Work Safely Behind the Scenes?

Editing the beginning of a file is trickier than it sounds. If you change a short song title like `"Hi"` to a long title like `"Symphony No. 9 in D Minor"`, the label gets bigger — meaning every byte of the music after it has to shift forward neatly, and the label's "table of contents" size number must be updated so music players don't get confused.

Here is the safe 4-step process our program follows whenever you edit a song:

```text
  [Original MP3]
        │
        ▼  Step 1: Verify it's a real MP3 and read all existing label pieces
  [In-Memory Copy of Labels]
        │
        ▼  Step 2: Apply your edits (or deletions) and recalculate the exact label size
  [Temporary Scratch File: song.mp3.id3tmp]
        │  Step 3: Write the new label + copy the original music untouched
        ▼
  [Swap Scratch File -> Original MP3]
           Step 4: Only after everything succeeds 100%, replace the original file
```

**Why this matters:**
- **Zero corrupted songs:** Because the program writes to a temporary scratch file first and only swaps it in after every single byte succeeds, an unexpected error or interruption will never leave you with a half-broken MP3.
- **Music stays 100% bit-for-bit identical:** The sound quality never drops because the audio portion is copied as-is without re-encoding.
- **International text works seamlessly:** Accented letters and international alphabets (like `"Café"` or `"Björk"`) are automatically translated into the text format each ID3 version expects.

---

## 6. Map of the Project Folders (What Each File Does)

If you open this project on GitHub, here is what each piece is for — in plain English:

- **`src/` (The Engine Room — where the C code lives)**
  - `main.c` — **The Receptionist**: reads the command you typed (like `-v` or `-e`), checks for typos, and sends the request to the right worker.
  - `id3.c` — **The Translator**: understands how ID3 labels are packed inside binary files, translates international text encodings, and knows the list of 192 music genres (e.g., genre `#52` = `"Electronic"`).
  - `view.c` — **The Reader**: neatly prints all song details on your screen and saves embedded cover art images to disk.
  - `edit.c` — **The Editor**: safely updates, inserts, or removes tags using the temporary-file method described above.
- **`include/` (The Blueprints)**
  - `id3.h`, `view.h`, `edit.h` — Shared blueprints that let the four `.c` files talk to each other cleanly.
- **`samples/` (Ready-to-Try Demo)**
  - `sample.mp3` — A tiny, copyright-free sample MP3 file with tags and a cover image already inside so you can test the program immediately.
- **`tests/` (The Quality Inspectors)**
  - `generate_samples.py` — Creates test MP3 files covering every ID3 version and tricky edge case.
  - `run_tests.py` — Automatically runs 11 end-to-end checks every time code changes, proving that viewing, editing, deleting, artwork extraction, and audio integrity all work flawlessly.
- **`docs/` (Documentation)**
  - `LAYMAN_GUIDE.md` — This plain-English guide.
  - `mp3-tag-reader.pdf` — The original technical project requirements and design specification.
- **Build & GitHub Files**
  - `Makefile` & `CMakeLists.txt` — One-command build recipes so anyone on Linux, macOS, or Windows can turn the C source code into a runnable program.
  - `.github/workflows/ci.yml` — Automated GitHub robot that builds and tests the project on Linux, macOS, and Windows every time new code is pushed.
  - `README.md`, `CONTRIBUTING.md`, `LICENSE`, `.gitignore` — Standard open-source handbook, contributor guide, MIT usage permission, and clutter filter.

---

## 7. Plain-English Glossary

| Term | Everyday Explanation |
| :--- | :--- |
| **MP3** | The most common audio file format for music. |
| **ID3 Tag** | The "label" attached to an MP3 file holding information like Title, Artist, Album, and Cover Art. |
| **Frame** | One individual line on that label (for example, `TIT2` is the code name for **Title**, and `APIC` is the code name for **Album Cover**). |
| **CLI (Command-Line Interface)** | Running a program by typing short text commands into a terminal instead of clicking buttons in a window. |
| **C / C11** | A fast, classic programming language widely used for system tools; C11 is a modern standard version of it. |
| **Zero Dependencies** | The program doesn't need you to download extra libraries or plugins — everything it needs is built right in. |
| **Binary Mode** | Reading a file as raw exact bytes rather than plain text, preventing Windows/Linux line-ending conversions from scrambling audio data. |
| **Atomic Replacement** | Writing the updated file completely to a temporary file first and swapping it into place in one step so your original file can't be half-overwritten. |
| **UTF-8 / UTF-16** | Standard ways computers store text so symbols and languages from around the world display properly instead of turning into gibberish. |
| **Automated Tests & CI** | Scripts that automatically check every feature after any edit (and run on GitHub automatically) to catch bugs before users ever see them. |

---

## 8. Try It Yourself in 60 Seconds

Open a terminal in the project folder and run:

```bash
# 1. Build the program
make

# 2. Inspect the included demo song
./mp3_tag_reader -v samples/sample.mp3

# 3. Run the automated self-check (11 tests)
make test
```

You should see the demo song's full details (Title, Artist, Album, Year, Track, Genre, Comment, and Cover Art info) followed by `Summary: 11 passed, 0 failed.`
