/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/* theme.c - theme values, glamour key mapping, SGR building. */
#include "theme.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "theme_json.h"

#define NO_BREAK_SPACE "\xC2\xA0" /* plain spaces would be trimmed on wrap */
#define COLOR_256_MAX 255U
#define COLOR_HEX_LENGTH 7U /* "#rrggbb" */
#define COLOR_CUBE_STEPS 6U
#define COLOR_CUBE_START 16U
#define COLOR_GRAY_START 232U
#define COLOR_CUBE_STEP_SIZE 40U
#define COLOR_GRAY_STEP_SIZE 10U
#define COLOR_GRAY_LAST 243U
#define COLOR_WHITE_INDEX 231U
#define COLOR_CUBE_LOW_LIMIT 48U
#define COLOR_CUBE_MID_LIMIT 115U
#define COLOR_CUBE_OFFSET 35U
#define COLOR_GRAY_FIRST 8U
#define COLOR_BYTE_MAX 255U
#define COLOR_HEX_BASE 16U
#define COLOR_DECIMAL_BASE 10U
#define THEME_FILE_LIMIT 1048576L
#define THEME_MAX_INDENT 32U /* columns; a style file must not ask for more */
#define THEME_READ_CHUNK 4096U
#define CHROMA_TEXT_SECTION "chroma_text" /* code_block.chroma.text */
#define IMAGE_TEXT_TOKEN "{{.text}}"
#define PARAM_FOREGROUND_256 "38;5;"
#define PARAM_BACKGROUND_256 "48;5;"
#define PARAM_FOREGROUND_RGB "38;2;"
#define PARAM_BACKGROUND_RGB "48;2;"

typedef enum {
    SEC_DOCUMENT = 0,
    SEC_HEADING,
    SEC_H1,
    SEC_H2,
    SEC_H3,
    SEC_H4,
    SEC_H5,
    SEC_H6,
    SEC_STRONG,
    SEC_EMPH,
    SEC_STRIKE,
    SEC_HR,
    SEC_LINK,
    SEC_LINK_TEXT,
    SEC_IMAGE,
    SEC_IMAGE_TEXT,
    SEC_CODE,
    SEC_CODE_BLOCK,
    SEC_COUNT
} section_t;

/* Glamour section names, in section_t order. */
static const char *const SECTION_NAMES[SEC_COUNT] = {
    "document",
    "heading",
    "h1",
    "h2",
    "h3",
    "h4",
    "h5",
    "h6",
    "strong",
    "emph",
    "strikethrough",
    "hr",
    "link",
    "link_text",
    "image",
    "image_text",
    "code",
    "code_block",
};

typedef struct {
    const char *section;
    const char *key;
    const char *value;
} theme_entry_t;

/* What glow prints with "-s dark" (code blocks measured, see README). */
static const theme_entry_t DARK_ENTRIES[] = {
    {"document", "color", "252"},
    {"heading", "color", "39"},
    {"heading", "bold", "true"},
    {"h1", "prefix", " "},
    {"h1", "suffix", " "},
    {"h1", "color", "228"},
    {"h1", "background_color", "63"},
    {"h1", "bold", "true"},
    {"h2", "prefix", "## "},
    {"h3", "prefix", "### "},
    {"h4", "prefix", "#### "},
    {"h5", "prefix", "##### "},
    {"h6", "prefix", "###### "},
    {"h6", "color", "35"},
    {"h6", "bold", "false"},
    {"strong", "bold", "true"},
    {"emph", "italic", "true"},
    {"strikethrough", "crossed_out", "true"},
    {"hr", "color", "240"},
    {"hr", "format", "\n--------\n"},
    {"table", "center_separator", "\xE2\x94\xBC"},
    {"table", "column_separator", "\xE2\x94\x82"},
    {"table", "row_separator", "\xE2\x94\x80"},
    {"item", "block_prefix", "\xE2\x80\xA2 "},
    {"enumeration", "block_prefix", ". "},
    {"task", "ticked", "[\xE2\x9C\x93] "},
    {"task", "unticked", "[ ] "},
    {"link", "color", "30"},
    {"link", "underline", "true"},
    {"link_text", "color", "35"},
    {"link_text", "bold", "true"},
    {"image", "color", "212"},
    {"image", "underline", "true"},
    {"image_text", "color", "243"},
    {"image_text", "format", "Image: {{.text}} \xE2\x86\x92"},
    {"code", "prefix", " "},
    {"code", "suffix", " "},
    {"code", "color", "203"},
    {"code", "background_color", "236"},
    {"code_block", "color", "251"},
    {"code_block", "margin", "2"},
    {"block_quote", "indent_token", "\xE2\x94\x82 "},
};

