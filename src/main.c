/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/*
 * main.c - mdrioli: a glow-compatible Markdown viewer for the terminal.
 * Why and how: see README.md.
 */
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "cli.h"
#include "live.h"
#include "render.h"
#include "source.h"
#include "strbuf.h"
#include "theme.h"
#include "themes_data.h"

#define DEFAULT_WIDTH 80U
#define MAX_AUTO_WIDTH 120U
#define RIGHT_MARGIN 2U
#define MESSAGE_SIZE 512U
#define STYLE_SIZE 256U
#define DEFAULT_PAGER "less -r"
#define PLAIN_STRIKE_TOKEN "~~"
#define LIGHT_BACKGROUND_FIRST 7 /* COLORFGBG background 7..15 = light */
#define NUMBER_BASE 10
#define JSON_SUFFIX ".json"
#define EXIT_ERROR 1

typedef struct {
    theme_t theme;
    bool is_plain; /* notty / ascii: no colour codes at all */
} style_choice_t;

static bool is_truecolor_terminal(void)
{
    const char *value = getenv("COLORTERM");

    return (NULL != value) &&
           ((0 == strcmp(value, "truecolor")) || (0 == strcmp(value, "24bit")));
}

static bool is_light_background(void)
{
    const char *value = getenv("COLORFGBG");
    const char *last = (NULL != value) ? strrchr(value, ';') : NULL;

    return (NULL != last) &&
           (strtol(last + 1, NULL, NUMBER_BASE) >= LIGHT_BACKGROUND_FIRST);
}

static bool wants_color(void)
{
    const char *force = getenv("CLICOLOR_FORCE");
    bool is_forced =
        (NULL != force) && ('\0' != force[0]) && (0 != strcmp(force, "0"));

    if (NULL != getenv("NO_COLOR")) {
        return false;
    }
    return is_forced || (0 != isatty(STDOUT_FILENO));
}

static size_t terminal_columns(void)
{
    struct winsize size;

    if ((0 == ioctl(STDOUT_FILENO, TIOCGWINSZ, &size)) && (size.ws_col > 0U)) {
        return (size.ws_col > MAX_AUTO_WIDTH) ? MAX_AUTO_WIDTH : size.ws_col;
    }
    return DEFAULT_WIDTH;
}

/* glow's -w counts the margins: the text is two columns narrower. */
static size_t render_width(const cli_options_t *options)
{
    size_t width = terminal_columns();

    if (options->has_width) {
        /* A value above what this platform can address is clamped: it means
         * "as wide as possible" either way. */
        width = (options->width > (unsigned long long)SIZE_MAX)
                    ? SIZE_MAX
                    : (size_t)options->width;
    } else {
        /* Nothing */
    }

    if (0U == width) {
        return 0U;
    }
    return (width > RIGHT_MARGIN + RIGHT_MARGIN) ? width - RIGHT_MARGIN : 1U;
}

static bool is_plain_name(const char *name)
{
    return (0 == strcmp(name, "notty")) || (0 == strcmp(name, "ascii"));
}

/* "auto" picks dark or light on a terminal and notty in a pipe. */
static const char *auto_style_name(bool has_color)
{
    if (!has_color) {
        return "notty";
    }
    return is_light_background() ? "light" : "dark";
}

static bool load_named_style(const char *name, theme_t *theme)
{
    const char *json = NULL;

    if (0 == strcmp(name, "dark")) {
        theme_apply_dark(theme);
        return true;
    }
    json = themes_builtin(name);
    return (NULL != json) &&
           (THEME_OK == theme_load_text(theme, json, strlen(json)));
}

static bool load_path_style(const char *path, theme_t *theme, char *message,
                            size_t size)
{
    theme_result_t result = theme_load_file(theme, path);

    if (THEME_ERR_IO == result) {
        (void)snprintf(message, size, "specified style does not exist: %s",
                       path);
    } else if (THEME_ERR_SYNTAX == result) {
        (void)snprintf(message, size, "invalid style file: %s", path);
    } else {
        return true;
    }
    return false;
}

static bool is_style_path(const char *name)
{
    return (NULL != strchr(name, '/')) ||
           ((strlen(name) > strlen(JSON_SUFFIX)) &&
            (0 ==
             strcmp(name + strlen(name) - strlen(JSON_SUFFIX), JSON_SUFFIX)));
}

static bool choose_style(const char *requested, bool has_color,
                         style_choice_t *choice, char *message, size_t size)
{
    const char *name = (NULL == requested) || (0 == strcmp(requested, "auto"))
                           ? auto_style_name(has_color)
                           : requested;

    if (THEME_OK != theme_init(&choice->theme, is_truecolor_terminal())) {
        (void)snprintf(message, size, "out of memory");
        return false;
    }
    choice->is_plain = is_plain_name(name);
    if (is_style_path(name)) {
        if (!load_path_style(name, &choice->theme, message, size)) {
            theme_free(&choice->theme);
            return false;
        } else {
            return true;
        }
    } else {
        /* Nothing */
    }
    if (!load_named_style(name, &choice->theme)) {
        (void)snprintf(message, size, "specified style does not exist: %s",
                       name);
        theme_free(&choice->theme);
        return false;
    } else {
        /* Nothing */
    }
    if (choice->is_plain) {
        (void)snprintf(choice->theme.span_prefix[STYLE_STRIKE],
                       THEME_TOKEN_SIZE, "%s", PLAIN_STRIKE_TOKEN);
        (void)snprintf(choice->theme.span_suffix[STYLE_STRIKE],
                       THEME_TOKEN_SIZE, "%s", PLAIN_STRIKE_TOKEN);
    } else {
        /* Nothing */
    }
    return true;
}

