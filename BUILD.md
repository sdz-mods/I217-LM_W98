# Building the driver from scratch

The driver is an NDIS 5.0 miniport built as a native i386 **PE `.SYS`** — the same
binary format an NT/2000 miniport uses. Windows 98 SE loads it through
`NTKERN.VXD` + `NDIS.VXD`. You build it with **Visual C++ 6.0** and the **Windows
2000 DDK**.

No virtual machine is required — any Windows that can host VC6 + the 2000 DDK works
as the build box (a real PC or a VM, your choice).

---

## 1. Pick / prepare a build machine

VC6 (1998) and the Windows 2000 DDK (2000) install most cleanly on a period OS.
**Windows XP is the sweet spot** (Windows 2000 and 32-bit Windows 7 also work).
You only need it to *compile*; the resulting `.SYS` runs on Windows 98.

## 2. Install Visual C++ 6.0

Any edition of Visual C++ 6.0 / Visual Studio 6.0 works (no service pack required).
Install the C++ compiler and tools. After install you should have, by default:

```
C:\Program Files\Microsoft Visual Studio\VC98\Bin\cl.exe
C:\Program Files\Microsoft Visual Studio\VC98\Bin\link.exe
C:\Program Files\Microsoft Visual Studio\VC98\Bin\VCVARS32.BAT
```

VC6 also ships `winsock.h` + `wsock32.lib`, which the optional `nettest` tool uses.

## 3. Install the Windows 2000 DDK

**Why the 2000 DDK specifically:**
- It has the **NDIS 5.0 miniport `ndis.h`** plus `ntddk.h` and an importable
  **`ndis.lib`** — everything a PE miniport needs.
- The **Windows 98 DDK** only has the old NDIS 3.0 *MAC* model (`NdisRegisterMac`,
  no `NdisMRegisterMiniport`) — useless for a miniport.
- The **Windows ME DDK** has an NDIS 5 `ndis.h`, but it depends on an NT base it does
  not ship.

Install the DDK (e.g. to `C:\NTDDK`). A normal install lays out:

```
C:\NTDDK\inc\ddk\ndis.h        (+ ntddk.h, etc.)
C:\NTDDK\inc\...
C:\NTDDK\lib\i386\free\ndis.lib
```

## 4. Configure and build

Edit the two paths at the top of [`build/build.bat`](build/build.bat) if your
installs differ from the defaults:

```bat
set DDK=C:\NTDDK
set VC98=C:\Program Files\Microsoft Visual Studio\VC98
```

Then, from a normal command prompt:

```
cd build
build.bat
```

It compiles every `src\*.c`, links the driver, and writes **`e1000w98.sys`** in the
repo root. Success looks like:

```
======================================================
 Built: ...\e1000w98.sys
======================================================
```

### What the flags do (from `build.bat`)
Compile (`cl`):
```
/c /Zp8 /Gy /W3 /Gz /D_X86_=1 /Di386=1 /DWIN32=100 /DWINNT=1 /D_WIN32_WINNT=0x0500
/DNDIS50_MINIPORT /DNDIS_MINIPORT_DRIVER /DBINARY_COMPATIBLE=1 /FIcompat_vc6.h
```
- **`/Zp8`** (8-byte struct packing) is mandatory — it sets the `NDIS_MINIPORT_BLOCK`
  field offsets that NDIS's inline macros dereference.
- **`/Gz`** makes `__stdcall` the default. **`/FIcompat_vc6.h`** force-includes the
  compatibility shim (no-op SAL, `ARRAYSIZE`, `NDIS_MINIPORT_MAJOR/MINOR_VERSION=5/0`).

Link (`link`):
```
/release /driver /align:512 /base:0x10000 /subsystem:native
/entry:DriverEntry@8 /nodefaultlib ...objs... ndis.lib
```
- **`/driver /subsystem:native /entry:DriverEntry@8`** — a kernel driver PE.
- **`/nodefaultlib` + `ndis.lib` only** — the compat layer (`w9xcompat.h`, `w9xio.c`)
  redirects the ntoskrnl/HAL macros to Win9x-safe inline forms, so nothing is imported
  from `ntoskrnl.exe`/`hal.dll`; the driver's only import is `NDIS.SYS` (resolved to
  `NDIS.VXD` on 98). **`/release`** writes a valid PE checksum; **`/align:512`** keeps
  the file compact.

---

## 5. Install on Windows 98 SE

Copy `e1000w98.sys` and [`inf/e1000w98.inf`](inf/e1000w98.inf) to the Win98 machine.
Install via **Control Panel → Network → Add → Adapter → Have Disk**, or point Device
Manager's *Update Driver* at the INF. Pick your card from the list (or PnP matches it
by PCI ID). Reboot; TCP/IP binds automatically.

> **The INF matters.** A perfectly good miniport still fails to load with Device
> Manager **code 2** unless the INF carries the registry values `NDIS.VXD` reads at
> *load* time — `Driver`, `DeviceVxDs`, `NDIS\LogDriverName`, `NDIS\MajorNdisVersion`
> (03), `NDIS\MinorNdisVersion` (0A), `Ndi\Interfaces\UpperRange` (ndis3).

### Verify
- Device Manager: the adapter shows with no `!`.
- `winipcfg`: pick the adapter — it should show the card's MAC and get a DHCP lease.
- Ping your router / the internet.

## 6. Optional: the throughput tool

[`tools/nettest.c`](tools/nettest.c) is a tiny native-Win32 TCP throughput tester
(mini-iperf) that runs on Win98 through Win11. Build it with VC6:

```
cl /nologo /MT /O2 tools\nettest.c wsock32.lib
```

Run `nettest -s` on one machine and `nettest -c <ip> -t 20 [-r]` on the other.
`-MT` links the CRT statically so it needs no `msvcrt.dll` on Win98.

---

## Retargeting to another Intel NIC

The datapath (TX/RX/interrupts/descriptors) is register-compatible across the whole
family; only bring-up differs. To add a NIC: add its PCI ID to `inf/e1000w98.inf` and
the `SupportedDevices[]` table in `src/hardware.c`, and — for a new PHY/MAC family —
implement its bring-up (reset, MAC source, PHY link) alongside the existing `IsPchLan`
branches. See the PHY notes in `src/hardware.c` (`NICSetupPhyLink`).
