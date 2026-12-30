/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/*
 * render_state.h - output side of the renderer.
 *
 * render.c turns md4c events into calls on this module. It owns the line
 * prefix stack (margin, quote bars, list bullets), list counters and the
 * blank-line rules.
 */
#ifndef RENDER_STATE_H
#define RENDER_STATE_H

#include "links.h"
#include "render.h"
#include "strbuf.h"
#include "table.h"

#define RENDER_MAX_SEGMENTS 64U
#define RENDER_MAX_LISTS 32U

typedef struct {
    char *first_text; /* printed on the first line of the block */
    char *cont_text;  /* printed on every later line */
    size_t width;     /* visible columns of either text */
    bool is_used;
    bool is_quote;
} segment_t;

typedef struct {
    bool is_ordered;
    bool is_tight;
    bool has_indent; /* a nested list pushed an indent segment */
    unsigned int counter;
} list_state_t;

/* One open link or image; a stack, because an image can sit inside a link. */
typedef struct {
    strbuf_t target;   /* cleaned URL */
    size_t text_start; /* inline_text length where the target text starts */
    size_t id;         /* link table id */
    bool is_autolink;
    bool is_image;
} target_state_t;

typedef struct {
    FILE *out;
    size_t width;
    bool use_color;
    bool use_hyperlinks;
    const theme_t *theme;
    const fx_gradient_t *gradient;
    link_table_t links;
    size_t footnote_count; /* numbered links shown inside tables */
    strbuf_t footnotes;    /* "[n] url" lines waiting for the table end */
    strbuf_t inline_text;  /* paragraph, heading or table cell being built */
    strbuf_t code_text;    /* code or HTML block being built */
    target_state_t targets[RENDER_MAX_TARGETS];
    size_t target_count;
    size_t flat_count; /* open links beyond RENDER_MAX_TARGETS */
    bool *is_flattened;
    segment_t segments[RENDER_MAX_SEGMENTS];
    size_t segment_count;
    list_state_t lists[RENDER_MAX_LISTS];
    size_t list_count;
    bool is_blank_pending;
    bool has_printed;
    unsigned int heading_level;
    bool is_in_code;
    bool is_in_html;
    bool is_in_table;
    bool is_in_table_head;
    table_align_t cell_align;
    table_t table;
    render_result_t failure; /* first error seen; RENDER_OK if none */
} renderer_t;

void rend_init(renderer_t *r, const render_options_t *options);
void rend_cleanup(renderer_t *r);
/* True if any buffer ran out of memory. */
bool rend_has_failed_buffer(const renderer_t *r);

void rend_begin_document(renderer_t *r);
void rend_end_document(renderer_t *r);

/* Block spacing: call begin before a block's output, end after it. */
void rend_begin_block(renderer_t *r);
void rend_end_block(renderer_t *r);
void rend_flush_inline(renderer_t *r);

render_result_t rend_push_quote(renderer_t *r);
void rend_pop_segment(renderer_t *r);
render_result_t rend_push_list(renderer_t *r, bool is_ordered, bool is_tight,
                               unsigned int start);
void rend_pop_list(renderer_t *r);
render_result_t rend_push_item(renderer_t *r, bool is_task, char task_mark);
void rend_pop_item(renderer_t *r);

/*
 * Links and images: begin adds the style and link markers, end adds the
 * closing markers and the address (or a footnote number inside a table).
 */
render_result_t rend_begin_target(renderer_t *r, const char *url, size_t size,
                                  bool is_image, bool is_autolink);
void rend_end_target(renderer_t *r, bool is_image);

void rend_emit_heading(renderer_t *r);
void rend_emit_verbatim(renderer_t *r);
/* HTML block: comments and tags dropped, the text between them shown. */
void rend_emit_html(renderer_t *r);
void rend_emit_rule(renderer_t *r);

render_result_t rend_begin_table(renderer_t *r, size_t column_count);
render_result_t rend_end_cell(renderer_t *r);
void rend_emit_table(renderer_t *r);

#endif
