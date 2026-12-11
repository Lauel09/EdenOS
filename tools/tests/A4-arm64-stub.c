/* A4 arm64 harness stub: minimal AArch64 UEFI application for testing the
 * arm64 mkimage/bootcheck/xnu-boot path before real A2 loader artifacts.
 *
 * Writes a marker to the PL011 UART at 0x09000000 (QEMU virt serial), then
 * halts.  -DRA4_PANIC prints a panic( line instead so the fast-fail verdict
 * can be proven.  Build (in A4-arm64-harness.sh):
 *   zig cc -target aarch64-windows -ffreestanding ... -nostdlib \
 *       -Wl,/subsystem:efi_application -o BOOTAA64.EFI A4-arm64-stub.c
 */
typedef unsigned long long efi_status_t;
typedef struct {
    volatile unsigned int dr;
    volatile unsigned int reserved0[4];
    volatile unsigned int fr;
} pl011_t;

#define UART ((pl011_t *)0x09000000ULL)

static void uart_putc(char c)
{
    while (UART->fr & (1u << 5)) /* TXFF */
        ;
    UART->dr = (unsigned int)(unsigned char)c;
}

static void uart_puts(const char *s)
{
    while (*s) {
        if (*s == '\n')
            uart_putc('\r');
        uart_putc(*s++);
    }
}

efi_status_t EfiMain(void *image_handle, void *system_table)
{
    (void)image_handle;
    (void)system_table;
#ifdef RA4_PANIC
    uart_puts("panic(a4 arm64 stub deliberate panic)\n");
#else
    uart_puts("RAVYNOS-ARM64-STUB-OK\n");
#endif
    for (;;)
        __asm__ volatile("wfe");
}