static text_style_t *style_at(const theme_t *theme, section_t section)
{
    return &((text_style_t *)theme->sections)[section];
}

static void style_clear(text_style_t *style)
{
    style->foreground[0] = '\0';
    style->background[0] = '\0';
    style->bold = -1;
    style->faint = -1;
    style->italic = -1;
    style->underline = -1;
    style->crossed_out = -1;
}

/* xterm cube levels are 0, 95, 135, 175, 215, 255. */
static unsigned int cube_index(unsigned int value)
{
    if (value < COLOR_CUBE_LOW_LIMIT) {
        return 0U;
    } else if (value < COLOR_CUBE_MID_LIMIT) {
        return 1U;
    } else {
        return (value - COLOR_CUBE_OFFSET) / COLOR_CUBE_STEP_SIZE;
    }
}

unsigned int theme_rgb_to_256(unsigned int red, unsigned int green,
                              unsigned int blue)
{
    unsigned int gray_step = 0U;

    if ((red == green) && (green == blue)) {
        if (red < COLOR_GRAY_FIRST) {
            return COLOR_CUBE_START;
        } else if (red > COLOR_GRAY_LAST) {
            return COLOR_WHITE_INDEX;
        } else {
            gray_step = (red - COLOR_GRAY_FIRST + COLOR_GRAY_STEP_SIZE / 2U) /
                        COLOR_GRAY_STEP_SIZE;
            return COLOR_GRAY_START + gray_step;
        }
    }
    return COLOR_CUBE_START +
           COLOR_CUBE_STEPS * COLOR_CUBE_STEPS * cube_index(red) +
           COLOR_CUBE_STEPS * cube_index(green) + cube_index(blue);
}

/* Turns "252" or "#rrggbb" into SGR parameters ("38;5;252"). */
static bool color_to_params(const theme_t *theme, const char *value,
                            bool is_background, char *out, size_t size)
{
    char *end = NULL;
    unsigned long number = 0UL;
    unsigned int channel[3] = {0U, 0U, 0U};
    size_t index = 0U;
    char pair[3] = {0, 0, 0};

    if ('#' == value[0]) {
        if (COLOR_HEX_LENGTH != strlen(value)) {
            return false;
        }
        for (index = 0U; index < 3U; index++) {
            pair[0] = value[1U + index * 2U];
            pair[1] = value[2U + index * 2U];
            channel[index] = (unsigned int)strtoul(pair, &end, COLOR_HEX_BASE);
            if ('\0' != *end) {
                return false;
            }
        }
        if (theme->is_truecolor) {
            (void)snprintf(out, size, "%s%u;%u;%u",
                           is_background ? PARAM_BACKGROUND_RGB
                                         : PARAM_FOREGROUND_RGB,
                           channel[0], channel[1], channel[2]);
            return true;
        }
        number = theme_rgb_to_256(channel[0], channel[1], channel[2]);
    } else {
        number = strtoul(value, &end, COLOR_DECIMAL_BASE);
        if (('\0' == value[0]) || ('\0' != *end) || (number > COLOR_256_MAX)) {
            return false;
        }
    }
    (void)snprintf(out, size, "%s%lu",
                   is_background ? PARAM_BACKGROUND_256 : PARAM_FOREGROUND_256,
                   number);
    return true;
}

