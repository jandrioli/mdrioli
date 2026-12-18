/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/* links.c - link target table (see links.h). */
#include "links.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define LINKS_INITIAL_CAPACITY 16U
#define LINKS_GROWTH_FACTOR 2U

void links_init(link_table_t *links)
{
    links->urls = NULL;
    links->count = 0U;
    links->capacity = 0U;
}

void links_free(link_table_t *links)
{
    size_t index = 0U;

    for (index = 0U; index < links->count; index++) {
        free(links->urls[index]);
    }
    free((void *)links->urls);
    links_init(links);
}

static bool links_reserve(link_table_t *links)
{
    size_t new_capacity = 0U;
    char **grown = NULL;
    size_t bytes = 0U;

    if (links->count < links->capacity) {
        return true;
    }
    if (links->capacity > (SIZE_MAX / sizeof(char *)) / LINKS_GROWTH_FACTOR) {
        return false;
    } else {
        /* Nothing */
    }
    new_capacity = (links->capacity > 0U)
                       ? links->capacity * LINKS_GROWTH_FACTOR
                       : LINKS_INITIAL_CAPACITY;
    bytes = new_capacity * sizeof(char *); /* no overflow: checked above */
    grown = (char **)realloc((void *)links->urls, bytes);
    if (NULL == grown) {
        return false;
    }
    links->urls = grown;
    links->capacity = new_capacity;
    return true;
}

bool links_add(link_table_t *links, const char *url, size_t *id)
{
    char *copy = NULL;

    if (!links_reserve(links)) {
        return false;
    }
    copy = strdup(url);
    if (NULL == copy) {
        return false;
    }
    links->urls[links->count] = copy;
    *id = links->count;
    links->count++;
    return true;
}

const char *links_get(const link_table_t *links, size_t id)
{
    return (id < links->count) ? links->urls[id] : NULL;
}
