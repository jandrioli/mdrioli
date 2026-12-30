/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/* view.c - keys of the --live view (see view.h). */
#include "view.h"

#include <stdio.h>
#include <string.h>

#include "search.h"
#include "textutil.h"

#define CONTROL(letter) ((unsigned char)((letter) & 0x1F))
#define DELETE_BYTE 0x7FU
#define BACKSPACE_BYTE 0x08U
#define FIRST_PRINTABLE 0x20U
#define UTF8_CONTINUATION_MASK 0xC0U
#define UTF8_CONTINUATION_BITS 0x80U
#define DECIMAL_BASE 10U
#define MAX_COUNT 100000000U /* far above any line count; no overflow */
#define PERCENT 100U
#define SS3_LENGTH 3U        /* ESC O letter: arrows in "application" mode */
#define CHORD_LENGTH 2U      /* ESC letter, as in less's ESC-u */
#define STATUS_PART_SIZE 96U /* longer than any status line written here */

typedef enum {
    KEY_CHARACTER,
    KEY_UP,
    KEY_DOWN,
    KEY_PAGE_UP,
    KEY_PAGE_DOWN,
    KEY_HOME,
    KEY_END,
    KEY_ESCAPE, /* Esc alone, or Esc plus a key (less: ESC-u) */
    KEY_UNKNOWN
} key_kind_t;

typedef struct {
    key_kind_t kind;
    unsigned char character; /* for KEY_CHARACTER */
} view_key_t;

static const char *const HELP_LINES[] = {
    "",
    "  mdrioli --live keys (as in less)",
    "",
    "  Moving",
    "    j  e  Down  Enter  ^E  ^N     one line down     (Nj: N lines)",
    "    k  y  Up  ^Y  ^P              one line up",
    "    Space  f  PgDn  ^F  ^V        one screen down",
    "    b  PgUp  ^B                   one screen up",
    "    d  ^D   /   u  ^U             half a screen down / up",
    "    g  <  Home                    first line        (Ng: line N)",
    "    G  >  End                     last line         (NG: line N)",
    "    p  %                          N percent into the document",
    "",
    "  Searching (plain text; ignores case unless you type a capital)",
    "    /text  Enter                  search forwards",
    "    ?text  Enter                  search backwards",
    "    n   /   N                     next / previous match",
    "    Esc                           remove the highlighting",
    "",
    "  Following",
    "    F                             go to the end and reload the file when",
    "                                  it changes, like tail -f; any key stops",
    "",
    "  Other",
    "    0-9                           count for the next key",
    "    h  H                          this help (any key closes it)",
    "    q  Q  ^C                      quit",
};

void view_init(view_state_t *view, bool can_follow)
{
    memset(view, 0, sizeof(*view));
    view->mode = VIEW_MODE_NORMAL;
    view->can_follow = can_follow;
}

void view_frame_line(const view_frame_t *frame, size_t index,
                     const char **start, size_t *length)
{
    size_t end = ((index + 1U) < frame->line_count) ? frame->starts[index + 1U]
                                                    : frame->length;

    *start = &frame->text[frame->starts[index]];
    *length = end - frame->starts[index];
    if ((*length > 0U) && ('\n' == (*start)[*length - 1U])) {
        (*length)--;
    } else {
        /* Nothing */
    }
}

size_t view_last_top(const view_state_t *view, size_t line_count)
{
    return (line_count > view->rows) ? line_count - view->rows : 0U;
}

void view_clamp(view_state_t *view, size_t line_count)
{
    size_t last_top = view_last_top(view, line_count);

    view->top = (view->top > last_top) ? last_top : view->top;
}

