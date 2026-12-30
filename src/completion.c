/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/*
 * completion.c - shell completion scripts for bash, zsh, fish and PowerShell.
 *
 * Every script is printed from the tables below, so a new flag, command or
 * style is added in one place. tests/run.sh checks that these tables agree
 * with `mdrioli --help` and with themes/. The committed copies in
 * completions/ are made by `make completions`.
 */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "cli.h"

#define COUNT_OF(array) (sizeof(array) / sizeof((array)[0]))

typedef enum { VALUE_NONE, VALUE_NUMBER, VALUE_FILE, VALUE_STYLE } value_kind_t;

typedef struct {
    const char *long_name;
    char short_name; /* '\0' = none */
    value_kind_t value;
    /* Used inside quotes in every shell: no quotes, brackets, $ or backticks */
    const char *help;
} flag_info_t;

typedef struct {
    const char *name;
    const char *help;
} command_info_t;

/* Same order as `mdrioli --help`; tests/run.sh compares the two. */
static const flag_info_t FLAGS[] = {
    {"all", 'a', VALUE_NONE,
     "show system files and directories (TUI-mode only)"},
    {"config", '\0', VALUE_FILE, "config file"},
    {"help", 'h', VALUE_NONE, "help for mdrioli"},
    {"line-numbers", 'l', VALUE_NONE, "show line numbers (TUI-mode only)"},
    {"pager", 'p', VALUE_NONE, "display with pager"},
    {"preserve-new-lines", 'n', VALUE_NONE, "preserve newlines in the output"},
    {"style", 's', VALUE_STYLE, "style name or JSON path"},
    {"tui", 't', VALUE_NONE, "display with tui"},
    {"version", 'v', VALUE_NONE, "version for mdrioli"},
    {"width", 'w', VALUE_NUMBER, "word-wrap at width (0 to disable)"},
    {"gradient", '\0', VALUE_NONE, "colour the headings with a gradient"},
    {"live", '\0', VALUE_NONE, "animated view: shifting colours, edge haze"},
    {"no-haze", '\0', VALUE_NONE, "with --live, keep the edges clear"},
    {"no-links", '\0', VALUE_NONE, "no clickable (OSC 8) hyperlinks"},
    {"allow-large-input", '\0', VALUE_NONE,
     "allow input larger than 64 MiB (at your own risk)"},
};

static const command_info_t COMMANDS[] = {
    {"completion", "generate the autocompletion script for a shell"},
    {"config", "edit the mdrioli config file"},
    {"help", "help about any command"},
};

static const char *const SHELLS[] = {"bash", "fish", "powershell", "zsh"};

/* "auto" plus the built-in styles of themes_data.c */
static const char *const STYLES[] = {"ascii", "auto",  "dark", "dracula",
                                     "light", "notty", "pink", "tokyo-night"};

static void print_separator(bool *is_first, const char *separator)
{
    if (!*is_first) {
        (void)fputs(separator, stdout);
    } else {
        /* Nothing */
    }
    *is_first = false;
}

static void print_words(const char *const *words, size_t count,
                        const char *open, const char *separator,
                        const char *close)
{
    bool is_first = true;
    size_t index = 0U;

    for (index = 0U; index < count; index++) {
        print_separator(&is_first, separator);
        (void)printf("%s%s%s", open, words[index], close);
    }
}

static void print_command_words(const char *open, const char *separator,
                                const char *close)
{
    bool is_first = true;
    size_t index = 0U;

    for (index = 0U; index < COUNT_OF(COMMANDS); index++) {
        print_separator(&is_first, separator);
        (void)printf("%s%s%s", open, COMMANDS[index].name, close);
    }
}

static void print_flag_words(const char *open, const char *separator,
                             const char *close)
{
    bool is_first = true;
    size_t index = 0U;

    for (index = 0U; index < COUNT_OF(FLAGS); index++) {
        if ('\0' != FLAGS[index].short_name) {
            print_separator(&is_first, separator);
            (void)printf("%s-%c%s", open, FLAGS[index].short_name, close);
        } else {
            /* Nothing */
        }
        print_separator(&is_first, separator);
        (void)printf("%s--%s%s", open, FLAGS[index].long_name, close);
    }
}

static void print_style_words(const char *open, const char *separator,
                              const char *close)
{
    print_words(STYLES, COUNT_OF(STYLES), open, separator, close);
}

static void print_shell_words(const char *open, const char *separator,
                              const char *close)
{
    print_words(SHELLS, COUNT_OF(SHELLS), open, separator, close);
}

/* ---- bash ------------------------------------------------------------ */

