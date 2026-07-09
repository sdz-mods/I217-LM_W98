# Intel I217-LM (and 8254x) gigabit NDIS driver for Windows 98 SE

A working **Windows 98 SE** network driver for the **Intel I217-LM** PCH LAN — the
onboard gigabit NIC of the Dell Precision M4800 (tested on a coreboot build) — and,
from the same binary, the Intel **8254x** family (82540EM / 82543GC).

It's an NDIS 5.0 miniport (a native PE `.SYS` that Win98loads via
`NTKERN.VXD` + `NDIS.VXD`), derived from the ReactOS `e1000` driver
and extended with a Win9x compatibility layer and the I217 bring-up.

**Status:** working end-to-end on real hardware — DHCP, internet, the works — and
measured at **~563 Mbit/s TX / ~370 Mbit/s RX** on the M4800.

## Supported hardware

| PCI ID | Device |
|--------|--------|
| `8086:153A` | Intel **I217-LM** (primary target) |
| `8086:153B` | Intel I217-V |
| `8086:155A` | Intel I218-LM `*` |
| `8086:1559` | Intel I218-V `*` |
| `8086:100E` / `100A` | Intel 82540EM (incl. the VirtualBox-emulated NIC) |
| `8086:1004` | Intel 82543GC |

`*` I218 IDs are declared and should work (same PCH-LAN path) but are untested — no
hardware on hand.

This driver will likely not work (without changes) on a ME enabled firmware.
With the OEM BIOS on the Dell Precision M4800, the i217 doesn't even show as a
PCI device in device manager (same as most/all M4800 devices). 

## How it works

- **NDIS 5.0 miniport, PE `.SYS`.** Win98 SE / ME support NDIS 5.0; the miniport is a
  binary-compatible NT-style PE driver loaded by NTKERN + NDIS.VXD.
- **Win9x compatibility layer.** The ntoskrnl/HAL macros the DDK's `ndis.h` expands to
  are redirected to Win9x-safe inline forms (`w9xcompat.h`, `w9xio.c`), so the only
  import is `NDIS.SYS` → `NDIS.VXD`. VC6 intrinsics that don't exist (`_InterlockedOr`,
  …) are provided as `lock`-prefixed asm (`intrlck.c`).
- **Win9x busmaster TX.** `NdisMInitializeScatterGatherDma` isn't available on Win98,
  so TX copies each frame into a shared-memory bounce buffer and DMAs from there.
  Because the copy is synchronous, `MiniportSend` completes the packet immediately
  (returns `NDIS_STATUS_SUCCESS`) and **never calls `NdisMSendComplete` from the
  interrupt DPC** — doing so resets this NDIS.VXD.
- **I217 bring-up.** The MAC is read from `RAL0/RAH0` (coreboot programs it; the ME is
  neutered, so no flash-NVM dance). The external PHY is brought up over MDIC —
  crucially at **MDIC address 2** — with a power-up + auto-negotiation restart,
  and **no `EXTCNF_CTRL` semaphore** (raw MDIC is fine with the ME neutered).
  The 8254x parts use the MAC's ASDE instead and need none of this.

## Build & install

See **[BUILD.md](BUILD.md)**. In short: Visual C++ 6.0 + the Windows 2000 DDK on any
period Windows (XP recommended); edit the two paths in `build/build.bat`; run it; it
produces `e1000w98.sys`. Install on Win98 with `inf/e1000w98.inf` (Have Disk).

## Repository layout

```
src/                 driver source (ReactOS e1000 base + Win9x layer + I217 bring-up)
inf/e1000w98.inf     single INF covering all supported device IDs
build/build.bat      VC6 + Win2000 DDK build script
tools/nettest.c      tiny native-Win32 TCP throughput tester (mini-iperf, runs on 98)
BUILD.md             from-scratch build & install guide
LICENSE              GNU GPL v2
```

## Credits & acknowledgements

This project stands on other people's work:

- **ReactOS `e1000` driver** — the NDIS 5 miniport this is derived from (the datapath,
  descriptor handling, OID plumbing). Copyright its authors — Cameron Gutman, Mark
  Jansen, Victor Perevertkin — and the ReactOS project. Licensed GPL-2.0-or-later.
  <https://reactos.org> · <https://github.com/reactos/reactos>
- **The Linux kernel `e1000e` driver** (`ich8lan.c` / `pch_lpt`) — the reference for
  the I217 PHY/PCH bring-up: PHY address, MDIC access, the `EXTCNF_CTRL` semaphore, and
  the reset/link sequence. Copyright Intel & the Linux kernel contributors, GPL-2.0.
  <https://github.com/torvalds/linux/tree/master/drivers/net/ethernet/intel/e1000e>
- **Intel's PRO/1000 Windows 98 driver** — used only as a *reference* to work out the
  Win9x load path (the INF registry keys NDIS.VXD needs) and to confirm the
  bounce-buffer busmaster TX model. No code was copied from it.
- Toolchain: **Microsoft Visual C++ 6.0** and the **Windows 2000 DDK**.

## License

**GNU General Public License v2.0 or later** (GPL-2.0-or-later), inherited from the
ReactOS `e1000` driver this is based on. See [LICENSE](LICENSE). The original ReactOS
copyright/license headers are preserved in the `src/` files; Win9x/I217 modifications
are released under the same license.
