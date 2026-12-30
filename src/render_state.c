/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/* render_state.c - output side of the renderer (see render_state.h). */
#include "render_state.h"

#include <stdlib.h>
#include <string.h>

#include "textutil.h"
#include "wrap.h"

#define MIN_CONTENT_WIDTH 10U
#define MARGIN_TEXT "  "
#define ITEM_MARKER_SIZE 64U
#define FOOTNOTE_LABEL_SIZE 32U
#define GRADIENT_SGR_SIZE 40U
#define SGR_RESET_TEXT "\x1b[0m"
#define NO_BREAK_SPACE "\xC2\xA0"
#define HTML_COMMENT_OPEN "<!--"
#define HTML_COMMENT_CLOSE "-->"

static void record_failure(renderer_t *r, render_result_t failure)
{
    if (RENDER_OK == r->failure) {
        r->failure = failure;
    } else {
        /* Nothing: the first error is the one reported */
    }
}

void rend_init(renderer_t *r, const render_options_t *options)
{
    size_t index = 0U;

    memset(r, 0, sizeof(*r));
    r->out = options->out;
    r->is_flattened = options->is_flattened;
    r->width = options->width;
    r->use_color = options->use_color;
    r->use_hyperlinks = options->use_hyperlinks && options->use_color;
    r->theme = options->theme;
    r->gradient = options->gradient;
    r->failure = RENDER_OK;
    links_init(&r->links);
    sb_init(&r->footnotes);
    sb_init(&r->inline_text);
    sb_init(&r->code_text);
    for (index = 0U; index < RENDER_MAX_TARGETS; index++) {
        sb_init(&r->targets[index].target);
    }
    table_init(&r->table);
}

void rend_cleanup(renderer_t *r)
{
    size_t index = 0U;

    while (r->segment_count > 0U) {
        rend_pop_segment(r);
    }
    links_free(&r->links);
    sb_free(&r->footnotes);
    sb_free(&r->inline_text);
    sb_free(&r->code_text);
    for (index = 0U; index < RENDER_MAX_TARGETS; index++) {
        sb_free(&r->targets[index].target);
    }
    table_free(&r->table);
}

bool rend_has_failed_buffer(const renderer_t *r)
{
    size_t index = 0U;
    bool failed = r->inline_text.is_failed || r->code_text.is_failed ||
                  r->footnotes.is_failed;

    for (index = 0U; index < RENDER_MAX_TARGETS; index++) {
        failed = failed || r->targets[index].target.is_failed;
    }
    return failed;
}

/* Columns left for content after every prefix segment (0 width = no wrap). */
static size_t content_width(const renderer_t *r)
{
    size_t prefix = 0U;
    size_t index = 0U;

    if (0U == r->width) {
        return SIZE_MAX / 2U;
    }
    for (index = 0U; index < r->segment_count; index++) {
        prefix += r->segments[index].width;
    }
    if ((r->width > prefix) && ((r->width - prefix) > MIN_CONTENT_WIDTH)) {
        return r->width - prefix;
    }
    return MIN_CONTENT_WIDTH;
}

static wrap_options_t wrap_options(const renderer_t *r, size_t width,
                                   const char *base, bool use_gradient)
{
    wrap_options_t options;

    options.width = width;
    options.base_sgr = base;
    options.use_color = r->use_color;
    options.theme = r->theme;
    options.links = r->use_hyperlinks ? &r->links : NULL;
    options.gradient = use_gradient ? r->gradient : NULL;
    return options;
}

/*
 * Adds one prefix segment. marker is plain text; repeats says whether later
 * lines show the marker again (quote bar) or blank space (list bullet).
 */
static render_result_t push_segment(renderer_t *r, const char *marker,
                                    bool repeats, bool is_quote)
{
    segment_t *segment = NULL;
    strbuf_t first;
    strbuf_t rest;
    size_t marker_width = text_visible_width(marker, strlen(marker));

    if (r->segment_count >= RENDER_MAX_SEGMENTS) {
        return RENDER_ERR_NESTING;
    }
    sb_init(&first);
    sb_init(&rest);
    if (r->use_color && ('\0' != r->theme->document[0])) {
        sb_add_str(&first, r->theme->document);
        sb_add_str(&first, marker);
        sb_add_str(&first, SGR_RESET_TEXT);
    } else {
        sb_add_str(&first, marker);
    }
    if (repeats) {
        sb_add_str(&rest, sb_text(&first));
    } else {
        sb_add_repeat(&rest, " ", marker_width);
    }
    segment = &r->segments[r->segment_count];
    segment->first_text = sb_detach(&first);
    segment->cont_text = sb_detach(&rest);
    if ((NULL == segment->first_text) || (NULL == segment->cont_text)) {
        free(segment->first_text);
        free(segment->cont_text);
        return RENDER_ERR_NOMEM;
    }
    segment->width = marker_width;
    segment->is_used = false;
    segment->is_quote = is_quote;
    r->segment_count++;
    return RENDER_OK;
}

