#pragma once

#include <stdio.h>
#include <stdbool.h>
#include <stdlib.h>

#define CHECK(condition)                                                    \
    do {                                                                    \
        if (!(condition)) {                                                 \
            fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #condition); \
            exit(1);                                                        \
        }                                                                   \
    } while (0)