static void print_bash_head(void)
{
    (void)fputs(
        "# bash completion for mdrioli (made by: mdrioli completion bash)\n"
        "# shellcheck shell=bash disable=SC2207\n"
        "_mdrioli() {\n"
        "  local cur=${COMP_WORDS[COMP_CWORD]}\n"
        "  local prev=${COMP_WORDS[COMP_CWORD-1]}\n"
        "  local command=\"\"\n"
        "  local index=1\n"
        "  COMPREPLY=()\n"
        "  case ${prev} in\n"
        "    -s | --style)\n"
        "      COMPREPLY=($(compgen -W \"",
        stdout);
    print_style_words("", " ", "");
    (void)fputs("\" -- \"${cur}\") $(compgen -f -- \"${cur}\"))\n"
                "      compopt -o filenames 2> /dev/null\n"
                "      return\n"
                "      ;;\n"
                "    --config)\n"
                "      COMPREPLY=($(compgen -f -- \"${cur}\"))\n"
                "      compopt -o filenames 2> /dev/null\n"
                "      return\n"
                "      ;;\n"
                "    -w | --width)\n"
                "      return\n"
                "      ;;\n"
                "  esac\n",
                stdout);
}

/* The first word that is not a flag or a flag's value is the command. */
static void print_bash_find_command(void)
{
    (void)fputs("  while ((index < COMP_CWORD)); do\n"
                "    case ${COMP_WORDS[index]} in\n"
                "      -s | --style | --config | -w | --width) index=$((index "
                "+ 1)) ;;\n"
                "      -*) ;;\n"
                "      *)\n"
                "        command=${COMP_WORDS[index]}\n"
                "        break\n"
                "        ;;\n"
                "    esac\n"
                "    index=$((index + 1))\n"
                "  done\n",
                stdout);
}

static void print_bash_choose(void)
{
    (void)fputs("  if [[ ${command} == completion && $((COMP_CWORD - index)) "
                "-eq 1 ]]; then\n"
                "    COMPREPLY=($(compgen -W \"",
                stdout);
    print_shell_words("", " ", "");
    (void)fputs("\" -- \"${cur}\"))\n"
                "  elif [[ ${command} == help && $((COMP_CWORD - index)) "
                "-eq 1 ]]; then\n"
                "    COMPREPLY=($(compgen -W \"",
                stdout);
    print_command_words("", " ", "");
    (void)fputs("\" -- \"${cur}\"))\n"
                "  elif [[ ${cur} == -* ]]; then\n"
                "    COMPREPLY=($(compgen -W \"",
                stdout);
    print_flag_words("", " ", "");
    (void)fputs("\" -- \"${cur}\"))\n"
                "  elif [[ -z ${command} ]]; then\n"
                "    COMPREPLY=($(compgen -W \"",
                stdout);
    print_command_words("", " ", "");
    (void)fputs("\" -- \"${cur}\") $(compgen -f -- \"${cur}\"))\n"
                "    compopt -o filenames 2> /dev/null\n"
                "  fi\n"
                "}\n"
                "complete -F _mdrioli mdrioli\n",
                stdout);
}

static void print_bash(void)
{
    print_bash_head();
    print_bash_find_command();
    print_bash_choose();
}

/* ---- zsh ------------------------------------------------------------- */

static const char *zsh_value_spec(value_kind_t value)
{
    switch (value) {
        case VALUE_NONE:
            return "";
        case VALUE_NUMBER:
            return ":columns:";
        case VALUE_FILE:
            return ":config file:_files";
        case VALUE_STYLE:
            return ":style or JSON file:_mdrioli_styles";
        default:
            return "";
    }
}

static void print_zsh_flags(void)
{
    size_t index = 0U;

    for (index = 0U; index < COUNT_OF(FLAGS); index++) {
        const flag_info_t *flag = &FLAGS[index];

        if ('\0' != flag->short_name) {
            (void)printf("    '(-%c --%s)'{-%c,--%s}'[%s]%s' \\\n",
                         flag->short_name, flag->long_name, flag->short_name,
                         flag->long_name, flag->help,
                         zsh_value_spec(flag->value));
        } else {
            (void)printf("    '--%s[%s]%s' \\\n", flag->long_name, flag->help,
                         zsh_value_spec(flag->value));
        }
    }
}

static void print_zsh_commands_spec(void)
{
    size_t index = 0U;

    (void)fputs("'commands:command:((", stdout);
    for (index = 0U; index < COUNT_OF(COMMANDS); index++) {
        (void)printf("%s%s\\:\"%s\"", (index > 0U) ? " " : "",
                     COMMANDS[index].name, COMMANDS[index].help);
    }
    (void)fputs("))'", stdout);
}

static void print_zsh(void)
{
    (void)fputs("#compdef mdrioli\n"
                "# zsh completion for mdrioli (made by: mdrioli completion "
                "zsh)\n\n"
                "_mdrioli_styles() {\n"
                "  _alternative 'styles:style:(",
                stdout);
    print_style_words("", " ", "");
    (void)fputs(")' 'files:JSON style file:_files'\n}\n\n"
                "_mdrioli() {\n"
                "  local state\n"
                "  local -a line\n"
                "  _arguments -C \\\n",
                stdout);
    print_zsh_flags();
    (void)fputs("    '1: :->first' \\\n"
                "    '*:: :->rest'\n"
                "  case ${state} in\n"
                "    first)\n"
                "      _alternative ",
                stdout);
    print_zsh_commands_spec();
    (void)fputs(" 'files:markdown file:_files'\n"
                "      ;;\n"
                "    rest)\n"
                "      case ${line[1]} in\n"
                "        completion) compadd ",
                stdout);
    print_shell_words("", " ", "");
    (void)fputs(" ;;\n        help) compadd ", stdout);
    print_command_words("", " ", "");
    (void)fputs(" ;;\n      esac\n"
                "      ;;\n"
                "  esac\n}\n\n"
                "if [ \"${funcstack[1]}\" = \"_mdrioli\" ]; then\n"
                "  _mdrioli \"$@\"\n"
                "else\n"
                "  compdef _mdrioli mdrioli\n"
                "fi\n",
                stdout);
}

