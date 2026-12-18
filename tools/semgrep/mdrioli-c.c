/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/* Test file for mdrioli-c.yaml. ruleid = must match, ok = must not match. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void tests(char *dst, const char *src, const char *user, size_t n, char *p)
{
    // ruleid: mdrioli-unbounded-string-function
    strcpy(dst, src);
    // ruleid: mdrioli-unbounded-string-function
    sprintf(dst, "%s", src);
    // ok: mdrioli-unbounded-string-function
    snprintf(dst, n, "%s", src);

    // ruleid: mdrioli-strncpy-family
    strncpy(dst, src, n);
    // ok: mdrioli-strncpy-family
    memcpy(dst, src, n);

    // ruleid: mdrioli-format-string-not-literal
    printf(user);
    // ruleid: mdrioli-format-string-not-literal
    fprintf(stderr, user, 1);
    // ok: mdrioli-format-string-not-literal
    printf("%s\n", user);
    // ok: mdrioli-format-string-not-literal
    snprintf(dst, n, "%s", user);

    // ruleid: mdrioli-command-execution
    system(user);
    // ruleid: mdrioli-command-execution
    popen(user, "r");
    // ok: mdrioli-command-execution
    fopen(user, "r");

    // ruleid: mdrioli-number-parsing-no-check
    n = (size_t)atoi(user);
    // ok: mdrioli-number-parsing-no-check
    n = strtoul(user, NULL, 10);

    // ruleid: mdrioli-allocation-size-multiplication
    p = malloc(n * sizeof(int));
    // ok: mdrioli-allocation-size-multiplication
    p = calloc(n, sizeof(int));

    // ruleid: mdrioli-realloc-overwrites-pointer
    p = realloc(p, n);

    // ruleid: mdrioli-insecure-temp-file
    tmpnam(dst);

    // ruleid: mdrioli-environment-input
    user = getenv("HOME");

    // ruleid: mdrioli-unbounded-scanf
    sscanf(src, "%s", dst);
    // ok: mdrioli-unbounded-scanf
    sscanf(src, "%31s", dst);
}
