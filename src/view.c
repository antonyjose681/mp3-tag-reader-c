/*
 * MP3 Tag Reader and Editor
 * Copyright (c) 2026 Contributors. Licensed under the MIT License.
 *
 * File: src/view.c
 * Description:
 *   Implementation of MP3 ID3 tag viewing (ID3v1, v1.1, v2.2, v2.3, v2.4)
 *   and embedded album artwork extraction.
 */

#include "view.h"

#include <stdlib.h>
#include <string.h>

static void print_divider(void)
{
    printf("--------------------------------------------------\n");
}

static void print_id3v1(const Id3v1Tag *v1)
{
    printf("Version ID   : ID3v1.%u\n", v1->is_v1_1 ? 1U : 0U);
    print_divider();
    if (v1->title[0])   printf("%-13s: %s\n", "Title", v1->title);
    if (v1->artist[0])  printf("%-13s: %s\n", "Artist", v1->artist);
    if (v1->album[0])   printf("%-13s: %s\n", "Album", v1->album);
    if (v1->year[0])    printf("%-13s: %s\n", "Year", v1->year);
    if (v1->is_v1_1 && v1->track > 0U) {
        printf("%-13s: %u\n", "Track", (unsigned)v1->track);
    }
    if (v1->genre_code != 0xFFU) {
        printf("%-13s: %s\n", "Genre", id3_genre_name(v1->genre_code));
    }
    if (v1->comment[0]) printf("%-13s: %s\n", "Comment", v1->comment);
}

/* Display preferred standard frames first in clean order, then any extra frames */
static void print_id3v2_frames(const Id3v2Header *hdr, const Id3FrameList *list)
{
    static const char *const ORDERED_IDS[] = {
        "TIT2", "TT2",
        "TPE1", "TP1",
        "TALB", "TAL",
        "TYER", "TDRC", "TYE",
        "TRCK", "TRK",
        "TCON", "TCO",
        "COMM", "COM",
        "TCOM", "TCM",
        "TPE2", "TP2",
        "TPUB", "TPB",
        "TENC", "TEN",
        "TSSE", "TSS",
        "TCOP", "TCR",
        "TPOS", "TPA"
    };
    const size_t ordered_count = sizeof(ORDERED_IDS) / sizeof(ORDERED_IDS[0]);

    bool *printed = (bool *)calloc(list->count > 0U ? list->count : 1U, sizeof(bool));
    if (!printed) {
        return;
    }

    size_t displayed_fields = 0U;

    /* Pass 1: Print known frames in consistent human-friendly order */
    for (size_t o = 0U; o < ordered_count; o++) {
        for (size_t i = 0U; i < list->count; i++) {
            if (printed[i] || strcmp(list->items[i].id, ORDERED_IDS[o]) != 0) {
                continue;
            }
            const Id3Frame *f = &list->items[i];
            const char *label = id3_frame_label(f->id);
            char *value = NULL;

            if (strcmp(f->id, "COMM") == 0 || strcmp(f->id, "COM") == 0) {
                char lang[4];
                value = id3_decode_comm_frame(f->data, f->size, lang);
            } else if (strcmp(f->id, "TCON") == 0 || strcmp(f->id, "TCO") == 0) {
                char *raw = id3_decode_text_frame(f->data, f->size);
                if (raw) {
                    value = id3_format_genre(raw);
                    free(raw);
                }
            } else {
                value = id3_decode_text_frame(f->data, f->size);
            }

            if (value) {
                printf("%-13s: %s\n", label ? label : f->id, value);
                free(value);
                displayed_fields++;
            }
            printed[i] = true;
        }
    }

    /* Pass 2: Display any remaining custom text frames (T*** except TXXX handled neatly) */
    for (size_t i = 0U; i < list->count; i++) {
        if (printed[i]) {
            continue;
        }
        const Id3Frame *f = &list->items[i];
        if (f->id[0] == 'T' && strcmp(f->id, "TXXX") != 0 && strcmp(f->id, "TXX") != 0) {
            char *value = id3_decode_text_frame(f->data, f->size);
            if (value && value[0] != '\0') {
                printf("%-13s: %s\n", f->id, value);
                displayed_fields++;
            }
            free(value);
            printed[i] = true;
        }
    }

    /* Pass 3: Embedded album artwork details (APIC / PIC) */
    size_t art_index = 0U;
    for (size_t i = 0U; i < list->count; i++) {
        const Id3Frame *f = &list->items[i];
        if (strcmp(f->id, "APIC") == 0 || strcmp(f->id, "PIC") == 0) {
            Id3Picture pic;
            if (id3_parse_picture_frame(f, hdr->major_version, &pic)) {
                art_index++;
                if (art_index == 1U) {
                    print_divider();
                }
                printf("Album Art #%zu : %s | MIME: %s | Size: %zu bytes (%.1f KB)\n",
                       art_index,
                       id3_picture_type_name(pic.picture_type),
                       pic.mime_type,
                       pic.image_size,
                       (double)pic.image_size / 1024.0);
                if (pic.description[0] != '\0') {
                    printf("  Description: %s\n", pic.description);
                }
                displayed_fields++;
            }
            printed[i] = true;
        }
    }

    if (displayed_fields == 0U) {
        printf("INFO: ID3v2 header present, but no metadata frames were found.\n");
    }

    free(printed);
}

