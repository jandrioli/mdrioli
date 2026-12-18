/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/*
 * table.h - collects the cells of a Markdown table and draws it as text.
 *
 *   Name  | Value          Name │ Value
 *   ------|------   --->  ──────┼──────
 *   a     | b              a    │ b
 */
#ifndef TABLE_H
#define TABLE_H

#include <stdbool.h>
#include <stddef.h>

#include "strbuf.h"
#include "wrap.h"

typedef enum {
    TABLE_ALIGN_LEFT,
    TABLE_ALIGN_CENTER,
    TABLE_ALIGN_RIGHT
} table_align_t;

typedef enum { TABLE_OK = 0, TABLE_ERR_NOMEM } table_result_t;

typedef struct {
    char *text;
    table_align_t align;
    bool is_header;
} table_cell_t;

typedef struct {
    table_cell_t *cells;
    size_t cell_count;
    size_t cell_capacity;
    size_t *row_starts; /* index in cells of the first cell of each row */
    size_t row_count;
    size_t row_capacity;
    size_t column_count;
} table_t;

void table_init(table_t *table);
void table_reset(table_t *table, size_t column_count);
void table_free(table_t *table);
table_result_t table_begin_row(table_t *table);
table_result_t table_add_cell(table_t *table, const char *text,
                              table_align_t align, bool is_header);

/*
 * Appends newline-terminated lines no wider than max_width (best effort).
 * Cell text is wrapped with the given options (its width field is ignored).
 */
table_result_t table_render(const table_t *table, size_t max_width,
                            const wrap_options_t *wrap, strbuf_t *lines);

#endif
