#ifndef PICO_OS_CONTEXT_H
#define PICO_OS_CONTEXT_H

#include <stdint.h>
#include <stddef.h>

typedef struct {
    uint32_t ra;
    uint32_t sp;

    uint32_t s[12];
} context_t;

int context_selftest(unsigned int rounds);

_Static_assert(offsetof(context_t, ra) == 0,
               "Invalid RA offset");

_Static_assert(offsetof(context_t, sp) == 4,
               "Invalid SP offset");

_Static_assert(offsetof(context_t, s) == 8,
               "Invalid saved register offset");

_Static_assert(sizeof(context_t) == 56,
               "Invalid context size");

void context_switch(
    context_t *old_context,
    const context_t *new_context
);

#endif
