/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/*
 * theme.h - colours and small text tokens, in the format glow uses.
 *
 * The built-in theme is glow's "dark" style. A theme can also be loaded from
 * a glamour style file (the JSON files glow reads with -s). Only the keys
 * listed in theme.c are used; others, such as syntax-highlighting rules, are
 * ignored.
 */
#ifndef THEME_H
#define THEME_H

#include <stdbool.h>
#include <stddef.h>

#include "textutil.h"

#define THEME_PARAMS_SIZE 72U
#define THEME_SGR_SIZE 80U
#define THEME_TOKEN_SIZE 24U
#define THEME_HEADING_COUNT 7U /* index 0 unused, 1..6 are h1..h6 */
#define THEME_COLOR_SIZE 24U

typedef enum { THEME_OK = 0, THEME_ERR_IO, THEME_ERR_SYNTAX } theme_result_t;

/* One style section as read from a file; -1 = not set. */
typedef struct {
    char foreground[THEME_COLOR_SIZE]; /* SGR parameters, "" = unset */
    char background[THEME_COLOR_SIZE];
    int bold;
    int faint;
    int italic;
    int underline;
    int crossed_out;
} text_style_t;

typedef struct {
    /* Derived, used by the renderer. SGR strings are full escape sequences. */
    char document[THEME_SGR_SIZE];
    char heading[THEME_HEADING_COUNT][THEME_SGR_SIZE];
    char heading_prefix[THEME_HEADING_COUNT][THEME_TOKEN_SIZE];
    char heading_suffix[THEME_HEADING_COUNT][THEME_TOKEN_SIZE];
    char style_params[STYLE_COUNT][THEME_PARAMS_SIZE]; /* parameters only */
    char rule[THEME_SGR_SIZE];
    char code_block[THEME_SGR_SIZE];
    char code_prefix[THEME_TOKEN_SIZE];
    char code_suffix[THEME_TOKEN_SIZE];
    char bullet[THEME_TOKEN_SIZE];
    char ordered_suffix[THEME_TOKEN_SIZE];
    char task_ticked[THEME_TOKEN_SIZE];
    char task_unticked[THEME_TOKEN_SIZE];
    char quote_token[THEME_TOKEN_SIZE];
    char image_prefix[THEME_TOKEN_SIZE];
    char image_suffix[THEME_TOKEN_SIZE];
    char rule_text[THEME_TOKEN_SIZE];
    char table_column[THEME_TOKEN_SIZE];
    char table_center[THEME_TOKEN_SIZE];
    char table_row[THEME_TOKEN_SIZE];
    char span_prefix[STYLE_COUNT][THEME_TOKEN_SIZE]; /* e.g. "**" in notty */
    char span_suffix[STYLE_COUNT][THEME_TOKEN_SIZE];
    size_t code_margin;
    size_t list_indent; /* extra columns for a nested list */
    /* Source data. */
    bool is_truecolor;
    void *sections; /* internal style table, see theme.c */
} theme_t;

/* An empty theme with glow's default tokens. is_truecolor: allow 24-bit
 * colours; otherwise hex colours are rounded to the 256-colour palette. */
theme_result_t theme_init(theme_t *theme, bool is_truecolor);
/* What glow prints with "-s dark". */
void theme_apply_dark(theme_t *theme);
/* Applies glamour JSON text over the current theme. */
theme_result_t theme_load_text(theme_t *theme, const char *json, size_t length);
theme_result_t theme_load_file(theme_t *theme, const char *path);
void theme_free(theme_t *theme);

/* Used by the JSON reader: set one value; returns false for a bad value. */
bool theme_set(theme_t *theme, const char *section, const char *key,
               const char *value);
/* Recomputes the derived strings after one or more theme_set calls. */
void theme_finish(theme_t *theme);

/* Nearest xterm-256 colour index for an RGB value. */
unsigned int theme_rgb_to_256(unsigned int red, unsigned int green,
                              unsigned int blue);

#endif