void rend_pop_segment(renderer_t *r)
{
    if (0U == r->segment_count) {
        return;
    }
    r->segment_count--;
    free(r->segments[r->segment_count].first_text);
    free(r->segments[r->segment_count].cont_text);
}

static void emit_prefix(renderer_t *r)
{
    size_t index = 0U;
    segment_t *segment = NULL;

    for (index = 0U; index < r->segment_count; index++) {
        segment = &r->segments[index];
        (void)fputs(segment->is_used ? segment->cont_text : segment->first_text,
                    r->out);
        segment->is_used = true;
    }
}

static void emit_line(renderer_t *r, const char *line, size_t length)
{
    emit_prefix(r);
    (void)fwrite(line, 1U, length, r->out);
    (void)fputc('\n', r->out);
    r->has_printed = true;
}

static void emit_lines(renderer_t *r, const strbuf_t *lines)
{
    const char *line = sb_text(lines);
    const char *end = NULL;

    while ('\0' != *line) {
        end = strchr(line, '\n');
        if (NULL == end) {
            end = line + strlen(line);
        } else {
            /* Nothing */
        }
        emit_line(r, line, (size_t)(end - line));
        line = ('\n' == *end) ? end + 1 : end;
    }
}

/* A blank line keeps quote bars so a quote stays one visual block. */
static void emit_blank(renderer_t *r)
{
    size_t index = 0U;
    bool is_in_quote = false;

    for (index = 0U; index < r->segment_count; index++) {
        is_in_quote = is_in_quote || r->segments[index].is_quote;
    }
    if (is_in_quote) {
        for (index = 0U; index < r->segment_count; index++) {
            (void)fputs(r->segments[index].cont_text, r->out);
        }
    } else {
        /* Nothing: a plain empty line */
    }
    (void)fputc('\n', r->out);
}

static void emit_wrapped(renderer_t *r, const char *text, const char *base,
                         bool use_gradient)
{
    strbuf_t lines;
    wrap_options_t options =
        wrap_options(r, content_width(r), base, use_gradient);

    sb_init(&lines);
    wrap_text(&lines, text, &options);
    if (lines.is_failed) {
        record_failure(r, RENDER_ERR_NOMEM);
    } else {
        emit_lines(r, &lines);
    }
    sb_free(&lines);
}

void rend_begin_document(renderer_t *r)
{
    render_result_t result = push_segment(r, MARGIN_TEXT, true, false);

    if (RENDER_OK != result) {
        record_failure(r, result);
    } else {
        (void)fputc('\n', r->out);
    }
}

void rend_end_document(renderer_t *r)
{
    rend_flush_inline(r);
    (void)fputc('\n', r->out);
}

void rend_begin_block(renderer_t *r)
{
    if (r->is_blank_pending && r->has_printed) {
        emit_blank(r);
    } else {
        /* Nothing */
    }
    r->is_blank_pending = false;
}

void rend_end_block(renderer_t *r)
{
    r->is_blank_pending = true;
}

void rend_flush_inline(renderer_t *r)
{
    if (r->is_in_table || (0U == r->inline_text.length)) {
        return;
    }
    emit_wrapped(r, sb_text(&r->inline_text), r->theme->document, false);
    sb_clear(&r->inline_text);
}

render_result_t rend_push_quote(renderer_t *r)
{
    return push_segment(r, r->theme->quote_token, true, true);
}

render_result_t rend_push_list(renderer_t *r, bool is_ordered, bool is_tight,
                               unsigned int start)
{
    list_state_t *list = NULL;
    strbuf_t indent;
    render_result_t result = RENDER_OK;

    if (r->list_count >= RENDER_MAX_LISTS) {
        return RENDER_ERR_NESTING;
    }
    list = &r->lists[r->list_count];
    list->is_ordered = is_ordered;
    list->is_tight = is_tight;
    list->has_indent = false;
    list->counter = start;
    if ((r->list_count > 0U) && (r->segment_count > 0U) &&
        (r->theme->list_indent > r->segments[r->segment_count - 1U].width)) {
        /* glow puts a nested bullet level_indent columns right of its
         * parent bullet; the parent marker already covers some of that. */
        sb_init(&indent);
        sb_add_repeat(&indent, " ",
                      r->theme->list_indent -
                          r->segments[r->segment_count - 1U].width);
        result = push_segment(r, sb_text(&indent), false, false);
        sb_free(&indent);
        list->has_indent = (RENDER_OK == result);
    } else {
        /* Nothing */
    }
    r->list_count++;
    return result;
}

