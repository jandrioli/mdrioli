/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/* table.c - table collection and drawing (see table.h). */
#include "table.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "textutil.h"
#include "wrap.h"

#define TABLE_CELL_PADDING 2U /* one space on each side of a cell */
#define TABLE_MIN_COLUMN_WIDTH 6U
#define TABLE_UNLIMITED_WIDTH 100000U
#define TABLE_MAX_GROWN_WIDTH 500U /* a table never grows wider than this */
#define TABLE_GROWTH_FACTOR 2U
#define TABLE_INITIAL_CAPACITY 16U

void table_init(table_t *table)
{
    memset(table, 0, sizeof(*table));
}

void table_free(table_t *table)
{
    size_t index = 0U;

    for (index = 0U; index < table->cell_count; index++) {
        free(table->cells[index].text);
    }
    free(table->cells);
    free(table->row_starts);
    table_init(table);
}

void table_reset(table_t *table, size_t column_count)
{
    table_free(table);
    table->column_count = column_count;
}

/* Doubles *capacity until it holds needed items of item_size bytes. */
static bool grow_array(void **array, size_t *capacity, size_t needed,
                       size_t item_size)
{
    size_t new_capacity = (*capacity > 0U) ? *capacity : TABLE_INITIAL_CAPACITY;
    void *grown = NULL;

    if (needed <= *capacity) {
        return true;
    }
    while (new_capacity < needed) {
        if (new_capacity > (SIZE_MAX / item_size) / TABLE_GROWTH_FACTOR) {
            return false;
        } else {
            new_capacity *= TABLE_GROWTH_FACTOR;
        }
    }
    // overflow checked above: see SECURITY-AUDIT.md
    // nosemgrep
    grown = realloc(*array, new_capacity * item_size);
    if (NULL == grown) {
        return false;
    }
    *array = grown;
    *capacity = new_capacity;
    return true;
}

table_result_t table_begin_row(table_t *table)
{
    if (!grow_array((void **)&table->row_starts, &table->row_capacity,
                    table->row_count + 1U, sizeof(size_t))) {
        return TABLE_ERR_NOMEM;
    }
    table->row_starts[table->row_count] = table->cell_count;
    table->row_count++;
    return TABLE_OK;
}

table_result_t table_add_cell(table_t *table, const char *text,
                              table_align_t align, bool is_header)
{
    table_cell_t *cell = NULL;

    if (!grow_array((void **)&table->cells, &table->cell_capacity,
                    table->cell_count + 1U, sizeof(table_cell_t))) {
        return TABLE_ERR_NOMEM;
    }
    cell = &table->cells[table->cell_count];
    cell->text = strdup(text);
    if (NULL == cell->text) {
        return TABLE_ERR_NOMEM;
    }
    cell->align = align;
    cell->is_header = is_header;
    table->cell_count++;
    return TABLE_OK;
}

/* Cell at (row, column), or NULL if that row is shorter. */
static const table_cell_t *cell_at(const table_t *table, size_t row,
                                   size_t column)
{
    size_t first = table->row_starts[row];
    size_t end = ((row + 1U) < table->row_count) ? table->row_starts[row + 1U]
                                                 : table->cell_count;

    return ((first + column) < end) ? &table->cells[first + column] : NULL;
}

/* Width of the longest line of a cell that has forced breaks. */
static size_t natural_width(const char *text)
{
    size_t widest = 0U;
    size_t columns = 0U;
    const char *line = text;
    const char *end = NULL;

    while (true) {
        end = strchr(line, '\n');
        columns = text_visible_width(line, (NULL != end) ? (size_t)(end - line)
                                                         : strlen(line));
        widest = (columns > widest) ? columns : widest;
        if (NULL == end) {
            return widest;
        } else {
            line = end + 1;
        }
    }
}

static size_t total_width(const size_t *widths, size_t column_count)
{
    size_t total = column_count - 1U; /* separators */
    size_t column = 0U;

    for (column = 0U; column < column_count; column++) {
        total += widths[column] + TABLE_CELL_PADDING;
    }
    return total;
}

