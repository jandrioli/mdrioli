/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <joao_andrioli@hotmail.com>
 */
/*
 * live.h - animated full-screen view (--live).
 *
 * The document is rendered again for every frame with a moving gradient
 * phase, so headings and rules shift colour; text near the top and bottom
 * edges fades ("haze") when there is more to scroll. Keys: j/k or arrows,
 * space/b or PgDn/PgUp, g/G, q. Needs a terminal.
 */
#ifndef LIVE_H
#define LIVE_H

#include <stdbool.h>
#include <stddef.h>

#include "render.h"

typedef enum {
    LIVE_OK = 0,
    LIVE_ERR_NOT_A_TERMINAL,
    LIVE_ERR_RENDER
} live_result_t;

live_result_t live_run(const char *markdown, size_t size,
                       const render_options_t *options, bool use_haze);

#endif