/* Decodes the key at the start of bytes; returns how many bytes it used. */
static size_t decode_key(const char *bytes, size_t count, view_key_t *key)
{
    size_t length = 0U;
    char final = '\0';

    key->kind = KEY_UNKNOWN;
    key->character = (unsigned char)bytes[0];
    if (ESCAPE_BYTE != (unsigned char)bytes[0]) {
        key->kind = KEY_CHARACTER;
        return 1U;
    } else if (1U == count) {
        key->kind = KEY_ESCAPE;
        return 1U;
    } else if (('O' == bytes[1]) && (count >= SS3_LENGTH)) {
        length = SS3_LENGTH;
        final = bytes[2];
    } else if ('[' == bytes[1]) {
        length = text_escape_length(bytes, count);
        final = bytes[length - 1U];
    } else {
        key->kind = KEY_ESCAPE;
        return CHORD_LENGTH;
    }
    if ('~' == final) {
        /* ESC [ n ~ : 1 and 7 Home, 4 and 8 End, 5 PgUp, 6 PgDn (xterm, vt) */
        final = bytes[2];
        if ((SS3_LENGTH + 1U) != length) {
            final = '\0'; /* two digits (ESC [ 1 5 ~ is F5): not ours */
        } else {
            /* Nothing */
        }
        key->kind = (('1' == final) || ('7' == final))   ? KEY_HOME
                    : (('4' == final) || ('8' == final)) ? KEY_END
                    : ('5' == final)                     ? KEY_PAGE_UP
                    : ('6' == final)                     ? KEY_PAGE_DOWN
                                                         : KEY_UNKNOWN;
    } else {
        key->kind = ('A' == final)   ? KEY_UP
                    : ('B' == final) ? KEY_DOWN
                    : ('H' == final) ? KEY_HOME
                    : ('F' == final) ? KEY_END
                                     : KEY_UNKNOWN;
    }
    return length;
}

static size_t count_or(const view_state_t *view, size_t fallback)
{
    return view->has_count ? view->count : fallback;
}

static void scroll_down(view_state_t *view, size_t lines)
{
    view->top = (view->top > MAX_COUNT) ? view->top : view->top + lines;
}

static void scroll_up(view_state_t *view, size_t lines)
{
    view->top = (view->top > lines) ? view->top - lines : 0U;
}

static void go_to_line(view_state_t *view, size_t line_number)
{
    view->top = (line_number > 0U) ? line_number - 1U : 0U;
}

/* Written to avoid line_count * percent, which overflows on 32 bits. */
static void go_to_percent(view_state_t *view, size_t line_count)
{
    size_t percent = count_or(view, 0U);

    percent = (percent > PERCENT) ? PERCENT : percent;
    view->top = (line_count / PERCENT) * percent +
                (line_count % PERCENT) * percent / PERCENT;
}

static bool line_matches(const view_frame_t *frame, size_t index,
                         const search_pattern_t *pattern)
{
    const char *start = NULL;
    size_t length = 0U;

    view_frame_line(frame, index, &start, &length);
    return search_line_has_match(start, length, pattern);
}

/* Finds the first matching line from `from` (inclusive) in one direction. */
static bool find_line(const view_frame_t *frame,
                      const search_pattern_t *pattern, size_t from,
                      bool is_backward, size_t *found)
{
    size_t index = 0U;

    if (is_backward) {
        for (index = from + 1U; index > 0U; index--) {
            if (line_matches(frame, index - 1U, pattern)) {
                *found = index - 1U;
                return true;
            } else {
                /* Nothing */
            }
        }
        return false;
    }
    for (index = from; index < frame->line_count; index++) {
        if (line_matches(frame, index, pattern)) {
            *found = index;
            return true;
        } else {
            /* Nothing */
        }
    }
    return false;
}

/*
 * Where the next search starts. A new search starts at the top line (less
 * does the same); a repeat continues after the last match while that match
 * is still on screen, so a match near the end, where the screen cannot
 * scroll it to the top, does not stop n from moving on.
 */