/* Like glow: a table narrower than the text area grows, narrowest first. */
static void expand_columns(size_t *widths, size_t column_count,
                           size_t max_width)
{
    size_t smallest = 0U;
    size_t column = 0U;

    if (max_width > TABLE_UNLIMITED_WIDTH) {
        return; /* -w 0: no wrapping, so no target width to grow to */
    } else {
        /* Nothing */
    }
    if (max_width > TABLE_MAX_GROWN_WIDTH) {
        max_width = TABLE_MAX_GROWN_WIDTH;
    } else {
        /* Nothing */
    }
    while (total_width(widths, column_count) < max_width) {
        smallest = 0U;
        for (column = 1U; column < column_count; column++) {
            smallest = (widths[column] < widths[smallest]) ? column : smallest;
        }
        widths[smallest]++;
    }
}

/*
 * Lowers the widest columns until the table fits. One pass takes one cell
 * from the widest column, but many passes are slow on a wide table (see
 * SECURITY-AUDIT.md, F7/F8): lower the whole widest group to the next width
 * in one step. Ties still lose cells in column order, as one pass at a time.
 */
static void shrink_columns(size_t *widths, size_t column_count,
                           size_t max_width)
{
    size_t total = total_width(widths, column_count);
    size_t excess = 0U;
    size_t widest = 0U;
    size_t widest_width = 0U;
    size_t next_width = 0U;
    size_t group_count = 0U;
    size_t cost = 0U;
    size_t each = 0U;
    size_t extra = 0U;
    size_t column = 0U;

    while (total > max_width) {
        excess = total - max_width;
        widest = 0U;
        for (column = 1U; column < column_count; column++) {
            widest = (widths[column] > widths[widest]) ? column : widest;
        }
        widest_width = widths[widest];
        if (widest_width <= TABLE_MIN_COLUMN_WIDTH) {
            return;
        } else {
            /* Nothing */
        }
        next_width = TABLE_MIN_COLUMN_WIDTH;
        group_count = 0U;
        for (column = 0U; column < column_count; column++) {
            if (widths[column] == widest_width) {
                group_count++;
            } else if (widths[column] > next_width) {
                next_width = widths[column];
            } else {
                /* Nothing */
            }
        }
        cost = group_count * (widest_width - next_width);
        if (excess < cost) {
            each = excess / group_count;
            extra = excess % group_count;
            for (column = 0U; column < column_count; column++) {
                if (widths[column] == widest_width) {
                    widths[column] -= each;
                    if (extra > 0U) {
                        widths[column]--;
                        extra--;
                    } else {
                        /* Nothing */
                    }
                } else {
                    /* Nothing */
                }
            }
            return;
        } else {
            /* Nothing */
        }
        for (column = 0U; column < column_count; column++) {
            if (widths[column] == widest_width) {
                widths[column] = next_width;
            } else {
                /* Nothing */
            }
        }
        total -= cost;
    }
}

static void compute_widths(const table_t *table, size_t max_width,
                           size_t *widths)
{
    size_t row = 0U;
    size_t column = 0U;
    const table_cell_t *cell = NULL;

    for (column = 0U; column < table->column_count; column++) {
        widths[column] = 1U;
    }
    for (row = 0U; row < table->row_count; row++) {
        for (column = 0U; column < table->column_count; column++) {
            cell = cell_at(table, row, column);
            if ((NULL != cell) &&
                (natural_width(cell->text) > widths[column])) {
                widths[column] = natural_width(cell->text);
            } else {
                /* Nothing */
            }
        }
    }
    expand_columns(widths, table->column_count, max_width);
    shrink_columns(widths, table->column_count, max_width);
}

static void add_cell_line(strbuf_t *out, const char *line, size_t length,
                          size_t width, table_align_t align)
{
    size_t visible = text_visible_width(line, length);
    size_t spare = (width > visible) ? width - visible : 0U;
    size_t left = 0U;

    switch (align) {
        case TABLE_ALIGN_LEFT:
            left = 0U;
            break;
        case TABLE_ALIGN_CENTER:
            left = spare / 2U;
            break;
        case TABLE_ALIGN_RIGHT:
            left = spare;
            break;
        default:
            (void)fprintf(stderr, "mdrioli: unknown table alignment %d\n",
                          (int)align);
            break;
    }
    sb_add_char(out, ' ');
    sb_add_repeat(out, " ", left);
    sb_add(out, line, length);
    sb_add_repeat(out, " ", spare - left);
    sb_add_char(out, ' ');
}

