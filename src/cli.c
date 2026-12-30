/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/* cli.c - glow-compatible command line (see cli.h). */
#include "cli.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "VERSION.h"

#define LONG_NAME_SIZE 32U
#define PATH_SIZE 512U
#define LINE_SIZE 256U
#define NUMBER_BASE 10
#define CONFIG_DIRECTORY_MODE 0700

typedef enum { OPTION_NO_VALUE, OPTION_WITH_VALUE } option_kind_t;

typedef struct {
    const char *long_name;
    char short_name;
    option_kind_t kind;
} option_spec_t;

static const option_spec_t OPTIONS[] = {
    {"all", 'a', OPTION_NO_VALUE},
    {"config", '\0', OPTION_WITH_VALUE},
    {"help", 'h', OPTION_NO_VALUE},
    {"line-numbers", 'l', OPTION_NO_VALUE},
    {"preserve-new-lines", 'n', OPTION_NO_VALUE},
    {"pager", 'p', OPTION_NO_VALUE},
    {"style", 's', OPTION_WITH_VALUE},
    {"tui", 't', OPTION_NO_VALUE},
    {"version", 'v', OPTION_NO_VALUE},
    {"width", 'w', OPTION_WITH_VALUE},
    {"gradient", '\0', OPTION_NO_VALUE},
    {"live", '\0', OPTION_NO_VALUE},
    {"no-haze", '\0', OPTION_NO_VALUE},
    {"no-links", '\0', OPTION_NO_VALUE},
    {"allow-large-input", '\0', OPTION_NO_VALUE},
};

#define HELP_TEXT                                                              \
    "\n  Render markdown on the CLI, with pizzazz!\n\n"                        \
    "Usage:\n"                                                                 \
    "  mdrioli [SOURCE|DIR] [flags]\n"                                         \
    "  mdrioli [command]\n\n"                                                  \
    "Available Commands:\n"                                                    \
    "  completion  Generate the autocompletion script for the specified "      \
    "shell\n"                                                                  \
    "  config      Edit the mdrioli config file\n"                             \
    "  help        Help about any command\n\n"                                 \
    "Flags:\n"                                                                 \
    "  -a, --all                  show system files and directories "          \
    "(TUI-mode only)\n"                                                        \
    "      --config string        config file (default %s)\n"                  \
    "  -h, --help                 help for mdrioli\n"                          \
    "  -l, --line-numbers         show line numbers (TUI-mode only)\n"         \
    "  -p, --pager                display with pager\n"                        \
    "  -n, --preserve-new-lines   preserve newlines in the output\n"           \
    "  -s, --style string         style name or JSON path (default "           \
    "\"auto\")\n"                                                              \
    "  -t, --tui                  display with tui\n"                          \
    "  -v, --version              version for mdrioli\n"                       \
    "  -w, --width uint           word-wrap at width (set to 0 to "            \
    "disable)\n\n"                                                             \
    "Extra flags (not in glow):\n"                                             \
    "      --gradient             colour the headings with a gradient\n"       \
    "      --live                 animated view: shifting colours, edge "      \
    "haze\n"                                                                   \
    "      --no-haze              with --live, keep the edges clear\n"         \
    "      --no-links             no clickable (OSC 8) hyperlinks\n"           \
    "      --allow-large-input    allow input larger than 64 MiB (at your "    \
    "own risk)\n\n"                                                            \
    "SOURCE is a file, - for standard input, an http(s) URL, or\n"             \
    "github.com/OWNER/REPO (its README). TUI mode (-t, -a, -l) is not "        \
    "implemented.\n\n"                                                         \
    "Use \"mdrioli [command] --help\" for more information about a "           \
    "command.\n"

static void default_config_path(char *path, size_t size)
{
    const char *xdg = getenv("XDG_CONFIG_HOME");
    const char *home = getenv("HOME");

    if ((NULL != xdg) && ('\0' != xdg[0])) {
        (void)snprintf(path, size, "%s/mdrioli/mdrioli.yml", xdg);
    } else if (NULL != home) {
        (void)snprintf(path, size, "%s/.config/mdrioli/mdrioli.yml", home);
    } else {
        (void)snprintf(path, size, "mdrioli.yml");
    }
}

static const option_spec_t *find_long(const char *name, size_t length)
{
    size_t index = 0U;

    for (index = 0U; index < sizeof(OPTIONS) / sizeof(OPTIONS[0]); index++) {
        if ((strlen(OPTIONS[index].long_name) == length) &&
            (0 == strncmp(OPTIONS[index].long_name, name, length))) {
            return &OPTIONS[index];
        }
    }
    return NULL;
}