static bool search_start(const view_state_t *view, bool is_backward,
                         bool is_repeat, size_t *from)
{
    size_t anchor = view->top;
    bool is_found_visible = view->has_found &&
                            (view->found_line >= view->top) &&
                            (view->found_line < view->top + view->rows);

    if (is_repeat && is_found_visible) {
        anchor = view->found_line;
    } else {
        /* Nothing */
    }
    if (!is_backward) {
        *from = is_repeat ? anchor + 1U : anchor;
        return true;
    }
    *from = (anchor > 0U) ? anchor - 1U : 0U;
    return anchor > 0U;
}

/* Searches count times; is_repeat is false for a pattern just typed. */
static void search(view_state_t *view, const view_frame_t *frame,
                   bool is_backward, bool is_repeat)
{
    search_pattern_t pattern;
    size_t times = count_or(view, 1U);
    size_t from = 0U;
    size_t found = 0U;

    if (0U == view->pattern_length) {
        view->message = " No previous search pattern ";
        return;
    }
    search_pattern_init(&pattern, view->pattern, view->pattern_length);
    for (; times > 0U; times--) {
        if (!search_start(view, is_backward, is_repeat, &from) ||
            !find_line(frame, &pattern, from, is_backward, &found)) {
            view->message = " Pattern not found ";
            return;
        }
        view->has_found = true;
        view->found_line = found;
        view->top = found;
        view_clamp(view, frame->line_count);
        is_repeat = true;
    }
}

static void start_prompt(view_state_t *view, view_mode_t mode)
{
    view->mode = mode;
    view->prompt_length = 0U;
}

static void follow(view_state_t *view, size_t line_count)
{
    view->top = view_last_top(view, line_count);
    if (view->can_follow) {
        view->is_following = true;
    } else {
        view->message = " F needs a local file; showing the end ";
    }
}

/* Keys that move by lines or screens; returns false if key is not one. */
static bool move_key(view_state_t *view, const view_key_t *key,
                     size_t line_count)
{
    size_t screen = (view->rows > 1U) ? view->rows - 1U : 1U;
    size_t half = (view->rows > 1U) ? view->rows / 2U : 1U;
    unsigned char letter = key->character;
    bool is_char = KEY_CHARACTER == key->kind;

    if ((KEY_DOWN == key->kind) ||
        (is_char && (('j' == letter) || ('e' == letter) || ('\r' == letter) ||
                     ('\n' == letter) || (CONTROL('E') == letter) ||
                     (CONTROL('N') == letter)))) {
        scroll_down(view, count_or(view, 1U));
    } else if ((KEY_UP == key->kind) ||
               (is_char &&
                (('k' == letter) || ('y' == letter) ||
                 (CONTROL('Y') == letter) || (CONTROL('P') == letter)))) {
        scroll_up(view, count_or(view, 1U));
    } else if ((KEY_PAGE_DOWN == key->kind) ||
               (is_char &&
                ((' ' == letter) || ('f' == letter) ||
                 (CONTROL('F') == letter) || (CONTROL('V') == letter)))) {
        scroll_down(view, count_or(view, screen));
    } else if ((KEY_PAGE_UP == key->kind) ||
               (is_char && (('b' == letter) || (CONTROL('B') == letter)))) {
        scroll_up(view, count_or(view, screen));
    } else if (is_char && (('d' == letter) || (CONTROL('D') == letter))) {
        scroll_down(view, count_or(view, half));
    } else if (is_char && (('u' == letter) || (CONTROL('U') == letter))) {
        scroll_up(view, count_or(view, half));
    } else if ((KEY_HOME == key->kind) ||
               (is_char && (('g' == letter) || ('<' == letter)))) {
        go_to_line(view, count_or(view, 1U));
    } else if ((KEY_END == key->kind) ||
               (is_char && (('G' == letter) || ('>' == letter)))) {
        if (view->has_count) {
            go_to_line(view, view->count);
        } else {
            view->top = view_last_top(view, line_count);
        }
    } else if (is_char && (('p' == letter) || ('%' == letter))) {
        go_to_percent(view, line_count);
    } else {
        return false;
    }
    return true;
}

