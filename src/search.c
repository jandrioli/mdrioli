/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/* search.c - finding text in rendered lines (see search.h). */
#include "search.h"

#include <ctype.h>

#include "textutil.h"

/* Reverse video on and off (SGR 7 / 27): 27 leaves the colours alone. */
#define HIGHLIGHT_ON "\x1b[7m"
#define HIGHLIGHT_OFF "\x1b[27m"
#define ASCII_LAST 0x7FU

static unsigned char fold_case(unsigned char byte, bool is_case_sensitive)
{
    if (is_case_sensitive || (byte > ASCII_LAST)) {
        return byte;
    }
    return (unsigned char)tolower(byte);
}

void search_pattern_init(search_pattern_t *pattern, const char *text,
                         size_t length)
{
    size_t index = 0U;

    pattern->text = text;
    pattern->length = length;
    pattern->is_case_sensitive = false;
    for (index = 0U; index < length; index++) {
        if (((unsigned char)text[index] <= ASCII_LAST) &&
            (0 != isupper((unsigned char)text[index]))) {
            pattern->is_case_sensitive = true;
        } else {
            /* Nothing */
        }
    }
}

/* Index of the first visible byte at or after position (skips escapes). */
static size_t skip_escapes(const char *line, size_t length, size_t position)
{
    size_t skipped = 0U;

    while (position < length) {
        skipped = text_escape_length(&line[position], length - position);
        if (0U == skipped) {
            return position;
        } else {
            position += skipped;
        }
    }
    return length;
}

/*
 * If the pattern matches the visible text starting at the visible byte
 * start, returns the index just after the last matched byte; 0 otherwise
 * (a match always ends after start, so 0 is never a real end).
 */
static size_t match_end(const char *line, size_t length, size_t start,
                        const search_pattern_t *pattern)
{
    size_t position = start;
    size_t matched = 0U;

    while (matched < pattern->length) {
        position = skip_escapes(line, length, position);
        if ((position >= length) ||
            (fold_case((unsigned char)line[position],
                       pattern->is_case_sensitive) !=
             fold_case((unsigned char)pattern->text[matched],
                       pattern->is_case_sensitive))) {
            return 0U;
        } else {
            position++;
            matched++;
        }
    }
    return position;
}

bool search_line_has_match(const char *line, size_t length,
                           const search_pattern_t *pattern)
{
    size_t position = 0U;

    if (0U == pattern->length) {
        return false;
    }
    position = skip_escapes(line, length, 0U);
    while (position < length) {
        if (0U != match_end(line, length, position, pattern)) {
            return true;
        } else {
            position = skip_escapes(line, length, position + 1U);
        }
    }
    return false;
}

/*
 * Copies line[start, end) in reverse video. A reset inside the match
 * (an SGR 0 from the renderer) would end the reverse video, so it is
 * switched on again after every escape sequence.
 */
static void add_match(strbuf_t *out, const char *line, size_t start, size_t end)
{
    size_t position = start;
    size_t skipped = 0U;

    sb_add_str(out, HIGHLIGHT_ON);
    while (position < end) {
        skipped = text_escape_length(&line[position], end - position);
        if (0U == skipped) {
            sb_add_char(out, line[position]);
            position++;
        } else {
            sb_add(out, &line[position], skipped);
            sb_add_str(out, HIGHLIGHT_ON);
            position += skipped;
        }
    }
    sb_add_str(out, HIGHLIGHT_OFF);
}

void search_add_highlighted(strbuf_t *out, const char *line, size_t length,
                            const search_pattern_t *pattern)
{
    size_t position = 0U;
    size_t copied = 0U; /* line[0, copied) is already in out */
    size_t visible = 0U;
    size_t end = 0U;

    if (0U == pattern->length) {
        sb_add(out, line, length);
        return;
    }
    while (position < length) {
        visible = skip_escapes(line, length, position);
        end =
            (visible < length) ? match_end(line, length, visible, pattern) : 0U;
        if (0U != end) {
            sb_add(out, &line[copied], visible - copied);
            add_match(out, line, visible, end);
            copied = end;
            position = end;
        } else {
            position = visible + 1U;
        }
    }
    sb_add(out, &line[copied], length - copied);
}
