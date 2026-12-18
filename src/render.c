/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/* render.c - md4c events to renderer calls (see render.h). */
#include "render.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

#include "md4c/md4c.h"
#include "render_state.h"
#include "textutil.h"

static void add_marker(renderer_t *r, char marker)
{
    sb_add_char(&r->inline_text, marker);
}

/* Converts a result into md4c's convention: non-zero aborts the parse. */
static int to_md4c(renderer_t *r, render_result_t result)
{
    if ((RENDER_OK != result) && (RENDER_OK == r->failure)) {
        r->failure = result;
    } else {
        /* Nothing */
    }
    return (RENDER_OK != r->failure) ? 1 : 0;
}

static table_align_t map_align(MD_ALIGN align)
{
    switch (align) {
        case MD_ALIGN_DEFAULT:
        case MD_ALIGN_LEFT:
            return TABLE_ALIGN_LEFT;
        case MD_ALIGN_CENTER:
            return TABLE_ALIGN_CENTER;
        case MD_ALIGN_RIGHT:
            return TABLE_ALIGN_RIGHT;
        default:
            (void)fprintf(stderr, "mdrioli: unknown alignment %d\n",
                          (int)align);
            return TABLE_ALIGN_LEFT;
    }
}

static render_result_t enter_container(renderer_t *r, MD_BLOCKTYPE type,
                                       const void *detail)
{
    const MD_BLOCK_UL_DETAIL *list = detail;
    const MD_BLOCK_OL_DETAIL *ordered = detail;
    const MD_BLOCK_LI_DETAIL *item = detail;

    switch (type) {
        case MD_BLOCK_QUOTE:
            rend_begin_block(r);
            return rend_push_quote(r);
        case MD_BLOCK_UL:
            rend_begin_block(r);
            return rend_push_list(r, false, 0 != list->is_tight, 1U);
        case MD_BLOCK_OL:
            rend_begin_block(r);
            return rend_push_list(r, true, 0 != ordered->is_tight,
                                  ordered->start);
        case MD_BLOCK_LI:
            return rend_push_item(r, 0 != item->is_task, item->task_mark);
        default:
            (void)fprintf(stderr, "mdrioli: not a container block: %d\n",
                          (int)type);
            return RENDER_ERR_UNKNOWN_EVENT;
    }
}

static render_result_t leave_container(renderer_t *r, MD_BLOCKTYPE type)
{
    switch (type) {
        case MD_BLOCK_QUOTE:
            rend_flush_inline(r);
            rend_pop_segment(r);
            rend_end_block(r);
            return RENDER_OK;
        case MD_BLOCK_UL:
        case MD_BLOCK_OL:
            rend_pop_list(r);
            rend_end_block(r);
            return RENDER_OK;
        case MD_BLOCK_LI:
            rend_flush_inline(r);
            rend_pop_item(r);
            return RENDER_OK;
        default:
            (void)fprintf(stderr, "mdrioli: not a container block: %d\n",
                          (int)type);
            return RENDER_ERR_UNKNOWN_EVENT;
    }
}

static render_result_t enter_leaf(renderer_t *r, MD_BLOCKTYPE type,
                                  const void *detail)
{
    const MD_BLOCK_H_DETAIL *heading = detail;

    rend_begin_block(r);
    switch (type) {
        case MD_BLOCK_HR:
            rend_emit_rule(r);
            break;
        case MD_BLOCK_H:
            r->heading_level = heading->level;
            break;
        case MD_BLOCK_CODE:
            r->is_in_code = true;
            sb_clear(&r->code_text);
            break;
        case MD_BLOCK_HTML:
            r->is_in_html = true;
            sb_clear(&r->code_text);
            break;
        case MD_BLOCK_P:
            break;
        default:
            (void)fprintf(stderr, "mdrioli: not a leaf block: %d\n", (int)type);
            return RENDER_ERR_UNKNOWN_EVENT;
    }
    return RENDER_OK;
}

