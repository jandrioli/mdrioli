/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/*
 * search.h - finding text in rendered lines (--live "/" and "?").
 *
 * A rendered line holds escape sequences (colours, OSC 8 hyperlinks) between
 * the characters. Matching looks only at the visible text, so a pattern can
 * span a colour change. The pattern is a plain string, not a regular
 * expression. Like less with -i, the match ignores ASCII case unless the
 * pattern has an upper-case letter.
 */
#ifndef SEARCH_H
#define SEARCH_H

#include <stdbool.h>
#include <stddef.h>

#include "strbuf.h"

typedef struct {
    const char *text; /* not NUL-terminated */
    size_t length;
    bool is_case_sensitive;
} search_pattern_t;

/* An empty pattern (length 0) matches nothing. */
void search_pattern_init(search_pattern_t *pattern, const char *text,
                         size_t length);

bool search_line_has_match(const char *line, size_t length,
                           const search_pattern_t *pattern);

/* Appends line with every match in reverse video; other bytes unchanged. */
void search_add_highlighted(strbuf_t *out, const char *line, size_t length,
                            const search_pattern_t *pattern);

#endif
