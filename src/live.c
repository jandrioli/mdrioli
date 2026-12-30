/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/* live.c - animated full-screen view (see live.h). */
#include "live.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include "fx.h"
#include "search.h"
#include "source.h"
#include "strbuf.h"
#include "view.h"

#define FRAME_INTERVAL_US 50000L
#define SECONDS_PER_HUE_TURN 10.0
#define NANOSECONDS_PER_SECOND 1000000000.0
#define FOLLOW_CHECK_INTERVAL_S 0.5 /* how often F looks at the file */
#define DEFAULT_ROWS 24U
#define DEFAULT_COLUMNS 80U
#define KEY_BUFFER_SIZE 64U /* room for a pasted search pattern */
#define STATUS_TEXT_SIZE 256U
#define MESSAGE_SIZE 512U
#define SCREEN_ENTER "\x1b[?1049h\x1b[?25l"
#define SCREEN_LEAVE "\x1b[?25h\x1b[?1049l"
#define CURSOR_HOME "\x1b[H"
#define ERASE_LINE "\x1b[K"
#define STATUS_STYLE "\x1b[7m"
#define PROMPT_CURSOR "\x1b[7m \x1b[27m"
#define SGR_RESET_TEXT "\x1b[0m"

static volatile sig_atomic_t g_is_stopped = 0;

/* The Markdown shown, and the file F watches for changes. */
typedef struct {
    const char *markdown;
    size_t size;
    const char *path; /* NULL: nothing to follow */
    struct stat seen; /* the file as it was when last read */
    double checked_at;
    strbuf_t reloaded;      /* owns markdown after the first reload */
    bool allow_large_input; /* same limit as the first load */
} document_t;

typedef struct {
    size_t rows;
    size_t columns;
} screen_size_t;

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

static screen_size_t terminal_size(void)
{
    struct winsize size;
    screen_size_t screen = {DEFAULT_ROWS, DEFAULT_COLUMNS};

    if ((0 == ioctl(STDOUT_FILENO, TIOCGWINSZ, &size)) && (size.ws_row > 2U)) {
        screen.rows = size.ws_row;
        screen.columns = (size.ws_col > 0U) ? size.ws_col : DEFAULT_COLUMNS;
    } else {
        /* Nothing: keep the defaults */
    }
    return screen;
}

static void frame_free(view_frame_t *frame)
{
    free(frame->text);
    free(frame->starts);
    memset(frame, 0, sizeof(*frame));
}

/* Records where each line starts. */
static bool frame_index_lines(view_frame_t *frame)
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

static bool render_frame(const document_t *document,
                         const render_options_t *options, double phase,
                         view_frame_t *frame)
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
    result =
        render_markdown(document->markdown, document->size, &frame_options);
    (void)fclose(memory);
    if ((RENDER_OK != result) || !frame_index_lines(frame)) {
        frame_free(frame);
        return false;
    }
    return true;
}

/* True when the file was replaced, written to, or resized since last read. */
static bool is_file_changed(document_t *document)
{
    struct stat now;

    if (0 != stat(document->path, &now)) {
        return false; /* gone for a moment, as during an editor's save */
    }
    return (now.st_ino != document->seen.st_ino) ||
           (now.st_size != document->seen.st_size) ||
           (now.st_mtime != document->seen.st_mtime) ||
           (now.st_ctime != document->seen.st_ctime);
}

