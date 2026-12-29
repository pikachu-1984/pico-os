
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "panic.h"
#include "trap.h"
#include "heap.h"

#include "pico/stdlib.h"
#include "hardware/watchdog.h"

#include "uart.h"
#include "shell.h"
#include "led.h"
#include "timer.h"
#include "task.h"
#include "context.h"
#include "softirq.h"

#define SHELL_BUFFER_SIZE 128

static char command[SHELL_BUFFER_SIZE];
static unsigned int length = 0;
static bool previous_cr = false;

//Helper functions

static void print_runtime(
    const char *name,
    uint64_t us)
{
    console_puts(name);

    console_putdec64(us / 1000);

    console_puts(" ms\n");
}

static void print_percentage(
    const char *name,
    uint64_t part,
    uint64_t total)
{
    uint32_t permille = 0;

    if (total != 0) {
        permille =
            (uint32_t)((part * 1000ULL) / total);
    }

    console_puts(name);

    console_putdec(permille / 10);

    console_putc('.');

    console_putdec(permille % 10);

    console_puts("%\n");
}

static void cmd_uartstat(void)
{
    uart_rx_stats_t stats;

    console_get_rx_stats(&stats);

    console_puts("\nUART RX statistics:\n");

    console_puts("  Bytes received : ");
    console_putdec(stats.received);
    console_puts("\n");

    console_puts("  Bytes dropped  : ");
    console_putdec(stats.dropped);
    console_puts("\n");

    console_puts("  Interrupts     : ");
    console_putdec(stats.interrupts);
    console_puts("\n");

    console_puts("  Buffer         : ");
    console_putdec(stats.buffered);

    console_puts(" / ");
    console_putdec(stats.capacity);
    console_puts(" bytes\n");
}

//End of helper functions

static volatile bool preempt_stop;

static volatile uint32_t preempt_counter[2];
static volatile bool preempt_done[2];

static void preempt_worker(void *arg)
{
    unsigned id = (unsigned)(uintptr_t)arg;

    task_preempt_enable();

    while (!preempt_stop) {
        preempt_counter[id]++;
    }

    task_preempt_disable();

    preempt_done[id] = true;
}

static void run_preempt_test(void)
{
    preempt_stop = false;

    preempt_counter[0] = 0;
    preempt_counter[1] = 0;

    preempt_done[0] = false;
    preempt_done[1] = false;

    console_puts("Starting CPU-bound tasks...\n");

    int a = task_create(
        "busy-a", preempt_worker,
        (void *)(uintptr_t)0, 4096
    );

    int b = task_create(
        "busy-b", preempt_worker,
        (void *)(uintptr_t)1, 4096
    );

    if (a <= 0 || b <= 0) {
        preempt_stop = true;

        while ((a > 0 && !preempt_done[0]) ||
               (b > 0 && !preempt_done[1])) {
            task_sleep(10);
        }

        console_puts("[FAIL] Task creation\n");
        return;
    }

    task_sleep(200);

    uint32_t a1 = preempt_counter[0];
    uint32_t b1 = preempt_counter[1];

    task_sleep(200);

    uint32_t a2 = preempt_counter[0];
    uint32_t b2 = preempt_counter[1];

    preempt_stop = true;

    while (!preempt_done[0] || !preempt_done[1]) {
        task_sleep(10);
    }

    if (a1 > 0 && a2 > a1) {
        console_puts("[PASS] Worker A progressing\n");
    } else {
        console_puts("[FAIL] Worker A\n");
    }

    if (b1 > 0 && b2 > b1) {
        console_puts("[PASS] Worker B progressing\n");
    } else {
        console_puts("[FAIL] Worker B\n");
    }

    console_puts("[PASS] Shell regained CPU control\n");

    if (a1 > 0 && a2 > a1 &&
        b1 > 0 && b2 > b1) {
        console_puts("Preemption test passed.\n");
    } else {
        console_puts("Preemption test failed.\n");
    }
}

static uint32_t read_mhartid(void)
{
    uint32_t value;

    __asm__ volatile (
        "csrr %0, mhartid" : "=r"(value)
    );

    return value;
}

