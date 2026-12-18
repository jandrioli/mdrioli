/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/* textutil.c - UTF-8 widths, style markers, input cleaning. */
#include "textutil.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MARKER_ON_BASE 0x01U
#define MARKER_OFF_BASE 0x11U
#define ASCII_FIRST_PRINTABLE 0x20U
#define ASCII_DELETE 0x7FU
#define C1_LAST 0x9FU
#define UTF8_C1_LEAD 0xC2U
#define UTF8_C1_FIRST 0x80U
#define UTF8_C1_LAST 0x9FU
#define TAB_WIDTH_SPACES 4U
#define UTF8_CONTINUATION_MASK 0xC0U
#define UTF8_CONTINUATION_TAG 0x80U
#define UTF8_PAYLOAD_BITS 6U
#define UTF8_PAYLOAD_MASK 0x3FU
#define UTF8_MAX_BYTES 4U
#define ASCII_LIMIT 0x80U
#define UTF8_TWO_BYTE_LIMIT 0x800U
#define UTF8_THREE_BYTE_LIMIT 0x10000U
#define CODEPOINT_MAX 0x10FFFFU
#define SURROGATE_FIRST 0xD800U
#define SURROGATE_LAST 0xDFFFU
#define WIDE_COLUMNS 2U
#define ENTITY_MIN_NUMERIC_LENGTH 4U /* "&#9;" */
#define ENTITY_HEX_BASE 16U
#define ENTITY_DECIMAL_BASE 10U
#define ENTITY_NUMBER_OFFSET 2U /* skips "&#" */

typedef struct {
    uint32_t first;
    uint32_t last;
} range_t;

typedef struct {
    unsigned char mask;
    unsigned char tag;
    unsigned char payload_mask;
    size_t length;
} utf8_lead_t;

typedef struct {
    const char *name;
    const char *replacement;
} entity_t;

/* Lead byte shapes: 0xxxxxxx, 110xxxxx, 1110xxxx, 11110xxx. */
static const utf8_lead_t UTF8_LEADS[] = {
    {0x80U, 0x00U, 0x7FU, 1U},
    {0xE0U, 0xC0U, 0x1FU, 2U},
    {0xF0U, 0xE0U, 0x0FU, 3U},
    {0xF8U, 0xF0U, 0x07U, UTF8_MAX_BYTES},
};

/*
 * Approximation of the Unicode East Asian Wide and combining ranges. libc
 * wcwidth() is not used because its answer depends on the locale in effect.
 */
static const range_t ZERO_WIDTH_RANGES[] = {
    {0x0300U, 0x036FU},
    {0x200BU, 0x200FU},
    {0xFE00U, 0xFE0FU},
    {0xFE20U, 0xFE2FU},
};

static const range_t WIDE_RANGES[] = {
    {0x1100U, 0x115FU},   {0x2E80U, 0xA4CFU},   {0xAC00U, 0xD7A3U},
    {0xF900U, 0xFAFFU},   {0xFE30U, 0xFE6FU},   {0xFF00U, 0xFF60U},
    {0xFFE0U, 0xFFE6U},   {0x1F300U, 0x1F64FU}, {0x1F900U, 0x1F9FFU},
    {0x20000U, 0x3FFFDU},
};

#define ZERO_WIDTH_COUNT                                                       \
    (sizeof(ZERO_WIDTH_RANGES) / sizeof(ZERO_WIDTH_RANGES[0]))
#define WIDE_COUNT (sizeof(WIDE_RANGES) / sizeof(WIDE_RANGES[0]))

