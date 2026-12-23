/*
 * MP3 Tag Reader and Editor
 * Copyright (c) 2026 Contributors. Licensed under the MIT License.
 *
 * File: src/id3.c
 * Description:
 *   Core ID3 binary parsing, synchsafe/big-endian encoding, UTF-16/UTF-8/Latin-1
 *   decoding, frame parsing, genre/picture tables, and portable file utilities.
 */

#include "id3.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

/* Standard ID3v1 + Winamp extended genre list (0..191) */
static const char *const ID3_GENRES[] = {
    "Blues", "Classic Rock", "Country", "Dance", "Disco", "Funk", "Grunge",
    "Hip-Hop", "Jazz", "Metal", "New Age", "Oldies", "Other", "Pop", "R&B",
    "Rap", "Reggae", "Rock", "Techno", "Industrial", "Alternative", "Ska",
    "Death Metal", "Pranks", "Soundtrack", "Euro-Techno", "Ambient", "Trip-Hop",
    "Vocal", "Jazz+Funk", "Fusion", "Trance", "Classical", "Instrumental",
    "Acid", "House", "Game", "Sound Clip", "Gospel", "Noise", "AlternRock",
    "Bass", "Soul", "Punk", "Space", "Meditative", "Instrumental Pop",
    "Instrumental Rock", "Ethnic", "Gothic", "Darkwave", "Techno-Industrial",
    "Electronic", "Pop-Folk", "Eurodance", "Dream", "Southern Rock", "Comedy",
    "Cult", "Gangsta", "Top 40", "Christian Rap", "Pop/Funk", "Jungle",
    "Native American", "Cabaret", "New Wave", "Psychedelic", "Rave",
    "Showtunes", "Trailer", "Lo-Fi", "Tribal", "Acid Punk", "Acid Jazz",
    "Polka", "Retro", "Musical", "Rock & Roll", "Hard Rock", "Folk",
    "Folk-Rock", "National Folk", "Swing", "Fast Fusion", "Bebop", "Latin",
    "Revival", "Celtic", "Bluegrass", "Avantgarde", "Gothic Rock",
    "Progressive Rock", "Psychedelic Rock", "Symphonic Rock", "Slow Rock",
    "Big Band", "Chorus", "Easy Listening", "Acoustic", "Humour", "Speech",
    "Chanson", "Opera", "Chamber Music", "Sonata", "Symphony", "Booty Bass",
    "Primus", "Porn Groove", "Satire", "Slow Jam", "Club", "Tango", "Samba",
    "Folklore", "Ballad", "Power Ballad", "Rhythmic Soul", "Freestyle", "Duet",
    "Punk Rock", "Drum Solo", "A Cappella", "Euro-House", "Dance Hall", "Goa",
    "Drum & Bass", "Club-House", "Hardcore Techno", "Terror", "Indie",
    "BritPop", "Negerpunk", "Polsk Punk", "Beat", "Christian Gangsta Rap",
    "Heavy Metal", "Black Metal", "Crossover", "Contemporary Christian",
    "Christian Rock", "Merengue", "Salsa", "Thrash Metal", "Anime", "JPop",
    "Synthpop", "Abstract", "Art Rock", "Baroque", "Bhangra", "Big Beat",
    "Breakbeat", "Chillout", "Downtempo", "Dub", "EBM", "Eclectic", "Electro",
    "Electroclash", "Emo", "Experimental", "Garage", "Global", "IDM",
    "Illbient", "Industro-Goth", "Jam Band", "Krautrock", "Leftfield", "Lounge",
    "Math Rock", "New Romantic", "Nu-Breakz", "Post-Punk", "Post-Rock",
    "Psytrance", "Shoegaze", "Space Rock", "Trop Rock", "World Music",
    "Neoclassical", "Audiobook", "Audio Theatre", "Neue Deutsche Welle",
    "Podcast", "Indie Rock", "G-Funk", "Dubstep", "Garage Rock", "Psybient"
};

#define ID3_GENRE_COUNT (sizeof(ID3_GENRES) / sizeof(ID3_GENRES[0]))

static const char *const ID3_PICTURE_TYPES[] = {
    "Other",
    "32x32 File Icon",
    "Other File Icon",
    "Cover (front)",
    "Cover (back)",
    "Leaflet Page",
    "Media (e.g. label side of CD)",
    "Lead Artist / Performer",
    "Artist / Performer",
    "Conductor",
    "Band / Orchestra",
    "Composer",
    "Lyricist / Text Writer",
    "Recording Location",
    "During Recording",
    "During Performance",
    "Movie / Video Screen Capture",
    "A Bright Coloured Fish",
    "Illustration",
    "Band / Artist Logotype",
    "Publisher / Studio Logotype"
};

#define ID3_PICTURE_TYPE_COUNT (sizeof(ID3_PICTURE_TYPES) / sizeof(ID3_PICTURE_TYPES[0]))