static void copy_token(char *out, const char *raw_value, bool is_spaces_fixed)
{
    size_t index = 0U;
    size_t length = 0U;
    strbuf_t clean;
    const char *value = NULL;
    bool is_all_spaces = false;

    /* A style file may be hostile: no control byte gets into a token. */
    sb_init(&clean);
    text_add_clean(&clean, raw_value, strlen(raw_value), CLEAN_INLINE);
    value = sb_text(&clean);
    is_all_spaces = (strspn(value, " ") == strlen(value));

    for (index = 0U; ('\0' != value[index]) && (length < THEME_TOKEN_SIZE - 3U);
         index++) {
        if (is_spaces_fixed && is_all_spaces && (' ' == value[index])) {
            memcpy(&out[length], NO_BREAK_SPACE, 2U);
            length += 2U;
        } else {
            out[length++] = value[index];
        }
    }
    out[length] = '\0';
    sb_free(&clean);
}

/* Returns 1..6 for "h1".."h6", 0 for anything else. */
static size_t heading_level(const char *section)
{
    if (('h' == section[0]) && (section[1] >= '1') && (section[1] <= '6') &&
        ('\0' == section[2])) {
        return (size_t)(section[1] - '0');
    }
    return 0U;
}

static int section_index(const char *name)
{
    size_t index = 0U;

    for (index = 0U; index < (size_t)SEC_COUNT; index++) {
        if (0 == strcmp(SECTION_NAMES[index], name)) {
            return (int)index;
        }
    }
    return -1;
}

static bool set_flag(const char *value, int *flag)
{
    if (0 == strcmp(value, "true")) {
        *flag = 1;
        return true;
    } else if (0 == strcmp(value, "false")) {
        *flag = 0;
        return true;
    } else {
        return false;
    }
}

static bool set_style_key(theme_t *theme, text_style_t *style, const char *key,
                          const char *value)
{
    if (0 == strcmp(key, "color")) {
        return color_to_params(theme, value, false, style->foreground,
                               sizeof(style->foreground));
    } else if (0 == strcmp(key, "background_color")) {
        return color_to_params(theme, value, true, style->background,
                               sizeof(style->background));
    } else if (0 == strcmp(key, "bold")) {
        return set_flag(value, &style->bold);
    } else if (0 == strcmp(key, "faint")) {
        return set_flag(value, &style->faint);
    } else if (0 == strcmp(key, "italic")) {
        return set_flag(value, &style->italic);
    } else if (0 == strcmp(key, "underline")) {
        return set_flag(value, &style->underline);
    } else if (0 == strcmp(key, "crossed_out")) {
        return set_flag(value, &style->crossed_out);
    } else {
        return true; /* unknown keys are ignored */
    }
}

static void set_image_format(theme_t *theme, const char *value)
{
    const char *marker = strstr(value, IMAGE_TEXT_TOKEN);
    size_t before = (NULL != marker) ? (size_t)(marker - value) : strlen(value);
    char prefix[THEME_TOKEN_SIZE] = {0};

    if (before >= sizeof(prefix)) {
        before = sizeof(prefix) - 1U;
    } else {
        /* Nothing */
    }
    /* buffer is zero-initialised and before < sizeof(prefix) */
    // NOLINTNEXTLINE(bugprone-not-null-terminated-result)
    memcpy(prefix, value, before);
    copy_token(theme->image_prefix, prefix, false);
    copy_token(theme->image_suffix,
               (NULL != marker) ? marker + strlen(IMAGE_TEXT_TOKEN) : "",
               false);
}

/* Prefix and suffix of headings and inline code. */
static void set_affix(theme_t *theme, const char *section, const char *key,
                      const char *value)
{
    size_t level = heading_level(section);
    size_t index = 0U;
    bool is_prefix = (0 == strcmp(key, "prefix"));

    if (0 == strcmp(section, "code")) {
        copy_token(is_prefix ? theme->code_prefix : theme->code_suffix, value,
                   true);
    } else if (level > 0U) {
        copy_token(is_prefix ? theme->heading_prefix[level]
                             : theme->heading_suffix[level],
                   value, true);
    } else if (0 == strcmp(section, "heading")) {
        for (index = 1U; index < THEME_HEADING_COUNT; index++) {
            copy_token(is_prefix ? theme->heading_prefix[index]
                                 : theme->heading_suffix[index],
                       value, true);
        }
    } else {
        /* Nothing: other sections have no prefix or suffix */
    }
}

