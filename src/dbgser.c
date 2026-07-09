/* dbgser.c - raw COM1 (0x3F8) serial debug for driver bring-up.
 * VBox --uartmode file captures it to the host. Kernel ring-0 OUT is always
 * allowed. No headers, to stay independent of the DDK. */

static int g_ser_ready = 0;

static void ser_init(void)
{
    __asm {
        mov dx, 0x3F9
        xor al, al
        out dx, al          ; IER = 0 (no interrupts)
        mov dx, 0x3FB
        mov al, 0x80
        out dx, al          ; LCR: DLAB
        mov dx, 0x3F8
        mov al, 0x01
        out dx, al          ; divisor low = 1 -> 115200
        mov dx, 0x3F9
        xor al, al
        out dx, al          ; divisor high = 0
        mov dx, 0x3FB
        mov al, 0x03
        out dx, al          ; 8N1
        mov dx, 0x3FA
        mov al, 0xC7
        out dx, al          ; FIFO on
    }
    g_ser_ready = 1;
}

static void ser_ch(unsigned char c)
{
    unsigned char lsr;
    unsigned long spin = 0;
    /* Bounded wait for THR-empty: never hang the caller if some other COM1
     * owner (Win98 serial.vxd) left the UART with THR-empty never asserting. */
    for (spin = 0; spin < 100000UL; spin++) {
        __asm {
            mov dx, 0x3FD   ; LSR
            in  al, dx
            mov lsr, al
        }
        if (lsr & 0x20) break;   /* THR empty */
    }
    __asm {
        mov al, c
        mov dx, 0x3F8
        out dx, al
    }
}

void SerStr(const char *s)
{
    if (!g_ser_ready) ser_init();
    while (*s) {
        if (*s == '\n') ser_ch('\r');
        ser_ch((unsigned char)*s);
        s++;
    }
}

/* Print a 32-bit value as 8 hex digits (for one-shot bring-up diagnostics). */
void SerHex(unsigned long v)
{
    static const char h[] = "0123456789ABCDEF";
    int i;
    if (!g_ser_ready) ser_init();
    for (i = 28; i >= 0; i -= 4)
        ser_ch(h[(v >> i) & 0xF]);
}

/* NDIS_DbgPrint(level, ("fmt", args)) routes here; we print the format string
 * (args ignored) - enough to locate which code path ran. */
void SerDbg(const char *fmt, ...)
{
    SerStr(fmt);
}
