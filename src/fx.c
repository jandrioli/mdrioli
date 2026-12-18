/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/* fx.c - gradients and haze (see fx.h). */
#include "fx.h"

#include <stdio.h>
#include <string.h>

#include "textutil.h"
#include "theme.h"

#define HUE_FULL_TURN 360.0
#define HUE_SECTOR 60.0
#define GRADIENT_SATURATION 0.45
#define GRADIENT_VALUE 1.0
#define GRADIENT_DEFAULT_START 190.0
#define GRADIENT_DEFAULT_SPAN 140.0
#define COLOR_CHANNEL_MAX 255.0
#define HAZE_GRAY_DARK "\x1b[38;5;237m"
#define HAZE_GRAY_MID "\x1b[38;5;241m"
#define SGR_FAINT "\x1b[2m"
#define SGR_RESET_TEXT "\x1b[0m"
#define SGR_RESET_LENGTH 4U
#define HAZE_LEVEL_DARK 1U
#define HAZE_LEVEL_MID 2U
#define HAZE_LEVEL_FAINT 3U
#define SECTOR_COUNT 6U

void fx_gradient_default(fx_gradient_t *gradient, bool is_truecolor)
{
    gradient->is_truecolor = is_truecolor;
    gradient->phase = 0.0;
    gradient->hue_start = GRADIENT_DEFAULT_START;
    gradient->hue_span = GRADIENT_DEFAULT_SPAN;
}

/* Keeps a hue in [0, 360). */
static double wrap_hue(double hue)
{
    double turns = (double)(long)(hue / HUE_FULL_TURN);
    double wrapped = hue - turns * HUE_FULL_TURN;

    return (wrapped < 0.0) ? wrapped + HUE_FULL_TURN : wrapped;
}

static void hsv_to_rgb(double hue, unsigned int *red, unsigned int *green,
                       unsigned int *blue)
{
    double sector = hue / HUE_SECTOR;
    unsigned int index = (unsigned int)sector % SECTOR_COUNT;
    double fraction = sector - (double)(unsigned int)sector;
    double low = GRADIENT_VALUE * (1.0 - GRADIENT_SATURATION);
    double falling = GRADIENT_VALUE * (1.0 - GRADIENT_SATURATION * fraction);
    double rising =
        GRADIENT_VALUE * (1.0 - GRADIENT_SATURATION * (1.0 - fraction));
    double channels[SECTOR_COUNT][3] = {
        {GRADIENT_VALUE, rising, low}, {falling, GRADIENT_VALUE, low},
        {low, GRADIENT_VALUE, rising}, {low, falling, GRADIENT_VALUE},
        {rising, low, GRADIENT_VALUE}, {GRADIENT_VALUE, low, falling},
    };

    *red = (unsigned int)(channels[index][0] * COLOR_CHANNEL_MAX);
    *green = (unsigned int)(channels[index][1] * COLOR_CHANNEL_MAX);
    *blue = (unsigned int)(channels[index][2] * COLOR_CHANNEL_MAX);
}

void fx_gradient_sgr(const fx_gradient_t *gradient, size_t column, char *out,
                     size_t size)
{
    double position = (double)(column % FX_GRADIENT_PERIOD_COLUMNS) /
                      (double)FX_GRADIENT_PERIOD_COLUMNS;
    double hue = wrap_hue(gradient->hue_start + gradient->hue_span * position +
                          HUE_FULL_TURN * gradient->phase);
    unsigned int red = 0U;
    unsigned int green = 0U;
    unsigned int blue = 0U;

    hsv_to_rgb(hue, &red, &green, &blue);
    if (gradient->is_truecolor) {
        (void)snprintf(out, size, "\x1b[38;2;%u;%u;%um", red, green, blue);
    } else {
        (void)snprintf(out, size, "\x1b[38;5;%um",
                       theme_rgb_to_256(red, green, blue));
    }
}

/* Copies only the visible text of line (no escape sequences). */
static void add_plain_text(strbuf_t *out, const char *line, size_t length)
{
    size_t position = 0U;
    size_t skipped = 0U;

    while (position < length) {
        skipped = text_escape_length(&line[position], length - position);
        if (skipped > 0U) {
            position += skipped;
        } else {
            sb_add_char(out, line[position]);
            position++;
        }
    }
}

/* Keeps the colours but makes them faint, also after every reset. */
static void add_faint_text(strbuf_t *out, const char *line, size_t length)
{
    size_t position = 0U;

    sb_add_str(out, SGR_FAINT);
    while (position < length) {
        if (((length - position) >= SGR_RESET_LENGTH) &&
            (0 == memcmp(&line[position], SGR_RESET_TEXT, SGR_RESET_LENGTH))) {
            sb_add_str(out, SGR_RESET_TEXT);
            sb_add_str(out, SGR_FAINT);
            position += SGR_RESET_LENGTH;
        } else {
            sb_add_char(out, line[position]);
            position++;
        }
    }
    sb_add_str(out, SGR_RESET_TEXT);
}

void fx_haze_line(strbuf_t *out, const char *line, size_t length,
                  unsigned int level)
{
    switch (level) {
        case HAZE_LEVEL_DARK:
        case HAZE_LEVEL_MID:
            sb_add_str(out, (HAZE_LEVEL_DARK == level) ? HAZE_GRAY_DARK
                                                       : HAZE_GRAY_MID);
            add_plain_text(out, line, length);
            sb_add_str(out, SGR_RESET_TEXT);
            break;
        case HAZE_LEVEL_FAINT:
            add_faint_text(out, line, length);
            break;
        default:
            sb_add(out, line, length);
            break;
    }
}
