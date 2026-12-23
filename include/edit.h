/*
 * MP3 Tag Reader and Editor
 * Copyright (c) 2026 Contributors. Licensed under the MIT License.
 *
 * File: include/edit.h
 * Description:
 *   Public interface for editing ID3 tags, deleting individual tag frames,
 *   and stripping all ID3 metadata from an MP3 file.
 */

#ifndef EDIT_H
#define EDIT_H

#include "id3.h"

#define MAX_BATCH_EDITS 16

typedef struct {
    TagField field;
    const char *value;
} TagEditSpec;

/* Apply one or more tag edits to filepath (supports updating existing frames,
 * inserting missing frames, upgrading ID3v2.2 -> v2.3, or creating an ID3v2.3
 * tag on a valid MP3 file without one). */
Status edit_mp3_tags(const char *filepath, const TagEditSpec *edits, size_t edit_count);

/* Delete a specific tag field (including FIELD_ALBUM_ART) from filepath. */
Status delete_mp3_tag(const char *filepath, TagField field);

/* Delete all ID3v2 and ID3v1 tags from filepath, preserving audio data verbatim. */
Status delete_all_mp3_tags(const char *filepath);

#endif /* EDIT_H */
