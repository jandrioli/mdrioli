/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/* strbuf.c - growable string buffer (see strbuf.h). */
#include "strbuf.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define SB_INITIAL_CAPACITY 64U
#define SB_GROWTH_FACTOR 2U
#define SB_MAX_BYTES                                                           \
    ((size_t)512U * 1024U * 1024U) /* hostile input must not eat all memory */

void sb_init(strbuf_t *sb)
{
    sb->text = NULL;
    sb->length = 0U;
    sb->capacity = 0U;
    sb->is_failed = false;
}

void sb_free(strbuf_t *sb)
{
    free(sb->text);
    sb_init(sb);
}

void sb_clear(strbuf_t *sb)
{
    sb->length = 0U;
    if (NULL != sb->text) {
        sb->text[0] = '\0';
    }
}

/* Makes room for extra bytes plus the terminating NUL. */
static bool sb_reserve(strbuf_t *sb, size_t extra)
{
    size_t needed = 0U;
    size_t new_capacity = 0U;
    char *new_text = NULL;

    if (sb->is_failed) {
        return false;
    }
    if (extra > SB_MAX_BYTES - sb->length) {
        sb->is_failed = true;
        return false;
    }
    needed = sb->length + extra + 1U;
    if (needed <= sb->capacity) {
        return true;
    }
    new_capacity = (sb->capacity > 0U) ? sb->capacity : SB_INITIAL_CAPACITY;
    while (new_capacity < needed) {
        if (new_capacity > SIZE_MAX / SB_GROWTH_FACTOR) {
            sb->is_failed = true;
            return false;
        }
        new_capacity *= SB_GROWTH_FACTOR;
    }
    new_text = realloc(sb->text, new_capacity);
    if (NULL == new_text) {
        sb->is_failed = true;
        return false;
    }
    sb->text = new_text;
    sb->capacity = new_capacity;
    return true;
}

void sb_add(strbuf_t *sb, const char *text, size_t length)
{
    if (!sb_reserve(sb, length)) {
        return;
    }
    memcpy(&sb->text[sb->length], text, length);
    sb->length += length;
    sb->text[sb->length] = '\0';
}

void sb_add_str(strbuf_t *sb, const char *text)
{
    sb_add(sb, text, strlen(text));
}

void sb_add_char(strbuf_t *sb, char character)
{
    sb_add(sb, &character, 1U);
}

void sb_add_repeat(strbuf_t *sb, const char *text, size_t count)
{
    size_t text_length = strlen(text);
    size_t total_length = 0U;
    size_t index = 0U;

    if ((0U == text_length) || (0U == count)) {
        return;
    } else {
        /* Nothing */
    }
    /* Check before multiplying (CERT INT30-C). Same cap as sb_reserve. */
    if (count > (SB_MAX_BYTES / text_length)) {
        sb->is_failed = true;
        return;
    } else {
        /* Nothing */
    }
    total_length = count * text_length;
    /* One reservation, then plain copies: -w 0 tables pad every row to the
     * widest cell, so this runs hundreds of millions of times on hostile input
     * (SECURITY-AUDIT.md F8). */
    if (!sb_reserve(sb, total_length)) {
        return;
    } else {
        /* Nothing */
    }
    if (1U == text_length) {
        (void)memset(&sb->text[sb->length], (unsigned char)text[0], count);
    } else {
        for (index = 0U; index < count; index++) {
            (void)memcpy(&sb->text[sb->length + (index * text_length)], text,
                         text_length);
        }
    }
    sb->length += total_length;
    sb->text[sb->length] = '\0';
}

const char *sb_text(const strbuf_t *sb)
{
    return (NULL != sb->text) ? sb->text : "";
}

char *sb_detach(strbuf_t *sb)
{
    char *detached = NULL;

    if (sb->is_failed) {
        sb_free(sb);
        return NULL;
    }
    if (NULL == sb->text) {
        return calloc(1U, 1U);
    }
    detached = sb->text;
    sb_init(sb);
    return detached;
}