static const entity_t NAMED_ENTITIES[] = {
    {"&amp;", "&"},
    {"&lt;", "<"},
    {"&gt;", ">"},
    {"&quot;", "\""},
    {"&apos;", "'"},
    {"&nbsp;", "\xC2\xA0"},
    {"&copy;", "\xC2\xA9"},
    {"&reg;", "\xC2\xAE"},
    {"&deg;", "\xC2\xB0"},
    {"&times;", "\xC3\x97"},
    {"&hellip;", "\xE2\x80\xA6"},
    {"&ndash;", "\xE2\x80\x93"},
    {"&mdash;", "\xE2\x80\x94"},
    {"&laquo;", "\xC2\xAB"},
    {"&raquo;", "\xC2\xBB"},
    {"&larr;", "\xE2\x86\x90"},
    {"&rarr;", "\xE2\x86\x92"},
};

bool text_is_marker(unsigned char byte)
{
    bool is_on_marker = (byte >= MARKER_ON_BASE) &&
                        (byte < MARKER_ON_BASE + (unsigned)STYLE_COUNT);
    bool is_off_marker = (byte >= MARKER_OFF_BASE) &&
                         (byte < MARKER_OFF_BASE + (unsigned)STYLE_COUNT);

    return is_on_marker || is_off_marker;
}

char text_marker_on(style_t style)
{
    return (char)(MARKER_ON_BASE + (unsigned)style);
}

char text_marker_off(style_t style)
{
    return (char)(MARKER_OFF_BASE + (unsigned)style);
}

bool text_decode_marker(unsigned char byte, style_t *style, bool *is_on)
{
    if (!text_is_marker(byte)) {
        return false;
    }
    if (byte >= MARKER_OFF_BASE) {
        *style = (style_t)(byte - MARKER_OFF_BASE);
        *is_on = false;
    } else {
        *style = (style_t)(byte - MARKER_ON_BASE);
        *is_on = true;
    }
    return true;
}

static size_t utf8_expected_length(unsigned char lead, unsigned char *payload)
{
    size_t index = 0U;

    for (index = 0U; index < sizeof(UTF8_LEADS) / sizeof(UTF8_LEADS[0]);
         index++) {
        if ((lead & UTF8_LEADS[index].mask) == UTF8_LEADS[index].tag) {
            *payload = (unsigned char)(lead & UTF8_LEADS[index].payload_mask);
            return UTF8_LEADS[index].length;
        }
    }
    *payload = lead;
    return 1U;
}

/* An invalid sequence decodes as its first byte alone (length 1). */
static uint32_t utf8_decode(const unsigned char *s, size_t *byte_count)
{
    unsigned char payload = 0U;
    size_t expected = utf8_expected_length(s[0], &payload);
    uint32_t codepoint = payload;
    size_t index = 0U;

    for (index = 1U; index < expected; index++) {
        if ((s[index] & UTF8_CONTINUATION_MASK) != UTF8_CONTINUATION_TAG) {
            *byte_count = 1U;
            return s[0];
        }
        codepoint = (codepoint << UTF8_PAYLOAD_BITS) |
                    (uint32_t)(s[index] & UTF8_PAYLOAD_MASK);
    }
    *byte_count = expected;
    return codepoint;
}

static bool is_in_ranges(uint32_t codepoint, const range_t *ranges,
                         size_t count)
{
    size_t index = 0U;

    for (index = 0U; index < count; index++) {
        if ((codepoint >= ranges[index].first) &&
            (codepoint <= ranges[index].last)) {
            return true;
        }
    }
    return false;
}

size_t text_codepoint_width(const unsigned char *s, size_t *byte_count)
{
    uint32_t codepoint = utf8_decode(s, byte_count);

    if ((codepoint < ASCII_FIRST_PRINTABLE) ||
        ((codepoint >= ASCII_DELETE) && (codepoint <= C1_LAST))) {
        return 0U;
    }
    if (is_in_ranges(codepoint, ZERO_WIDTH_RANGES, ZERO_WIDTH_COUNT)) {
        return 0U;
    }
    if (is_in_ranges(codepoint, WIDE_RANGES, WIDE_COUNT)) {
        return WIDE_COLUMNS;
    }
    return 1U;
}

#define LINK_ID_MAX_DIGITS 12U
#define CSI_FINAL_FIRST 0x40U
#define CSI_FINAL_LAST 0x7EU

