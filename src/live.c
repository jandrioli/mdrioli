/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <joao_andrioli@hotmail.com>
 */
/* live.c - animated full-screen view (see live.h). */
#include "live.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include "fx.h"
#include "strbuf.h"

#define FRAME_INTERVAL_US 50000L
#define SECONDS_PER_HUE_TURN 10.0
#define NANOSECONDS_PER_SECOND 1000000000.0
#define DEFAULT_ROWS 24U
#define KEY_BUFFER_SIZE 8U
#define STATUS_TEXT_SIZE 96U
#define PERCENT 100U
#define SCREEN_ENTER "\x1b[?1049h\x1b[?25l"
#define SCREEN_LEAVE "\x1b[?25h\x1b[?1049l"
#define CURSOR_HOME "\x1b[H"
#define ERASE_LINE "\x1b[K"
#define STATUS_STYLE "\x1b[7m"
#define SGR_RESET_TEXT "\x1b[0m"

static volatile sig_atomic_t g_is_stopped = 0;

typedef struct {
    char *text;
    size_t length;
    size_t *starts; /* offset of each line in text */
    size_t line_count;
} frame_t;

static void on_signal(int signal_number)
{
    (void)signal_number;
    g_is_stopped = 1;
}

/* Writes everything; a failed write only loses a frame, so it is not fatal. */
static void write_all(const char *text, size_t length)
{
    size_t done = 0U;
    ssize_t count = 0;

    while (done < length) {
        count = write(STDOUT_FILENO, &text[done], length - done);
        if (count <= 0) {
            return;
        } else {
            done += (size_t)count;
        }
    }
}

static double now_seconds(void)
{
    struct timespec now;

    (void)clock_gettime(CLOCK_MONOTONIC, &now);
    return (double)now.tv_sec + (double)now.tv_nsec / NANOSECONDS_PER_SECOND;
}

static size_t terminal_rows(void)
{
    struct winsize size;

    if ((0 == ioctl(STDOUT_FILENO, TIOCGWINSZ, &size)) && (size.ws_row > 2U)) {
        return size.ws_row;
    }
    return DEFAULT_ROWS;
}

static void frame_free(frame_t *frame)
{
    free(frame->text);
    free(frame->starts);
    memset(frame, 0, sizeof(*frame));
}

/* Records where each line starts. */
static bool frame_index_lines(frame_t *frame)
{
    size_t index = 0U;
    size_t count = 0U;

    for (index = 0U; index < frame->length; index++) {
        count += ('\n' == frame->text[index]) ? 1U : 0U;
    }
    frame->starts = calloc(count + 1U, sizeof(size_t));
    if (NULL == frame->starts) {
        return false;
    }
    frame->line_count = 0U;
    for (index = 0U; index < frame->length; index++) {
        if (('\n' == frame->text[index]) && ((index + 1U) < frame->length)) {
            frame->starts[++frame->line_count] = index + 1U;
        } else {
            /* Nothing */
        }
    }
    frame->line_count = (frame->length > 0U) ? frame->line_count + 1U : 0U;
    return true;
}

static bool render_frame(const char *markdown, size_t size,
                         const render_options_t *options, double phase,
                         frame_t *frame)
{
    render_options_t frame_options = *options;
    fx_gradient_t gradient;
    FILE *memory = NULL;
    render_result_t result = RENDER_OK;

    fx_gradient_default(&gradient, options->theme->is_truecolor);
    gradient.phase = phase;
    memset(frame, 0, sizeof(*frame));
    memory = open_memstream(&frame->text, &frame->length);
    if (NULL == memory) {
        return false;
    }
    frame_options.out = memory;
    frame_options.gradient = &gradient;
    result = render_markdown(markdown, size, &frame_options);
    (void)fclose(memory);
    if ((RENDER_OK != result) || !frame_index_lines(frame)) {
        frame_free(frame);
        return false;
    }
    return true;
}

/* How strongly row is hazed: 0 = clear, 1..FX_HAZE_LEVELS from the edge. */
static unsigned int haze_level(size_t row, size_t rows, bool has_more_above,
                               bool has_more_below)
{
    size_t from_top = row;
    size_t from_bottom = rows - 1U - row;

    if (has_more_above && (from_top < FX_HAZE_LEVELS)) {
        return (unsigned int)from_top + 1U;
    } else if (has_more_below && (from_bottom < FX_HAZE_LEVELS)) {
        return (unsigned int)from_bottom + 1U;
    } else {
        return 0U;
    }
}

static void add_status(strbuf_t *out, size_t top, size_t rows,
                       size_t line_count)
{
    size_t bottom = (top + rows < line_count) ? top + rows : line_count;
    size_t percent =
        (line_count > 0U) ? bottom * PERCENT / line_count : PERCENT;
    char text[STATUS_TEXT_SIZE];

    (void)snprintf(text, sizeof(text),
                   " q quit  j/k scroll  space/b page  g/G ends  %zu%% ",
                   percent);
    sb_add_str(out, STATUS_STYLE);
    sb_add_str(out, text);
    sb_add_str(out, SGR_RESET_TEXT ERASE_LINE);
}

