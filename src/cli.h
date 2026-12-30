/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/*
 * cli.h - command line in the shape of glow 3.0:
 *   mdrioli [SOURCE|DIR] [flags]    mdrioli config | completion | help
 * Extra flags that glow does not have: --gradient, --live, --no-haze,
 * --no-links.
 */
#ifndef CLI_H
#define CLI_H

#include <stdbool.h>
#include <stddef.h>

typedef enum {
    COMMAND_RENDER,
    COMMAND_CONFIG,
    COMMAND_COMPLETION,
    COMMAND_HELP
} command_t;

typedef enum { CLI_OK = 0, CLI_ERROR } cli_result_t;

typedef struct {
    command_t command;
    const char *source; /* file, "-", URL or github.com/owner/repo */
    const char *style;  /* NULL = from config, then "auto" */
    bool has_width;
    unsigned long long width; /* 0 = no wrapping; 64 bits on every platform */
    bool use_pager;
    bool has_pager_flag;
    bool is_version;
    bool is_help;
    bool is_tui_requested;   /* -t, -a or -l: not implemented */
    const char *config_path; /* NULL = default */
    const char *argument;    /* shell name or help topic */
    bool use_gradient;
    bool use_live;
    bool use_haze;
    bool use_links;
    bool allow_large_input; /* --allow-large-input: no 64 MiB input limit */
} cli_options_t;

/* On error, message holds the text after "Error: ". */
cli_result_t cli_parse(int argc, char **argv, cli_options_t *options,
                       char *message, size_t message_size);

/* Fills style, width and pager from the config file where no flag was given. */
void cli_apply_config(cli_options_t *options, char *style_storage,
                      size_t style_size);

void cli_print_help(const char *topic);
void cli_print_version(void);
cli_result_t cli_print_completion(const char *shell, char *message,
                                  size_t message_size);
cli_result_t cli_edit_config(const cli_options_t *options, char *message,
                             size_t message_size);

#endif
