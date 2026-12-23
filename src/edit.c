/*
 * MP3 Tag Reader and Editor
 * Copyright (c) 2026 Contributors. Licensed under the MIT License.
 *
 * File: src/edit.c
 * Description:
 *   Safe binary ID3v2 tag editor, frame inserter/updater, single-frame deleter,
 *   and full tag stripper with atomic file replacement and accurate synchsafe
 *   header size recalculation.
 */

#include "edit.h"

#include <stdlib.h>
#include <string.h>

#define COPY_CHUNK_SIZE 65536U

/* Returns true if all bytes in UTF-8 string s are 7-bit ASCII */
static bool is_pure_ascii(const char *s)
{
    for (const unsigned char *p = (const unsigned char *)s; *p != '\0'; p++) {
        if (*p >= 0x80U) {
            return false;
        }
    }
    return true;
}

/* Decode one UTF-8 code point and advance pointer */
static uint32_t utf8_next(const unsigned char **pp)
{
    const unsigned char *p = *pp;
    uint32_t c = p[0];
    if (c < 0x80U) {
        *pp = p + 1;
        return c;
    }
    if ((c & 0xE0U) == 0xC0U && p[1] != 0U) {
        *pp = p + 2;
        return ((c & 0x1FU) << 6) | (uint32_t)(p[1] & 0x3FU);
    }
    if ((c & 0xF0U) == 0xE0U && p[1] != 0U && p[2] != 0U) {
        *pp = p + 3;
        return ((c & 0x0FU) << 12) | ((uint32_t)(p[1] & 0x3FU) << 6) | (uint32_t)(p[2] & 0x3FU);
    }
    if ((c & 0xF8U) == 0xF0U && p[1] != 0U && p[2] != 0U && p[3] != 0U) {
        *pp = p + 4;
        return ((c & 0x07U) << 18) | ((uint32_t)(p[1] & 0x3FU) << 12) |
               ((uint32_t)(p[2] & 0x3FU) << 6) | (uint32_t)(p[3] & 0x3FU);
    }
    *pp = p + 1;
    return '?';
}

/* Encode UTF-8 string into UTF-16LE with BOM (returns heap buffer + byte len) */
static uint8_t *utf8_to_utf16le_bom(const char *utf8, size_t *out_len)
{
    size_t src_len = strlen(utf8);
    /* Max 2 bytes BOM + 4 bytes per UTF-8 byte */
    uint8_t *buf = (uint8_t *)malloc(2U + src_len * 4U + 4U);
    if (!buf) {
        return NULL;
    }

    size_t pos = 0U;
    buf[pos++] = 0xFFU;
    buf[pos++] = 0xFEU;

    const unsigned char *p = (const unsigned char *)utf8;
    while (*p != '\0') {
        uint32_t cp = utf8_next(&p);
        if (cp <= 0xFFFFU) {
            buf[pos++] = (uint8_t)(cp & 0xFFU);
            buf[pos++] = (uint8_t)((cp >> 8) & 0xFFU);
        } else {
            uint32_t v = cp - 0x10000U;
            uint16_t hi = (uint16_t)(0xD800U + (v >> 10));
            uint16_t lo = (uint16_t)(0xDC00U + (v & 0x3FFU));
            buf[pos++] = (uint8_t)(hi & 0xFFU);
            buf[pos++] = (uint8_t)((hi >> 8) & 0xFFU);
            buf[pos++] = (uint8_t)(lo & 0xFFU);
            buf[pos++] = (uint8_t)((lo >> 8) & 0xFFU);
        }
    }

    *out_len = pos;
    return buf;
}

