#ifndef CHECK_H
#define CHECK_H

#include <stdio.h>

#define CHECK(Condition, Message)                       \
    do {                                                \
        if (!(Condition)) {                             \
            fprintf(stderr, "FAIL: %s\n", Message);     \
            return 1;                                   \
        }                                               \
    } while (0)

#endif