/* A number from a style file, clamped so it cannot ask for a huge indent. */
static size_t parse_small_number(const char *value)
{
    char *end = NULL;
    unsigned long number = strtoul(value, &end, COLOR_DECIMAL_BASE);

    if (('\0' == value[0]) || ('\0' != *end) || ('-' == value[0])) {
        return 0U;
    } else if (number > THEME_MAX_INDENT) {
        return THEME_MAX_INDENT;
    } else {
        return (size_t)number;
    }
}

/* The rule is the format text without its surrounding newlines. */
static void set_rule_text(theme_t *theme, const char *value)
{
    char text[THEME_TOKEN_SIZE] = {0};
    size_t length = 0U;
    size_t index = 0U;

    for (index = 0U; ('\0' != value[index]) && (length < sizeof(text) - 1U);
         index++) {
        if ('\n' != value[index]) {
            text[length++] = value[index];
        } else {
            /* Nothing */
        }
    }
    copy_token(theme->rule_text, text, false);
}

static bool is_block_prefix(const char *key)
{
    return 0 == strcmp(key, "block_prefix");
}

/* Style of the inline spans, or STYLE_COUNT for other sections. */
static style_t span_style_of(const char *section)
{
    if (0 == strcmp(section, "strong")) {
        return STYLE_BOLD;
    } else if (0 == strcmp(section, "emph")) {
        return STYLE_ITALIC;
    } else if (0 == strcmp(section, "strikethrough")) {
        return STYLE_STRIKE;
    } else {
        return STYLE_COUNT;
    }
}

/* Which of the three table separators a "table" key sets. */
static char *table_token_for(theme_t *theme, const char *key)
{
    if (0 == strcmp(key, "center_separator")) {
        return theme->table_center;
    } else if (0 == strcmp(key, "column_separator")) {
        return theme->table_column;
    } else {
        return theme->table_row;
    }
}

/* "list": {"level_indent": N} is the extra indent of a nested list. */
static void set_list_key(theme_t *theme, const char *key, const char *value)
{
    if (0 == strcmp(key, "level_indent")) {
        theme->list_indent = parse_small_number(value);
    } else {
        /* Nothing */
    }
}

/* Keys that are tokens rather than style attributes. */
static bool set_token_key(theme_t *theme, const char *section, const char *key,
                          const char *value)
{
    style_t span = span_style_of(section);

    if ((STYLE_COUNT != span) && ((0 == strcmp(key, "block_prefix")) ||
                                  (0 == strcmp(key, "block_suffix")))) {
        copy_token(is_block_prefix(key) ? theme->span_prefix[span]
                                        : theme->span_suffix[span],
                   value, false);
    } else if ((0 == strcmp(key, "prefix")) || (0 == strcmp(key, "suffix"))) {
        set_affix(theme, section, key, value);
    } else if ((0 == strcmp(section, "item")) &&
               (0 == strcmp(key, "block_prefix"))) {
        copy_token(theme->bullet, value, false);
    } else if ((0 == strcmp(section, "enumeration")) &&
               (0 == strcmp(key, "block_prefix"))) {
        copy_token(theme->ordered_suffix, value, false);
    } else if (0 == strcmp(section, "task")) {
        copy_token((0 == strcmp(key, "ticked")) ? theme->task_ticked
                                                : theme->task_unticked,
                   value, false);
    } else if ((0 == strcmp(section, "block_quote")) &&
               (0 == strcmp(key, "indent_token"))) {
        copy_token(theme->quote_token, value, false);
    } else if ((0 == strcmp(section, "image_text")) &&
               (0 == strcmp(key, "format"))) {
        set_image_format(theme, value);
    } else if (0 == strcmp(section, "list")) {
        set_list_key(theme, key, value);
    } else if (0 == strcmp(section, "table")) {
        copy_token(table_token_for(theme, key), value, false);
    } else if ((0 == strcmp(section, "hr")) && (0 == strcmp(key, "format"))) {
        set_rule_text(theme, value);
    } else if ((0 == strcmp(section, "code_block")) &&
               (0 == strcmp(key, "margin"))) {
        theme->code_margin = parse_small_number(value);
    } else {
        /* Nothing: not a token key */
    }
    return true;
}

