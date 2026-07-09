/*
 * w9xcompat.h - Redirect the DDK ndis.h macros that expand to ntoskrnl.exe /
 * hal.dll exports (WRITE_REGISTER_ULONG, WRITE_PORT_ULONG,
 * KeStallExecutionProcessor, and memset/memcpy via Rtl*) to Win9x-safe
 * implementations. Win98's NTKERN provides none of those exports, so importing
 * them makes NTKERN refuse to load the .sys (Device Manager Code 2).
 *
 * MUST be included AFTER <ndis.h> so these #undef/#define win.
 */
#ifndef _W9X_COMPAT_H_
#define _W9X_COMPAT_H_

/* --- MMIO register access ---
 * BAR0 is mapped by NdisMMapIoSpace into a valid ring-0 virtual address, so a
 * plain volatile dereference is the MMIO access. (On NT these macros became
 * READ/WRITE_REGISTER_ULONG imports from ntoskrnl.) */
#ifdef NdisWriteRegisterUlong
#undef NdisWriteRegisterUlong
#endif
#define NdisWriteRegisterUlong(reg, val)   (*(volatile ULONG *)(reg) = (ULONG)(val))

#ifdef NdisReadRegisterUlong
#undef NdisReadRegisterUlong
#endif
#define NdisReadRegisterUlong(reg, pval)   (*(pval) = *(volatile ULONG *)(reg))

#ifdef NdisWriteRegisterUchar
#undef NdisWriteRegisterUchar
#endif
#define NdisWriteRegisterUchar(reg, val)   (*(volatile UCHAR *)(reg) = (UCHAR)(val))

#ifdef NdisReadRegisterUchar
#undef NdisReadRegisterUchar
#endif
#define NdisReadRegisterUchar(reg, pval)   (*(pval) = *(volatile UCHAR *)(reg))

/* --- Port I/O (BAR2 IOADDR/IODATA indirect register window) ---
 * inline-asm in/out instead of hal.dll WRITE_PORT_ULONG. */
unsigned long W9xReadPortUlong(void *port);
void          W9xWritePortUlong(void *port, unsigned long val);

#ifdef NdisRawWritePortUlong
#undef NdisRawWritePortUlong
#endif
#define NdisRawWritePortUlong(port, val)   W9xWritePortUlong((void *)(port), (unsigned long)(val))

#ifdef NdisRawReadPortUlong
#undef NdisRawReadPortUlong
#endif
#define NdisRawReadPortUlong(port, pval)   (*(pval) = W9xReadPortUlong((void *)(port)))

/* --- Microsecond stall ---
 * NT's NdisStallExecution is a macro -> KeStallExecutionProcessor (hal), which
 * Win98 lacks and the Win2000 ndis.lib does not export. Use the time-honoured
 * `out 0x80` POST-port I/O delay (~1us/iteration on real ISA/LPC hardware). */
void W9xStall(unsigned int us);

#ifdef NdisStallExecution
#undef NdisStallExecution
#endif
#define NdisStallExecution(us)             W9xStall((unsigned int)(us))

#endif /* _W9X_COMPAT_H_ */