/* Portable strdup replacement (pure ISO C11) */
static char *str_dup_range(const char *s, size_t len)
{
    char *copy = (char *)malloc(len + 1U);
    if (!copy) {
        return NULL;
    }
    if (len > 0U) {
        memcpy(copy, s, len);
    }
    copy[len] = '\0';
    return copy;
}

bool id3_is_synchsafe(const uint8_t b[4])
{
    return ((b[0] | b[1] | b[2] | b[3]) & 0x80U) == 0U;
}

uint32_t id3_decode_synchsafe(const uint8_t b[4])
{
    return ((uint32_t)(b[0] & 0x7FU) << 21) |
           ((uint32_t)(b[1] & 0x7FU) << 14) |
           ((uint32_t)(b[2] & 0x7FU) << 7)  |
           ((uint32_t)(b[3] & 0x7FU));
}

void id3_encode_synchsafe(uint32_t value, uint8_t out[4])
{
    out[0] = (uint8_t)((value >> 21) & 0x7FU);
    out[1] = (uint8_t)((value >> 14) & 0x7FU);
    out[2] = (uint8_t)((value >> 7)  & 0x7FU);
    out[3] = (uint8_t)(value & 0x7FU);
}

uint32_t id3_read_be32(const uint8_t b[4])
{
    return ((uint32_t)b[0] << 24) |
           ((uint32_t)b[1] << 16) |
           ((uint32_t)b[2] << 8)  |
           ((uint32_t)b[3]);
}

uint32_t id3_read_be24(const uint8_t b[3])
{
    return ((uint32_t)b[0] << 16) |
           ((uint32_t)b[1] << 8)  |
           ((uint32_t)b[2]);
}

void id3_write_be32(uint32_t value, uint8_t out[4])
{
    out[0] = (uint8_t)((value >> 24) & 0xFFU);
    out[1] = (uint8_t)((value >> 16) & 0xFFU);
    out[2] = (uint8_t)((value >> 8)  & 0xFFU);
    out[3] = (uint8_t)(value & 0xFFU);
}

uint8_t *id3_deunsync(const uint8_t *src, size_t src_len, size_t *out_len)
{
    uint8_t *dst = (uint8_t *)malloc(src_len > 0U ? src_len : 1U);
    if (!dst) {
        return NULL;
    }

    size_t w = 0U;
    for (size_t r = 0U; r < src_len; r++) {
        dst[w++] = src[r];
        if (src[r] == 0xFFU && (r + 1U) < src_len && src[r + 1U] == 0x00U) {
            r++; /* Skip inserted 0x00 synchronisation byte */
        }
    }

    if (out_len) {
        *out_len = w;
    }
    return dst;
}

Status id3_file_size(FILE *fp, uint64_t *size_out)
{
    if (!fp || !size_out) {
        return STATUS_FAILURE;
    }
    long saved = ftell(fp);
    if (saved < 0) {
        return STATUS_FAILURE;
    }
    if (fseek(fp, 0L, SEEK_END) != 0) {
        return STATUS_FAILURE;
    }
    long end = ftell(fp);
    if (end < 0) {
        return STATUS_FAILURE;
    }
    if (fseek(fp, saved, SEEK_SET) != 0) {
        return STATUS_FAILURE;
    }
    *size_out = (uint64_t)end;
    return STATUS_SUCCESS;
}

Status id3_read_v2_header(FILE *fp, Id3v2Header *hdr)
{
    if (!fp || !hdr) {
        return STATUS_FAILURE;
    }
    memset(hdr, 0, sizeof(*hdr));

    uint64_t fsize = 0U;
    if (id3_file_size(fp, &fsize) != STATUS_SUCCESS) {
        return STATUS_FAILURE;
    }
    if (fsize < ID3V2_HEADER_SIZE) {
        return STATUS_SUCCESS; /* Valid small file, just no ID3v2 header */
    }
    if (fseek(fp, 0L, SEEK_SET) != 0) {
        return STATUS_FAILURE;
    }

    uint8_t raw[ID3V2_HEADER_SIZE];
    if (fread(raw, 1U, ID3V2_HEADER_SIZE, fp) != ID3V2_HEADER_SIZE) {
        return STATUS_FAILURE;
    }

    if (raw[0] != 'I' || raw[1] != 'D' || raw[2] != '3') {
        return STATUS_SUCCESS;
    }
    if (raw[3] < 2U || raw[3] > 4U || raw[4] == 0xFFU) {
        return STATUS_SUCCESS;
    }
    if (!id3_is_synchsafe(raw + 6)) {
        return STATUS_SUCCESS;
    }

    uint32_t tag_size = id3_decode_synchsafe(raw + 6);
    uint64_t footer = (raw[3] == 4U && (raw[5] & ID3V2_FLAG_FOOTER)) ? ID3V2_FOOTER_SIZE : 0U;
    uint64_t total = (uint64_t)ID3V2_HEADER_SIZE + (uint64_t)tag_size + footer;

    if (tag_size > ID3_MAX_TAG_SIZE || total > fsize) {
        return STATUS_FAILURE;
    }

    hdr->present = true;
    hdr->major_version = raw[3];
    hdr->revision = raw[4];
    hdr->flags = raw[5];
    hdr->tag_size = tag_size;
    hdr->audio_offset = total;
    return STATUS_SUCCESS;
}

