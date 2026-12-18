/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/*
 * fx.h - colour effects: moving gradients and a "haze" at screen edges.
 *
 * A gradient colours each character by its column, cycling through hues;
 * changing the phase over time makes the colours shift. Haze dims text near
 * the top and bottom of a scrolling view. Both only work with escape codes,
 * so there is no real blur or transparency (see README).
 */
#ifndef FX_H
#define FX_H

#include <stdbool.h>
#include <stddef.h>

#include "strbuf.h"

#define FX_GRADIENT_PERIOD_COLUMNS 48U
#define FX_HAZE_LEVELS 3U /* rows at each edge that fade, 1 = outermost */

typedef struct {
    bool is_truecolor;
    double phase;     /* 0..1, one full turn of the hue wheel */
    double hue_start; /* degrees */
    double hue_span;  /* degrees covered by FX_GRADIENT_PERIOD_COLUMNS */
} fx_gradient_t;

void fx_gradient_default(fx_gradient_t *gradient, bool is_truecolor);

/* Writes the escape sequence that colours the text at this column. */
void fx_gradient_sgr(const fx_gradient_t *gradient, size_t column, char *out,
                     size_t size);

/*
 * Appends line dimmed by level: 1 = flat dark grey, 2 = flat mid grey,
 * 3 = the original colours made faint. Other values copy the line as is.
 */
void fx_haze_line(strbuf_t *out, const char *line, size_t length,
                  unsigned int level);

#endif