/* Every other key of the normal mode. */
static void command_key(view_state_t *view, const view_frame_t *frame,
                        const view_key_t *key)
{
    unsigned char letter = key->character;

    if (KEY_ESCAPE == key->kind) {
        view->pattern_length = 0U; /* less: ESC-u */
        view->has_found = false;
        return;
    } else if (KEY_CHARACTER != key->kind) {
        return;
    } else {
        /* Nothing */
    }
    switch (letter) {
        case 'q':
        case 'Q':
            view->is_quit = true;
            break;
        case '/':
            start_prompt(view, VIEW_MODE_SEARCH_FORWARD);
            break;
        case '?':
            start_prompt(view, VIEW_MODE_SEARCH_BACKWARD);
            break;
        case 'n':
            search(view, frame, view->is_backward, true);
            break;
        case 'N':
            search(view, frame, !view->is_backward, true);
            break;
        case 'F':
            follow(view, frame->line_count);
            break;
        case 'h':
        case 'H':
            view->mode = VIEW_MODE_HELP;
            break;
        default:
            break; /* unknown keys do nothing, as in less */
    }
}

static void add_digit(view_state_t *view, unsigned char digit)
{
    size_t value = (size_t)(digit - '0');

    view->count = view->has_count ? view->count : 0U;
    view->count = (view->count > (MAX_COUNT - value) / DECIMAL_BASE)
                      ? MAX_COUNT
                      : view->count * DECIMAL_BASE + value;
    view->has_count = true;
}

static void normal_key(view_state_t *view, const view_frame_t *frame,
                       const view_key_t *key)
{
    if ((KEY_CHARACTER == key->kind) && (key->character >= '0') &&
        (key->character <= '9')) {
        add_digit(view, key->character);
        return;
    }
    if (!move_key(view, key, frame->line_count)) {
        command_key(view, frame, key);
    } else {
        /* Nothing */
    }
    view->has_count = false;
    view->count = 0U;
    view_clamp(view, frame->line_count);
}

/* Removes the last character, with all of its UTF-8 bytes. */
static void erase_last_character(view_state_t *view)
{
    while ((view->prompt_length > 0U) &&
           (UTF8_CONTINUATION_BITS ==
            ((unsigned char)view->prompt[view->prompt_length - 1U] &
             UTF8_CONTINUATION_MASK))) {
        view->prompt_length--;
    }
    view->prompt_length =
        (view->prompt_length > 0U) ? view->prompt_length - 1U : 0U;
}

/* Enter: an empty pattern repeats the last one, as in less. */
static void submit_prompt(view_state_t *view, const view_frame_t *frame)
{
    bool is_backward = VIEW_MODE_SEARCH_BACKWARD == view->mode;

    view->mode = VIEW_MODE_NORMAL;
    if (view->prompt_length > 0U) {
        memcpy(view->pattern, view->prompt, view->prompt_length);
        view->pattern_length = view->prompt_length;
        view->has_found = false;
    } else {
        /* Nothing: search again for the last pattern */
    }
    view->is_backward = is_backward;
    search(view, frame, is_backward, false);
    view->has_count = false;
    view->count = 0U;
}

static void prompt_key(view_state_t *view, const view_frame_t *frame,
                       const view_key_t *key)
{
    unsigned char letter = key->character;
    bool is_char = KEY_CHARACTER == key->kind;

    if ((KEY_ESCAPE == key->kind) || (is_char && (CONTROL('G') == letter))) {
        view->mode = VIEW_MODE_NORMAL;
    } else if (is_char && (('\r' == letter) || ('\n' == letter))) {
        submit_prompt(view, frame);
    } else if (is_char &&
               ((DELETE_BYTE == letter) || (BACKSPACE_BYTE == letter))) {
        if (0U == view->prompt_length) {
            view->mode = VIEW_MODE_NORMAL; /* less: backspace past the "/" */
        } else {
            erase_last_character(view);
        }
    } else if (is_char && (CONTROL('U') == letter)) {
        view->prompt_length = 0U;
    } else if (is_char && (letter >= FIRST_PRINTABLE) &&
               ((view->prompt_length + 1U) < sizeof(view->prompt))) {
        view->prompt[view->prompt_length] = (char)letter;
        view->prompt_length++;
    } else {
        /* Nothing: other control keys, or the pattern is full */
    }
}