static uint32_t read_misa(void)
{
    uint32_t value;

    __asm__ volatile (
        "csrr %0, misa" : "=r"(value)
    );

    return value;
}

static uint32_t read_mstatus(void)
{
    uint32_t value;

    __asm__ volatile (
        "csrr %0, mstatus" : "=r"(value)
    );

    return value;
}

static void show_help(void)
{
    static const struct {
        const char *name;
        const char *description;
    } commands[] = {
        {"help",       "Show available commands"},
        {"cpu",        "Show CPU information"},
        {"ps",         "Show kernel tasks"},
        {"sched",      "Show scheduler statistics"},
        {"tasktest",   "Create two demonstration tasks"},
        {"idletest",   "Test the kernel idle task"},
        {"schedtest",  "Stress-test context switching"},
        {"mem",        "Display kernel heap statistics"},
        {"heaptest",   "Run kernel heap tests"},
        {"heapdouble", "Trigger double-free panic"},
        {"heapbad",    "Trigger invalid-free panic"},
        {"uptime",     "Show system uptime"},
        {"panic",      "Trigger a kernel panic"},
        {"trap",       "Trigger an illegal instruction"},
        {"led on",     "Turn LED on"},
        {"led off",    "Turn LED off"},
        {"echo",       "Print text"},
        {"uartstat",   "Show UART receive statistics"},
        {"clear",      "Clear terminal"},
        {"ticks",      "Kernel tick counter"},
        {"irqtest",    "Test machine software interrupt"},
        {"preempttest","Test preemptive multitasking"},
        {"led blink",  "Blink the LED"},
        {"led stop",   "Stop LED blinking"},
        {"reboot",     "Restart system"},
    };

    char buffer[128];

    for (size_t i = 0;
         i < sizeof(commands) / sizeof(commands[0]);
         i++) {

        snprintf(
            buffer,
            sizeof(buffer),
            "%-16s %s\n",
            commands[i].name,
            commands[i].description
        );

        console_puts(buffer);
    }
}

static void show_cpu(void)
{
    console_puts("Architecture: RV32\n");

    console_puts("Hart ID: ");
    console_putdec(read_mhartid());
    console_puts("\n");

    console_puts("misa:    ");
    console_puthex(read_misa());
    console_puts("\n");

    console_puts("mstatus: ");
    console_puthex(read_mstatus());
    console_puts("\n");
}

static void show_uptime(void)
{
    uint32_t seconds = time_us_64() / 1000000ULL;

    console_puts("Uptime: ");
    console_putdec(seconds);
    console_puts(" seconds\n");
}

// Diagnostic commands
static void cmd_idletest(void)
{
    scheduler_stats_t before;
    scheduler_stats_t after;

    console_puts(
        "Sleeping shell task for 1000 ms...\n"
    );

    scheduler_get_stats(&before);

    task_sleep(1000);

    scheduler_get_stats(&after);

    uint64_t idle_delta =
        after.idle_us - before.idle_us;

    uint64_t elapsed_delta =
        after.elapsed_us - before.elapsed_us;

    print_runtime(
        "Elapsed time: ",
        elapsed_delta
    );

    print_runtime(
        "Idle time   : ",
        idle_delta
    );

    print_percentage(
        "Idle usage  : ",
        idle_delta,
        elapsed_delta
    );
}

static volatile bool stress_done = false;

static void stress_worker(void *arg)
{
    (void)arg;

    if (!context_selftest(1000)) {
        kernel_panic(
            "Worker context test failed"
        );
    }

    stress_done = true;
}