/* Build encoded frame payload for a text frame or COMM frame */
static Status build_frame_payload(TagField field, const char *value, uint8_t target_major,
                                  uint8_t **data_out, uint32_t *size_out)
{
    if (!value || !data_out || !size_out) {
        return STATUS_FAILURE;
    }

    bool is_comm = (field == FIELD_COMMENT);
    size_t val_len = strlen(value);

    /* Use UTF-8 (0x03) for ID3v2.4, Latin-1 (0x00) for ASCII in ID3v2.3,
     * and UTF-16LE with BOM (0x01) for non-ASCII UTF-8 in ID3v2.3. */
    if (target_major == 4U || is_pure_ascii(value)) {
        uint8_t enc = (target_major == 4U) ? 0x03U : 0x00U;
        size_t prefix = is_comm ? 5U : 1U; /* [enc] or [enc]['e']['n']['g'][0x00] */
        size_t total = prefix + val_len;
        uint8_t *buf = (uint8_t *)malloc(total > 0U ? total : 1U);
        if (!buf) {
            return STATUS_FAILURE;
        }
        buf[0] = enc;
        if (is_comm) {
            buf[1] = 'e';
            buf[2] = 'n';
            buf[3] = 'g';
            buf[4] = 0x00U;
        }
        if (val_len > 0U) {
            memcpy(buf + prefix, value, val_len);
        }
        *data_out = buf;
        *size_out = (uint32_t)total;
        return STATUS_SUCCESS;
    }

    /* Non-ASCII in ID3v2.3 -> UTF-16LE with BOM */
    size_t u16_len = 0U;
    uint8_t *u16 = utf8_to_utf16le_bom(value, &u16_len);
    if (!u16) {
        return STATUS_FAILURE;
    }
    size_t prefix = is_comm ? 6U : 1U; /* [0x01] or [0x01]['e']['n']['g'][0x00][0x00] */
    size_t total = prefix + u16_len;
    uint8_t *buf = (uint8_t *)malloc(total);
    if (!buf) {
        free(u16);
        return STATUS_FAILURE;
    }
    buf[0] = 0x01U;
    if (is_comm) {
        buf[1] = 'e';
        buf[2] = 'n';
        buf[3] = 'g';
        buf[4] = 0x00U;
        buf[5] = 0x00U;
    }
    memcpy(buf + prefix, u16, u16_len);
    free(u16);
    *data_out = buf;
    *size_out = (uint32_t)total;
    return STATUS_SUCCESS;
}

/* Upgrade an ID3v2.2 frame list to ID3v2.3 frame IDs/formats */
static Status upgrade_v22_frames(const Id3FrameList *src, Id3FrameList *dst)
{
    uint8_t zero_flags[2] = {0U, 0U};

    for (size_t i = 0U; i < src->count; i++) {
        const Id3Frame *f = &src->items[i];

        if (strcmp(f->id, "PIC") == 0) {
            Id3Picture pic;
            if (id3_parse_picture_frame(f, 2U, &pic)) {
                size_t mime_len = strlen(pic.mime_type);
                size_t desc_len = strlen(pic.description);
                size_t total = 1U + mime_len + 1U + 1U + desc_len + 1U + pic.image_size;
                uint8_t *buf = (uint8_t *)malloc(total);
                if (!buf) {
                    return STATUS_FAILURE;
                }
                size_t pos = 0U;
                buf[pos++] = 0x00U; /* ISO-8859-1 */
                memcpy(buf + pos, pic.mime_type, mime_len + 1U);
                pos += mime_len + 1U;
                buf[pos++] = pic.picture_type;
                memcpy(buf + pos, pic.description, desc_len + 1U);
                pos += desc_len + 1U;
                memcpy(buf + pos, pic.image_data, pic.image_size);

                Status st = id3_frame_list_push(dst, "APIC", zero_flags, buf, (uint32_t)total);
                free(buf);
                if (st != STATUS_SUCCESS) {
                    return STATUS_FAILURE;
                }
            }
            continue;
        }

        const char *mapped = id3_v22_to_v23_id(f->id);
        if (mapped) {
            if (id3_frame_list_push(dst, mapped, zero_flags, f->data, f->size) != STATUS_SUCCESS) {
                return STATUS_FAILURE;
            }
        }
    }
    return STATUS_SUCCESS;
}

