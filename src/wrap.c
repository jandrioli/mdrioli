/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/* wrap.c - word wrapping with style markers (see wrap.h). */
#include "wrap.h"

#include <string.h>

#include "textutil.h"

#define GRADIENT_SGR_SIZE 40U
#define OSC_HYPERLINK_OPEN "\x1b]8;;"
#define OSC_HYPERLINK_CLOSE "\x1b]8;;\x1b\\"
#define OSC_TERMINATOR "\x1b\\"
#define SGR_RESET_TEXT "\x1b[0m"
#define NO_LINK ((size_t) - 1)

typedef struct {
    strbuf_t *out;
    const wrap_options_t *options;
    size_t width;
    size_t column;
    unsigned int active_styles; /* bit n set = style_t n is on */
    size_t active_link;         /* link id, or NO_LINK */
    bool has_content;           /* the current line has started */
    bool is_styled;             /* an escape was written on this line */
    bool is_link_open;          /* an OSC 8 open is pending a close */
} wrapper_t;

static void open_link(wrapper_t *wrapper)
{
    const char *url = NULL;

    if ((NULL == wrapper->options->links) || wrapper->is_link_open ||
        (NO_LINK == wrapper->active_link) || !wrapper->options->use_color) {
        return;
    }
    url = links_get(wrapper->options->links, wrapper->active_link);
    if (NULL != url) {
        sb_add_str(wrapper->out, OSC_HYPERLINK_OPEN);
        sb_add_str(wrapper->out, url);
        sb_add_str(wrapper->out, OSC_TERMINATOR);
        wrapper->is_link_open = true;
        wrapper->is_styled = true;
    } else {
        /* Nothing: unknown id */
    }
}

static void close_link(wrapper_t *wrapper)
{
    if (wrapper->is_link_open) {
        sb_add_str(wrapper->out, OSC_HYPERLINK_CLOSE);
        wrapper->is_link_open = false;
    } else {
        /* Nothing */
    }
}

/* Restates the full style: reset, base, then every active style. */
static void emit_style(wrapper_t *wrapper)
{
    unsigned int style = 0U;

    if (!wrapper->options->use_color) {
        return;
    }
    sb_add_str(wrapper->out, SGR_RESET_TEXT);
    sb_add_str(wrapper->out, wrapper->options->base_sgr);
    for (style = 0U; style < (unsigned int)STYLE_COUNT; style++) {
        if ((0U != (wrapper->active_styles & (1U << style))) &&
            ('\0' != wrapper->options->theme->style_params[style][0])) {
            sb_add_str(wrapper->out, "\x1b[");
            sb_add_str(wrapper->out,
                       wrapper->options->theme->style_params[style]);
            sb_add_char(wrapper->out, 'm');
        } else {
            /* Nothing */
        }
    }
    wrapper->is_styled = true;
}

/* Lazily opens a line, so a line that never gets text writes nothing. */
static void begin_content(wrapper_t *wrapper)
{
    if (wrapper->has_content) {
        return;
    }
    wrapper->has_content = true;
    if (('\0' != wrapper->options->base_sgr[0]) ||
        (0U != wrapper->active_styles)) {
        emit_style(wrapper);
    } else {
        /* Nothing */
    }
    open_link(wrapper);
}

static void end_line(wrapper_t *wrapper)
{
    close_link(wrapper);
    if (wrapper->options->use_color && wrapper->is_styled) {
        sb_add_str(wrapper->out, SGR_RESET_TEXT);
    } else {
        /* Nothing */
    }
    sb_add_char(wrapper->out, '\n');
    wrapper->column = 0U;
    wrapper->has_content = false;
    wrapper->is_styled = false;
}

static bool is_link_style(style_t style)
{
    return (STYLE_LINK == style) || (STYLE_URL == style) ||
           (STYLE_IMAGE_URL == style);
}

static void apply_marker(wrapper_t *wrapper, unsigned char byte)
{
    style_t style = STYLE_BOLD;
    bool is_on = false;

    if (!text_decode_marker(byte, &style, &is_on)) {
        return;
    }
    if (is_on) {
        wrapper->active_styles |= 1U << (unsigned int)style;
    } else {
        wrapper->active_styles &= ~(1U << (unsigned int)style);
        if (is_link_style(style)) {
            close_link(wrapper);
            wrapper->active_link = NO_LINK;
        } else {
            /* Nothing */
        }
    }
    if (wrapper->has_content) {
        emit_style(wrapper);
        open_link(wrapper);
    } else {
        /* Nothing: applied when the line starts */
    }
}

