/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/*
 * view.h - what the keys do in --live: scrolling, searching, following.
 *
 * The keys follow less(1), so muscle memory works: a number typed first is a
 * count (50g goes to line 50, 5j scrolls 5 lines), "/" and "?" search
 * forwards and backwards, n and N repeat, F follows the file like tail -f.
 * This module holds no terminal code: live.c reads the keys, passes them
 * here, and draws what the state says.
 */
#ifndef VIEW_H
#define VIEW_H

#include <stdbool.h>
#include <stddef.h>

#define VIEW_PATTERN_SIZE 128U

/* One rendered document, split into lines. */
typedef struct {
    char *text;
    size_t length;
    size_t *starts; /* offset of each line in text */
    size_t line_count;
} view_frame_t;

typedef enum {
    VIEW_MODE_NORMAL,
    VIEW_MODE_SEARCH_FORWARD,  /* typing after "/" */
    VIEW_MODE_SEARCH_BACKWARD, /* typing after "?" */
    VIEW_MODE_HELP
} view_mode_t;

typedef struct {
    size_t top;  /* first document line on screen */
    size_t rows; /* document rows on screen; live.c sets it every frame */
    size_t count;
    bool has_count;
    view_mode_t mode;
    char prompt[VIEW_PATTERN_SIZE]; /* pattern being typed */
    size_t prompt_length;
    char pattern[VIEW_PATTERN_SIZE]; /* last search; highlighted on screen */
    size_t pattern_length;
    bool is_backward; /* direction of the last search */
    bool has_found;
    size_t found_line; /* where the last search stopped */
    bool can_follow;   /* the source is a local file that can be re-read */
    bool is_following;
    bool is_quit;
    const char *message; /* shown in the status line until the next key */
} view_state_t;

void view_init(view_state_t *view, bool can_follow);

/* The text of a line, without its newline. */
void view_frame_line(const view_frame_t *frame, size_t index,
                     const char **start, size_t *length);

/* Applies every key in bytes[0, count) (a read can hold several). */
void view_handle_input(view_state_t *view, const view_frame_t *frame,
                       const char *bytes, size_t count);

/* Keeps top inside the document, after a resize or a reload. */
void view_clamp(view_state_t *view, size_t line_count);

/* The last useful top: the end of the document fills the screen. */
size_t view_last_top(const view_state_t *view, size_t line_count);

/*
 * Writes the status line, at most columns - 1 characters so the terminal
 * never wraps it. In a search prompt it is the prompt, showing the end of
 * the pattern when the pattern is too long.
 */
void view_status(const view_state_t *view, size_t line_count, size_t columns,
                 char *out, size_t size);

size_t view_help_line_count(void);
const char *view_help_line(size_t index);

#endif