static void copy_id3v1_field(char *dst, const uint8_t *src, size_t max_len)
{
    size_t len = max_len;
    while (len > 0U && (src[len - 1U] == '\0' || src[len - 1U] == ' ')) {
        len--;
    }
    for (size_t i = 0U; i < len; i++) {
        dst[i] = (src[i] == '\0') ? ' ' : (char)src[i];
    }
    dst[len] = '\0';
}

Status id3_read_v1_tag(FILE *fp, Id3v1Tag *v1)
{
    if (!fp || !v1) {
        return STATUS_FAILURE;
    }
    memset(v1, 0, sizeof(*v1));

    uint64_t fsize = 0U;
    if (id3_file_size(fp, &fsize) != STATUS_SUCCESS) {
        return STATUS_FAILURE;
    }
    if (fsize < ID3V1_TAG_SIZE) {
        return STATUS_SUCCESS;
    }
    if (fseek(fp, (long)(fsize - ID3V1_TAG_SIZE), SEEK_SET) != 0) {
        return STATUS_FAILURE;
    }

    uint8_t raw[ID3V1_TAG_SIZE];
    if (fread(raw, 1U, ID3V1_TAG_SIZE, fp) != ID3V1_TAG_SIZE) {
        return STATUS_FAILURE;
    }

    if (raw[0] != 'T' || raw[1] != 'A' || raw[2] != 'G') {
        return STATUS_SUCCESS;
    }

    v1->present = true;
    copy_id3v1_field(v1->title, raw + 3, 30U);
    copy_id3v1_field(v1->artist, raw + 33, 30U);
    copy_id3v1_field(v1->album, raw + 63, 30U);
    copy_id3v1_field(v1->year, raw + 93, 4U);

    if (raw[125] == 0U && raw[126] != 0U) {
        v1->is_v1_1 = true;
        copy_id3v1_field(v1->comment, raw + 97, 28U);
        v1->track = raw[126];
    } else {
        v1->is_v1_1 = false;
        copy_id3v1_field(v1->comment, raw + 97, 30U);
        v1->track = 0U;
    }
    v1->genre_code = raw[127];
    return STATUS_SUCCESS;
}

bool id3_has_mpeg_sync(FILE *fp, uint64_t offset)
{
    if (!fp) {
        return false;
    }
    uint64_t fsize = 0U;
    if (id3_file_size(fp, &fsize) != STATUS_SUCCESS || offset + 4U > fsize) {
        return false;
    }
    if (fseek(fp, (long)offset, SEEK_SET) != 0) {
        return false;
    }

    uint8_t buf[4096];
    size_t to_read = (fsize - offset < sizeof(buf)) ? (size_t)(fsize - offset) : sizeof(buf);
    size_t n = fread(buf, 1U, to_read, fp);
    for (size_t i = 0U; i + 3U < n; i++) {
        /* MPEG audio frame sync: 11 set bits (0xFF, 0xE0..0xFF),
         * valid MPEG version (bits 4..3 != 01), valid layer (bits 2..1 != 00),
         * valid bitrate index (bits 7..4 of byte 2 != 0xF),
         * valid sample rate index (bits 3..2 of byte 2 != 0x3). */
        if (buf[i] == 0xFFU && (buf[i + 1U] & 0xE0U) == 0xE0U) {
            uint8_t ver = (uint8_t)((buf[i + 1U] >> 3) & 0x03U);
            uint8_t layer = (uint8_t)((buf[i + 1U] >> 1) & 0x03U);
            uint8_t br = (uint8_t)((buf[i + 2U] >> 4) & 0x0FU);
            uint8_t sr = (uint8_t)((buf[i + 2U] >> 2) & 0x03U);
            if (ver != 1U && layer != 0U && br != 0x0FU && sr != 0x03U) {
                return true;
            }
        }
    }
    return false;
}

bool id3_validate_mp3_stream(FILE *fp, Id3v2Header *v2_out, Id3v1Tag *v1_out)
{
    Id3v2Header v2;
    Id3v1Tag v1;
    if (id3_read_v2_header(fp, &v2) != STATUS_SUCCESS) {
        return false;
    }
    if (id3_read_v1_tag(fp, &v1) != STATUS_SUCCESS) {
        return false;
    }
    if (v2_out) {
        *v2_out = v2;
    }
    if (v1_out) {
        *v1_out = v1;
    }
    if (v2.present || v1.present) {
        return true;
    }
    return id3_has_mpeg_sync(fp, 0U);
}

