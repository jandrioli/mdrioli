/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/* theme_json.c - small JSON reader for glamour style files. */
#include "theme_json.h"

#include <string.h>

#define JSON_NAME_SIZE 48U
#define JSON_VALUE_SIZE 128U
#define JSON_MAX_DEPTH 16U
#define JSON_DECIMAL_BASE 10
#define JSON_UTF8_2BYTE_LEAD 0xC0U
#define JSON_UTF8_3BYTE_LEAD 0xE0U
#define JSON_UTF8_CONTINUATION 0x80U
#define JSON_UTF8_PAYLOAD_MASK 0x3FU
#define JSON_THREE_BYTE_SHIFT 12U
#define JSON_UNICODE_DIGITS 4U
#define JSON_HEX_BASE 16U
#define JSON_ASCII_LIMIT 0x80U
#define JSON_TWO_BYTE_LIMIT 0x800U
#define JSON_BYTE_PAYLOAD_BITS 6U

typedef struct {
    const char *position;
    const char *end;
} cursor_t;

static void skip_space(cursor_t *cursor)
{
    while ((cursor->position < cursor->end) &&
           ((' ' == *cursor->position) || ('\n' == *cursor->position) ||
            ('\t' == *cursor->position) || ('\r' == *cursor->position))) {
        cursor->position++;
    }
}

static bool accept(cursor_t *cursor, char expected)
{
    skip_space(cursor);
    if ((cursor->position < cursor->end) && (expected == *cursor->position)) {
        cursor->position++;
        return true;
    }
    return false;
}

static int hex_digit(char digit)
{
    if ((digit >= '0') && (digit <= '9')) {
        return digit - '0';
    } else if ((digit >= 'a') && (digit <= 'f')) {
        return digit - 'a' + JSON_DECIMAL_BASE;
    } else if ((digit >= 'A') && (digit <= 'F')) {
        return digit - 'A' + JSON_DECIMAL_BASE;
    } else {
        return -1;
    }
}

/* Appends a \uXXXX escape (BMP only) to out as UTF-8. */
static bool add_unicode_escape(cursor_t *cursor, char *out, size_t size,
                               size_t *length)
{
    unsigned int code = 0U;
    size_t index = 0U;
    int digit = 0;

    if ((size_t)(cursor->end - cursor->position) < JSON_UNICODE_DIGITS) {
        return false;
    }
    for (index = 0U; index < JSON_UNICODE_DIGITS; index++) {
        digit = hex_digit(cursor->position[index]);
        if (digit < 0) {
            return false;
        }
        code = code * JSON_HEX_BASE + (unsigned int)digit;
    }
    cursor->position += JSON_UNICODE_DIGITS;
    if (((*length) + 3U) >= size) {
        return false;
    }
    if (code < JSON_ASCII_LIMIT) {
        out[(*length)++] = (char)code;
    } else if (code < JSON_TWO_BYTE_LIMIT) {
        out[(*length)++] =
            (char)(JSON_UTF8_2BYTE_LEAD | (code >> JSON_BYTE_PAYLOAD_BITS));
        out[(*length)++] =
            (char)(JSON_UTF8_CONTINUATION | (code & JSON_UTF8_PAYLOAD_MASK));
    } else {
        out[(*length)++] =
            (char)(JSON_UTF8_3BYTE_LEAD | (code >> JSON_THREE_BYTE_SHIFT));
        out[(*length)++] =
            (char)(JSON_UTF8_CONTINUATION |
                   ((code >> JSON_BYTE_PAYLOAD_BITS) & JSON_UTF8_PAYLOAD_MASK));
        out[(*length)++] =
            (char)(JSON_UTF8_CONTINUATION | (code & JSON_UTF8_PAYLOAD_MASK));
    }
    return true;
}

static bool add_escape(cursor_t *cursor, char *out, size_t size, size_t *length)
{
    char escape = 0;

    if (cursor->position >= cursor->end) {
        return false;
    }
    escape = *cursor->position++;
    switch (escape) {
        case 'u':
            return add_unicode_escape(cursor, out, size, length);
        case 'n':
            out[(*length)++] = '\n';
            return true;
        case 't':
            out[(*length)++] = '\t';
            return true;
        default:
            /* \" \\ \/ are the character itself; \b \f \r are kept as the
             * letter */
            out[(*length)++] = escape;
            return true;
    }
}

/* Reads a string after its opening quote into out (NUL-terminated). */
static bool read_string(cursor_t *cursor, char *out, size_t size)
{
    size_t length = 0U;
    char character = 0;

    while (cursor->position < cursor->end) {
        character = *cursor->position++;
        if ('"' == character) {
            out[length] = '\0';
            return true;
        }
        if ((length + 4U) >= size) {
            return false;
        }
        if ('\\' == character) {
            if (!add_escape(cursor, out, size, &length)) {
                return false;
            }
        } else {
            out[length++] = character;
        }
    }
    return false;
}

static bool read_string_token(cursor_t *cursor, char *out, size_t size)
{
    return accept(cursor, '"') && read_string(cursor, out, size);
}