static void draw_frame(const frame_t *frame, size_t top, size_t rows,
                       bool use_haze, strbuf_t *out)
{
    size_t row = 0U;
    size_t line = 0U;
    size_t length = 0U;
    const char *start = NULL;
    bool has_above = top > 0U;
    bool has_below = (top + rows) < frame->line_count;

    sb_add_str(out, CURSOR_HOME);
    for (row = 0U; row < rows; row++) {
        line = top + row;
        if (line < frame->line_count) {
            start = &frame->text[frame->starts[line]];
            length = ((line + 1U) < frame->line_count)
                         ? frame->starts[line + 1U] - frame->starts[line] - 1U
                         : frame->length - frame->starts[line];
            if ((length > 0U) && ('\n' == start[length - 1U])) {
                length--;
            } else {
                /* Nothing */
            }
            fx_haze_line(out, start, length,
                         use_haze ? haze_level(row, rows, has_above, has_below)
                                  : 0U);
        } else {
            /* Nothing: empty row below the end */
        }
        sb_add_str(out, ERASE_LINE "\r\n");
    }
    add_status(out, top, rows, frame->line_count);
}

/* Applies a key; returns false to quit. */
static bool handle_key(const char *keys, size_t count, size_t *top, size_t rows,
                       size_t line_count)
{
    size_t last_top = (line_count > rows) ? line_count - rows : 0U;
    size_t step = rows - 1U;

    if (0U == count) {
        return true;
    } else if ('q' == keys[0]) {
        return false;
    } else {
        /* Nothing */
    }
    if (('j' == keys[0]) || ('\n' == keys[0]) ||
        ((count >= 3U) && ('B' == keys[2]))) {
        *top += 1U;
    } else if (('k' == keys[0]) || ((count >= 3U) && ('A' == keys[2]))) {
        *top = (*top > 0U) ? *top - 1U : 0U;
    } else if ((' ' == keys[0]) || ((count >= 4U) && ('6' == keys[2]))) {
        *top += step;
    } else if (('b' == keys[0]) || ((count >= 4U) && ('5' == keys[2]))) {
        *top = (*top > step) ? *top - step : 0U;
    } else if ('g' == keys[0]) {
        *top = 0U;
    } else if ('G' == keys[0]) {
        *top = last_top;
    } else {
        /* Nothing: unknown key */
    }
    *top = (*top > last_top) ? last_top : *top;
    return true;
}

static bool wait_for_key(char *keys, size_t *count)
{
    fd_set readable;
    struct timeval timeout = {0, FRAME_INTERVAL_US};
    ssize_t received = 0;

    FD_ZERO(&readable);
    FD_SET(STDIN_FILENO, &readable);
    *count = 0U;
    if (select(STDIN_FILENO + 1, &readable, NULL, NULL, &timeout) > 0) {
        received = read(STDIN_FILENO, keys, KEY_BUFFER_SIZE);
        if (received > 0) {
            *count = (size_t)received;
        } else if (0 == received) {
            return false; /* input closed */
        } else {
            /* Nothing: interrupted */
        }
    } else {
        /* Nothing: timeout, time for the next frame */
    }
    return true;
}

static void run_loop(const char *markdown, size_t size,
                     const render_options_t *options, bool use_haze,
                     bool *is_render_failed)
{
    double started = now_seconds();
    size_t top = 0U;
    size_t count = 0U;
    char keys[KEY_BUFFER_SIZE];
    frame_t frame;
    strbuf_t out;
    size_t rows = 0U;

    while (!g_is_stopped) {
        rows = terminal_rows() - 1U;
        if (!render_frame(markdown, size, options,
                          (now_seconds() - started) / SECONDS_PER_HUE_TURN -
                              (double)(long)((now_seconds() - started) /
                                             SECONDS_PER_HUE_TURN),
                          &frame)) {
            *is_render_failed = true;
            return;
        }
        top = (top + rows > frame.line_count && frame.line_count > rows)
                  ? frame.line_count - rows
                  : top;
        sb_init(&out);
        draw_frame(&frame, top, rows, use_haze, &out);
        write_all(sb_text(&out), out.length);
        sb_free(&out);
        if (!wait_for_key(keys, &count) ||
            !handle_key(keys, count, &top, rows, frame.line_count)) {
            g_is_stopped = 1;
        } else {
            /* Nothing */
        }
        frame_free(&frame);
    }
}

live_result_t live_run(const char *markdown, size_t size,
                       const render_options_t *options, bool use_haze)
{
    struct termios saved;
    struct termios raw;
    bool is_render_failed = false;

    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO) ||
        !options->use_color) {
        return LIVE_ERR_NOT_A_TERMINAL;
    }
    (void)tcgetattr(STDIN_FILENO, &saved);
    raw = saved;
    raw.c_lflag &= ~(tcflag_t)(ICANON | ECHO);
    (void)tcsetattr(STDIN_FILENO, TCSANOW, &raw);
    (void)signal(SIGINT, on_signal);
    (void)signal(SIGTERM, on_signal);
    g_is_stopped = 0;
    write_all(SCREEN_ENTER, strlen(SCREEN_ENTER));
    run_loop(markdown, size, options, use_haze, &is_render_failed);
    write_all(SCREEN_LEAVE, strlen(SCREEN_LEAVE));
    (void)tcsetattr(STDIN_FILENO, TCSANOW, &saved);
    return is_render_failed ? LIVE_ERR_RENDER : LIVE_OK;
}