static const option_spec_t *find_short(char name)
{
    size_t index = 0U;

    for (index = 0U; index < sizeof(OPTIONS) / sizeof(OPTIONS[0]); index++) {
        if ((name == OPTIONS[index].short_name) && ('\0' != name)) {
            return &OPTIONS[index];
        }
    }
    return NULL;
}

static cli_result_t set_width(cli_options_t *options, const char *value,
                              char *message, size_t size)
{
    char *end = NULL;
    unsigned long long number = 0ULL;

    if (NULL == value) {
        (void)snprintf(message, size, "flag needs an argument: --width");
        return CLI_ERROR;
    } else {
        /* Nothing */
    }
    errno = 0;
    /* strtoull, not strtoul: glow reads a 64-bit number, and unsigned long
     * is only 32 bits on armv7 and i386 (found by running the tests on a
     * Tinker Board S). */
    number = strtoull(value, &end, NUMBER_BASE);
    /* strtoull skips spaces and accepts '+'; Go's ParseUint rejects both. */
    if ((value[0] < '0') || (value[0] > '9') || ('\0' != *end) ||
        (errno != 0)) {
        (void)snprintf(message, size,
                       "invalid argument \"%s\" for \"-w, --width\" flag: "
                       "strconv.ParseUint: parsing \"%s\": invalid syntax",
                       value, value);
        return CLI_ERROR;
    }
    options->has_width = true;
    options->width = number;
    return CLI_OK;
}

/* Applies one recognised flag; value is NULL for flags without one. */
static cli_result_t apply_option(cli_options_t *options,
                                 const option_spec_t *spec, const char *value,
                                 char *message, size_t size)
{
    const char *name = spec->long_name;

    if ((OPTION_WITH_VALUE == spec->kind) && (NULL == value)) {
        (void)snprintf(message, size, "flag needs an argument: --%s", name);
        return CLI_ERROR;
    } else {
        /* Nothing */
    }
    if (0 == strcmp(name, "width")) {
        return set_width(options, value, message, size);
    } else if (0 == strcmp(name, "style")) {
        options->style = value;
    } else if (0 == strcmp(name, "config")) {
        options->config_path = value;
    } else if (0 == strcmp(name, "pager")) {
        options->use_pager = true;
        options->has_pager_flag = true;
    } else if (0 == strcmp(name, "help")) {
        options->is_help = true;
    } else if (0 == strcmp(name, "version")) {
        options->is_version = true;
    } else if ((0 == strcmp(name, "tui")) || (0 == strcmp(name, "all")) ||
               (0 == strcmp(name, "line-numbers"))) {
        options->is_tui_requested = true;
    } else if (0 == strcmp(name, "gradient")) {
        options->use_gradient = true;
    } else if (0 == strcmp(name, "live")) {
        options->use_live = true;
    } else if (0 == strcmp(name, "no-haze")) {
        options->use_haze = false;
    } else if (0 == strcmp(name, "no-links")) {
        options->use_links = false;
    } else if (0 == strcmp(name, "allow-large-input")) {
        options->allow_large_input = true;
    } else {
        /* Nothing: -n is accepted; glow 3.0 prints the same either way */
    }
    return CLI_OK;
}

/* Parses --name or --name=value; advances *index when it uses the next arg. */
static cli_result_t parse_long(cli_options_t *options, int argc, char **argv,
                               int *index, char *message, size_t size)
{
    const char *arg = &argv[*index][2];
    const char *equals = strchr(arg, '=');
    size_t length = (NULL != equals) ? (size_t)(equals - arg) : strlen(arg);
    const option_spec_t *spec = find_long(arg, length);
    const char *value = (NULL != equals) ? equals + 1 : NULL;

    if (NULL == spec) {
        (void)snprintf(message, size, "unknown flag: --%.*s", (int)length, arg);
        return CLI_ERROR;
    }
    if ((OPTION_WITH_VALUE == spec->kind) && (NULL == value)) {
        if ((*index + 1) >= argc) {
            (void)snprintf(message, size, "flag needs an argument: --%s",
                           spec->long_name);
            return CLI_ERROR;
        }
        (*index)++;
        value = argv[*index];
    } else if ((OPTION_NO_VALUE == spec->kind) && (NULL != value)) {
        (void)snprintf(message, size, "flag --%s takes no value",
                       spec->long_name);
        return CLI_ERROR;
    } else {
        /* Nothing */
    }
    return apply_option(options, spec, value, message, size);
}

