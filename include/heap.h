#ifndef PICO_OS_HEAP_H
#define PICO_OS_HEAP_H

#include <stddef.h>

#define KERNEL_HEAP_SIZE  (64u * 1024u)
#define HEAP_ALIGNMENT    16u

typedef struct {
    size_t total;
    size_t used;
    size_t free;
    size_t overhead;

    size_t blocks;
    size_t used_blocks;
    size_t free_blocks;

    size_t largest_free;
} heap_stats_t;

void heap_init(void);

void *kmalloc(size_t size);
void kfree(void *ptr);

void heap_get_stats(heap_stats_t *stats);

size_t heap_get_total(void);
size_t heap_get_used(void);
size_t heap_get_free(void);

#endif