/* Seed ID3v2.3 frames from an existing ID3v1 tag when no ID3v2 tag exists */
static Status seed_frames_from_v1(const Id3v1Tag *v1, Id3FrameList *list)
{
    uint8_t zero_flags[2] = {0U, 0U};
    struct {
        TagField field;
        const char *val;
    } entries[6];
    char track_buf[16];
    const char *genre_str = (v1->genre_code != 0xFFU) ? id3_genre_name(v1->genre_code) : "";

    entries[0].field = FIELD_TITLE;   entries[0].val = v1->title;
    entries[1].field = FIELD_ARTIST;  entries[1].val = v1->artist;
    entries[2].field = FIELD_ALBUM;   entries[2].val = v1->album;
    entries[3].field = FIELD_YEAR;    entries[3].val = v1->year;
    entries[4].field = FIELD_GENRE;   entries[4].val = genre_str;
    entries[5].field = FIELD_COMMENT; entries[5].val = v1->comment;

    for (size_t i = 0U; i < 6U; i++) {
        if (entries[i].val && entries[i].val[0] != '\0') {
            uint8_t *payload = NULL;
            uint32_t psize = 0U;
            if (build_frame_payload(entries[i].field, entries[i].val, 3U, &payload, &psize) != STATUS_SUCCESS) {
                return STATUS_FAILURE;
            }
            const char *fid = id3_field_to_frame_id(entries[i].field, 3U);
            Status st = id3_frame_list_push(list, fid, zero_flags, payload, psize);
            free(payload);
            if (st != STATUS_SUCCESS) {
                return STATUS_FAILURE;
            }
        }
    }

    if (v1->is_v1_1 && v1->track > 0U) {
        snprintf(track_buf, sizeof(track_buf), "%u", (unsigned)v1->track);
        uint8_t *payload = NULL;
        uint32_t psize = 0U;
        if (build_frame_payload(FIELD_TRACK, track_buf, 3U, &payload, &psize) != STATUS_SUCCESS) {
            return STATUS_FAILURE;
        }
        Status st = id3_frame_list_push(list, "TRCK", zero_flags, payload, psize);
        free(payload);
        if (st != STATUS_SUCCESS) {
            return STATUS_FAILURE;
        }
    }

    return STATUS_SUCCESS;
}

static bool frame_matches_field(const char *frame_id, TagField field)
{
    switch (field) {
        case FIELD_TITLE:     return strcmp(frame_id, "TIT2") == 0;
        case FIELD_ARTIST:    return strcmp(frame_id, "TPE1") == 0;
        case FIELD_ALBUM:     return strcmp(frame_id, "TALB") == 0;
        case FIELD_YEAR:      return strcmp(frame_id, "TYER") == 0 || strcmp(frame_id, "TDRC") == 0;
        case FIELD_TRACK:     return strcmp(frame_id, "TRCK") == 0;
        case FIELD_GENRE:     return strcmp(frame_id, "TCON") == 0;
        case FIELD_COMMENT:   return strcmp(frame_id, "COMM") == 0;
        case FIELD_COMPOSER:  return strcmp(frame_id, "TCOM") == 0;
        case FIELD_ALBUM_ART: return strcmp(frame_id, "APIC") == 0;
        default:              return false;
    }
}

/* Remove all frames matching field; returns count removed */
static size_t remove_matching_frames(Id3FrameList *list, TagField field)
{
    size_t removed = 0U;
    size_t w = 0U;
    for (size_t r = 0U; r < list->count; r++) {
        if (frame_matches_field(list->items[r].id, field)) {
            free(list->items[r].data);
            removed++;
        } else {
            if (w != r) {
                list->items[w] = list->items[r];
            }
            w++;
        }
    }
    list->count = w;
    return removed;
}

/* Update first matching frame in place (removing any duplicates) or append a new frame */
static Status upsert_frame(Id3FrameList *list, TagField field, const char *value, uint8_t target_major)
{
    const char *target_id = id3_field_to_frame_id(field, target_major);
    if (!target_id) {
        return STATUS_FAILURE;
    }

    uint8_t *payload = NULL;
    uint32_t psize = 0U;
    if (build_frame_payload(field, value, target_major, &payload, &psize) != STATUS_SUCCESS) {
        return STATUS_FAILURE;
    }

    bool updated = false;
    size_t w = 0U;
    for (size_t r = 0U; r < list->count; r++) {
        if (frame_matches_field(list->items[r].id, field)) {
            if (!updated) {
                free(list->items[r].data);
                strncpy(list->items[r].id, target_id, 4U);
                list->items[r].id[4] = '\0';
                list->items[r].flags[0] = 0U;
                list->items[r].flags[1] = 0U;
                list->items[r].data = payload;
                list->items[r].size = psize;
                updated = true;
                if (w != r) {
                    list->items[w] = list->items[r];
                }
                w++;
            } else {
                free(list->items[r].data);
            }
        } else {
            if (w != r) {
                list->items[w] = list->items[r];
            }
            w++;
        }
    }
    list->count = w;

    if (!updated) {
        uint8_t zero_flags[2] = {0U, 0U};
        Status st = id3_frame_list_push(list, target_id, zero_flags, payload, psize);
        free(payload);
        return st;
    }

    return STATUS_SUCCESS;
}

