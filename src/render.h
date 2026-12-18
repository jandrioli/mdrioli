/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/* render.h - Markdown to ANSI text, using md4c for parsing. */
#ifndef RENDER_H
#define RENDER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#include "fx.h"
#include "theme.h"

typedef enum {
    RENDER_OK = 0,
    RENDER_ERR_PARSE,
    RENDER_ERR_NOMEM,
    RENDER_ERR_NESTING,
    RENDER_ERR_UNKNOWN_EVENT
} render_result_t;

typedef struct {
    FILE *out;
    size_t width;                  /* total columns, margins included */
    bool use_color;                /* false: plain text, no escape codes */
    bool use_hyperlinks;           /* clickable links (needs use_color) */
    const theme_t *theme;          /* colours; required */
    const fx_gradient_t *gradient; /* NULL = flat heading colours */
} render_options_t;

render_result_t render_markdown(const char *input, size_t size,
                                const render_options_t *options);

const char *render_result_name(render_result_t result);

#endif