void id3_frame_list_init(Id3FrameList *list)
{
    if (!list) {
        return;
    }
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

void id3_frame_list_free(Id3FrameList *list)
{
    if (!list) {
        return;
    }
    for (size_t i = 0U; i < list->count; i++) {
        free(list->items[i].data);
    }
    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

Status id3_frame_list_push(Id3FrameList *list, const char *id, const uint8_t flags[2],
                           const uint8_t *data, uint32_t size)
{
    if (!list || !id) {
        return STATUS_FAILURE;
    }
    if (list->count == list->capacity) {
        size_t new_cap = (list->capacity == 0U) ? 16U : (list->capacity * 2U);
        Id3Frame *grown = (Id3Frame *)realloc(list->items, new_cap * sizeof(Id3Frame));
        if (!grown) {
            return STATUS_FAILURE;
        }
        list->items = grown;
        list->capacity = new_cap;
    }

    uint8_t *buf = NULL;
    if (size > 0U) {
        buf = (uint8_t *)malloc(size);
        if (!buf) {
            return STATUS_FAILURE;
        }
        if (data) {
            memcpy(buf, data, size);
        } else {
            memset(buf, 0, size);
        }
    }

    Id3Frame *f = &list->items[list->count++];
    memset(f, 0, sizeof(*f));
    strncpy(f->id, id, 4U);
    f->id[4] = '\0';
    if (flags) {
        f->flags[0] = flags[0];
        f->flags[1] = flags[1];
    }
    f->size = size;
    f->data = buf;
    return STATUS_SUCCESS;
}

static bool is_valid_frame_id(const uint8_t *id, size_t len)
{
    for (size_t i = 0U; i < len; i++) {
        if (!((id[i] >= 'A' && id[i] <= 'Z') || (id[i] >= '0' && id[i] <= '9'))) {
            return false;
        }
    }
    return true;
}

Status id3_parse_frames(FILE *fp, const Id3v2Header *hdr, Id3FrameList *list)
{
    if (!fp || !hdr || !hdr->present || !list) {
        return STATUS_FAILURE;
    }
    if (hdr->tag_size == 0U) {
        return STATUS_SUCCESS;
    }
    if (fseek(fp, (long)ID3V2_HEADER_SIZE, SEEK_SET) != 0) {
        return STATUS_FAILURE;
    }

    uint8_t *raw_body = (uint8_t *)malloc(hdr->tag_size);
    if (!raw_body) {
        return STATUS_FAILURE;
    }
    if (fread(raw_body, 1U, hdr->tag_size, fp) != hdr->tag_size) {
        free(raw_body);
        return STATUS_FAILURE;
    }

    uint8_t *body = raw_body;
    size_t body_len = hdr->tag_size;

    /* Tag-level unsynchronisation applies to entire tag body in v2.2 and v2.3 */
    if ((hdr->flags & ID3V2_FLAG_UNSYNC) && hdr->major_version < 4U) {
        size_t decoded_len = 0U;
        uint8_t *decoded = id3_deunsync(raw_body, body_len, &decoded_len);
        free(raw_body);
        if (!decoded) {
            return STATUS_FAILURE;
        }
        body = decoded;
        body_len = decoded_len;
    }

    size_t pos = 0U;

    /* Skip extended header if present */
    if (hdr->flags & ID3V2_FLAG_EXT_HEADER) {
        if (pos + 4U > body_len) {
            free(body);
            return STATUS_FAILURE;
        }
        if (hdr->major_version == 3U) {
            uint32_t ext_size = id3_read_be32(body + pos);
            pos += 4U + (size_t)ext_size;
        } else if (hdr->major_version == 4U) {
            uint32_t ext_size = id3_decode_synchsafe(body + pos);
            if (ext_size < 6U) {
                free(body);
                return STATUS_FAILURE;
            }
            pos += (size_t)ext_size;
        }
        if (pos > body_len) {
            free(body);
            return STATUS_FAILURE;
        }
    }

    size_t frame_hdr_size = (hdr->major_version == 2U) ? 6U : 10U;
    size_t id_len = (hdr->major_version == 2U) ? 3U : 4U;

    while (pos + frame_hdr_size <= body_len) {
        /* Padding begins with 0x00 */
        if (body[pos] == 0x00U) {
            break;
        }
        if (!is_valid_frame_id(body + pos, id_len)) {
            break;
        }

        char frame_id[5];
        memset(frame_id, 0, sizeof(frame_id));
        memcpy(frame_id, body + pos, id_len);

        uint32_t frame_size = 0U;
        uint8_t flags[2] = {0U, 0U};

        if (hdr->major_version == 2U) {
            frame_size = id3_read_be24(body + pos + 3U);
        } else if (hdr->major_version == 3U) {
            frame_size = id3_read_be32(body + pos + 4U);
            flags[0] = body[pos + 8U];
            flags[1] = body[pos + 9U];
        } else {
            /* ID3v2.4 uses synchsafe frame sizes; gracefully handle buggy non-synchsafe writers */
            if (id3_is_synchsafe(body + pos + 4U)) {
                frame_size = id3_decode_synchsafe(body + pos + 4U);
            } else {
                frame_size = id3_read_be32(body + pos + 4U);
            }
            flags[0] = body[pos + 8U];
            flags[1] = body[pos + 9U];
        }

        pos += frame_hdr_size;
        if (frame_size > body_len - pos) {
            break; /* Truncated trailing frame */
        }

        const uint8_t *payload = body + pos;
        size_t payload_len = frame_size;
        pos += frame_size;

        uint8_t *owned_payload = NULL;

        /* Handle ID3v2.4 frame-level unsynchronisation & data-length indicator */
        if (hdr->major_version == 4U) {
            if ((hdr->flags & ID3V2_FLAG_UNSYNC) || (flags[1] & ID3V24_FRAME_UNSYNC)) {
                size_t de_len = 0U;
                owned_payload = id3_deunsync(payload, payload_len, &de_len);
                if (!owned_payload) {
                    free(body);
                    return STATUS_FAILURE;
                }
                payload = owned_payload;
                payload_len = de_len;
                flags[1] = (uint8_t)(flags[1] & ~ID3V24_FRAME_UNSYNC);
            }
            if ((flags[1] & ID3V24_FRAME_DATA_LEN) && payload_len >= 4U) {
                payload += 4U;
                payload_len -= 4U;
                flags[1] = (uint8_t)(flags[1] & ~ID3V24_FRAME_DATA_LEN);
            }
        }

        Status st = id3_frame_list_push(list, frame_id, flags, payload, (uint32_t)payload_len);
        free(owned_payload);
        if (st != STATUS_SUCCESS) {
            free(body);
            return STATUS_FAILURE;
        }
    }

    free(body);
    return STATUS_SUCCESS;
}

/* Append a single Unicode code point as UTF-8 */
static void utf8_append(char *out, size_t *pos, uint32_t cp)
{
    if (cp <= 0x7FU) {
        out[(*pos)++] = (char)cp;
    } else if (cp <= 0x7FFU) {
        out[(*pos)++] = (char)(0xC0U | (cp >> 6));
        out[(*pos)++] = (char)(0x80U | (cp & 0x3FU));
    } else if (cp <= 0xFFFFU) {
        out[(*pos)++] = (char)(0xE0U | (cp >> 12));
        out[(*pos)++] = (char)(0x80U | ((cp >> 6) & 0x3FU));
        out[(*pos)++] = (char)(0x80U | (cp & 0x3FU));
    } else if (cp <= 0x10FFFFU) {
        out[(*pos)++] = (char)(0xF0U | (cp >> 18));
        out[(*pos)++] = (char)(0x80U | ((cp >> 12) & 0x3FU));
        out[(*pos)++] = (char)(0x80U | ((cp >> 6) & 0x3FU));
        out[(*pos)++] = (char)(0x80U | (cp & 0x3FU));
    }
}

char *id3_decode_text(uint8_t encoding, const uint8_t *data, size_t len)
{
    if (!data || len == 0U) {
        return str_dup_range("", 0U);
    }

    if (encoding == 0U) {
        /* ISO-8859-1 -> UTF-8 */
        while (len > 0U && data[len - 1U] == 0x00U) {
            len--;
        }
        char *out = (char *)malloc(len * 2U + 1U);
        if (!out) {
            return NULL;
        }
        size_t pos = 0U;
        for (size_t i = 0U; i < len; i++) {
            if (data[i] == 0x00U) {
                /* In ID3v2.4 multi-value strings are NUL-separated */
                if (i + 1U < len) {
                    out[pos++] = ';';
                    out[pos++] = ' ';
                }
            } else {
                utf8_append(out, &pos, data[i]);
            }
        }
        out[pos] = '\0';
        return out;
    }

    if (encoding == 3U) {
        /* UTF-8 */
        while (len > 0U && data[len - 1U] == 0x00U) {
            len--;
        }
        char *out = (char *)malloc(len * 2U + 1U);
        if (!out) {
            return NULL;
        }
        size_t pos = 0U;
        for (size_t i = 0U; i < len; i++) {
            if (data[i] == 0x00U) {
                if (i + 1U < len) {
                    out[pos++] = ';';
                    out[pos++] = ' ';
                }
            } else {
                out[pos++] = (char)data[i];
            }
        }
        out[pos] = '\0';
        return out;
    }

    if (encoding == 1U || encoding == 2U) {
        /* UTF-16 (with BOM for encoding 1, big-endian without BOM for encoding 2) */
        bool little_endian = false;
        size_t i = 0U;

        if (encoding == 1U && len >= 2U) {
            if (data[0] == 0xFFU && data[1] == 0xFEU) {
                little_endian = true;
                i = 2U;
            } else if (data[0] == 0xFEU && data[1] == 0xFFU) {
                little_endian = false;
                i = 2U;
            } else {
                little_endian = true;
            }
        }

        /* Worst case: 3 UTF-8 bytes per 2-byte UTF-16 code unit */
        char *out = (char *)malloc((len * 2U) + 4U);
        if (!out) {
            return NULL;
        }
        size_t pos = 0U;

        while (i + 1U < len) {
            uint16_t u1 = little_endian
                ? (uint16_t)(data[i] | ((uint16_t)data[i + 1U] << 8))
                : (uint16_t)(((uint16_t)data[i] << 8) | data[i + 1U]);
            i += 2U;

            if (u1 == 0x0000U) {
                break; /* Stop at UTF-16 NUL terminator */
            }
            if (u1 == 0xFEFFU) {
                continue; /* Skip stray BOM */
            }

            uint32_t cp = u1;
            if (u1 >= 0xD800U && u1 <= 0xDBFFU && (i + 1U) < len) {
                uint16_t u2 = little_endian
                    ? (uint16_t)(data[i] | ((uint16_t)data[i + 1U] << 8))
                    : (uint16_t)(((uint16_t)data[i] << 8) | data[i + 1U]);
                if (u2 >= 0xDC00U && u2 <= 0xDFFFU) {
                    cp = 0x10000U + (((uint32_t)(u1 - 0xD800U) << 10) | (uint32_t)(u2 - 0xDC00U));
                    i += 2U;
                }
            }
            utf8_append(out, &pos, cp);
        }
        out[pos] = '\0';
        return out;
    }

    /* Fallback for unknown encoding byte */
    return id3_decode_text(0U, data, len);
}

char *id3_decode_text_frame(const uint8_t *data, size_t len)
{
    if (!data || len < 1U) {
        return str_dup_range("", 0U);
    }
    return id3_decode_text(data[0], data + 1U, len - 1U);
}

/* Locate end of a NUL-terminated string within [0, len) according to text encoding */
static size_t find_encoded_nul_end(uint8_t encoding, const uint8_t *buf, size_t len)
{
    if (encoding == 1U || encoding == 2U) {
        for (size_t i = 0U; i + 1U < len; i += 2U) {
            if (buf[i] == 0x00U && buf[i + 1U] == 0x00U) {
                return i + 2U;
            }
        }
        return len;
    }
    for (size_t i = 0U; i < len; i++) {
        if (buf[i] == 0x00U) {
            return i + 1U;
        }
    }
    return len;
}

char *id3_decode_comm_frame(const uint8_t *data, size_t len, char lang_out[4])
{
    if (lang_out) {
        strcpy(lang_out, "und");
    }
    if (!data || len < 4U) {
        return str_dup_range("", 0U);
    }

    uint8_t encoding = data[0];
    if (lang_out) {
        for (int i = 0; i < 3; i++) {
            uint8_t c = data[1 + i];
            lang_out[i] = (c >= 0x20U && c < 0x7FU) ? (char)c : '?';
        }
        lang_out[3] = '\0';
    }

    const uint8_t *rest = data + 4U;
    size_t rest_len = len - 4U;
    size_t after_desc = find_encoded_nul_end(encoding, rest, rest_len);

    if (after_desc >= rest_len) {
        /* Some non-compliant encoders omit the description separator and put
         * the comment directly after the 3-byte language code. */
        return id3_decode_text(encoding, rest, rest_len);
    }

    return id3_decode_text(encoding, rest + after_desc, rest_len - after_desc);
}

char *id3_format_genre(const char *raw_genre)
{
    if (!raw_genre) {
        return str_dup_range("", 0U);
    }
    /* Match "(N)" or "(N)CustomText" */
    if (raw_genre[0] == '(' && isdigit((unsigned char)raw_genre[1])) {
        char *endptr = NULL;
        unsigned long code = strtoul(raw_genre + 1, &endptr, 10);
        if (endptr && *endptr == ')') {
            const char *after = endptr + 1;
            while (*after == ' ') {
                after++;
            }
            if (*after != '\0') {
                return str_dup_range(after, strlen(after));
            }
            if (code < ID3_GENRE_COUNT) {
                const char *name = ID3_GENRES[code];
                return str_dup_range(name, strlen(name));
            }
        }
    }
    /* Match bare numeric genre code in ID3v2.4 (e.g. "17") */
    if (isdigit((unsigned char)raw_genre[0])) {
        char *endptr = NULL;
        unsigned long code = strtoul(raw_genre, &endptr, 10);
        if (endptr && *endptr == '\0' && code < ID3_GENRE_COUNT) {
            const char *name = ID3_GENRES[code];
            return str_dup_range(name, strlen(name));
        }
    }
    return str_dup_range(raw_genre, strlen(raw_genre));
}

bool id3_parse_picture_frame(const Id3Frame *frame, uint8_t major_version, Id3Picture *pic_out)
{
    if (!frame || !frame->data || !pic_out) {
        return false;
    }
    memset(pic_out, 0, sizeof(*pic_out));

    const uint8_t *p = frame->data;
    size_t len = frame->size;

    if (major_version == 2U && strcmp(frame->id, "PIC") == 0) {
        if (len < 6U) {
            return false;
        }
        uint8_t encoding = p[0];
        char fmt[4] = {(char)p[1], (char)p[2], (char)p[3], '\0'};
        if (strcmp(fmt, "PNG") == 0) {
            strncpy(pic_out->mime_type, "image/png", sizeof(pic_out->mime_type) - 1U);
        } else if (strcmp(fmt, "JPG") == 0) {
            strncpy(pic_out->mime_type, "image/jpeg", sizeof(pic_out->mime_type) - 1U);
        } else if (strcmp(fmt, "GIF") == 0) {
            strncpy(pic_out->mime_type, "image/gif", sizeof(pic_out->mime_type) - 1U);
        } else {
            snprintf(pic_out->mime_type, sizeof(pic_out->mime_type), "image/%s", fmt);
        }
        pic_out->picture_type = p[4];

        size_t desc_end = find_encoded_nul_end(encoding, p + 5U, len - 5U);
        if (desc_end > 0U) {
            char *desc = id3_decode_text(encoding, p + 5U, desc_end);
            if (desc) {
                strncpy(pic_out->description, desc, sizeof(pic_out->description) - 1U);
                free(desc);
            }
        }
        size_t img_offset = 5U + desc_end;
        if (img_offset >= len) {
            return false;
        }
        pic_out->image_data = p + img_offset;
        pic_out->image_size = len - img_offset;
        return true;
    }

    if (strcmp(frame->id, "APIC") == 0) {
        if (len < 4U) {
            return false;
        }
        uint8_t encoding = p[0];
        size_t pos = 1U;

        /* Null-terminated ASCII MIME type */
        size_t mime_start = pos;
        while (pos < len && p[pos] != 0x00U) {
            pos++;
        }
        if (pos >= len) {
            return false;
        }
        size_t mime_len = pos - mime_start;
        if (mime_len == 0U) {
            strncpy(pic_out->mime_type, "image/jpeg", sizeof(pic_out->mime_type) - 1U);
        } else {
            if (mime_len >= sizeof(pic_out->mime_type)) {
                mime_len = sizeof(pic_out->mime_type) - 1U;
            }
            memcpy(pic_out->mime_type, p + mime_start, mime_len);
            pic_out->mime_type[mime_len] = '\0';
        }
        pos++; /* Skip MIME NUL */

        if (pos >= len) {
            return false;
        }
        pic_out->picture_type = p[pos++];

        size_t desc_end = find_encoded_nul_end(encoding, p + pos, len - pos);
        char *desc = id3_decode_text(encoding, p + pos, desc_end);
        if (desc) {
            strncpy(pic_out->description, desc, sizeof(pic_out->description) - 1U);
            free(desc);
        }
        pos += desc_end;
        if (pos >= len) {
            return false;
        }
        pic_out->image_data = p + pos;
        pic_out->image_size = len - pos;
        return true;
    }

    return false;
}

const char *id3_genre_name(uint8_t code)
{
    if ((size_t)code < ID3_GENRE_COUNT) {
        return ID3_GENRES[code];
    }
    return "Unknown";
}

const char *id3_picture_type_name(uint8_t pic_type)
{
    if ((size_t)pic_type < ID3_PICTURE_TYPE_COUNT) {
        return ID3_PICTURE_TYPES[pic_type];
    }
    return "Other";
}

const char *id3_mime_to_extension(const char *mime)
{
    if (!mime) {
        return "bin";
    }
    if (strstr(mime, "png") || strstr(mime, "PNG")) {
        return "png";
    }
    if (strstr(mime, "jpeg") || strstr(mime, "jpg") || strstr(mime, "JPEG") || strstr(mime, "JPG")) {
        return "jpg";
    }
    if (strstr(mime, "gif") || strstr(mime, "GIF")) {
        return "gif";
    }
    if (strstr(mime, "bmp") || strstr(mime, "BMP")) {
        return "bmp";
    }
    if (strstr(mime, "webp") || strstr(mime, "WEBP")) {
        return "webp";
    }
    return "img";
}

const char *id3_frame_label(const char *frame_id)
{
    if (!frame_id) {
        return NULL;
    }
    /* ID3v2.3 / ID3v2.4 */
    if (strcmp(frame_id, "TIT2") == 0 || strcmp(frame_id, "TT2") == 0) return "Title";
    if (strcmp(frame_id, "TPE1") == 0 || strcmp(frame_id, "TP1") == 0) return "Artist";
    if (strcmp(frame_id, "TALB") == 0 || strcmp(frame_id, "TAL") == 0) return "Album";
    if (strcmp(frame_id, "TYER") == 0 || strcmp(frame_id, "TDRC") == 0 || strcmp(frame_id, "TYE") == 0) return "Year";
    if (strcmp(frame_id, "TRCK") == 0 || strcmp(frame_id, "TRK") == 0) return "Track";
    if (strcmp(frame_id, "TCON") == 0 || strcmp(frame_id, "TCO") == 0) return "Genre";
    if (strcmp(frame_id, "COMM") == 0 || strcmp(frame_id, "COM") == 0) return "Comment";
    if (strcmp(frame_id, "TCOM") == 0 || strcmp(frame_id, "TCM") == 0) return "Composer";
    if (strcmp(frame_id, "TPE2") == 0 || strcmp(frame_id, "TP2") == 0) return "Album Artist";
    if (strcmp(frame_id, "TPUB") == 0 || strcmp(frame_id, "TPB") == 0) return "Publisher";
    if (strcmp(frame_id, "TENC") == 0 || strcmp(frame_id, "TEN") == 0) return "Encoded By";
    if (strcmp(frame_id, "TSSE") == 0 || strcmp(frame_id, "TSS") == 0) return "Software";
    if (strcmp(frame_id, "TCOP") == 0 || strcmp(frame_id, "TCR") == 0) return "Copyright";
    if (strcmp(frame_id, "TPOS") == 0 || strcmp(frame_id, "TPA") == 0) return "Disc";
    return NULL;
}

TagField id3_parse_modifier(const char *arg)
{
    if (!arg) {
        return FIELD_NONE;
    }
    if (strcmp(arg, "-t") == 0 || strcmp(arg, "--title") == 0)    return FIELD_TITLE;
    if (strcmp(arg, "-a") == 0 || strcmp(arg, "--artist") == 0)   return FIELD_ARTIST;
    if (strcmp(arg, "-A") == 0 || strcmp(arg, "--album") == 0)    return FIELD_ALBUM;
    if (strcmp(arg, "-y") == 0 || strcmp(arg, "--year") == 0)     return FIELD_YEAR;
    if (strcmp(arg, "-T") == 0 || strcmp(arg, "--track") == 0)    return FIELD_TRACK;
    if (strcmp(arg, "-g") == 0 || strcmp(arg, "-G") == 0 ||
        strcmp(arg, "--genre") == 0)                              return FIELD_GENRE;
    if (strcmp(arg, "-c") == 0 || strcmp(arg, "--comment") == 0)  return FIELD_COMMENT;
    if (strcmp(arg, "-C") == 0 || strcmp(arg, "--composer") == 0) return FIELD_COMPOSER;
    if (strcmp(arg, "--art") == 0 || strcmp(arg, "-p") == 0)      return FIELD_ALBUM_ART;
    return FIELD_NONE;
}

const char *id3_field_name(TagField field)
{
    switch (field) {
        case FIELD_TITLE:     return "Title";
        case FIELD_ARTIST:    return "Artist";
        case FIELD_ALBUM:     return "Album";
        case FIELD_YEAR:      return "Year";
        case FIELD_TRACK:     return "Track";
        case FIELD_GENRE:     return "Genre";
        case FIELD_COMMENT:   return "Comment";
        case FIELD_COMPOSER:  return "Composer";
        case FIELD_ALBUM_ART: return "Album Art";
        default:              return "Unknown";
    }
}

const char *id3_field_to_frame_id(TagField field, uint8_t major_version)
{
    switch (field) {
        case FIELD_TITLE:     return "TIT2";
        case FIELD_ARTIST:    return "TPE1";
        case FIELD_ALBUM:     return "TALB";
        case FIELD_YEAR:      return (major_version == 4U) ? "TDRC" : "TYER";
        case FIELD_TRACK:     return "TRCK";
        case FIELD_GENRE:     return "TCON";
        case FIELD_COMMENT:   return "COMM";
        case FIELD_COMPOSER:  return "TCOM";
        case FIELD_ALBUM_ART: return "APIC";
        default:              return NULL;
    }
}

const char *id3_v22_to_v23_id(const char *v22_id)
{
    if (!v22_id) return NULL;
    if (strcmp(v22_id, "TT2") == 0) return "TIT2";
    if (strcmp(v22_id, "TP1") == 0) return "TPE1";
    if (strcmp(v22_id, "TAL") == 0) return "TALB";
    if (strcmp(v22_id, "TYE") == 0) return "TYER";
    if (strcmp(v22_id, "TRK") == 0) return "TRCK";
    if (strcmp(v22_id, "TCO") == 0) return "TCON";
    if (strcmp(v22_id, "COM") == 0) return "COMM";
    if (strcmp(v22_id, "TCM") == 0) return "TCOM";
    if (strcmp(v22_id, "TP2") == 0) return "TPE2";
    if (strcmp(v22_id, "TPB") == 0) return "TPUB";
    if (strcmp(v22_id, "TEN") == 0) return "TENC";
    if (strcmp(v22_id, "TSS") == 0) return "TSSE";
    if (strcmp(v22_id, "TCR") == 0) return "TCOP";
    if (strcmp(v22_id, "TPA") == 0) return "TPOS";
    return NULL;
}

Status id3_replace_file(const char *tmp_path, const char *dst_path)
{
    if (!tmp_path || !dst_path) {
        return STATUS_FAILURE;
    }
#ifdef _WIN32
    if (!MoveFileExA(tmp_path, dst_path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        return STATUS_FAILURE;
    }
    return STATUS_SUCCESS;
#else
    if (rename(tmp_path, dst_path) != 0) {
        return STATUS_FAILURE;
    }
    return STATUS_SUCCESS;
#endif
}