Status view_mp3_tags(const char *filepath)
{
    if (!filepath || filepath[0] == '\0') {
        fprintf(stderr, "ERROR: Missing MP3 file path.\n");
        return STATUS_FAILURE;
    }

    FILE *fp = fopen(filepath, "rb");
    if (!fp) {
        fprintf(stderr, "ERROR: Unable to open '%s' for reading.\n", filepath);
        return STATUS_FAILURE;
    }

    Id3v2Header v2;
    Id3v1Tag v1;
    if (!id3_validate_mp3_stream(fp, &v2, &v1)) {
        fprintf(stderr, "ERROR: '%s' is not a valid MP3 file (no ID3 tag or MPEG sync found).\n",
                filepath);
        fclose(fp);
        return STATUS_FAILURE;
    }

    if (!v2.present && !v1.present) {
        fprintf(stderr, "ERROR: No ID3 tag found in '%s'.\n", filepath);
        fclose(fp);
        return STATUS_FAILURE;
    }

    print_divider();
    printf("MP3 Tag Reader and Editor (v%s)\n", MP3_TOOL_VERSION);
    printf("File         : %s\n", filepath);
    print_divider();

    if (v2.present) {
        printf("Version ID   : ID3v2.%u.%u (Tag Size: %u bytes)\n",
               (unsigned)v2.major_version,
               (unsigned)v2.revision,
               v2.tag_size);
        print_divider();

        Id3FrameList frames;
        id3_frame_list_init(&frames);
        if (id3_parse_frames(fp, &v2, &frames) != STATUS_SUCCESS) {
            fprintf(stderr, "ERROR: Failed to parse ID3v2 frames in '%s'.\n", filepath);
            id3_frame_list_free(&frames);
            fclose(fp);
            return STATUS_FAILURE;
        }

        print_id3v2_frames(&v2, &frames);
        id3_frame_list_free(&frames);

        if (v1.present) {
            print_divider();
            printf("Note         : Trailing ID3v1.%u tag is also present.\n",
                   v1.is_v1_1 ? 1U : 0U);
        }
    } else {
        print_id3v1(&v1);
    }

    print_divider();
    fclose(fp);
    return STATUS_SUCCESS;
}

static void derive_art_output_path(const char *mp3_path, const char *ext, char *out, size_t out_size)
{
    /* Strip .mp3 extension if present */
    size_t len = strlen(mp3_path);
    size_t stem_len = len;
    if (len >= 4U) {
        const char *tail = mp3_path + (len - 4U);
        if ((tail[0] == '.') &&
            (tail[1] == 'm' || tail[1] == 'M') &&
            (tail[2] == 'p' || tail[2] == 'P') &&
            (tail[3] == '3')) {
            stem_len = len - 4U;
        }
    }
    snprintf(out, out_size, "%.*s_cover.%s", (int)stem_len, mp3_path, ext);
}

Status extract_album_art(const char *filepath, const char *output_path)
{
    if (!filepath || filepath[0] == '\0') {
        fprintf(stderr, "ERROR: Missing MP3 file path.\n");
        return STATUS_FAILURE;
    }

    FILE *fp = fopen(filepath, "rb");
    if (!fp) {
        fprintf(stderr, "ERROR: Unable to open '%s' for reading.\n", filepath);
        return STATUS_FAILURE;
    }

    Id3v2Header v2;
    if (id3_read_v2_header(fp, &v2) != STATUS_SUCCESS || !v2.present) {
        fprintf(stderr, "ERROR: No ID3v2 tag found in '%s'; cannot extract album art.\n", filepath);
        fclose(fp);
        return STATUS_FAILURE;
    }

    Id3FrameList frames;
    id3_frame_list_init(&frames);
    if (id3_parse_frames(fp, &v2, &frames) != STATUS_SUCCESS) {
        fprintf(stderr, "ERROR: Failed to parse ID3v2 frames in '%s'.\n", filepath);
        id3_frame_list_free(&frames);
        fclose(fp);
        return STATUS_FAILURE;
    }
    fclose(fp);

    Id3Picture pic;
    memset(&pic, 0, sizeof(pic));
    bool found = false;
    for (size_t i = 0U; i < frames.count; i++) {
        if (strcmp(frames.items[i].id, "APIC") == 0 || strcmp(frames.items[i].id, "PIC") == 0) {
            if (id3_parse_picture_frame(&frames.items[i], v2.major_version, &pic)) {
                found = true;
                break;
            }
        }
    }

    if (!found) {
        fprintf(stderr, "ERROR: No embedded album artwork found in '%s'.\n", filepath);
        id3_frame_list_free(&frames);
        return STATUS_FAILURE;
    }

    char derived[512];
    const char *dest = output_path;
    if (!dest || dest[0] == '\0') {
        derive_art_output_path(filepath, id3_mime_to_extension(pic.mime_type), derived, sizeof(derived));
        dest = derived;
    }

    FILE *out = fopen(dest, "wb");
    if (!out) {
        fprintf(stderr, "ERROR: Unable to create output image file '%s'.\n", dest);
        id3_frame_list_free(&frames);
        return STATUS_FAILURE;
    }

    size_t written = fwrite(pic.image_data, 1U, pic.image_size, out);
    int close_err = fclose(out);
    if (written != pic.image_size || close_err != 0) {
        fprintf(stderr, "ERROR: Failed while writing artwork to '%s'.\n", dest);
        remove(dest);
        id3_frame_list_free(&frames);
        return STATUS_FAILURE;
    }

    printf("INFO: Extracted %s (%s, %zu bytes) -> %s\n",
           id3_picture_type_name(pic.picture_type),
           pic.mime_type,
           pic.image_size,
           dest);

    id3_frame_list_free(&frames);
    return STATUS_SUCCESS;
}