static void cmd_schedtest(void)
{
    stress_done = false;

    console_puts(
        "Running scheduler stress test...\n"
    );

    int id = task_create(
        "stress",
        stress_worker,
        NULL,
        4096
    );

    if (id < 0) {
        console_puts(
            "[FAIL] Cannot create stress task\n"
        );
        return;
    }

    uint64_t start = time_us_64();

    if (!context_selftest(1000)) {
        kernel_panic(
            "Shell context test failed"
        );
    }

    console_puts(
        "[PASS] Shell context preserved\n"
    );

    while (!stress_done)
        task_yield();

    console_puts(
        "[PASS] Worker context preserved\n"
    );

    uint64_t elapsed =
        time_us_64() - start;

    console_puts(
        "[PASS] 2000 register-preservation tests\n"
    );

    console_puts("Test duration: ");
    console_putdec64(elapsed);
    console_puts(" us\n");

    console_puts(
        "Scheduler stress test passed.\n"
    );
}

//End of diagnostic commands


static void cmd_ticks(void)
{
    uint64_t ticks = timer_get_ticks();

    console_puts("Kernel ticks: ");
    console_putdec64(ticks);
    console_puts("\n");

    console_puts("Tick frequency: ");
    console_putdec(TIMER_HZ);
    console_puts(" Hz\n");
}

static void cmd_ps(void)
{
    task_info_t info;
    char buffer[160];

    console_puts(
        "PID  NAME             STATE"
        "       STACK USED    SWITCHES"
        "    PREEMPTIONS"
        "    TIME(ms)\n"
    );

    for (unsigned int i = 0; i < TASK_MAX; i++) {

        if (!task_get_info(i, &info))
            continue;

        snprintf(
            buffer,
            sizeof(buffer),
            "%-4d %-16s %-11s "
            "%5zu/%-7zu %-11lu %-11lu %llu\n",
            info.id,
            info.name,
            task_state_name(info.state),
            info.stack_used,
            info.stack_size,
            (unsigned long)info.switches,
            (unsigned long)info.preemptions,
            (unsigned long long)
                (info.runtime_us / 1000)
        );

        console_puts(buffer);
    }
}

static void cmd_sched(void)
{
    scheduler_stats_t stats;

    scheduler_get_stats(&stats);

    console_puts("\nScheduler statistics:\n");

    print_runtime(
        "  Elapsed   : ",
        stats.elapsed_us
    );

    print_runtime(
        "  Active    : ",
        stats.active_us
    );

    print_runtime(
        "  Idle      : ",
        stats.idle_us
    );

    print_runtime(
        "  Scheduler : ",
        stats.scheduler_us
    );

    console_puts("  Dispatches: ");
    console_putdec64(stats.dispatches);
    console_puts("\n\n");

    print_percentage(
        "  Active    : ",
        stats.active_us,
        stats.elapsed_us
    );

    print_percentage(
        "  Idle      : ",
        stats.idle_us,
        stats.elapsed_us
    );

    print_percentage(
        "  Scheduler : ",
        stats.scheduler_us,
        stats.elapsed_us
    );
}

static void demo_task(void *arg)
{
    const char *name = arg;

    for (unsigned int i = 1; i <= 5; i++) {

        console_puts("\nTask ");
        console_puts(name);

        console_puts(" iteration ");
        console_putdec(i);

        console_puts("\n");

        task_sleep(1000);
    }

    console_puts("Task ");
    console_puts(name);
    console_puts(" finished.\n");

    /*
     * Returning from this function
     * automatically terminates the task.
     */
}

static void cmd_tasktest(void)
{
    int a = task_create(
        "demo_a",
        demo_task,
        (void *)"A",
        4096
    );

    int b = task_create(
        "demo_b",
        demo_task,
        (void *)"B",
        4096
    );

    if (a < 0 || b < 0) {
        console_puts(
            "Could not create both demo tasks.\n"
        );
        return;
    }

    console_puts("Demo tasks created.\n");
}

static void cmd_mem(void)
{
    heap_stats_t stats;
    char buffer[256];

    heap_get_stats(&stats);

    snprintf(
        buffer,
        sizeof(buffer),
        "\nKernel heap:\n"
        "  Total        : %zu bytes\n"
        "  Used         : %zu bytes\n"
        "  Free         : %zu bytes\n"
        "  Overhead     : %zu bytes\n"
        "  Blocks       : %zu\n"
        "  Used blocks  : %zu\n"
        "  Free blocks  : %zu\n"
        "  Largest free : %zu bytes\n",
        stats.total,
        stats.used,
        stats.free,
        stats.overhead,
        stats.blocks,
        stats.used_blocks,
        stats.free_blocks,
        stats.largest_free
    );

    console_puts(buffer);
}


