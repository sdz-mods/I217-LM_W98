/* compat_vc6.h - force-included shim so ReactOS e1000 builds with VC6 + Win2000 DDK.
 * Defines the SAL2 source-annotations and modern keywords the old toolchain lacks. */
#ifndef _COMPAT_VC6_H_
#define _COMPAT_VC6_H_

/* SAL annotations (added long after VC6) -> no-ops */
#define _In_
#define _In_opt_
#define _Out_
#define _Out_opt_
#define _Inout_
#define _Inout_opt_
#define _In_reads_(x)
#define _In_reads_bytes_(x)
#define _Out_writes_(x)
#define _Out_writes_bytes_(x)
#define _Success_(x)
#define _Must_inspect_result_
#define _Interlocked_
#define _IRQL_requires_(x)
#define _IRQL_requires_max_(x)
#define _Function_class_(x)
#define _Dispatch_type_(x)

/* keywords */
#ifndef FORCEINLINE
#define FORCEINLINE __inline
#endif
#ifndef NTAPI
#define NTAPI __stdcall
#endif

/* NDIS miniport version the driver reports (ReactOS names; NDIS 5.0) */
#ifndef NDIS_MINIPORT_MAJOR_VERSION
#define NDIS_MINIPORT_MAJOR_VERSION 5
#endif
#ifndef NDIS_MINIPORT_MINOR_VERSION
#define NDIS_MINIPORT_MINOR_VERSION 0
#endif

/* ARRAYSIZE - macro in newer SDKs, absent in the Win2000 DDK */
#ifndef ARRAYSIZE
#define ARRAYSIZE(a) (sizeof(a) / sizeof((a)[0]))
#endif

/* NdisPhysicalMedium802_3 is an NDIS 6 enum value; on NDIS 5.0 wired
 * ethernet reports "Unspecified" (0) for OID_GEN_PHYSICAL_MEDIUM. */
#ifndef NdisPhysicalMedium802_3
#define NdisPhysicalMedium802_3 0
#endif

#endif /* _COMPAT_VC6_H_ */