static FILE *open_output(bool use_pager)
{
    const char *pager = getenv("PAGER");
    FILE *pipe_out = NULL;

    if (!use_pager) {
        return stdout;
    }
    (void)signal(SIGPIPE, SIG_IGN); /* the user may quit the pager early */
    // $PAGER runs on purpose: see SECURITY-AUDIT.md
    // nosemgrep
    pipe_out = popen( // NOLINT(cert-env33-c): like glow, $PAGER holds arguments
        ((NULL != pager) && ('\0' != pager[0])) ? pager : DEFAULT_PAGER, "w");
    return (NULL != pipe_out) ? pipe_out : stdout;
}

static void report_flattened(bool is_flattened)
{
    if (true == is_flattened) {
        (void)fprintf(stderr,
                      "Error: links and images nested deeper than %u are "
                      "shown as plain text\n",
                      RENDER_MAX_TARGETS);
    } else {
        /* Nothing */
    }
}

static int show(const cli_options_t *options, const char *markdown, size_t size,
                style_choice_t *choice)
{
    render_options_t render;
    fx_gradient_t gradient;
    FILE *out = NULL;
    render_result_t result = RENDER_OK;
    live_result_t live = LIVE_OK;
    bool is_flattened = false;

    render.width = render_width(options);
    render.is_flattened = &is_flattened;
    render.use_color = !choice->is_plain && wants_color();
    render.use_hyperlinks = options->use_links;
    render.theme = &choice->theme;
    fx_gradient_default(&gradient, is_truecolor_terminal());
    render.gradient = options->use_gradient ? &gradient : NULL;
    if (options->use_live) {
        render.out = stdout;
        live = live_run(markdown, size, &render, options->use_haze,
                        source_is_local_file(options->source) ? options->source
                                                              : NULL,
                        options->allow_large_input);
        report_flattened(is_flattened); /* after the screen is restored */
        if (LIVE_OK != live) {
            (void)fprintf(stderr, "Error: --live needs a colour terminal\n");
        }
        return (LIVE_OK == live) ? EXIT_SUCCESS : EXIT_ERROR;
    }
    out = open_output(options->use_pager);
    render.out = out;
    result = render_markdown(markdown, size, &render);
    if (out != stdout) {
        (void)pclose(out);
    }
    report_flattened(is_flattened);
    if (RENDER_OK != result) {
        (void)fprintf(stderr, "Error: %s\n", render_result_name(result));
    }
    return (RENDER_OK == result) ? EXIT_SUCCESS : EXIT_ERROR;
}

static int fail(const char *message)
{
    (void)fprintf(stderr, "Error: %s\n", message);
    return EXIT_ERROR;
}

/* Loads input and style, then renders. */
static int run_render(cli_options_t *options)
{
    char message[MESSAGE_SIZE] = {0};
    char style_storage[STYLE_SIZE] = {0};
    strbuf_t text;
    style_choice_t choice;
    source_result_t loaded = SOURCE_OK;
    size_t offset = 0U;
    int status = EXIT_ERROR;

    cli_apply_config(options, style_storage, sizeof(style_storage));
    if (options->is_tui_requested ||
        ((NULL == options->source) && (0 != isatty(STDIN_FILENO)))) {
        return fail("TUI mode (-t, -a, -l, or no argument on a terminal) is "
                    "not implemented; give a file, - or a URL");
    }
    if (options->allow_large_input && source_is_url(options->source)) {
        (void)fprintf(stderr, "Warning: --allow-large-input has no effect on "
                              "a URL (limit 20 MB)\n");
    } else if (options->allow_large_input) {
        (void)fprintf(stderr, "Warning: --allow-large-input lifts the 64 MiB "
                              "input limit; use it at your own risk\n");
    } else {
        /* Nothing */
    }
    sb_init(&text);
    loaded = source_load(options->source, options->allow_large_input, &text,
                         message, sizeof(message));
    if (SOURCE_IS_DIRECTORY == loaded) {
        sb_free(&text);
        return fail("a directory opens glow's file browser (TUI), which is "
                    "not implemented; give a file");
    } else if ((SOURCE_OK != loaded) ||
               !choose_style(options->style, wants_color(), &choice, message,
                             sizeof(message))) {
        sb_free(&text);
        return fail(message);
    }
    offset = source_bom_length(sb_text(&text), text.length);
    status =
        show(options, sb_text(&text) + offset, text.length - offset, &choice);
    theme_free(&choice.theme);
    sb_free(&text);
    return status;
}

int main(int argc, char **argv)
{
    cli_options_t options;
    char message[MESSAGE_SIZE] = {0};

    if (CLI_OK != cli_parse(argc, argv, &options, message, sizeof(message))) {
        (void)fprintf(stderr, "Error: %s\nRun 'mdrioli --help' for usage.\n",
                      message);
        return EXIT_ERROR;
    }
    if (options.is_version) {
        cli_print_version();
    } else if (options.is_help || (COMMAND_HELP == options.command)) {
        cli_print_help((COMMAND_RENDER == options.command)
                           ? NULL
                           : ((COMMAND_HELP == options.command)
                                  ? options.argument
                                  : "config"));
    } else if (COMMAND_COMPLETION == options.command) {
        return (CLI_OK == cli_print_completion(options.argument, message,
                                               sizeof(message)))
                   ? EXIT_SUCCESS
                   : fail(message);
    } else if (COMMAND_CONFIG == options.command) {
        return (CLI_OK == cli_edit_config(&options, message, sizeof(message)))
                   ? EXIT_SUCCESS
                   : fail(message);
    } else {
        return run_render(&options);
    }
    return EXIT_SUCCESS;
}