static render_result_t leave_leaf(renderer_t *r, MD_BLOCKTYPE type)
{
    switch (type) {
        case MD_BLOCK_HR:
            break;
        case MD_BLOCK_H:
            rend_emit_heading(r);
            r->heading_level = 0U;
            break;
        case MD_BLOCK_CODE:
            r->is_in_code = false;
            rend_emit_verbatim(r);
            break;
        case MD_BLOCK_HTML:
            r->is_in_html = false;
            rend_emit_html(r);
            break;
        case MD_BLOCK_P:
            rend_flush_inline(r);
            break;
        default:
            (void)fprintf(stderr, "mdrioli: not a leaf block: %d\n", (int)type);
            return RENDER_ERR_UNKNOWN_EVENT;
    }
    rend_end_block(r);
    return RENDER_OK;
}

static render_result_t enter_table_part(renderer_t *r, MD_BLOCKTYPE type,
                                        const void *detail)
{
    const MD_BLOCK_TABLE_DETAIL *table = detail;
    const MD_BLOCK_TD_DETAIL *cell = detail;

    switch (type) {
        case MD_BLOCK_TABLE:
            rend_begin_block(r);
            return rend_begin_table(r, table->col_count);
        case MD_BLOCK_THEAD:
            r->is_in_table_head = true;
            return RENDER_OK;
        case MD_BLOCK_TBODY:
            r->is_in_table_head = false;
            return RENDER_OK;
        case MD_BLOCK_TR:
            return (TABLE_OK == table_begin_row(&r->table)) ? RENDER_OK
                                                            : RENDER_ERR_NOMEM;
        case MD_BLOCK_TH:
        case MD_BLOCK_TD:
            r->cell_align = map_align(cell->align);
            return RENDER_OK;
        default:
            (void)fprintf(stderr, "mdrioli: not a table block: %d\n",
                          (int)type);
            return RENDER_ERR_UNKNOWN_EVENT;
    }
}

static render_result_t leave_table_part(renderer_t *r, MD_BLOCKTYPE type)
{
    switch (type) {
        case MD_BLOCK_TABLE:
            rend_emit_table(r);
            rend_end_block(r);
            return RENDER_OK;
        case MD_BLOCK_THEAD:
            r->is_in_table_head = false;
            return RENDER_OK;
        case MD_BLOCK_TBODY:
        case MD_BLOCK_TR:
            return RENDER_OK;
        case MD_BLOCK_TH:
        case MD_BLOCK_TD:
            return rend_end_cell(r);
        default:
            (void)fprintf(stderr, "mdrioli: not a table block: %d\n",
                          (int)type);
            return RENDER_ERR_UNKNOWN_EVENT;
    }
}

static int on_enter_block(MD_BLOCKTYPE type, void *detail, void *userdata)
{
    renderer_t *r = userdata;
    render_result_t result = RENDER_OK;

    rend_flush_inline(r);
    switch (type) {
        case MD_BLOCK_DOC:
            break;
        case MD_BLOCK_QUOTE:
        case MD_BLOCK_UL:
        case MD_BLOCK_OL:
        case MD_BLOCK_LI:
            result = enter_container(r, type, detail);
            break;
        case MD_BLOCK_HR:
        case MD_BLOCK_H:
        case MD_BLOCK_CODE:
        case MD_BLOCK_HTML:
        case MD_BLOCK_P:
            result = enter_leaf(r, type, detail);
            break;
        case MD_BLOCK_TABLE:
        case MD_BLOCK_THEAD:
        case MD_BLOCK_TBODY:
        case MD_BLOCK_TR:
        case MD_BLOCK_TH:
        case MD_BLOCK_TD:
            result = enter_table_part(r, type, detail);
            break;
        default:
            (void)fprintf(stderr, "mdrioli: unknown block type %d\n",
                          (int)type);
            result = RENDER_ERR_UNKNOWN_EVENT;
            break;
    }
    return to_md4c(r, result);
}