/* Reads a number, true, false or null as raw text. */
static bool read_bare_token(cursor_t *cursor, char *out, size_t size)
{
    size_t length = 0U;

    skip_space(cursor);
    while ((cursor->position < cursor->end) &&
           (NULL == strchr(",}] \n\t\r", *cursor->position))) {
        if ((length + 1U) >= size) {
            return false;
        }
        out[length++] = *cursor->position++;
    }
    out[length] = '\0';
    return length > 0U;
}

static bool skip_value(cursor_t *cursor, unsigned int depth);

/* Skips a container whose opening bracket was already consumed. */
static bool skip_container(cursor_t *cursor, char close, unsigned int depth)
{
    char name[JSON_VALUE_SIZE];

    if (accept(cursor, close)) {
        return true;
    }
    while (true) {
        if (('}' == close) && !(read_string_token(cursor, name, sizeof(name)) &&
                                accept(cursor, ':'))) {
            return false;
        }
        if (!skip_value(cursor, depth + 1U)) {
            return false;
        }
        if (accept(cursor, close)) {
            return true;
        } else if (!accept(cursor, ',')) {
            return false;
        } else {
            /* Nothing: next element */
        }
    }
}

static bool skip_value(cursor_t *cursor, unsigned int depth)
{
    char token[JSON_VALUE_SIZE];

    if (depth > JSON_MAX_DEPTH) {
        return false;
    }
    if (accept(cursor, '{')) {
        return skip_container(cursor, '}', depth);
    } else if (accept(cursor, '[')) {
        return skip_container(cursor, ']', depth);
    } else if (accept(cursor, '"')) {
        return read_string(cursor, token, sizeof(token));
    } else {
        return read_bare_token(cursor, token, sizeof(token));
    }
}

static bool read_section(cursor_t *cursor, const char *section,
                         json_value_fn_t callback, void *context);

/* code_block.chroma: only its "text" entry (the plain text colour) is read. */
static bool read_chroma(cursor_t *cursor, json_value_fn_t callback,
                        void *context)
{
    char name[JSON_NAME_SIZE];

    if (accept(cursor, '}')) {
        return true;
    }
    while (true) {
        if (!(read_string_token(cursor, name, sizeof(name)) &&
              accept(cursor, ':'))) {
            return false;
        }
        if ((0 == strcmp(name, "text")) && accept(cursor, '{')) {
            if (!read_section(cursor, "chroma_text", callback, context)) {
                return false;
            }
        } else if (!skip_value(cursor, 3U)) {
            return false;
        } else {
            /* Nothing */
        }
        if (accept(cursor, '}')) {
            return true;
        } else if (!accept(cursor, ',')) {
            return false;
        } else {
            /* Nothing */
        }
    }
}

/* Reads one {"key": scalar, ...} object and reports its scalars. */
static bool read_section(cursor_t *cursor, const char *section,
                         json_value_fn_t callback, void *context)
{
    char key[JSON_NAME_SIZE];
    char value[JSON_VALUE_SIZE];
    bool is_scalar_ok = false;

    if (accept(cursor, '}')) {
        return true;
    }
    while (true) {
        if (!(read_string_token(cursor, key, sizeof(key)) &&
              accept(cursor, ':'))) {
            return false;
        }
        skip_space(cursor);
        if ((0 == strcmp(section, "code_block")) &&
            (0 == strcmp(key, "chroma")) && accept(cursor, '{')) {
            if (!read_chroma(cursor, callback, context)) {
                return false;
            }
        } else if ((cursor->position < cursor->end) &&
                   ('{' != *cursor->position) && ('[' != *cursor->position)) {
            is_scalar_ok = ('"' == *cursor->position)
                               ? read_string_token(cursor, value, sizeof(value))
                               : read_bare_token(cursor, value, sizeof(value));
            if (!is_scalar_ok || !callback(context, section, key, value)) {
                return false;
            }
        } else if (!skip_value(cursor, 2U)) {
            return false;
        } else {
            /* Nothing: nested objects such as "chroma" are skipped */
        }
        if (accept(cursor, '}')) {
            return true;
        } else if (!accept(cursor, ',')) {
            return false;
        } else {
            /* Nothing */
        }
    }
}

bool json_walk_style(const char *text, size_t length, json_value_fn_t callback,
                     void *context)
{
    cursor_t cursor = {text, text + length};
    char section[JSON_NAME_SIZE];

    if (!accept(&cursor, '{')) {
        return false;
    }
    if (accept(&cursor, '}')) {
        return true;
    }
    while (true) {
        if (!(read_string_token(&cursor, section, sizeof(section)) &&
              accept(&cursor, ':'))) {
            return false;
        }
        if (accept(&cursor, '{')) {
            if (!read_section(&cursor, section, callback, context)) {
                return false;
            }
        } else if (!skip_value(&cursor, 1U)) {
            return false;
        } else {
            /* Nothing: a top-level scalar is ignored */
        }
        if (accept(&cursor, '}')) {
            return true;
        } else if (!accept(&cursor, ',')) {
            return false;
        } else {
            /* Nothing */
        }
    }
}