void rend_pop_list(renderer_t *r)
{
    if (r->list_count > 0U) {
        r->list_count--;
        if (r->lists[r->list_count].has_indent) {
            rend_pop_segment(r);
        } else {
            /* Nothing */
        }
    } else {
        /* Nothing */
    }
}

static void format_marker(const renderer_t *r, char *marker, size_t size,
                          const list_state_t *list, bool is_task,
                          char task_mark)
{
    if (is_task) {
        (void)snprintf(marker, size, "%s",
                       (' ' == task_mark) ? r->theme->task_unticked
                                          : r->theme->task_ticked);
    } else if (list->is_ordered) {
        (void)snprintf(marker, size, "%u%s", list->counter,
                       r->theme->ordered_suffix);
    } else {
        (void)snprintf(marker, size, "%s", r->theme->bullet);
    }
}

render_result_t rend_push_item(renderer_t *r, bool is_task, char task_mark)
{
    char marker[ITEM_MARKER_SIZE] = {0};
    list_state_t *list = NULL;

    if (0U == r->list_count) {
        return RENDER_ERR_NESTING;
    }
    list = &r->lists[r->list_count - 1U];
    if (list->is_tight) {
        r->is_blank_pending = false;
    } else {
        /* Nothing: a loose list keeps its blank lines */
    }
    format_marker(r, marker, sizeof(marker), list, is_task, task_mark);
    list->counter++;
    return push_segment(r, marker, false, false);
}

void rend_pop_item(renderer_t *r)
{
    rend_pop_segment(r);
    if ((r->list_count > 0U) && r->lists[r->list_count - 1U].is_tight) {
        r->is_blank_pending = false;
    } else {
        /* Nothing */
    }
}

void rend_emit_heading(renderer_t *r)
{
    strbuf_t text;
    unsigned int level = r->heading_level;

    if ((level < 1U) || (level >= THEME_HEADING_COUNT)) {
        level = 1U;
    } else {
        /* Nothing */
    }
    sb_init(&text);
    sb_add_str(&text, r->theme->heading_prefix[level]);
    sb_add_str(&text, sb_text(&r->inline_text));
    sb_add_str(&text, r->theme->heading_suffix[level]);
    emit_wrapped(r, sb_text(&text), r->theme->heading[level], true);
    sb_free(&text);
    sb_clear(&r->inline_text);
}

/*
 * Leading spaces become no-break spaces so the wrapper keeps them. glow also
 * wraps code that is longer than the text area; later lines lose the indent.
 */
static void add_code_text(strbuf_t *text, const char *line, size_t length,
                          size_t indent)
{
    size_t position = 0U;

    sb_add_repeat(text, NO_BREAK_SPACE, indent);
    while ((position < length) && (' ' == line[position])) {
        sb_add_str(text, NO_BREAK_SPACE);
        position++;
    }
    sb_add(text, &line[position], length - position);
}

/* One line of a code or HTML block; only an over-long line is wrapped. */
static void emit_verbatim_line(renderer_t *r, const char *line, size_t length)
{
    strbuf_t text;
    strbuf_t lines;
    wrap_options_t options =
        wrap_options(r, content_width(r), r->theme->code_block, false);

    sb_init(&text);
    sb_init(&lines);
    add_code_text(&text, line, length, r->theme->code_margin);
    if (text_visible_width(sb_text(&text), text.length) <= options.width) {
        sb_clear(&text);
        sb_add_repeat(&text, " ", r->theme->code_margin);
        sb_add(&text, line, length);
        sb_add_str(&lines, r->use_color ? r->theme->code_block : "");
        sb_add_str(&lines, sb_text(&text));
        sb_add_str(&lines, r->use_color ? SGR_RESET_TEXT : "");
        emit_line(r, sb_text(&lines), lines.length);
    } else {
        wrap_text(&lines, sb_text(&text), &options);
        emit_lines(r, &lines);
    }
    sb_free(&text);
    sb_free(&lines);
}

