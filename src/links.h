/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/* links.h - the link targets found in a document, addressed by id. */
#ifndef LINKS_H
#define LINKS_H

#include <stdbool.h>
#include <stddef.h>

typedef struct {
    char **urls;
    size_t count;
    size_t capacity;
} link_table_t;

void links_init(link_table_t *links);
void links_free(link_table_t *links);
/* Stores a copy of url; returns false if out of memory. */
bool links_add(link_table_t *links, const char *url, size_t *id);
/* Returns NULL for an unknown id. */
const char *links_get(const link_table_t *links, size_t id);

#endif