void view_handle_input(view_state_t *view, const view_frame_t *frame,
                       const char *bytes, size_t count)
{
    size_t position = 0U;
    view_key_t key;

    if (count > 0U) {
        view->is_following = false; /* any key stops F, as ^C does in less */
        view->message = NULL;
    } else {
        /* Nothing */
    }
    while ((position < count) && !view->is_quit) {
        position += decode_key(&bytes[position], count - position, &key);
        switch (view->mode) {
            case VIEW_MODE_NORMAL:
                normal_key(view, frame, &key);
                break;
            case VIEW_MODE_SEARCH_FORWARD:
            case VIEW_MODE_SEARCH_BACKWARD:
                prompt_key(view, frame, &key);
                break;
            case VIEW_MODE_HELP: /* any key closes the help */
            default:
                view->mode = VIEW_MODE_NORMAL;
                break;
        }
    }
}

/* The prompt, cut from the left so the end of the pattern stays visible. */
static void prompt_status(const view_state_t *view, size_t columns, char *out,
                          size_t size)
{
    /* columns - 1 in all: the "/", the pattern, and the cursor */
    size_t room = (columns > 3U) ? columns - 3U : 0U;
    size_t skip =
        (view->prompt_length > room) ? view->prompt_length - room : 0U;

    while ((skip < view->prompt_length) &&
           (UTF8_CONTINUATION_BITS ==
            ((unsigned char)view->prompt[skip] & UTF8_CONTINUATION_MASK))) {
        skip++;
    }
    (void)snprintf(out, size, "%c%.*s",
                   (VIEW_MODE_SEARCH_BACKWARD == view->mode) ? '?' : '/',
                   (int)(view->prompt_length - skip), &view->prompt[skip]);
}

void view_status(const view_state_t *view, size_t line_count, size_t columns,
                 char *out, size_t size)
{
    char where[STATUS_PART_SIZE];
    size_t bottom = (view->top + view->rows < line_count)
                        ? view->top + view->rows
                        : line_count;
    size_t limit = (columns > 1U) ? columns : 2U; /* columns - 1 + the NUL */

    if ((VIEW_MODE_SEARCH_FORWARD == view->mode) ||
        (VIEW_MODE_SEARCH_BACKWARD == view->mode)) {
        prompt_status(view, columns, out, size);
        return;
    }
    (void)snprintf(
        where, sizeof(where), "lines %zu-%zu/%zu  %zu%% ",
        (line_count > 0U) ? view->top + 1U : 0U, bottom, line_count,
        (line_count > 0U)
            ? (size_t)(((unsigned long long)bottom * PERCENT) / line_count)
            : PERCENT);
    size = (size < limit) ? size : limit;
    if (VIEW_MODE_HELP == view->mode) {
        (void)snprintf(out, size, " Help: press any key to go back ");
    } else if (NULL != view->message) {
        (void)snprintf(out, size, "%s", view->message);
    } else if (view->has_count) {
        (void)snprintf(out, size, " :%zu ", view->count);
    } else if (view->is_following) {
        (void)snprintf(out, size, " Following the file (any key stops)  %s",
                       where);
    } else {
        (void)snprintf(out, size, " q quit  / search  h help  %s", where);
    }
}

size_t view_help_line_count(void)
{
    return sizeof(HELP_LINES) / sizeof(HELP_LINES[0]);
}

const char *view_help_line(size_t index)
{
    return (index < view_help_line_count()) ? HELP_LINES[index] : "";
}
