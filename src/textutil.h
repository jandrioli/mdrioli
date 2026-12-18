/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/*
 * textutil.h - UTF-8 widths, inline style markers, input cleaning.
 *
 * Inline text is kept in one string. Style changes are stored as control
 * bytes 0x01..0x06 (switch a style on) and 0x11..0x16 (switch it off), so the
 * wrapper can count visible columns and restart a style on each new line.
 */
#ifndef TEXTUTIL_H
#define TEXTUTIL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "strbuf.h"

typedef enum {
    STYLE_BOLD = 0,
    STYLE_ITALIC,
    STYLE_STRIKE,
    STYLE_LINK, /* link text */
    STYLE_CODE,
    STYLE_URL, /* link address shown after the text */
    STYLE_IMAGE_TEXT,
    STYLE_IMAGE_URL,
    STYLE_COUNT
} style_t;

typedef enum {
    CLEAN_INLINE, /* paragraph text: newline and tab become a space */
    CLEAN_CODE    /* code block: keep newlines, expand tabs */
} clean_mode_t;

#define ESCAPE_BYTE 0x1BU
/* A link id is LINK_ID_OPEN, decimal digits, LINK_ID_CLOSE (zero width). */
#define LINK_ID_OPEN 0x1EU
#define LINK_ID_CLOSE 0x1FU

bool text_is_marker(unsigned char byte);
char text_marker_on(style_t style);
char text_marker_off(style_t style);
/* Returns true and fills style/is_on when byte is a marker. */
bool text_decode_marker(unsigned char byte, style_t *style, bool *is_on);

/*
 * If s starts a link id sequence, returns its byte length and stores the id;
 * returns 0 otherwise.
 */
size_t text_parse_link_id(const unsigned char *s, size_t *id);

/* Appends a link id sequence for id. */
void text_add_link_id(strbuf_t *sb, size_t id);

/* Display width of the code point at s; byte_count gets its UTF-8 length. */
size_t text_codepoint_width(const unsigned char *s, size_t *byte_count);

/* Bytes of the ANSI escape (CSI or OSC) starting at s; 0 if none. */
size_t text_escape_length(const char *s, size_t remaining);

/* Columns taken on screen; skips ANSI escapes and style markers. */
size_t text_visible_width(const char *s, size_t length);

/* Appends text with control bytes removed (blocks terminal injection). */
void text_add_clean(strbuf_t *sb, const char *text, size_t length,
                    clean_mode_t mode);

/* Appends the decoded form of an entity such as "&amp;" or "&#233;". */
void text_add_entity(strbuf_t *sb, const char *entity, size_t length);

#endif
