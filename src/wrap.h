/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/*
 * wrap.h - word wrapping for text that carries style markers.
 *
 * Output is one string of newline-terminated lines. With use_color each line
 * restates the active style at its start and ends with a reset, so lines can
 * be indented or boxed without the style leaking. Links stay clickable across
 * line breaks (OSC 8 hyperlinks are closed and reopened on each line).
 */
#ifndef WRAP_H
#define WRAP_H

#include <stdbool.h>
#include <stddef.h>

#include "fx.h"
#include "links.h"
#include "strbuf.h"
#include "theme.h"

typedef struct {
    size_t width;
    const char *base_sgr; /* escape sequence for every line, or "" */
    bool use_color;
    const theme_t *theme;          /* style parameters; required if colour */
    const link_table_t *links;     /* NULL = no clickable links */
    const fx_gradient_t *gradient; /* NULL = flat colour */
} wrap_options_t;

/* text: UTF-8 with style markers (see textutil.h); '\n' forces a break. */
void wrap_text(strbuf_t *out, const char *text, const wrap_options_t *options);

/*
 * Walks the lines of a wrap_text result. Start with *cursor = sb_text(lines);
 * each call returns the next line (not NUL-terminated: use *length) and moves
 * *cursor past it, or returns NULL after the last line. One pass over all the
 * lines is linear. (An index-based lookup was quadratic: a hostile table cell
 * that wraps into 180,000 lines took 11 s. See SECURITY-AUDIT.md.)
 */
const char *wrap_next_line(const char **cursor, size_t *length);

/* Number of lines in a wrap_text result. */
size_t wrap_line_count(const strbuf_t *lines);

#endif