static int on_leave_block(MD_BLOCKTYPE type, void *detail, void *userdata)
{
    renderer_t *r = userdata;
    render_result_t result = RENDER_OK;

    (void)detail;
    switch (type) {
        case MD_BLOCK_DOC:
            break;
        case MD_BLOCK_QUOTE:
        case MD_BLOCK_UL:
        case MD_BLOCK_OL:
        case MD_BLOCK_LI:
            result = leave_container(r, type);
            break;
        case MD_BLOCK_HR:
        case MD_BLOCK_H:
        case MD_BLOCK_CODE:
        case MD_BLOCK_HTML:
        case MD_BLOCK_P:
            result = leave_leaf(r, type);
            break;
        case MD_BLOCK_TABLE:
        case MD_BLOCK_THEAD:
        case MD_BLOCK_TBODY:
        case MD_BLOCK_TR:
        case MD_BLOCK_TH:
        case MD_BLOCK_TD:
            result = leave_table_part(r, type);
            break;
        default:
            (void)fprintf(stderr, "mdrioli: unknown block type %d\n",
                          (int)type);
            result = RENDER_ERR_UNKNOWN_EVENT;
            break;
    }
    return to_md4c(r, result);
}

static int on_enter_span(MD_SPANTYPE type, void *detail, void *userdata)
{
    renderer_t *r = userdata;
    const MD_SPAN_A_DETAIL *link = detail;
    const MD_SPAN_IMG_DETAIL *image = detail;

    switch (type) {
        case MD_SPAN_EM:
            add_marker(r, text_marker_on(STYLE_ITALIC));
            sb_add_str(&r->inline_text, r->theme->span_prefix[STYLE_ITALIC]);
            break;
        case MD_SPAN_STRONG:
            add_marker(r, text_marker_on(STYLE_BOLD));
            sb_add_str(&r->inline_text, r->theme->span_prefix[STYLE_BOLD]);
            break;
        case MD_SPAN_DEL:
            add_marker(r, text_marker_on(STYLE_STRIKE));
            sb_add_str(&r->inline_text, r->theme->span_prefix[STYLE_STRIKE]);
            break;
        case MD_SPAN_CODE:
        case MD_SPAN_LATEXMATH:
        case MD_SPAN_LATEXMATH_DISPLAY:
            add_marker(r, text_marker_on(STYLE_CODE));
            sb_add_str(&r->inline_text, r->theme->code_prefix);
            break;
        case MD_SPAN_A:
        case MD_SPAN_WIKILINK:
            return to_md4c(r, rend_begin_target(r, link->href.text,
                                                link->href.size, false,
                                                0 != link->is_autolink));
        case MD_SPAN_IMG:
            return to_md4c(r, rend_begin_target(r, image->src.text,
                                                image->src.size, true, false));
        case MD_SPAN_U:
            break;
        default:
            (void)fprintf(stderr, "mdrioli: unknown span type %d\n", (int)type);
            return to_md4c(r, RENDER_ERR_UNKNOWN_EVENT);
    }
    return 0;
}

static int on_leave_span(MD_SPANTYPE type, void *detail, void *userdata)
{
    renderer_t *r = userdata;

    (void)detail;
    switch (type) {
        case MD_SPAN_EM:
            sb_add_str(&r->inline_text, r->theme->span_suffix[STYLE_ITALIC]);
            add_marker(r, text_marker_off(STYLE_ITALIC));
            break;
        case MD_SPAN_STRONG:
            sb_add_str(&r->inline_text, r->theme->span_suffix[STYLE_BOLD]);
            add_marker(r, text_marker_off(STYLE_BOLD));
            break;
        case MD_SPAN_DEL:
            sb_add_str(&r->inline_text, r->theme->span_suffix[STYLE_STRIKE]);
            add_marker(r, text_marker_off(STYLE_STRIKE));
            break;
        case MD_SPAN_CODE:
        case MD_SPAN_LATEXMATH:
        case MD_SPAN_LATEXMATH_DISPLAY:
            sb_add_str(&r->inline_text, r->theme->code_suffix);
            add_marker(r, text_marker_off(STYLE_CODE));
            break;
        case MD_SPAN_A:
        case MD_SPAN_WIKILINK:
            rend_end_target(r, false);
            break;
        case MD_SPAN_IMG:
            rend_end_target(r, true);
            break;
        case MD_SPAN_U:
            break;
        default:
            (void)fprintf(stderr, "mdrioli: unknown span type %d\n", (int)type);
            return to_md4c(r, RENDER_ERR_UNKNOWN_EVENT);
    }
    return 0;
}

