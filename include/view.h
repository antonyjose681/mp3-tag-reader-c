/*
 * MP3 Tag Reader and Editor
 * Copyright (c) 2026 Contributors. Licensed under the MIT License.
 *
 * File: include/view.h
 * Description:
 *   Public interface for viewing MP3 ID3 metadata (v1, v1.1, v2.2, v2.3, v2.4)
 *   and extracting embedded album artwork.
 */

#ifndef VIEW_H
#define VIEW_H

#include "id3.h"

/* Read and print all ID3 tags and embedded image info from an MP3 file */
Status view_mp3_tags(const char *filepath);

/* Extract the first embedded album artwork image from an MP3 file.
 * If output_path is NULL, automatically derives "<stem>_cover.<ext>". */
Status extract_album_art(const char *filepath, const char *output_path);

#endif /* VIEW_H */