static void cmd_heaptest(void)
{
    heap_stats_t before;
    heap_stats_t after;

    heap_get_stats(&before);

    console_puts("Running kernel heap tests...\n");

    /* Test 1: Basic allocation */
    void *a = kmalloc(1024);
    void *b = kmalloc(512);
    void *c = kmalloc(256);

    if (!a || !b || !c)
        kernel_panic("Heap test: allocation failed");

    console_puts("[PASS] Basic allocation\n");

    /* Test 2: Alignment */
    if (((uintptr_t)a % HEAP_ALIGNMENT) ||
        ((uintptr_t)b % HEAP_ALIGNMENT) ||
        ((uintptr_t)c % HEAP_ALIGNMENT)) {
        kernel_panic("Heap test: alignment failed");
    }

    console_puts("[PASS] Memory alignment\n");

    /* Test 3: Write and verify allocated memory */
    memset(a, 0xAA, 1024);
    memset(b, 0xBB, 512);
    memset(c, 0xCC, 256);

    for (size_t i = 0; i < 1024; i++) {
        if (((uint8_t *)a)[i] != 0xAA)
            kernel_panic("Heap test: block A corrupted");
    }

    for (size_t i = 0; i < 512; i++) {
        if (((uint8_t *)b)[i] != 0xBB)
            kernel_panic("Heap test: block B corrupted");
    }

    for (size_t i = 0; i < 256; i++) {
        if (((uint8_t *)c)[i] != 0xCC)
            kernel_panic("Heap test: block C corrupted");
    }

    console_puts("[PASS] Memory integrity\n");

    /* Test 4: First-fit reuse */
    kfree(b);

    void *d = kmalloc(128);

    if (d != b)
        kernel_panic("Heap test: first-fit failed");

    console_puts("[PASS] First-fit reuse\n");

    /* Test 5: Release and coalesce */
    kfree(d);
    kfree(a);
    kfree(c);

    heap_get_stats(&after);

    if (after.used != before.used ||
        after.free != before.free ||
        after.blocks != before.blocks ||
        after.largest_free != before.largest_free) {
        kernel_panic("Heap test: coalescing failed");
    }

    console_puts("[PASS] Block coalescing\n");

    /* Test 6: Exhaust largest available block */
    void *large = kmalloc(after.largest_free);

    if (large == NULL)
        kernel_panic("Heap test: large allocation failed");

    kfree(large);

    console_puts("[PASS] Large allocation\n");

    /* Test 7: Out of memory */
    if (kmalloc(KERNEL_HEAP_SIZE) != NULL)
        kernel_panic("Heap test: oversized allocation");

    console_puts("[PASS] Out-of-memory handling\n");

    /* Test 8: Edge cases */
    if (kmalloc(0) != NULL)
        kernel_panic("Heap test: zero-size allocation");

    if (kmalloc(SIZE_MAX) != NULL)
        kernel_panic("Heap test: size overflow");

    kfree(NULL);

    console_puts("[PASS] Edge cases\n");

    /* Test 9: Final accounting */
    heap_get_stats(&after);

    if (after.total !=
        after.used + after.free + after.overhead) {
        kernel_panic("Heap test: accounting failed");
    }

    if (after.used != before.used ||
        after.free != before.free ||
        after.blocks != before.blocks) {
        kernel_panic("Heap test: memory leak");
    }

    console_puts("[PASS] Heap accounting\n");

    console_puts("All heap tests passed.\n");
}