size_t text_parse_link_id(const unsigned char *s, size_t *id)
{
    size_t value = 0U;
    size_t index = 1U;

    if (LINK_ID_OPEN != s[0]) {
        return 0U;
    }
    while ((s[index] >= '0') && (s[index] <= '9') &&
           (index <= LINK_ID_MAX_DIGITS)) {
        value = value * ENTITY_DECIMAL_BASE + (size_t)(s[index] - '0');
        index++;
    }
    if (LINK_ID_CLOSE != s[index]) {
        return 0U;
    }
    *id = value;
    return index + 1U;
}

void text_add_link_id(strbuf_t *sb, size_t id)
{
    char digits[LINK_ID_MAX_DIGITS + 1U] = {0};

    (void)snprintf(digits, sizeof(digits), "%zu", id);
    sb_add_char(sb, (char)LINK_ID_OPEN);
    sb_add_str(sb, digits);
    sb_add_char(sb, (char)LINK_ID_CLOSE);
}

size_t text_escape_length(const char *s, size_t remaining)
{
    size_t index = 2U;

    if (((unsigned char)s[0] != ESCAPE_BYTE) || (remaining < 2U)) {
        return 0U;
    }
    if ('[' == s[1]) {
        for (; index < remaining; index++) {
            if (((unsigned char)s[index] >= CSI_FINAL_FIRST) &&
                ((unsigned char)s[index] <= CSI_FINAL_LAST)) {
                return index + 1U;
            }
        }
    } else if (']' == s[1]) {
        for (; (index + 1U) < remaining; index++) {
            if (((unsigned char)s[index] == ESCAPE_BYTE) &&
                ('\\' == s[index + 1U])) {
                return index + 2U;
            }
        }
    } else {
        return 2U;
    }
    return remaining;
}

size_t text_visible_width(const char *s, size_t length)
{
    size_t position = 0U;
    size_t columns = 0U;
    size_t skipped = 0U;
    size_t byte_count = 0U;
    size_t id = 0U;

    while (position < length) {
        skipped = text_escape_length(&s[position], length - position);
        if (0U == skipped) {
            skipped =
                text_parse_link_id((const unsigned char *)&s[position], &id);
        } else {
            /* Nothing */
        }
        if (skipped > 0U) {
            position += skipped;
        } else if (text_is_marker((unsigned char)s[position])) {
            position++;
        } else {
            columns += text_codepoint_width((const unsigned char *)&s[position],
                                            &byte_count);
            position += byte_count;
        }
    }
    return columns;
}

static void add_control_byte(strbuf_t *sb, unsigned char byte,
                             clean_mode_t mode)
{
    switch (mode) {
        case CLEAN_INLINE:
            if (('\t' == byte) || ('\n' == byte)) {
                sb_add_char(sb, ' ');
            } else {
                /* Nothing: other control bytes are dropped */
            }
            break;
        case CLEAN_CODE:
            if ('\n' == byte) {
                sb_add_char(sb, '\n');
            } else if ('\t' == byte) {
                sb_add_repeat(sb, " ", TAB_WIDTH_SPACES);
            } else {
                /* Nothing: other control bytes are dropped */
            }
            break;
        default:
            (void)fprintf(stderr, "mdrioli: unknown clean mode %d\n",
                          (int)mode);
            break;
    }
}

/* True if text[index] starts the UTF-8 form (C2 80..C2 9F) of a C1 control. */
static bool is_c1_control(const char *text, size_t index, size_t length)
{
    return ((index + 1U) < length) &&
           (UTF8_C1_LEAD == (unsigned char)text[index]) &&
           ((unsigned char)text[index + 1U] >= UTF8_C1_FIRST) &&
           ((unsigned char)text[index + 1U] <= UTF8_C1_LAST);
}

