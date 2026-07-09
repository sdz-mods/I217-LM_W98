/*
 * debug.h - VC6/Win2000-DDK-safe replacement for ReactOS's debug.h
 * (the original used C99 variadic macros + __FUNCTION__, neither in VC6).
 * Debug output is compiled out for now; flip NDIS_DbgPrint to DbgPrint _x_ later.
 */
#ifndef _E1000_DEBUG_H_
#define _E1000_DEBUG_H_

#define NORMAL_MASK    0x000000FF
#define SPECIAL_MASK   0xFFFFFF00
#define MIN_TRACE      0x00000001
#define MID_TRACE      0x00000002
#define MAX_TRACE      0x00000003
#define DEBUG_MEMORY   0x00000100
#define DEBUG_ULTRA    0xFFFFFFFF

extern ULONG DebugTraceLevel;

/* Called as NDIS_DbgPrint(LEVEL, ("fmt", args)) -- double-paren idiom.
 * Routed to COM1 serial: SerDbg("fmt", args) prints the format string. */
void SerStr(const char *s);
void SerHex(unsigned long v);
void SerDbg(const char *fmt, ...);
/* Compiled out: printing this (esp. the MAX_TRACE "Called."/"Rx done"/"Tx Done"
 * spam) from the interrupt/DPC path via busy-wait serial I/O stalls Win9x under
 * network load. The direct SerStr() markers in ndis.c stay for load/init tracing.
 * Flip to `SerDbg _x_` temporarily if you need per-step MiniportInitialize output. */
#define NDIS_DbgPrint(_t_, _x_)     ((void)0)
#define ASSERT_IRQL(x)
#define ASSERT_IRQL_EQUAL(x)
#define assert(x)
#define assert_irql(x)
#define UNIMPLEMENTED               ((void)0)
#define UNIMPLEMENTED_DBGBREAK()    ((void)0)

const char* Oid2Str(NDIS_OID Oid);

#endif /* _E1000_DEBUG_H_ */