/* Text inside a code or HTML block goes to code_text, the rest is inline. */
static void add_text(renderer_t *r, MD_TEXTTYPE type, const char *text,
                     size_t size)
{
    switch (type) {
        case MD_TEXT_NORMAL:
        case MD_TEXT_LATEXMATH:
            text_add_clean(&r->inline_text, text, size, CLEAN_INLINE);
            break;
        case MD_TEXT_CODE:
            text_add_clean(r->is_in_code ? &r->code_text : &r->inline_text,
                           text, size,
                           r->is_in_code ? CLEAN_CODE : CLEAN_INLINE);
            break;
        case MD_TEXT_HTML:
            if (r->is_in_html) {
                text_add_clean(&r->code_text, text, size, CLEAN_CODE);
            } else {
                /* Nothing: inline HTML tags are not shown */
            }
            break;
        case MD_TEXT_NULLCHAR:
            sb_add_str(&r->inline_text, "\xEF\xBF\xBD"); /* U+FFFD */
            break;
        case MD_TEXT_BR:
        case MD_TEXT_SOFTBR:
            /* glow keeps the line breaks of the source paragraph too */
            sb_add_char(&r->inline_text, '\n');
            break;
        case MD_TEXT_ENTITY:
            text_add_entity(&r->inline_text, text, size);
            break;
        default:
            (void)fprintf(stderr, "mdrioli: unknown text type %d\n", (int)type);
            (void)to_md4c(r, RENDER_ERR_UNKNOWN_EVENT);
            break;
    }
}

static int on_text(MD_TEXTTYPE type, const MD_CHAR *text, MD_SIZE size,
                   void *userdata)
{
    renderer_t *r = userdata;

    add_text(r, type, text, size);
    return (RENDER_OK != r->failure) ? 1 : 0;
}

render_result_t render_markdown(const char *input, size_t size,
                                const render_options_t *options)
{
    renderer_t renderer;
    MD_PARSER parser = {0U,
                        MD_DIALECT_GITHUB,
                        on_enter_block,
                        on_leave_block,
                        on_enter_span,
                        on_leave_span,
                        on_text,
                        NULL,
                        NULL};
    render_result_t result = RENDER_OK;
    int parse_status = 0;

    if (size > UINT_MAX) {
        return RENDER_ERR_PARSE;
    }
    rend_init(&renderer, options);
    rend_begin_document(&renderer);
    parse_status = md_parse(input, (MD_SIZE)size, &parser, &renderer);
    rend_end_document(&renderer);
    if (rend_has_failed_buffer(&renderer)) {
        result = RENDER_ERR_NOMEM;
    } else if (RENDER_OK != renderer.failure) {
        result = renderer.failure;
    } else if (0 != parse_status) {
        result = RENDER_ERR_PARSE;
    } else {
        result = RENDER_OK;
    }
    rend_cleanup(&renderer);
    return result;
}

const char *render_result_name(render_result_t result)
{
    switch (result) {
        case RENDER_OK:
            return "ok";
        case RENDER_ERR_PARSE:
            return "the Markdown parser failed";
        case RENDER_ERR_NOMEM:
            return "out of memory";
        case RENDER_ERR_NESTING:
            return "blocks are nested too deeply";
        case RENDER_ERR_UNKNOWN_EVENT:
            return "unknown Markdown element";
        default:
            return "unknown error";
    }
}
