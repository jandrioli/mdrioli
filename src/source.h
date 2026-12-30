/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/*
 * source.h - where the Markdown comes from: a file, standard input, an
 * http(s) URL, or the README of a GitHub / GitLab repository
 * ("github.com/owner/repo"), like glow.
 */
#ifndef SOURCE_H
#define SOURCE_H

#include <stdbool.h>
#include <stddef.h>

#include "strbuf.h"

typedef enum {
    SOURCE_OK = 0,
    SOURCE_ERR_FAILED,  /* message says why */
    SOURCE_IS_DIRECTORY /* glow would open its file browser */
} source_result_t;

/*
 * source NULL or "-" reads standard input. With allow_large_input false,
 * input over 64 MiB is refused; with true, the limit is SB_MAX_BYTES.
 * A URL is always capped at 20 MB.
 */
source_result_t source_load(const char *source, bool allow_large_input,
                            strbuf_t *text, char *message, size_t message_size);

/* True when source_load would fetch source from the network. */
bool source_is_url(const char *source);

/*
 * True when source_load would read source as a local regular file, so it
 * can be read again when it changes (--live, key F).
 */
bool source_is_local_file(const char *source);

/* Bytes of the UTF-8 byte order mark at the start of text (3 or 0). */
size_t source_bom_length(const char *text, size_t length);

#endif