/* Stream exact byte range [start_offset, end_offset) from src to dst */
static Status copy_file_range(FILE *src, FILE *dst, uint64_t start_offset, uint64_t end_offset)
{
    if (start_offset > end_offset) {
        return STATUS_FAILURE;
    }
    if (fseek(src, (long)start_offset, SEEK_SET) != 0) {
        return STATUS_FAILURE;
    }

    uint8_t *buf = (uint8_t *)malloc(COPY_CHUNK_SIZE);
    if (!buf) {
        return STATUS_FAILURE;
    }

    uint64_t remaining = end_offset - start_offset;
    while (remaining > 0U) {
        size_t chunk = (remaining < COPY_CHUNK_SIZE) ? (size_t)remaining : COPY_CHUNK_SIZE;
        size_t n = fread(buf, 1U, chunk, src);
        if (n == 0U) {
            free(buf);
            return STATUS_FAILURE;
        }
        if (fwrite(buf, 1U, n, dst) != n) {
            free(buf);
            return STATUS_FAILURE;
        }
        remaining -= n;
    }

    free(buf);
    return STATUS_SUCCESS;
}

/* Write complete rewritten MP3 (optional ID3v2 header + frames, plus audio slice) atomically */
static Status rewrite_mp3_file(const char *filepath, bool write_v2, uint8_t target_major,
                               const Id3FrameList *frames, uint64_t audio_start, uint64_t audio_end)
{
    size_t path_len = strlen(filepath);
    char *tmp_path = (char *)malloc(path_len + 16U);
    if (!tmp_path) {
        return STATUS_FAILURE;
    }
    snprintf(tmp_path, path_len + 16U, "%s.id3tmp", filepath);

    FILE *src = fopen(filepath, "rb");
    if (!src) {
        fprintf(stderr, "ERROR: Unable to open '%s' for reading.\n", filepath);
        free(tmp_path);
        return STATUS_FAILURE;
    }

    FILE *dst = fopen(tmp_path, "wb");
    if (!dst) {
        fprintf(stderr, "ERROR: Unable to create temporary file '%s'.\n", tmp_path);
        fclose(src);
        free(tmp_path);
        return STATUS_FAILURE;
    }

    if (write_v2 && frames && frames->count > 0U) {
        uint64_t body_size = 0U;
        for (size_t i = 0U; i < frames->count; i++) {
            body_size += 10U + (uint64_t)frames->items[i].size;
        }
        if (body_size > 0x0FFFFFFFU) {
            fprintf(stderr, "ERROR: Resulting ID3v2 tag exceeds maximum 256 MiB synchsafe limit.\n");
            fclose(dst);
            fclose(src);
            remove(tmp_path);
            free(tmp_path);
            return STATUS_FAILURE;
        }

        uint8_t hdr[ID3V2_HEADER_SIZE];
        hdr[0] = 'I';
        hdr[1] = 'D';
        hdr[2] = '3';
        hdr[3] = target_major;
        hdr[4] = 0x00U;
        hdr[5] = 0x00U;
        id3_encode_synchsafe((uint32_t)body_size, hdr + 6);

        if (fwrite(hdr, 1U, ID3V2_HEADER_SIZE, dst) != ID3V2_HEADER_SIZE) {
            fclose(dst);
            fclose(src);
            remove(tmp_path);
            free(tmp_path);
            return STATUS_FAILURE;
        }

        for (size_t i = 0U; i < frames->count; i++) {
            const Id3Frame *f = &frames->items[i];
            uint8_t fhdr[10];
            memcpy(fhdr, f->id, 4U);
            if (target_major == 4U) {
                id3_encode_synchsafe(f->size, fhdr + 4);
            } else {
                id3_write_be32(f->size, fhdr + 4);
            }
            fhdr[8] = f->flags[0];
            fhdr[9] = f->flags[1];

            if (fwrite(fhdr, 1U, 10U, dst) != 10U) {
                fclose(dst);
                fclose(src);
                remove(tmp_path);
                free(tmp_path);
                return STATUS_FAILURE;
            }
            if (f->size > 0U && fwrite(f->data, 1U, f->size, dst) != f->size) {
                fclose(dst);
                fclose(src);
                remove(tmp_path);
                free(tmp_path);
                return STATUS_FAILURE;
            }
        }
    }

    if (copy_file_range(src, dst, audio_start, audio_end) != STATUS_SUCCESS) {
        fprintf(stderr, "ERROR: Failed while copying MP3 audio payload.\n");
        fclose(dst);
        fclose(src);
        remove(tmp_path);
        free(tmp_path);
        return STATUS_FAILURE;
    }

    int close_dst = fclose(dst);
    fclose(src);
    if (close_dst != 0) {
        fprintf(stderr, "ERROR: Failed to flush temporary file '%s'.\n", tmp_path);
        remove(tmp_path);
        free(tmp_path);
        return STATUS_FAILURE;
    }

    if (id3_replace_file(tmp_path, filepath) != STATUS_SUCCESS) {
        fprintf(stderr, "ERROR: Failed to replace '%s' with updated file.\n", filepath);
        remove(tmp_path);
        free(tmp_path);
        return STATUS_FAILURE;
    }

    free(tmp_path);
    return STATUS_SUCCESS;
}