void rend_emit_verbatim(renderer_t *r)
{
    const char *line = sb_text(&r->code_text);
    size_t remaining = r->code_text.length;
    const char *end = NULL;
    size_t length = 0U;

    while ((remaining > 0U) && ('\n' == line[remaining - 1U])) {
        remaining--; /* the final newline ends the last line, not a new one */
    }
    while (true) {
        end = memchr(line, '\n', remaining);
        length = (NULL != end) ? (size_t)(end - line) : remaining;
        emit_verbatim_line(r, line, length);
        if (NULL == end) {
            break;
        } else {
            remaining -= length + 1U;
            line = end + 1;
        }
    }
    sb_clear(&r->code_text);
}

/* The rule text comes from the theme; with a gradient it is coloured. */
/* Copies the text of html, leaving out <!-- comments --> and <tags>. */
static void strip_html(strbuf_t *out, const char *html, size_t length)
{
    size_t position = 0U;
    const char *close = NULL;

    while (position < length) {
        if (0 == strncmp(&html[position], HTML_COMMENT_OPEN,
                         strlen(HTML_COMMENT_OPEN))) {
            close = strstr(&html[position], HTML_COMMENT_CLOSE);
            position = (NULL != close)
                           ? (size_t)(close - html) + strlen(HTML_COMMENT_CLOSE)
                           : length;
        } else if ('<' == html[position]) {
            close = memchr(&html[position], '>', length - position);
            position = (NULL != close) ? (size_t)(close - html) + 1U : length;
        } else {
            sb_add_char(out, html[position]);
            position++;
        }
    }
}

void rend_emit_html(renderer_t *r)
{
    strbuf_t text;

    sb_init(&text);
    strip_html(&text, sb_text(&r->code_text), r->code_text.length);
    if (strspn(sb_text(&text), " \n") < text.length) {
        emit_wrapped(r, sb_text(&text), r->theme->document, false);
    } else {
        /* Nothing: only comments and tags */
    }
    sb_free(&text);
    sb_clear(&r->code_text);
}

void rend_emit_rule(renderer_t *r)
{
    strbuf_t text;
    char sgr[GRADIENT_SGR_SIZE];
    const char *rule = r->theme->rule_text;
    size_t column = 0U;
    size_t position = 0U;
    size_t byte_count = 0U;
    size_t rule_length = strlen(rule);

    sb_init(&text);
    if (r->use_color && (NULL != r->gradient)) {
        /* Step by UTF-8 character, not byte: the theme text can be wide. */
        while (position < rule_length) {
            fx_gradient_sgr(r->gradient, column, sgr, sizeof(sgr));
            sb_add_str(&text, sgr);
            byte_count = 0U;
            column += text_codepoint_width(
                (const unsigned char *)&rule[position], &byte_count);
            sb_add(&text, &rule[position], byte_count);
            position += byte_count;
        }
        sb_add_str(&text, SGR_RESET_TEXT);
    } else if (r->use_color) {
        sb_add_str(&text, r->theme->rule);
        sb_add_str(&text, rule);
        sb_add_str(&text, SGR_RESET_TEXT);
    } else {
        sb_add_str(&text, rule);
    }
    emit_line(r, sb_text(&text), text.length);
    sb_free(&text);
}

/* Registers the target and writes the opening markers. */
render_result_t rend_begin_target(renderer_t *r, const char *url, size_t size,
                                  bool is_image, bool is_autolink)
{
    target_state_t *target = NULL;

    if (r->target_count >= RENDER_MAX_TARGETS) {
        /* Too deep: keep only the text, and let the caller report it. */
        r->flat_count++;
        if (NULL != r->is_flattened) {
            *r->is_flattened = true;
        } else {
            /* Nothing */
        }
        return RENDER_OK;
    } else {
        /* Nothing */
    }
    target = &r->targets[r->target_count];
    r->target_count++;
    sb_clear(&target->target);
    text_add_clean(&target->target, url, size, CLEAN_INLINE);
    if (!links_add(&r->links, sb_text(&target->target), &target->id)) {
        r->target_count--;
        return RENDER_ERR_NOMEM;
    } else {
        /* Nothing */
    }
    if (is_image) {
        sb_add_char(&r->inline_text, text_marker_on(STYLE_IMAGE_TEXT));
        sb_add_str(&r->inline_text, r->theme->image_prefix);
    } else {
        sb_add_char(&r->inline_text, text_marker_on(STYLE_LINK));
        text_add_link_id(&r->inline_text, target->id);
    }
    target->text_start = r->inline_text.length;
    target->is_autolink = is_autolink;
    target->is_image = is_image;
    return RENDER_OK;
}

