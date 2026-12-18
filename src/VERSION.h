/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
 */
/*
 * VERSION.h - the program version.
 *
 * Do not edit the three numbers by hand: tools/bump-version.sh (or
 * "make bump-patch", "make bump-minor", "make bump-major") rewrites them.
 * The script reads and writes exactly the three MDRIOLI_VERSION_* lines below,
 * so keep their shape.
 */
#ifndef VERSION_H
#define VERSION_H

#define MDRIOLI_VERSION_MAJOR 5
#define MDRIOLI_VERSION_MINOR 7
#define MDRIOLI_VERSION_PATCH 2

#define MDRIOLI_STRINGIFY_(number) #number
#define MDRIOLI_STRINGIFY(number) MDRIOLI_STRINGIFY_(number)

/* "5.6.0" */
#define MDRIOLI_VERSION                                                        \
    MDRIOLI_STRINGIFY(MDRIOLI_VERSION_MAJOR)                                   \
    "." MDRIOLI_STRINGIFY(MDRIOLI_VERSION_MINOR) "." MDRIOLI_STRINGIFY(        \
        MDRIOLI_VERSION_PATCH)

/* 50600 for 5.6.0, for comparisons such as "version >= 50200". */
#define MDRIOLI_VERSION_NUMBER                                                 \
    ((MDRIOLI_VERSION_MAJOR * 10000) + (MDRIOLI_VERSION_MINOR * 100) +         \
     MDRIOLI_VERSION_PATCH)

#endif
