/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/*
 * strbuf.h - growable string buffer.
 *
 * Allocation failure never aborts: the buffer sets is_failed and every later
 * call becomes a no-op. The owner checks is_failed once, after a unit of work
 * (see render_markdown), instead of after every append.
 */
#ifndef STRBUF_H
#define STRBUF_H

#include <stdbool.h>
#include <stddef.h>

/* The most a buffer holds: hostile input must not eat all memory. */
#define SB_MAX_MIB 512U
#define SB_MAX_BYTES ((size_t)SB_MAX_MIB * 1024U * 1024U)

typedef struct {
    char *text;
    size_t length;
    size_t capacity;
    bool is_failed;
} strbuf_t;

void sb_init(strbuf_t *sb);
void sb_free(strbuf_t *sb);
void sb_clear(strbuf_t *sb);
void sb_add(strbuf_t *sb, const char *text, size_t length);
void sb_add_str(strbuf_t *sb, const char *text);
void sb_add_char(strbuf_t *sb, char character);
void sb_add_repeat(strbuf_t *sb, const char *text, size_t count);

/* Never NULL: an empty buffer reads as "". */
const char *sb_text(const strbuf_t *sb);

/* Hands the heap text to the caller (free() it); NULL if the buffer failed. */
char *sb_detach(strbuf_t *sb);

#endif
