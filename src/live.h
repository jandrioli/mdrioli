/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/*
 * live.h - animated full-screen view (--live).
 *
 * The document is rendered again for every frame with a moving gradient
 * phase, so headings and rules shift colour; text near the top and bottom
 * edges fades ("haze") when there is more to scroll. The keys follow
 * less(1): scrolling, counts, "/" and "?" search, F to follow the file like
 * tail -f (see view.h, and h inside the view). Needs a terminal.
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

/* follow_path: the local file that F re-reads when it changes; NULL if the
 * document did not come from one (standard input, a URL). */
live_result_t live_run(const char *markdown, size_t size,
                       const render_options_t *options, bool use_haze,
                       const char *follow_path, bool allow_large_input);

#endif