/* Parses -abc, -s value, -svalue; advances *index when it uses the next arg. */
static cli_result_t parse_short(cli_options_t *options, int argc, char **argv,
                                int *index, char *message, size_t size)
{
    const char *cluster = &argv[*index][1];
    size_t position = 0U;
    const option_spec_t *spec = NULL;
    const char *value = NULL;
    cli_result_t result = CLI_OK;

    for (position = 0U; '\0' != cluster[position]; position++) {
        spec = find_short(cluster[position]);
        if (NULL == spec) {
            (void)snprintf(message, size, "unknown shorthand flag: '%c' in -%s",
                           cluster[position], cluster);
            return CLI_ERROR;
        }
        value = NULL;
        if (OPTION_WITH_VALUE == spec->kind) {
            if ('\0' != cluster[position + 1U]) {
                value = &cluster[position + 1U];
            } else if ((*index + 1) < argc) {
                (*index)++;
                value = argv[*index];
            } else {
                (void)snprintf(message, size,
                               "flag needs an argument: '%c' in -%s",
                               cluster[position], cluster);
                return CLI_ERROR;
            }
        }
        result = apply_option(options, spec, value, message, size);
        if ((CLI_OK != result) || (NULL != value)) {
            return result;
        }
    }
    return CLI_OK;
}

/* The first plain argument is a subcommand or the source. */
static cli_result_t take_positional(cli_options_t *options, const char *arg,
                                    int *count, char *message, size_t size)
{
    if ((0 == *count) && (COMMAND_RENDER == options->command)) {
        if (0 == strcmp(arg, "config")) {
            options->command = COMMAND_CONFIG;
        } else if (0 == strcmp(arg, "completion")) {
            options->command = COMMAND_COMPLETION;
        } else if (0 == strcmp(arg, "help")) {
            options->command = COMMAND_HELP;
        } else {
            options->source = arg;
        }
    } else if ((COMMAND_COMPLETION == options->command) ||
               (COMMAND_HELP == options->command)) {
        options->argument = arg;
    } else {
        (void)snprintf(message, size, "accepts at most 1 arg(s), received %d",
                       *count + 1);
        return CLI_ERROR;
    }
    (*count)++;
    return CLI_OK;
}

cli_result_t cli_parse(int argc, char **argv, cli_options_t *options,
                       char *message, size_t message_size)
{
    int index = 1;
    int count = 0;
    bool is_only_positional = false;
    cli_result_t result = CLI_OK;

    memset(options, 0, sizeof(*options));
    options->command = COMMAND_RENDER;
    options->use_haze = true;
    options->use_links = true;
    for (index = 1; (index < argc) && (CLI_OK == result); index++) {
        if (is_only_positional || ('-' != argv[index][0]) ||
            ('\0' == argv[index][1])) {
            result = take_positional(options, argv[index], &count, message,
                                     message_size);
        } else if (0 == strcmp(argv[index], "--")) {
            is_only_positional = true;
        } else if ('-' == argv[index][1]) {
            result =
                parse_long(options, argc, argv, &index, message, message_size);
        } else {
            result =
                parse_short(options, argc, argv, &index, message, message_size);
        }
    }
    return result;
}

static char *trim(char *text)
{
    char *end = NULL;

    while ((' ' == *text) || ('\t' == *text)) {
        text++;
    }
    end = text + strlen(text);
    while ((end > text) && ((' ' == end[-1]) || ('\t' == end[-1]) ||
                            ('\n' == end[-1]) || ('\r' == end[-1]))) {
        end--;
    }
    *end = '\0';
    return text;
}

static void unquote(char *value)
{
    size_t length = strlen(value);

    if ((length >= 2U) && (('"' == value[0]) || ('\'' == value[0])) &&
        (value[length - 1U] == value[0])) {
        memmove(value, value + 1, length - 2U);
        value[length - 2U] = '\0';
    } else {
        /* Nothing */
    }
}

/* One "key: value" line of the (flat) YAML config file. */
static void apply_config_line(cli_options_t *options, char *line,
                              char *style_storage, size_t style_size)
{
    char *hash = strchr(line, '#');
    char *colon = NULL;
    char *key = NULL;
    char *value = NULL;
    char error[1] = {0};

    if (NULL != hash) {
        *hash = '\0';
    } else {
        /* Nothing */
    }
    colon = strchr(line, ':');
    if (NULL == colon) {
        return;
    }
    *colon = '\0';
    key = trim(line);
    value = trim(colon + 1);
    unquote(value);
    if ((0 == strcmp(key, "style")) && (NULL == options->style)) {
        (void)snprintf(style_storage, style_size, "%s", value);
        options->style = style_storage;
    } else if ((0 == strcmp(key, "width")) && !options->has_width) {
        /* The error is ignored, but must not overwrite the style value. */
        (void)set_width(options, value, error, sizeof(error));
    } else if ((0 == strcmp(key, "pager")) && !options->has_pager_flag) {
        options->use_pager = (0 == strcmp(value, "true"));
    } else {
        /* Nothing: mouse, all and unknown keys do not matter here */
    }
}

