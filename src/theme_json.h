/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/* theme_json.h - the small JSON reader for glamour style files. */
#ifndef THEME_JSON_H
#define THEME_JSON_H

#include <stdbool.h>
#include <stddef.h>

/* Called for every scalar found at depth 2: {"section": {"key": value}}.
 * value is the decoded text of a string, or the raw text of a number,
 * true, false or null. Return false to stop with an error. */
typedef bool (*json_value_fn_t)(void *context, const char *section,
                                const char *key, const char *value);

/* Walks the document; nested objects below depth 2 are skipped.
 * Returns false on a syntax error or when the callback returns false. */
bool json_walk_style(const char *text, size_t length, json_value_fn_t callback,
                     void *context);

#endif