static void execute_command(const char *cmd)
{
    if (strcmp(cmd, "") == 0) {
        return;
    }
    else if (strcmp(cmd, "help") == 0) {
        show_help();
    }
    else if (strcmp(cmd, "cpu") == 0) {
        show_cpu();
    }
    else if (strcmp(cmd, "ps") == 0) {
        cmd_ps();
    }
    else if (strcmp(cmd, "sched") == 0) {
        cmd_sched();
    }
    else if (strcmp(cmd, "tasktest") == 0) {
        cmd_tasktest();
    }
    else if (strcmp(cmd, "preempttest") == 0) {
        run_preempt_test();
    }
    else if (strcmp(cmd, "idletest") == 0) {
        cmd_idletest();
    }
    else if (strcmp(cmd, "schedtest") == 0) {
        cmd_schedtest();
    }
    else if (strcmp(cmd, "mem") == 0) {
        cmd_mem();
    }
    else if (strcmp(cmd, "heaptest") == 0) {
        cmd_heaptest();
    }
    else if (strcmp(cmd, "heapdouble") == 0) {
        void *ptr = kmalloc(64);

        if (!ptr)
            kernel_panic("Test allocation failed");

        kfree(ptr);
        kfree(ptr);
    }
    else if (strcmp(cmd, "heapbad") == 0) {
        uint32_t local = 0;

        kfree(&local);
    }
    else if (strcmp(cmd, "uptime") == 0) {
        show_uptime();
    }
    else if (strcmp(cmd, "panic") == 0) {
        kernel_panic("Manual panic requested");
    }
    else if (strcmp(cmd, "trap") == 0) {
        trap_test();
    }
    else if (strcmp(cmd, "led on") == 0) {
        led_blink_stop();
        led_set(true);
        console_puts("LED enabled.\n");
    }
    else if (strcmp(cmd, "led off") == 0) {
        led_blink_stop();
        led_set(false);
        console_puts("LED disabled.\n");
    }
    else if (strncmp(cmd, "echo ", 5) == 0) {
        console_puts(cmd + 5);
        console_puts("\n");
    }
    else if (strcmp(cmd, "echo") == 0) {
        console_puts("\n");
    }
    else if (strcmp(cmd, "uartstat") == 0) {
        cmd_uartstat();
    }
    else if (strcmp(cmd, "clear") == 0) {
        console_puts("\033[2J\033[H");
    }
    else if (strcmp(cmd, "ticks") == 0) {
        cmd_ticks();
    }
    else if (strcmp(cmd, "irqtest") == 0) {
        console_puts(
            "Testing machine software interrupt...\n"
        );

        if (softirq_test()) {
            console_puts("[PASS] Software interrupt\n");
            } else {
                console_puts("[FAIL] Software interrupt\n");
            }

    return;
    }
    else if (strcmp(cmd, "led blink") == 0) {
        led_blink_start(500);
    }
    else if (strcmp(cmd, "led stop") == 0) {
        led_blink_stop();
    }
    else if (strcmp(cmd, "reboot") == 0) {
        console_puts("Rebooting...\n");
        sleep_ms(50);
        watchdog_reboot(0, 0, 0);

        while (1)
            tight_loop_contents();
    }
    else {
        console_puts("Unknown command: ");
        console_puts(cmd);
        console_puts("\n");
    }
}

void shell_init(void)
{
    length = 0;
    previous_cr = false;
    command[0] = '\0';

    console_puts("pico> ");
}

void shell_poll(void)
{
    char c;

    if (!console_try_getc(&c))
        return;

    /* Ignore LF following CR. */
    if (c == '\n' && previous_cr) {
        previous_cr = false;
        return;
    }

    previous_cr = (c == '\r');

    /* Enter key */
    if (c == '\r' || c == '\n') {
        console_puts("\n");

        command[length] = '\0';
        execute_command(command);

        length = 0;
        console_puts("pico> ");
    }

    /* Backspace or delete */
    else if (c == 0x08 || c == 0x7F) {
        if (length > 0) {
            length--;
            console_puts("\b \b");
        }
    }

    /* Ctrl+C */
    else if (c == 0x03) {
        length = 0;
        console_puts("^C\npico> ");
    }

    /* Printable ASCII */
    else if (c >= 32 && c <= 126) {
        if (length < SHELL_BUFFER_SIZE - 1) {
            command[length++] = c;
            console_putc(c);
        }
    }
}