void text_add_clean(strbuf_t *sb, const char *text, size_t length,
                    clean_mode_t mode)
{
    size_t index = 0U;
    unsigned char byte = 0U;

    for (index = 0U; index < length; index++) {
        byte = (unsigned char)text[index];
        if (is_c1_control(text, index, length)) {
            index++; /* U+0080..U+009F: some terminals obey them (CSI, OSC) */
        } else if ((byte >= ASCII_FIRST_PRINTABLE) && (ASCII_DELETE != byte)) {
            sb_add_char(sb, (char)byte);
        } else {
            add_control_byte(sb, byte, mode);
        }
    }
}

static void add_utf8(strbuf_t *sb, uint32_t codepoint)
{
    char bytes[UTF8_MAX_BYTES] = {0};
    size_t count = 0U;
    size_t index = 0U;
    uint32_t rest = codepoint;

    if (codepoint < ASCII_LIMIT) {
        bytes[0] = (char)codepoint;
        count = 1U;
    } else {
        /* Fill continuation bytes from the end, then the lead byte. */
        count = UTF8_MAX_BYTES;
        if (codepoint < UTF8_TWO_BYTE_LIMIT) {
            count = 2U;
        } else if (codepoint < UTF8_THREE_BYTE_LIMIT) {
            count = 3U;
        } else {
            /* Nothing: four bytes */
        }
        for (index = count - 1U; index > 0U; index--) {
            bytes[index] =
                (char)(UTF8_CONTINUATION_TAG | (rest & UTF8_PAYLOAD_MASK));
            rest >>= UTF8_PAYLOAD_BITS;
        }
        bytes[0] = (char)(UTF8_LEADS[count - 1U].tag | rest);
    }
    sb_add(sb, bytes, count);
}

static bool is_valid_codepoint(uint32_t codepoint)
{
    bool is_control = (codepoint < ASCII_FIRST_PRINTABLE) ||
                      ((codepoint >= ASCII_DELETE) && (codepoint <= C1_LAST));
    bool is_surrogate =
        (codepoint >= SURROGATE_FIRST) && (codepoint <= SURROGATE_LAST);

    return !is_control && !is_surrogate && (codepoint <= CODEPOINT_MAX);
}

/* Handles "&#NNN;" and "&#xHHH;"; returns false if malformed. */
static bool add_numeric_entity(strbuf_t *sb, const char *entity, size_t length)
{
    char digits[UTF8_MAX_BYTES * 2U + 1U] = {0};
    size_t digit_count = 0U;
    unsigned int base = ENTITY_DECIMAL_BASE;
    size_t start = ENTITY_NUMBER_OFFSET;
    char *end = NULL;
    unsigned long value = 0UL;

    if (length < ENTITY_MIN_NUMERIC_LENGTH) {
        return false;
    }
    if (('x' == entity[start]) || ('X' == entity[start])) {
        base = ENTITY_HEX_BASE;
        start++;
    }
    digit_count = length - start - 1U; /* drop the trailing ';' */
    if ((0U == digit_count) || (digit_count >= sizeof(digits))) {
        return false;
    }
    memcpy(digits, &entity[start], digit_count);
    value = strtoul(digits, &end, (int)base);
    if (('\0' != *end) || !is_valid_codepoint((uint32_t)value)) {
        return false;
    }
    add_utf8(sb, (uint32_t)value);
    return true;
}

void text_add_entity(strbuf_t *sb, const char *entity, size_t length)
{
    size_t index = 0U;

    if ((length > 2U) && ('#' == entity[1])) {
        if (add_numeric_entity(sb, entity, length)) {
            return;
        } else {
            /* Nothing: fall through and keep the raw text */
        }
    }
    for (index = 0U; index < sizeof(NAMED_ENTITIES) / sizeof(NAMED_ENTITIES[0]);
         index++) {
        if ((strlen(NAMED_ENTITIES[index].name) == length) &&
            (0 == memcmp(NAMED_ENTITIES[index].name, entity, length))) {
            sb_add_str(sb, NAMED_ENTITIES[index].replacement);
            return;
        }
    }
    text_add_clean(sb, entity, length, CLEAN_INLINE);
}