Status edit_mp3_tags(const char *filepath, const TagEditSpec *edits, size_t edit_count)
{
    if (!filepath || filepath[0] == '\0' || !edits || edit_count == 0U) {
        fprintf(stderr, "ERROR: Invalid edit arguments.\n");
        return STATUS_FAILURE;
    }

    for (size_t i = 0U; i < edit_count; i++) {
        if (edits[i].field == FIELD_NONE || edits[i].field == FIELD_ALBUM_ART) {
            fprintf(stderr, "ERROR: Unsupported tag modifier for edit operation.\n");
            return STATUS_FAILURE;
        }
        if (!edits[i].value) {
            fprintf(stderr, "ERROR: Missing value for %s tag.\n", id3_field_name(edits[i].field));
            return STATUS_FAILURE;
        }
    }

    FILE *fp = fopen(filepath, "rb");
    if (!fp) {
        fprintf(stderr, "ERROR: Unable to open '%s'.\n", filepath);
        return STATUS_FAILURE;
    }

    Id3v2Header v2;
    Id3v1Tag v1;
    if (!id3_validate_mp3_stream(fp, &v2, &v1)) {
        fprintf(stderr, "ERROR: '%s' is not a valid MP3 file.\n", filepath);
        fclose(fp);
        return STATUS_FAILURE;
    }

    uint64_t fsize = 0U;
    if (id3_file_size(fp, &fsize) != STATUS_SUCCESS) {
        fclose(fp);
        return STATUS_FAILURE;
    }

    Id3FrameList frames;
    id3_frame_list_init(&frames);
    uint8_t target_major = 3U;

    if (v2.present) {
        if (v2.major_version == 2U) {
            Id3FrameList v22_frames;
            id3_frame_list_init(&v22_frames);
            Status st = id3_parse_frames(fp, &v2, &v22_frames);
            if (st == STATUS_SUCCESS) {
                st = upgrade_v22_frames(&v22_frames, &frames);
            }
            id3_frame_list_free(&v22_frames);
            if (st != STATUS_SUCCESS) {
                fprintf(stderr, "ERROR: Failed to parse/upgrade ID3v2.2 frames.\n");
                id3_frame_list_free(&frames);
                fclose(fp);
                return STATUS_FAILURE;
            }
            target_major = 3U;
        } else {
            target_major = v2.major_version; /* Preserve v2.3 or v2.4 */
            if (id3_parse_frames(fp, &v2, &frames) != STATUS_SUCCESS) {
                fprintf(stderr, "ERROR: Failed to parse ID3v2 frames.\n");
                id3_frame_list_free(&frames);
                fclose(fp);
                return STATUS_FAILURE;
            }
        }
    } else if (v1.present) {
        if (seed_frames_from_v1(&v1, &frames) != STATUS_SUCCESS) {
            id3_frame_list_free(&frames);
            fclose(fp);
            return STATUS_FAILURE;
        }
    }

    fclose(fp);

    for (size_t i = 0U; i < edit_count; i++) {
        if (upsert_frame(&frames, edits[i].field, edits[i].value, target_major) != STATUS_SUCCESS) {
            fprintf(stderr, "ERROR: Failed to update %s tag.\n", id3_field_name(edits[i].field));
            id3_frame_list_free(&frames);
            return STATUS_FAILURE;
        }
    }

    uint64_t audio_start = v2.present ? v2.audio_offset : 0U;
    Status st = rewrite_mp3_file(filepath, true, target_major, &frames, audio_start, fsize);
    id3_frame_list_free(&frames);

    if (st == STATUS_SUCCESS) {
        for (size_t i = 0U; i < edit_count; i++) {
            printf("INFO: Updated %-8s -> \"%s\"\n",
                   id3_field_name(edits[i].field), edits[i].value);
        }
    }
    return st;
}