void cli_apply_config(cli_options_t *options, char *style_storage,
                      size_t style_size)
{
    char path[PATH_SIZE];
    char line[LINE_SIZE];
    FILE *file = NULL;

    if (NULL != options->config_path) {
        (void)snprintf(path, sizeof(path), "%s", options->config_path);
    } else {
        default_config_path(path, sizeof(path));
    }
    file = fopen(path, "r");
    if (NULL == file) {
        return;
    }
    while (NULL != fgets(line, sizeof(line), file)) {
        apply_config_line(options, line, style_storage, style_size);
    }
    (void)fclose(file);
}

void cli_print_help(const char *topic)
{
    char path[PATH_SIZE];

    default_config_path(path, sizeof(path));
    if ((NULL != topic) && (0 == strcmp(topic, "config"))) {
        printf("\n  Edit the mdrioli config file. We'll use EDITOR to "
               "determine which editor to\n  use. If the config file doesn't "
               "exist, it will be created.\n\nUsage:\n  mdrioli config "
               "[flags]\n\nExamples:\n  mdrioli config\n  mdrioli config "
               "--config path/to/config.yml\n");
    } else if ((NULL != topic) && (0 == strcmp(topic, "completion"))) {
        printf("Generate the autocompletion script for mdrioli for the "
               "specified shell.\n\nUsage:\n  mdrioli completion [command]\n\n"
               "Available Commands:\n  bash        Generate the "
               "autocompletion script for bash\n  fish        Generate the "
               "autocompletion script for fish\n  powershell  Generate the "
               "autocompletion script for powershell\n  zsh         Generate "
               "the autocompletion script for zsh\n");
    } else {
        // HELP_TEXT is a literal macro: see SECURITY-AUDIT.md
        // nosemgrep
        printf(HELP_TEXT, path);
    }
}

void cli_print_version(void)
{
    /* __DATE__ and __TIME__ are the compile time of this file. With
     * SOURCE_DATE_EPOCH set, gcc and recent clang use that instant instead, so
     * a packager can still build the same bytes twice. */
    printf("mdrioli version %s (compiled %s %s)\n", MDRIOLI_VERSION, __DATE__,
           __TIME__);
}

static const char *const CONFIG_TEMPLATE =
    "# style name or JSON path (default \"auto\")\n"
    "style: \"auto\"\n"
    "# use pager to display markdown\n"
    "pager: false\n"
    "# word-wrap at width\n"
    "width: 80\n";

/* Creates the directory chain and the file (with a template) if missing. */
static bool ensure_config(const char *path)
{
    char directory[PATH_SIZE];
    char *slash = NULL;
    FILE *file = NULL;
    size_t index = 0U;

    (void)snprintf(directory, sizeof(directory), "%s", path);
    slash = strrchr(directory, '/');
    if (NULL != slash) {
        *slash = '\0';
        for (index = 1U; '\0' != directory[index]; index++) {
            if ('/' == directory[index]) {
                directory[index] = '\0';
                (void)mkdir(directory, CONFIG_DIRECTORY_MODE);
                directory[index] = '/';
            } else {
                /* Nothing */
            }
        }
        (void)mkdir(directory, CONFIG_DIRECTORY_MODE);
    } else {
        /* Nothing */
    }
    if (0 == access(path, F_OK)) {
        return true;
    }
    file = fopen(path, "wx"); /* never follow or overwrite */
    if (NULL == file) {
        return false;
    }
    (void)fputs(CONFIG_TEMPLATE, file);
    return 0 == fclose(file);
}

cli_result_t cli_edit_config(const cli_options_t *options, char *message,
                             size_t message_size)
{
    char path[PATH_SIZE];
    const char *editor = getenv("EDITOR");

    if (NULL != options->config_path) {
        (void)snprintf(path, sizeof(path), "%s", options->config_path);
    } else {
        default_config_path(path, sizeof(path));
    }
    if (!ensure_config(path)) {
        (void)snprintf(message, message_size,
                       "unable to create the config file %s", path);
        return CLI_ERROR;
    }
    if ((NULL == editor) || ('\0' == editor[0])) {
        (void)snprintf(message, message_size, "set EDITOR to edit %s", path);
        return CLI_ERROR;
    }
    // $EDITOR runs on purpose: see SECURITY-AUDIT.md
    // nosemgrep
    (void)execlp(editor, editor, path, (char *)NULL);
    (void)snprintf(message, message_size, "unable to run %s: %s", editor,
                   strerror(errno));
    return CLI_ERROR;
}