/* Colours one character when a gradient is active. */
static void emit_gradient(wrapper_t *wrapper)
{
    char sgr[GRADIENT_SGR_SIZE];

    if (!wrapper->options->use_color || (NULL == wrapper->options->gradient)) {
        return;
    }
    fx_gradient_sgr(wrapper->options->gradient, wrapper->column, sgr,
                    sizeof(sgr));
    sb_add_str(wrapper->out, sgr);
    wrapper->is_styled = true;
}

/* Handles a link id sequence at position; returns its length (0 if none). */
static size_t apply_link_id(wrapper_t *wrapper, const unsigned char *position)
{
    size_t id = 0U;
    size_t length = text_parse_link_id(position, &id);

    if (length > 0U) {
        close_link(wrapper);
        wrapper->active_link = id;
        if (wrapper->has_content) {
            open_link(wrapper);
        } else {
            /* Nothing: opened when the line starts */
        }
    } else {
        /* Nothing */
    }
    return length;
}

/* Writes [first, last); a word longer than the line is split by character. */
static void put_bytes(wrapper_t *wrapper, const unsigned char *first,
                      const unsigned char *last)
{
    const unsigned char *position = first;
    size_t byte_count = 0U;
    size_t columns = 0U;
    size_t id_length = 0U;

    while (position < last) {
        id_length = apply_link_id(wrapper, position);
        if (id_length > 0U) {
            position += id_length;
        } else if (text_is_marker(*position)) {
            apply_marker(wrapper, *position);
            position++;
        } else {
            columns = text_codepoint_width(position, &byte_count);
            if ((wrapper->column > 0U) &&
                (wrapper->column + columns > wrapper->width)) {
                end_line(wrapper);
            } else {
                /* Nothing */
            }
            begin_content(wrapper);
            emit_gradient(wrapper);
            sb_add(wrapper->out, (const char *)position, byte_count);
            wrapper->column += columns;
            position += byte_count;
        }
    }
}

static size_t word_width(const unsigned char *first, const unsigned char *last)
{
    return text_visible_width((const char *)first, (size_t)(last - first));
}

/* Decides where the word goes (this line, the next one), then writes it. */
static void put_word(wrapper_t *wrapper, const unsigned char *first,
                     const unsigned char *last, bool has_space_before)
{
    size_t columns = word_width(first, last);

    if ((columns > 0U) && (wrapper->column > 0U) && has_space_before) {
        if (wrapper->column + 1U + columns > wrapper->width) {
            end_line(wrapper);
        } else {
            begin_content(wrapper);
            sb_add_char(wrapper->out, ' ');
            wrapper->column++;
        }
    } else {
        /* Nothing */
    }
    put_bytes(wrapper, first, last);
}

void wrap_text(strbuf_t *out, const char *text, const wrap_options_t *options)
{
    wrapper_t wrapper = {out,     options, 1U,    0U,   0U,
                         NO_LINK, false,   false, false};
    const unsigned char *position = (const unsigned char *)text;
    const unsigned char *word_end = NULL;
    bool has_space_before = false;

    wrapper.width = (options->width > 0U) ? options->width : 1U;
    while ('\0' != *position) {
        if ('\n' == *position) {
            end_line(&wrapper);
            has_space_before = false;
            position++;
        } else if (' ' == *position) {
            has_space_before = true;
            position++;
        } else {
            word_end = position;
            while (('\0' != *word_end) && (' ' != *word_end) &&
                   ('\n' != *word_end)) {
                word_end++;
            }
            put_word(&wrapper, position, word_end, has_space_before);
            if (word_width(position, word_end) > 0U) {
                has_space_before = false;
            } else {
                /* Nothing: a style-only token keeps the pending space */
            }
            position = word_end;
        }
    }
    if (wrapper.has_content) {
        end_line(&wrapper);
    } else {
        /* Nothing */
    }
}

size_t wrap_line_count(const strbuf_t *lines)
{
    size_t count = 0U;
    size_t index = 0U;

    for (index = 0U; index < lines->length; index++) {
        if ('\n' == lines->text[index]) {
            count++;
        } else {
            /* Nothing */
        }
    }
    return count;
}

const char *wrap_next_line(const char **cursor, size_t *length)
{
    const char *line = *cursor;
    const char *end = NULL;

    if ('\0' == *line) {
        return NULL;
    } else {
        /* Nothing */
    }
    end = strchr(line, '\n');
    if (NULL == end) {
        end = line + strlen(line);
    } else {
        /* Nothing */
    }
    *length = (size_t)(end - line);
    *cursor = ('\n' == *end) ? end + 1 : end;
    return line;
}