/* glow colours unlabelled code with the syntax theme's "text" colour,
 * rounded to the 256-colour palette even on a truecolor terminal. */
static bool set_chroma_text(theme_t *theme, const char *key, const char *value)
{
    bool is_truecolor = theme->is_truecolor;
    bool is_ok = true;

    if (0 == strcmp(key, "color")) {
        theme->is_truecolor = false;
        is_ok =
            set_style_key(theme, style_at(theme, SEC_CODE_BLOCK), key, value);
        theme->is_truecolor = is_truecolor;
    } else {
        /* Nothing: only the colour is used */
    }
    return is_ok;
}

bool theme_set(theme_t *theme, const char *section, const char *key,
               const char *value)
{
    int index = section_index(section);

    if (0 == strcmp(section, CHROMA_TEXT_SECTION)) {
        return set_chroma_text(theme, key, value);
    } else {
        /* Nothing */
    }

    if (set_token_key(theme, section, key, value) && (index < 0)) {
        return true; /* unknown section, e.g. "table": ignored */
    }
    return set_style_key(theme, style_at(theme, (section_t)index), key, value);
}

static void append_param(char *out, size_t size, const char *param)
{
    size_t length = strlen(out);

    if (('\0' == param[0]) || (length >= size)) {
        return;
    }
    (void)snprintf(&out[length], size - length, "%s%s",
                   (length > 0U) ? ";" : "", param);
}

static void style_params(const text_style_t *style, char *out, size_t size)
{
    out[0] = '\0';
    append_param(out, size, style->foreground);
    append_param(out, size, style->background);
    append_param(out, size, (1 == style->bold) ? "1" : "");
    append_param(out, size, (1 == style->faint) ? "2" : "");
    append_param(out, size, (1 == style->italic) ? "3" : "");
    append_param(out, size, (1 == style->underline) ? "4" : "");
    append_param(out, size, (1 == style->crossed_out) ? "9" : "");
}

static void style_sgr(const text_style_t *style, char *out, size_t size)
{
    char params[THEME_PARAMS_SIZE];

    style_params(style, params, sizeof(params));
    if ('\0' == params[0]) {
        out[0] = '\0';
    } else {
        (void)snprintf(out, size, "\x1b[%sm", params);
    }
}

/* Fields set in over replace the ones in base. */
static text_style_t merge_styles(const text_style_t *base,
                                 const text_style_t *over)
{
    text_style_t merged = *base;

    if ('\0' != over->foreground[0]) {
        memcpy(merged.foreground, over->foreground, sizeof(merged.foreground));
    } else {
        /* Nothing */
    }
    if ('\0' != over->background[0]) {
        memcpy(merged.background, over->background, sizeof(merged.background));
    } else {
        /* Nothing */
    }
    merged.bold = (over->bold >= 0) ? over->bold : merged.bold;
    merged.faint = (over->faint >= 0) ? over->faint : merged.faint;
    merged.italic = (over->italic >= 0) ? over->italic : merged.italic;
    merged.underline =
        (over->underline >= 0) ? over->underline : merged.underline;
    merged.crossed_out =
        (over->crossed_out >= 0) ? over->crossed_out : merged.crossed_out;
    return merged;
}

/* Which section feeds each style_t, in style_t order. */
static const section_t STYLE_SECTIONS[STYLE_COUNT] = {
    SEC_STRONG, SEC_EMPH, SEC_STRIKE,     SEC_LINK_TEXT,
    SEC_CODE,   SEC_LINK, SEC_IMAGE_TEXT, SEC_IMAGE,
};