/* F: reads the file again when it changed. Keeps the old text on failure. */
static void follow_file(document_t *document, view_state_t *view)
{
    char message[MESSAGE_SIZE];
    strbuf_t fresh;
    size_t offset = 0U;

    if ((NULL == document->path) || !view->is_following ||
        ((now_seconds() - document->checked_at) < FOLLOW_CHECK_INTERVAL_S)) {
        return;
    }
    document->checked_at = now_seconds();
    if (!is_file_changed(document)) {
        return;
    }
    (void)stat(document->path, &document->seen);
    sb_init(&fresh);
    if (SOURCE_OK != source_load(document->path, document->allow_large_input,
                                 &fresh, message, sizeof(message))) {
        sb_free(&fresh);
        view->message = " Could not read the file again ";
        return;
    }
    sb_free(&document->reloaded);
    document->reloaded = fresh;
    offset = source_bom_length(sb_text(&fresh), fresh.length);
    document->markdown = sb_text(&document->reloaded) + offset;
    document->size = document->reloaded.length - offset;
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

/* Haze first, then the search highlight on top, so both show. */
static void add_line(strbuf_t *out, strbuf_t *scratch, const char *line,
                     size_t length, unsigned int level,
                     const search_pattern_t *pattern)
{
    if (0U == pattern->length) {
        fx_haze_line(out, line, length, level);
        return;
    }
    sb_clear(scratch);
    fx_haze_line(scratch, line, length, level);
    search_add_highlighted(out, sb_text(scratch), scratch->length, pattern);
}

static void draw_document(const view_frame_t *frame, const view_state_t *view,
                          bool use_haze, strbuf_t *out)
{
    size_t row = 0U;
    size_t length = 0U;
    const char *start = NULL;
    bool has_above = view->top > 0U;
    bool has_below = (view->top + view->rows) < frame->line_count;
    search_pattern_t pattern;
    strbuf_t scratch;

    search_pattern_init(&pattern, view->pattern, view->pattern_length);
    sb_init(&scratch);
    for (row = 0U; row < view->rows; row++) {
        if ((view->top + row) < frame->line_count) {
            view_frame_line(frame, view->top + row, &start, &length);
            add_line(out, &scratch, start, length,
                     use_haze
                         ? haze_level(row, view->rows, has_above, has_below)
                         : 0U,
                     &pattern);
        } else {
            /* Nothing: empty row below the end */
        }
        sb_add_str(out, ERASE_LINE "\r\n");
    }
    sb_free(&scratch);
}

static void draw_help(const view_state_t *view, strbuf_t *out)
{
    size_t row = 0U;

    for (row = 0U; row < view->rows; row++) {
        sb_add_str(out, view_help_line(row));
        sb_add_str(out, ERASE_LINE "\r\n");
    }
}

static void draw_status(const view_state_t *view, size_t line_count,
                        size_t columns, strbuf_t *out)
{
    char text[STATUS_TEXT_SIZE];
    bool is_prompt = (VIEW_MODE_SEARCH_FORWARD == view->mode) ||
                     (VIEW_MODE_SEARCH_BACKWARD == view->mode);

    view_status(view, line_count, columns, text, sizeof(text));
    if (is_prompt) {
        sb_add_str(out, text);
        sb_add_str(out, PROMPT_CURSOR);
    } else {
        sb_add_str(out, STATUS_STYLE);
        sb_add_str(out, text);
        sb_add_str(out, SGR_RESET_TEXT);
    }
    sb_add_str(out, ERASE_LINE);
}

static void draw_screen(const view_frame_t *frame, const view_state_t *view,
                        size_t columns, bool use_haze)
{
    strbuf_t out;

    sb_init(&out);
    sb_add_str(&out, CURSOR_HOME);
    if (VIEW_MODE_HELP == view->mode) {
        draw_help(view, &out);
    } else {
        draw_document(frame, view, use_haze, &out);
    }
    draw_status(view, frame->line_count, columns, &out);
    write_all(sb_text(&out), out.length);
    sb_free(&out);
}

/* Waits up to one frame for keys; false when the input has closed. */
static bool wait_for_keys(char *keys, size_t *count)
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

/* Gradient phase in [0, 1): one full turn every SECONDS_PER_HUE_TURN. */
static double hue_phase(double started)
{
    double turns = (now_seconds() - started) / SECONDS_PER_HUE_TURN;

    return turns - (double)(long)turns;
}

static void run_loop(document_t *document, const render_options_t *options,
                     bool use_haze, bool *is_render_failed)
{
    double started = now_seconds();
    size_t count = 0U;
    char keys[KEY_BUFFER_SIZE];
    view_frame_t frame;
    view_state_t view;
    screen_size_t screen;

    view_init(&view, NULL != document->path);
    while (!g_is_stopped && !view.is_quit) {
        screen = terminal_size();
        view.rows = screen.rows - 1U;
        follow_file(document, &view);
        if (!render_frame(document, options, hue_phase(started), &frame)) {
            *is_render_failed = true;
            return;
        }
        view.top = view.is_following ? view_last_top(&view, frame.line_count)
                                     : view.top;
        view_clamp(&view, frame.line_count);
        draw_screen(&frame, &view, screen.columns, use_haze);
        if (!wait_for_keys(keys, &count)) {
            g_is_stopped = 1;
        } else {
            view_handle_input(&view, &frame, keys, count);
        }
        frame_free(&frame);
    }
}

live_result_t live_run(const char *markdown, size_t size,
                       const render_options_t *options, bool use_haze,
                       const char *follow_path, bool allow_large_input)
{
    struct termios saved;
    struct termios raw;
    bool is_render_failed = false;
    document_t document;

    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO) ||
        !options->use_color) {
        return LIVE_ERR_NOT_A_TERMINAL;
    }
    memset(&document, 0, sizeof(document));
    document.markdown = markdown;
    document.size = size;
    document.allow_large_input = allow_large_input;
    sb_init(&document.reloaded);
    if ((NULL != follow_path) && (0 == stat(follow_path, &document.seen))) {
        document.path = follow_path;
    } else {
        /* Nothing: F only jumps to the end */
    }
    (void)tcgetattr(STDIN_FILENO, &saved);
    raw = saved;
    /* No IEXTEN: ^V and ^O reach the view instead of the line discipline. */
    raw.c_lflag &= ~(tcflag_t)(ICANON | ECHO | IEXTEN);
    (void)tcsetattr(STDIN_FILENO, TCSANOW, &raw);
    (void)signal(SIGINT, on_signal);
    (void)signal(SIGTERM, on_signal);
    g_is_stopped = 0;
    write_all(SCREEN_ENTER, strlen(SCREEN_ENTER));
    run_loop(&document, options, use_haze, &is_render_failed);
    write_all(SCREEN_LEAVE, strlen(SCREEN_LEAVE));
    (void)tcsetattr(STDIN_FILENO, TCSANOW, &saved);
    sb_free(&document.reloaded);
    return is_render_failed ? LIVE_ERR_RENDER : LIVE_OK;
}