Status delete_mp3_tag(const char *filepath, TagField field)
{
    if (!filepath || filepath[0] == '\0' || field == FIELD_NONE) {
        fprintf(stderr, "ERROR: Invalid arguments for tag deletion.\n");
        return STATUS_FAILURE;
    }

    FILE *fp = fopen(filepath, "rb");
    if (!fp) {
        fprintf(stderr, "ERROR: Unable to open '%s'.\n", filepath);
        return STATUS_FAILURE;
    }

    Id3v2Header v2;
    if (id3_read_v2_header(fp, &v2) != STATUS_SUCCESS || !v2.present) {
        fprintf(stderr, "ERROR: No ID3v2 tag found in '%s'.\n", filepath);
        fclose(fp);
        return STATUS_FAILURE;
    }

    uint64_t fsize = 0U;
    if (id3_file_size(fp, &fsize) != STATUS_SUCCESS) {
        fclose(fp);
        return STATUS_FAILURE;
    }

    Id3FrameList frames;
    id3_frame_list_init(&frames);
    uint8_t target_major = 3U;

    if (v2.major_version == 2U) {
        Id3FrameList v22_frames;
        id3_frame_list_init(&v22_frames);
        Status st = id3_parse_frames(fp, &v2, &v22_frames);
        if (st == STATUS_SUCCESS) {
            st = upgrade_v22_frames(&v22_frames, &frames);
        }
        id3_frame_list_free(&v22_frames);
        if (st != STATUS_SUCCESS) {
            id3_frame_list_free(&frames);
            fclose(fp);
            return STATUS_FAILURE;
        }
    } else {
        target_major = v2.major_version;
        if (id3_parse_frames(fp, &v2, &frames) != STATUS_SUCCESS) {
            id3_frame_list_free(&frames);
            fclose(fp);
            return STATUS_FAILURE;
        }
    }
    fclose(fp);

    size_t removed = remove_matching_frames(&frames, field);
    if (removed == 0U) {
        fprintf(stderr, "ERROR: %s tag not found in '%s'.\n", id3_field_name(field), filepath);
        id3_frame_list_free(&frames);
        return STATUS_FAILURE;
    }

    /* If all frames were deleted, remove the ID3v2 header cleanly as well */
    bool write_v2 = (frames.count > 0U);
    Status st = rewrite_mp3_file(filepath, write_v2, target_major, &frames, v2.audio_offset, fsize);
    id3_frame_list_free(&frames);

    if (st == STATUS_SUCCESS) {
        printf("INFO: Deleted %s tag (%zu frame%s removed) from '%s'.\n",
               id3_field_name(field), removed, removed == 1U ? "" : "s", filepath);
    }
    return st;
}

Status delete_all_mp3_tags(const char *filepath)
{
    if (!filepath || filepath[0] == '\0') {
        fprintf(stderr, "ERROR: Missing MP3 file path.\n");
        return STATUS_FAILURE;
    }

    FILE *fp = fopen(filepath, "rb");
    if (!fp) {
        fprintf(stderr, "ERROR: Unable to open '%s'.\n", filepath);
        return STATUS_FAILURE;
    }

    Id3v2Header v2;
    Id3v1Tag v1;
    if (!id3_validate_mp3_stream(fp, &v2, &v1)) {
        fprintf(stderr, "ERROR: '%s' is not a valid MP3 file.\n", filepath);
        fclose(fp);
        return STATUS_FAILURE;
    }

    if (!v2.present && !v1.present) {
        fprintf(stderr, "ERROR: No ID3 tags found in '%s'.\n", filepath);
        fclose(fp);
        return STATUS_FAILURE;
    }

    uint64_t fsize = 0U;
    if (id3_file_size(fp, &fsize) != STATUS_SUCCESS) {
        fclose(fp);
        return STATUS_FAILURE;
    }
    fclose(fp);

    uint64_t audio_start = v2.present ? v2.audio_offset : 0U;
    uint64_t audio_end = v1.present ? (fsize - ID3V1_TAG_SIZE) : fsize;

    if (audio_start > audio_end) {
        fprintf(stderr, "ERROR: Overlapping ID3v2/ID3v1 tag regions in '%s'.\n", filepath);
        return STATUS_FAILURE;
    }

    Status st = rewrite_mp3_file(filepath, false, 3U, NULL, audio_start, audio_end);
    if (st == STATUS_SUCCESS) {
        uint64_t stripped = (audio_start) + (fsize - audio_end);
        printf("INFO: Removed all ID3 tags from '%s' (%llu bytes stripped; audio preserved).\n",
               filepath, (unsigned long long)stripped);
    }
    return st;
}
