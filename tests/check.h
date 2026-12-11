// SPDX-License-Identifier: GPL-2.0-or-later
// Minimal assertion helper so unit tests need no framework.
#pragma once

#include <cstdio>

inline int &kfFailures()
{
    static int n = 0;
    return n;
}

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond);                              \
            ++kfFailures();                                                                                            \
        }                                                                                                              \
    } while (0)

inline int kfResult()
{
    return kfFailures() == 0 ? 0 : 1;
}