/* Wraps every cell of a row to its column width; returns the tallest height. */
static size_t wrap_row_cells(const table_t *table, size_t row,
                             const size_t *widths, const wrap_options_t *wrap,
                             strbuf_t *wrapped)
{
    const table_cell_t *cell = NULL;
    wrap_options_t cell_wrap = *wrap;
    size_t height = 1U;
    size_t lines = 0U;
    size_t column = 0U;

    for (column = 0U; column < table->column_count; column++) {
        cell = cell_at(table, row, column);
        if (NULL != cell) {
            cell_wrap.width = widths[column];
            wrap_text(&wrapped[column], cell->text, &cell_wrap);
            lines = wrap_line_count(&wrapped[column]);
            height = (lines > height) ? lines : height;
        } else {
            /* Nothing: a missing cell is drawn empty */
        }
    }
    return height;
}

/* Where the next line of one column's wrapped text starts. */
typedef struct {
    const char *position;
} line_cursor_t;

/*
 * Draws one table row, which may take several text lines. Each column keeps a
 * cursor that only moves forward: looking a line up by its number from the
 * start made a huge cell cost the square of its line count.
 */
static table_result_t render_row(const table_t *table, size_t row,
                                 const size_t *widths,
                                 const wrap_options_t *wrap, strbuf_t *out)
{
    strbuf_t *wrapped = calloc(table->column_count, sizeof(strbuf_t));
    line_cursor_t *cursors = calloc(table->column_count, sizeof(line_cursor_t));
    const table_cell_t *cell = NULL;
    size_t height = 0U;
    size_t column = 0U;
    size_t line_index = 0U;
    size_t length = 0U;
    const char *line = NULL;

    if ((NULL == wrapped) || (NULL == cursors)) {
        free(wrapped);
        free(cursors);
        return TABLE_ERR_NOMEM;
    }
    height = wrap_row_cells(table, row, widths, wrap, wrapped);
    for (column = 0U; column < table->column_count; column++) {
        cursors[column].position = sb_text(&wrapped[column]);
    }
    for (line_index = 0U; line_index < height; line_index++) {
        for (column = 0U; column < table->column_count; column++) {
            if (column > 0U) {
                sb_add_str(out, wrap->theme->table_column);
            } else {
                /* Nothing */
            }
            length = 0U;
            line = wrap_next_line(&cursors[column].position, &length);
            cell = cell_at(table, row, column);
            add_cell_line(out, (NULL != line) ? line : "", length,
                          widths[column],
                          (NULL != cell) ? cell->align : TABLE_ALIGN_LEFT);
        }
        sb_add_char(out, '\n');
    }
    for (column = 0U; column < table->column_count; column++) {
        sb_free(&wrapped[column]);
    }
    free(wrapped);
    free(cursors);
    return TABLE_OK;
}

static void render_rule(const size_t *widths, size_t column_count,
                        const theme_t *theme, strbuf_t *out)
{
    size_t column = 0U;

    for (column = 0U; column < column_count; column++) {
        if (column > 0U) {
            sb_add_str(out, theme->table_center);
        } else {
            /* Nothing */
        }
        sb_add_repeat(out, theme->table_row,
                      widths[column] + TABLE_CELL_PADDING);
    }
    sb_add_char(out, '\n');
}

/* True when row exists and its first cell is a header cell. */
static bool is_header_row(const table_t *table, size_t row)
{
    const table_cell_t *cell = NULL;

    if (row >= table->row_count) {
        return false;
    }
    cell = cell_at(table, row, 0U);
    return (NULL != cell) && cell->is_header;
}

table_result_t table_render(const table_t *table, size_t max_width,
                            const wrap_options_t *wrap, strbuf_t *lines)
{
    size_t *widths = NULL;
    size_t row = 0U;
    table_result_t result = TABLE_OK;

    if ((0U == table->column_count) || (0U == table->row_count)) {
        return TABLE_OK;
    }
    widths = calloc(table->column_count, sizeof(size_t));
    if (NULL == widths) {
        return TABLE_ERR_NOMEM;
    }
    compute_widths(table, max_width, widths);
    for (row = 0U; (row < table->row_count) && (TABLE_OK == result); row++) {
        result = render_row(table, row, widths, wrap, lines);
        if ((TABLE_OK == result) && is_header_row(table, row) &&
            !is_header_row(table, row + 1U)) {
            render_rule(widths, table->column_count, wrap->theme, lines);
        } else {
            /* Nothing */
        }
    }
    free(widths);
    return result;
}