/* A numbered reference keeps table cells narrow; the address follows. */
static void add_footnote(renderer_t *r, const target_state_t *target,
                         style_t url_style)
{
    char label[FOOTNOTE_LABEL_SIZE] = {0};

    r->footnote_count++;
    (void)snprintf(label, sizeof(label), "[%zu]", r->footnote_count);
    sb_add_char(&r->inline_text, text_marker_on(url_style));
    text_add_link_id(&r->inline_text, target->id);
    sb_add_str(&r->inline_text, label);
    sb_add_char(&r->inline_text, text_marker_off(url_style));
    sb_add_str(&r->footnotes, label);
    sb_add_char(&r->footnotes, ' ');
    sb_add_char(&r->footnotes, text_marker_on(url_style));
    text_add_link_id(&r->footnotes, target->id);
    sb_add_str(&r->footnotes, sb_text(&target->target));
    sb_add_char(&r->footnotes, text_marker_off(url_style));
    sb_add_char(&r->footnotes, '\n');
}

/* Shows the address unless the visible text already is the address. */
static void add_target_suffix(renderer_t *r, const target_state_t *target,
                              style_t url_style)
{
    size_t text_length = r->inline_text.length - target->text_start;
    bool is_same = (text_length == target->target.length) &&
                   (0 == memcmp(&r->inline_text.text[target->text_start],
                                sb_text(&target->target), text_length));

    if (target->is_autolink || is_same || (0U == target->target.length)) {
        return;
    } else {
        /* Nothing */
    }
    if (r->is_in_table) {
        add_footnote(r, target, url_style);
        return;
    } else {
        /* Nothing */
    }
    sb_add_char(&r->inline_text, ' ');
    sb_add_char(&r->inline_text, text_marker_on(url_style));
    text_add_link_id(&r->inline_text, target->id);
    sb_add_str(&r->inline_text, sb_text(&target->target));
    sb_add_char(&r->inline_text, text_marker_off(url_style));
}

/* The inner target ended its hyperlink: resume the enclosing link's. */
static void resume_link(renderer_t *r)
{
    size_t index = r->target_count;

    while (index > 0U) {
        index--;
        if (false == r->targets[index].is_image) {
            text_add_link_id(&r->inline_text, r->targets[index].id);
            return;
        } else {
            /* Nothing */
        }
    }
}

void rend_end_target(renderer_t *r, bool is_image)
{
    target_state_t *target = NULL;

    if (r->flat_count > 0U) {
        r->flat_count--;
        return;
    } else {
        /* Nothing */
    }
    if (0U == r->target_count) {
        return;
    } else {
        /* Nothing */
    }
    target = &r->targets[r->target_count - 1U];
    if (is_image) {
        sb_add_str(&r->inline_text, r->theme->image_suffix);
        sb_add_char(&r->inline_text, text_marker_off(STYLE_IMAGE_TEXT));
        add_target_suffix(r, target, STYLE_IMAGE_URL);
    } else {
        add_target_suffix(r, target, STYLE_URL);
        /* The link text style ends after the address bookkeeping. */
        sb_add_char(&r->inline_text, text_marker_off(STYLE_LINK));
    }
    r->target_count--;
    resume_link(r);
}

render_result_t rend_begin_table(renderer_t *r, size_t column_count)
{
    table_reset(&r->table, column_count);
    r->is_in_table = true;
    return RENDER_OK;
}

render_result_t rend_end_cell(renderer_t *r)
{
    table_result_t result = table_add_cell(&r->table, sb_text(&r->inline_text),
                                           r->cell_align, r->is_in_table_head);

    sb_clear(&r->inline_text);
    return (TABLE_OK == result) ? RENDER_OK : RENDER_ERR_NOMEM;
}

void rend_emit_table(renderer_t *r)
{
    strbuf_t lines;
    table_result_t result = TABLE_OK;
    wrap_options_t options = wrap_options(r, 0U, r->theme->document, false);

    sb_init(&lines);
    result = table_render(&r->table, content_width(r), &options, &lines);
    if ((TABLE_OK != result) || lines.is_failed) {
        record_failure(r, RENDER_ERR_NOMEM);
    } else {
        emit_lines(r, &lines);
    }
    sb_free(&lines);
    table_reset(&r->table, 0U);
    r->is_in_table = false;
    if (r->footnotes.length > 0U) {
        emit_wrapped(r, sb_text(&r->footnotes), r->theme->document, false);
        sb_clear(&r->footnotes);
    } else {
        /* Nothing */
    }
}
