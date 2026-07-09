/*
 * w9xio.c - Win9x-safe primitives that replace ntoskrnl/hal imports:
 *   memset, memcpy      (compiler + Rtl*Memory generate calls to these)
 *   W9xReadPortUlong / W9xWritePortUlong  (32-bit port I/O, inline asm)
 *   W9xStall            (microsecond busy delay via POST-port I/O)
 * Kept header-light so it does not drag in ntoskrnl/hal declarations.
 */
#include <string.h>     /* standard memset/memcpy prototypes */

/* Force real function bodies (not the compiler intrinsic) so our definitions
 * are used and no ntoskrnl import is emitted. __cdecl: the compiler emits cdecl
 * calls to memset/memcpy even though the build defaults to /Gz (stdcall). */
#pragma function(memset, memcpy)

void * __cdecl memset(void *dst, int c, size_t n)
{
    unsigned char *p = (unsigned char *)dst;
    while (n--)
        *p++ = (unsigned char)c;
    return dst;
}

void * __cdecl memcpy(void *dst, const void *src, size_t n)
{
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    while (n--)
        *d++ = *s++;
    return dst;
}

unsigned long W9xReadPortUlong(void *port)
{
    unsigned long v;
    __asm {
        mov edx, port
        in  eax, dx
        mov v, eax
    }
    return v;
}

void W9xWritePortUlong(void *port, unsigned long val)
{
    __asm {
        mov edx, port
        mov eax, val
        out dx, eax
    }
}

void W9xStall(unsigned int us)
{
    unsigned int i;
    for (i = 0; i < us; i++)
    {
        __asm {
            mov al, 0
            out 0x80, al    ; ~1us ISA/LPC POST-port write
        }
    }
}