void theme_finish(theme_t *theme)
{
    size_t level = 0U;
    size_t style = 0U;
    text_style_t merged;

    style_sgr(style_at(theme, SEC_DOCUMENT), theme->document,
              sizeof(theme->document));
    for (level = 1U; level < THEME_HEADING_COUNT; level++) {
        merged =
            merge_styles(style_at(theme, SEC_HEADING),
                         style_at(theme, (section_t)(SEC_H1 + level - 1U)));
        style_sgr(&merged, theme->heading[level],
                  sizeof(theme->heading[level]));
    }
    for (style = 0U; style < (size_t)STYLE_COUNT; style++) {
        style_params(style_at(theme, STYLE_SECTIONS[style]),
                     theme->style_params[style], THEME_PARAMS_SIZE);
    }
    style_sgr(style_at(theme, SEC_HR), theme->rule, sizeof(theme->rule));
    style_sgr(style_at(theme, SEC_CODE_BLOCK), theme->code_block,
              sizeof(theme->code_block));
}

static void set_default_tokens(theme_t *theme)
{
    size_t level = 0U;

    copy_token(theme->bullet, "\xE2\x80\xA2 ", false);
    copy_token(theme->ordered_suffix, ". ", false);
    copy_token(theme->task_ticked, "[\xE2\x9C\x93] ", false);
    copy_token(theme->task_unticked, "[ ] ", false);
    copy_token(theme->quote_token, "\xE2\x94\x82 ", false);
    copy_token(theme->image_prefix, "Image: ", false);
    copy_token(theme->image_suffix, " \xE2\x86\x92", false);
    copy_token(theme->rule_text, "--------", false);
    copy_token(theme->table_center, "\xE2\x94\xBC", false);
    copy_token(theme->table_column, "\xE2\x94\x82", false);
    copy_token(theme->table_row, "\xE2\x94\x80", false);
    theme->code_margin = 2U;
    theme->list_indent = 2U;
    for (level = 0U; level < THEME_HEADING_COUNT; level++) {
        theme->heading_prefix[level][0] = '\0';
        theme->heading_suffix[level][0] = '\0';
    }
}

theme_result_t theme_init(theme_t *theme, bool is_truecolor)
{
    size_t index = 0U;

    memset(theme, 0, sizeof(*theme));
    theme->is_truecolor = is_truecolor;
    theme->sections = calloc((size_t)SEC_COUNT, sizeof(text_style_t));
    if (NULL == theme->sections) {
        return THEME_ERR_IO;
    }
    for (index = 0U; index < (size_t)SEC_COUNT; index++) {
        style_clear(style_at(theme, (section_t)index));
    }
    set_default_tokens(theme);
    theme_finish(theme);
    return THEME_OK;
}

void theme_apply_dark(theme_t *theme)
{
    size_t index = 0U;

    for (index = 0U; index < sizeof(DARK_ENTRIES) / sizeof(DARK_ENTRIES[0]);
         index++) {
        (void)theme_set(theme, DARK_ENTRIES[index].section,
                        DARK_ENTRIES[index].key, DARK_ENTRIES[index].value);
    }
    theme_finish(theme);
}

void theme_free(theme_t *theme)
{
    free(theme->sections);
    theme->sections = NULL;
}

static bool on_json_value(void *context, const char *section, const char *key,
                          const char *value)
{
    return theme_set(context, section, key, value);
}

static bool read_file(const char *path, char **text, size_t *length)
{
    FILE *file = fopen(path, "rb");
    char chunk[THEME_READ_CHUNK];
    size_t count = 0U;
    strbuf_t buffer;

    if (NULL == file) {
        return false;
    }
    sb_init(&buffer);
    while (((count = fread(chunk, 1U, sizeof(chunk), file)) > 0U) &&
           (buffer.length < (size_t)THEME_FILE_LIMIT)) {
        sb_add(&buffer, chunk, count);
    }
    (void)fclose(file);
    *length = buffer.length;
    *text = sb_detach(&buffer);
    return NULL != *text;
}

theme_result_t theme_load_text(theme_t *theme, const char *json, size_t length)
{
    if (!json_walk_style(json, length, on_json_value, theme)) {
        return THEME_ERR_SYNTAX;
    }
    theme_finish(theme);
    return THEME_OK;
}

theme_result_t theme_load_file(theme_t *theme, const char *path)
{
    char *text = NULL;
    size_t length = 0U;
    theme_result_t result = THEME_OK;

    if (!read_file(path, &text, &length)) {
        return THEME_ERR_IO;
    }
    result = theme_load_text(theme, text, length);
    free(text);
    return result;
}