/* ---- fish ------------------------------------------------------------ */

static void print_fish_flag(const flag_info_t *flag)
{
    (void)fputs("complete -c mdrioli", stdout);
    if ('\0' != flag->short_name) {
        (void)printf(" -s %c", flag->short_name);
    } else {
        /* Nothing */
    }
    (void)printf(" -l %s", flag->long_name);
    if (VALUE_NUMBER == flag->value) {
        (void)fputs(" -x", stdout);
    } else if (VALUE_FILE == flag->value) {
        (void)fputs(" -r", stdout);
    } else if (VALUE_STYLE == flag->value) {
        (void)fputs(" -r -a '", stdout); /* styles, and files for JSON */
        print_style_words("", " ", "");
        (void)fputs("'", stdout);
    } else {
        /* Nothing */
    }
    (void)printf(" -d '%s'\n", flag->help);
}

static void print_fish(void)
{
    size_t index = 0U;

    (void)fputs("# fish completion for mdrioli (made by: mdrioli completion "
                "fish)\n",
                stdout);
    for (index = 0U; index < COUNT_OF(FLAGS); index++) {
        print_fish_flag(&FLAGS[index]);
    }
    for (index = 0U; index < COUNT_OF(COMMANDS); index++) {
        (void)printf("complete -c mdrioli -n __fish_use_subcommand -a %s "
                     "-d '%s'\n",
                     COMMANDS[index].name, COMMANDS[index].help);
    }
    (void)fputs("complete -c mdrioli -n '__fish_seen_subcommand_from "
                "completion' -f -a '",
                stdout);
    print_shell_words("", " ", "");
    (void)fputs("'\ncomplete -c mdrioli -n '__fish_seen_subcommand_from help' "
                "-f -a '",
                stdout);
    print_command_words("", " ", "");
    (void)fputs("'\n", stdout);
}

/* ---- PowerShell ------------------------------------------------------ */

static void print_powershell_array(const char *name,
                                   void (*print_items)(const char *,
                                                       const char *,
                                                       const char *))
{
    (void)printf("  $%s = @(", name);
    print_items("'", ", ", "'");
    (void)fputs(")\n", stdout);
}

static void print_powershell(void)
{
    (void)fputs("# PowerShell completion for mdrioli (made by: mdrioli "
                "completion powershell)\n"
                "Register-ArgumentCompleter -Native -CommandName mdrioli "
                "-ScriptBlock {\n"
                "  param($wordToComplete, $commandAst, $cursorPosition)\n",
                stdout);
    print_powershell_array("flags", print_flag_words);
    print_powershell_array("styles", print_style_words);
    print_powershell_array("commands", print_command_words);
    print_powershell_array("shells", print_shell_words);
    (void)fputs(
        "  $words = @($commandAst.CommandElements | ForEach-Object { "
        "$_.ToString() })\n"
        "  $previous = if ($wordToComplete -eq '') { $words[-1] } elseif "
        "($words.Count -ge 2) { $words[-2] } else { '' }\n"
        "  $candidates = switch -Regex ($previous) {\n"
        "    '^(-s|--style)$' { $styles }\n"
        "    '^completion$' { $shells }\n"
        "    '^help$' { $commands }\n"
        "    '^(-w|--width|--config)$' { @() }\n"
        "    default { if ($wordToComplete -like '-*') { $flags } else { "
        "$commands } }\n"
        "  }\n"
        "  $candidates | Where-Object { $_ -like \"$wordToComplete*\" } | "
        "ForEach-Object {\n"
        "    [System.Management.Automation.CompletionResult]::new($_, $_, "
        "'ParameterValue', $_)\n"
        "  }\n"
        "}\n",
        stdout);
}

cli_result_t cli_print_completion(const char *shell, char *message,
                                  size_t message_size)
{
    if (NULL == shell) {
        cli_print_help("completion");
    } else if (0 == strcmp(shell, "bash")) {
        print_bash();
    } else if (0 == strcmp(shell, "zsh")) {
        print_zsh();
    } else if (0 == strcmp(shell, "fish")) {
        print_fish();
    } else if (0 == strcmp(shell, "powershell")) {
        print_powershell();
    } else {
        (void)snprintf(message, message_size,
                       "unknown shell \"%s\" (bash, zsh, fish, powershell)",
                       shell);
        return CLI_ERROR;
    }
    return CLI_OK;
}
