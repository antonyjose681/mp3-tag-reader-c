/*
 * MP3 Tag Reader and Editor
 * Copyright (c) 2026 Contributors. Licensed under the MIT License.
 *
 * File: include/id3.h
 * Description:
 *   Core ID3v1, ID3v2.2, ID3v2.3, and ID3v2.4 constants, data structures,
 *   binary encoding utilities, text decoders, and shared helpers.
 */

#ifndef ID3_H
#define ID3_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define MP3_TOOL_VERSION "2.0.0"

/* ID3v2 header size and flags */
#define ID3V2_HEADER_SIZE        10U
#define ID3V2_FOOTER_SIZE        10U
#define ID3V2_FLAG_UNSYNC        0x80U
#define ID3V2_FLAG_EXT_HEADER    0x40U
#define ID3V2_FLAG_EXPERIMENTAL  0x20U
#define ID3V2_FLAG_FOOTER        0x10U

/* ID3v2.3 frame format flags (byte 9) */
#define ID3V23_FRAME_COMPRESSED  0x80U
#define ID3V23_FRAME_ENCRYPTED   0x40U
#define ID3V23_FRAME_GROUPING    0x20U

/* ID3v2.4 frame format flags (byte 9) */
#define ID3V24_FRAME_GROUPING    0x40U
#define ID3V24_FRAME_COMPRESSED  0x08U
#define ID3V24_FRAME_ENCRYPTED   0x04U
#define ID3V24_FRAME_UNSYNC      0x02U
#define ID3V24_FRAME_DATA_LEN    0x01U

/* ID3v1 footer size */
#define ID3V1_TAG_SIZE           128U

/* Safety limit for single tag/frame allocation (64 MiB) */
#define ID3_MAX_TAG_SIZE         (64U * 1024U * 1024U)

/* Function return status */
typedef enum {
    STATUS_SUCCESS = 0,
    STATUS_FAILURE = 1
} Status;

/* Supported CLI operations */
typedef enum {
    OP_VIEW = 0,
    OP_EDIT,
    OP_DELETE_TAG,
    OP_DELETE_ALL,
    OP_EXTRACT_ART,
    OP_HELP,
    OP_VERSION,
    OP_UNSUPPORTED
} OperationType;

/* Logical metadata fields supported by CLI modifiers */
typedef enum {
    FIELD_NONE = 0,
    FIELD_TITLE,
    FIELD_ARTIST,
    FIELD_ALBUM,
    FIELD_YEAR,
    FIELD_TRACK,
    FIELD_GENRE,
    FIELD_COMMENT,
    FIELD_COMPOSER,
    FIELD_ALBUM_ART
} TagField;

/* Parsed ID3v2 header */
typedef struct {
    bool present;
    uint8_t major_version;
    uint8_t revision;
    uint8_t flags;
    uint32_t tag_size;     /* Tag body size (excluding 10B header & optional 10B footer) */
    uint64_t audio_offset; /* Byte offset where audio payload starts */
} Id3v2Header;

/* Parsed ID3v1 / ID3v1.1 tag */
typedef struct {
    bool present;
    bool is_v1_1;
    char title[31];
    char artist[31];
    char album[31];
    char year[5];
    char comment[31];
    uint8_t track;
    uint8_t genre_code;
} Id3v1Tag;

/* Raw ID3v2 frame */
typedef struct {
    char id[5];        /* 3-char (v2.2) or 4-char (v2.3/v2.4) null-terminated */
    uint8_t flags[2];  /* Frame flags (0 for v2.2) */
    uint32_t size;     /* Raw payload size in bytes */
    uint8_t *data;     /* Heap-allocated payload buffer */
} Id3Frame;

/* Dynamic list of ID3v2 frames */
typedef struct {
    Id3Frame *items;
    size_t count;
    size_t capacity;
} Id3FrameList;

/* Parsed embedded album artwork info */
typedef struct {
    char mime_type[64];
    uint8_t picture_type;
    char description[256];
    const uint8_t *image_data; /* Points into source frame data (not owned) */
    size_t image_size;
} Id3Picture;

/* Endianness & synchsafe integer utilities */
bool id3_is_synchsafe(const uint8_t b[4]);
uint32_t id3_decode_synchsafe(const uint8_t b[4]);
void id3_encode_synchsafe(uint32_t value, uint8_t out[4]);
uint32_t id3_read_be32(const uint8_t b[4]);
uint32_t id3_read_be24(const uint8_t b[3]);
void id3_write_be32(uint32_t value, uint8_t out[4]);

/* Unsynchronisation helper (returns heap-allocated buffer) */
uint8_t *id3_deunsync(const uint8_t *src, size_t src_len, size_t *out_len);

/* Header, ID3v1, and MP3 validation helpers */
Status id3_read_v2_header(FILE *fp, Id3v2Header *hdr);
Status id3_read_v1_tag(FILE *fp, Id3v1Tag *v1);
bool id3_has_mpeg_sync(FILE *fp, uint64_t offset);
bool id3_validate_mp3_stream(FILE *fp, Id3v2Header *v2_out, Id3v1Tag *v1_out);

/* Frame list management & parsing */
void id3_frame_list_init(Id3FrameList *list);
void id3_frame_list_free(Id3FrameList *list);
Status id3_frame_list_push(Id3FrameList *list, const char *id, const uint8_t flags[2],
                           const uint8_t *data, uint32_t size);
Status id3_parse_frames(FILE *fp, const Id3v2Header *hdr, Id3FrameList *list);

/* Text & structured frame decoding (returns heap-allocated UTF-8 strings) */
char *id3_decode_text(uint8_t encoding, const uint8_t *data, size_t len);
char *id3_decode_text_frame(const uint8_t *data, size_t len);
char *id3_decode_comm_frame(const uint8_t *data, size_t len, char lang_out[4]);
char *id3_format_genre(const char *raw_genre);
bool id3_parse_picture_frame(const Id3Frame *frame, uint8_t major_version, Id3Picture *pic_out);

/* Lookup helpers */
const char *id3_genre_name(uint8_t code);
const char *id3_picture_type_name(uint8_t pic_type);
const char *id3_mime_to_extension(const char *mime);
const char *id3_frame_label(const char *frame_id);
TagField id3_parse_modifier(const char *arg);
const char *id3_field_name(TagField field);
const char *id3_field_to_frame_id(TagField field, uint8_t major_version);
const char *id3_v22_to_v23_id(const char *v22_id);

/* Portable file helpers */
Status id3_file_size(FILE *fp, uint64_t *size_out);
Status id3_replace_file(const char *tmp_path, const char *dst_path);

#endif /* ID3_H */
