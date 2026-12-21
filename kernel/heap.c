
#include "heap.h"
#include "panic.h"

#include <stdint.h>
#include <stdbool.h>

#include "hardware/sync.h"

#define HEAP_MAGIC  0x48454150u

typedef struct heap_block {
    uint32_t magic;
    size_t size;
    struct heap_block *next;
    uint32_t used;
} heap_block_t;

_Static_assert(sizeof(heap_block_t) == 16,
               "Unexpected heap header size");

_Static_assert(
    (HEAP_ALIGNMENT & (HEAP_ALIGNMENT - 1)) == 0,
    "Heap alignment must be a power of two"
);

_Static_assert(
    KERNEL_HEAP_SIZE % HEAP_ALIGNMENT == 0,
    "Heap size must be aligned"
);

_Alignas(HEAP_ALIGNMENT)
static uint8_t heap_area[KERNEL_HEAP_SIZE];

static heap_block_t *heap_head = NULL;

static size_t align_size(size_t size)
{
    return (size + HEAP_ALIGNMENT - 1)
           & ~(size_t)(HEAP_ALIGNMENT - 1);
}

static void validate_block(const heap_block_t *block)
{
    uintptr_t start = (uintptr_t)heap_area;
    uintptr_t end = start + KERNEL_HEAP_SIZE;
    uintptr_t addr = (uintptr_t)block;

    if (addr < start ||
        addr > end - sizeof(heap_block_t) ||
        (addr & (HEAP_ALIGNMENT - 1)) != 0) {
        kernel_panic("Invalid heap block address");
    }

    if (block->magic != HEAP_MAGIC)
        kernel_panic("Heap metadata corrupted");

    if (block->used > 1)
        kernel_panic("Invalid heap block state");

    if (block->size == 0 ||
        block->size % HEAP_ALIGNMENT != 0 ||
        block->size > end - addr - sizeof(heap_block_t)) {
        kernel_panic("Invalid heap block size");
    }

    uintptr_t next_addr =
        addr + sizeof(heap_block_t) + block->size;

    if (block->next != NULL) {
        if ((uintptr_t)block->next != next_addr ||
            next_addr > end - sizeof(heap_block_t)) {
            kernel_panic("Invalid heap block link");
        }
    } else if (next_addr != end) {
        kernel_panic("Invalid heap boundary");
    }
}

void heap_init(void)
{
    uint32_t irq_state = save_and_disable_interrupts();

    if (heap_head != NULL)
        kernel_panic("Heap already initialized");

    heap_head = (heap_block_t *)heap_area;

    heap_head->magic = HEAP_MAGIC;
    heap_head->size =
        KERNEL_HEAP_SIZE - sizeof(heap_block_t);
    heap_head->next = NULL;
    heap_head->used = 0;

    restore_interrupts(irq_state);
}

static void split_block(heap_block_t *block, size_t size)
{
    size_t remaining = block->size - size;

    /*
     * Split only if the remainder can hold
     * a header and at least one aligned payload.
     */
    if (remaining <
        sizeof(heap_block_t) + HEAP_ALIGNMENT) {
        return;
    }

    heap_block_t *new_block =
        (heap_block_t *)(
            (uint8_t *)block +
            sizeof(heap_block_t) +
            size
        );

    new_block->magic = HEAP_MAGIC;
    new_block->size =
        remaining - sizeof(heap_block_t);
    new_block->next = block->next;
    new_block->used = 0;

    block->size = size;
    block->next = new_block;
}

void *kmalloc(size_t size)
{
    if (size == 0)
        return NULL;

    if (size > KERNEL_HEAP_SIZE - sizeof(heap_block_t))
        return NULL;

    size = align_size(size);

    uint32_t irq_state = save_and_disable_interrupts();

    if (heap_head == NULL)
        kernel_panic("Heap not initialized");

    heap_block_t *block = heap_head;

    while (block != NULL) {
        validate_block(block);

        if (!block->used && block->size >= size) {
            split_block(block, size);

            block->used = 1;

            void *result =
                (uint8_t *)block + sizeof(heap_block_t);

            restore_interrupts(irq_state);

            return result;
        }

        block = block->next;
    }

    restore_interrupts(irq_state);

    return NULL;
}

static void coalesce_blocks(void)
{
    heap_block_t *block = heap_head;

    while (block != NULL) {
        validate_block(block);

        heap_block_t *next = block->next;

        if (next != NULL) {
            validate_block(next);

            if (!block->used && !next->used) {
                block->size +=
                    sizeof(heap_block_t) + next->size;

                block->next = next->next;

                /*
                 * Invalidate the obsolete header.
                 */
                next->magic = 0;

                /*
                 * Check the same block again.
                 * There may be another free neighbor.
                 */
                continue;
            }
        }

        block = block->next;
    }
}

void kfree(void *ptr)
{
    if (ptr == NULL)
        return;

    uint32_t irq_state = save_and_disable_interrupts();

    if (heap_head == NULL)
        kernel_panic("Heap not initialized");

    heap_block_t *block = heap_head;

    /*
     * Search the actual block list instead of
     * trusting metadata derived from ptr.
     */
    while (block != NULL) {
        validate_block(block);

        void *payload =
            (uint8_t *)block + sizeof(heap_block_t);

        if (payload == ptr) {
            if (!block->used)
                kernel_panic("Heap double free");

            block->used = 0;

            coalesce_blocks();

            restore_interrupts(irq_state);

            return;
        }

        block = block->next;
    }

    kernel_panic("Invalid heap free");
}

void heap_get_stats(heap_stats_t *stats)
{
    if (stats == NULL)
        return;

    uint32_t irq_state = save_and_disable_interrupts();

    if (heap_head == NULL)
        kernel_panic("Heap not initialized");

    *stats = (heap_stats_t){0};

    stats->total = KERNEL_HEAP_SIZE;

    heap_block_t *block = heap_head;

    while (block != NULL) {
        validate_block(block);

        stats->blocks++;
        stats->overhead += sizeof(heap_block_t);

        if (block->used) {
            stats->used += block->size;
            stats->used_blocks++;
        } else {
            stats->free += block->size;
            stats->free_blocks++;

            if (block->size > stats->largest_free)
                stats->largest_free = block->size;
        }

        block = block->next;
    }

    restore_interrupts(irq_state);
}

size_t heap_get_total(void)
{
    return KERNEL_HEAP_SIZE;
}

size_t heap_get_used(void)
{
    heap_stats_t stats;

    heap_get_stats(&stats);

    return stats.used;
}

size_t heap_get_free(void)
{
    heap_stats_t stats;

    heap_get_stats(&stats);

    return stats.free;
}

