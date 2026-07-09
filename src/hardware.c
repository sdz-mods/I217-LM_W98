/*
 * PROJECT:     ReactOS Intel PRO/1000 Driver
 * LICENSE:     GPL-2.0+ (https://spdx.org/licenses/GPL-2.0+)
 * PURPOSE:     Hardware specific functions
 * COPYRIGHT:   2018 Mark Jansen (mark.jansen@reactos.org)
 *              2019 Victor Perevertkin (victor.perevertkin@reactos.org)
 */

#include "nic.h"

#include <debug.h>


static USHORT SupportedDevices[] =
{
    /* 8254x Family adapters. Not all of them are tested */
    0x1000,     // Intel 82542
    0x1001,     // Intel 82543GC Fiber
    0x1004,     // Intel 82543GC Copper
    0x1008,     // Intel 82544EI Copper
    0x1009,     // Intel 82544EI Fiber
    0x100A,     // Intel 82540EM
    0x100C,     // Intel 82544GC Copper
    0x100D,     // Intel 82544GC LOM (LAN on Motherboard)
    0x100E,     // Intel 82540EM
    0x100F,     // Intel 82545EM Copper
    0x1010,     // Intel 82546EB Copper
    0x1011,     // Intel 82545EM Fiber
    0x1012,     // Intel 82546EB Fiber
    0x1013,     // Intel 82541EI
    0x1014,     // Intel 82541EI LOM
    0x1015,     // Intel 82540EM LOM
    0x1016,     // Intel 82540EP LOM
    0x1017,     // Intel 82540EP
    0x1018,     // Intel 82541EI Mobile
    0x1019,     // Intel 82547EI
    0x101A,     // Intel 82547EI Mobile
    0x101D,     // Intel 82546EB Quad Copper
    0x101E,     // Intel 82540EP LP (Low profile)
    0x1026,     // Intel 82545GM Copper
    0x1027,     // Intel 82545GM Fiber
    0x1028,     // Intel 82545GM SerDes
    0x1075,     // Intel 82547GI
    0x1076,     // Intel 82541GI
    0x1077,     // Intel 82541GI Mobile
    0x1078,     // Intel 82541ER
    0x1079,     // Intel 82546GB Copper
    0x107A,     // Intel 82546GB Fiber
    0x107B,     // Intel 82546GB SerDes
    0x107C,     // Intel 82541PI
    0x108A,     // Intel 82546GB PCI-E
    0x1099,     // Intel 82546GB Quad Copper
    0x10B5,     // Intel 82546GB Quad Copper KSP3

    /* PCH LAN (Lynx Point) The datapath is register-compatible
     * with the 8254x; only bring-up differs (see the
     * Adapter->IsPchLan branches). */
    0x153A,     // Intel I217-LM
    0x153B,     // Intel I217-V
    0x155A,     // Intel I218-LM
    0x1559,     // Intel I218-V
};

/* TRUE for the PCH-integrated LAN (I217/I218, "pch_lpt"): MAC in the PCH + external
 * PHY. These need a different bring-up (MAC from RAL0/RAH0, no EEPROM/NVM checksum,
 * MMIO reset) than the discrete 8254x cards. */
static BOOLEAN IsPchLanDevice(USHORT DeviceID)
{
    return (DeviceID == 0x153A || DeviceID == 0x153B ||
            DeviceID == 0x155A || DeviceID == 0x1559);
}

/* PC-speaker beep-code diagnostics
 * For systems without a serial port but with a working PC-speaker.
 * Standard PC speaker: PIT channel 2 (ports 0x43/0x42) drives the tone,
 * port 0x61 bits 0-1 gate it. Ring-0 OUT is always allowed. */
static VOID SpkDelayMs(ULONG ms)
{
    ULONG i;
    for (i = 0; i < ms; i++)
        NdisStallExecution(1000);   /* 1 ms each */
}

static VOID SpkBeep(ULONG freq, ULONG ms)
{
    ULONG div = 1193180UL / freq;
    UCHAR lo = (UCHAR)(div & 0xFF);
    UCHAR hi = (UCHAR)((div >> 8) & 0xFF);

    __asm {
        mov al, 0B6h        ; PIT ch2, lobyte/hibyte, mode 3, binary
        out 43h, al
        mov al, lo
        out 42h, al
        mov al, hi
        out 42h, al
        in  al, 61h
        or  al, 03h         ; enable speaker gate + data
        out 61h, al
    }
    SpkDelayMs(ms);
    __asm {
        in  al, 61h
        and al, 0FCh        ; silence
        out 61h, al
    }
}

/* Keyboard-LED blink diagnostics.
 * Talk to the 8042: send 0xED then a LED bitmask (bit0 Scroll, bit1 Num, bit2 Caps)
 * to port 0x60. We blink all three together for maximum visibility. All waits are
 * bounded so a busy/quiet controller can never hang boot. */
#define KBD_LED_ALL 0x07

static VOID KbdWaitInputEmpty(VOID)
{
    ULONG spin;
    UCHAR kst = 0;
    for (spin = 0; spin < 300000UL; spin++)
    {
        __asm { in al, 64h
                mov kst, al }
        if (!(kst & 0x02)) break;   /* input buffer empty */
    }
}

static VOID KbdDrainAck(VOID)
{
    ULONG spin;
    UCHAR kst = 0;
    for (spin = 0; spin < 300000UL; spin++)
    {
        __asm { in al, 64h
                mov kst, al }
        if (kst & 0x01) { __asm { in al, 60h } break; }   /* consume the 0xFA ack */
    }
}

static VOID KbdSetLeds(UCHAR leds)
{
    KbdWaitInputEmpty();
    __asm { mov al, 0EDh
            out 60h, al }
    KbdDrainAck();
    KbdWaitInputEmpty();
    __asm { mov al, leds
            out 60h, al }
    KbdDrainAck();
}

static VOID DiagBlink(ULONG onMs, ULONG offMs, ULONG count)
{
    ULONG i;
    for (i = 0; i < count; i++)
    {
        KbdSetLeds(KBD_LED_ALL);
        SpkDelayMs(onMs);
        KbdSetLeds(0);
        SpkDelayMs(offMs);
    }
}

/* Success = one long high beep AND one long (~1.5s) LED flash. */
VOID NTAPI NICBeepSuccess(VOID)
{
    SpkBeep(1760, 600);
    SpkDelayMs(300);
    DiagBlink(1500, 500, 1);
}

/* Failure = N beeps AND N short LED flashes; N identifies the bring-up stage. */
VOID NTAPI NICBeepStage(UCHAR n)
{
    UCHAR i;
    SpkDelayMs(400);
    for (i = 0; i < n; i++)
    {
        SpkBeep(700, 180);
        SpkDelayMs(170);
    }
    SpkDelayMs(700);           /* clear gap between the two channels */
    DiagBlink(300, 400, n);    /* n short LED flashes */
}

/* Post-init 3-group health diagnostic
 * A few seconds after init we report, via keyboard-LED flashes, three yes/no
 * facts that tell us why traffic isn't flowing:
 *     GROUP 1 = link up?            (STATUS.LU)
 *     GROUP 2 = interrupts firing?  (MiniportHandleInterrupt ran)
 *     GROUP 3 = frames received?    (any RX indicated up)
 * 1 flash = YES, 2 flashes = NO, with a dark gap between groups.
 * The sequence is played one LED-toggle per timer tick (300 ms) so nothing does
 * a long busy-wait at raised IRQL. */
static VOID DiagAppend(PE1000_ADAPTER Adapter, UCHAR v)
{
    if (Adapter->DiagLen < sizeof(Adapter->DiagSeq))
        Adapter->DiagSeq[Adapter->DiagLen++] = v;
}

static VOID DiagGroup(PE1000_ADAPTER Adapter, BOOLEAN yes)
{
    UCHAR flashes = yes ? 1 : 2;
    UCHAR i;
    for (i = 0; i < flashes; i++)
    {
        DiagAppend(Adapter, 1);   /* LED on  (300 ms) */
        DiagAppend(Adapter, 0);   /* LED off (300 ms) */
    }
}

static VOID DiagGap(PE1000_ADAPTER Adapter)
{
    DiagAppend(Adapter, 0);
    DiagAppend(Adapter, 0);
    DiagAppend(Adapter, 0);       /* ~900 ms dark between groups */
}

VOID NTAPI
NICDiagTimerFunc(IN PVOID SystemSpecific1,
                 IN PVOID FunctionContext,
                 IN PVOID SystemSpecific2,
                 IN PVOID SystemSpecific3)
{
    PE1000_ADAPTER Adapter = (PE1000_ADAPTER)FunctionContext;

    if (!Adapter->DiagBuilt)
    {
        ULONG Status = 0;
        BOOLEAN lu;

        E1000ReadUlong(Adapter, E1000_REG_STATUS, &Status);
        lu = (Status & E1000_STATUS_LU) ? TRUE : FALSE;

        /* Log the result too (visible on the VM's serial; validates the logic). */
        SerStr("\n=== e1000w98 DIAG  PHY@1="); SerStr(Adapter->Phy1Ok ? "1" : "0");
        SerStr(" PHY@2="); SerStr(Adapter->Phy2Ok ? "1" : "0");
        SerStr(" LU="); SerStr(lu ? "1" : "0");
        SerStr(" ===\n");

        Adapter->DiagLen = 0;
        DiagGap(Adapter);
        DiagGroup(Adapter, Adapter->Phy1Ok); DiagGap(Adapter);
        DiagGroup(Adapter, Adapter->Phy2Ok); DiagGap(Adapter);
        DiagGroup(Adapter, lu);              DiagGap(Adapter);
        Adapter->DiagIdx = 0;
        Adapter->DiagBuilt = TRUE;
    }

    if (Adapter->DiagIdx < Adapter->DiagLen)
    {
        if (Adapter->IsPchLan)
            KbdSetLeds(Adapter->DiagSeq[Adapter->DiagIdx] ? KBD_LED_ALL : 0);
        Adapter->DiagIdx++;
        NdisMSetTimer(&Adapter->DiagTimer, 300);
    }
    else
    {
        if (Adapter->IsPchLan)
            KbdSetLeds(0);
    }
}

/* Arm the diagnostic: fire once ~8 s after init (enough time for link-up and for
 * the stack to have attempted DHCP/ARP), then it self-re-arms to play the code. */
VOID NTAPI
NICStartLinkDiag(IN PE1000_ADAPTER Adapter)
{
    Adapter->DiagBuilt = FALSE;
    Adapter->DiagLen = 0;
    Adapter->DiagIdx = 0;
    NdisMInitializeTimer(&Adapter->DiagTimer, Adapter->AdapterHandle,
                         (PNDIS_TIMER_FUNCTION)NICDiagTimerFunc, Adapter);
    NdisMSetTimer(&Adapter->DiagTimer, 8000);
}

static ULONG PacketFilterToMask(ULONG PacketFilter)
{
    ULONG FilterMask = 0;

    if (PacketFilter & NDIS_PACKET_TYPE_ALL_MULTICAST)
    {
        /* Multicast Promiscuous Enabled */
        FilterMask |= E1000_RCTL_MPE;
    }
    if (PacketFilter & NDIS_PACKET_TYPE_PROMISCUOUS)
    {
        /* Unicast Promiscuous Enabled */
        FilterMask |= E1000_RCTL_UPE;
        /* Multicast Promiscuous Enabled */
        FilterMask |= E1000_RCTL_MPE;
    }
    if (PacketFilter & NDIS_PACKET_TYPE_MAC_FRAME)
    {
        /* Pass MAC Control Frames */
        FilterMask |= E1000_RCTL_PMCF;
    }
    if (PacketFilter & NDIS_PACKET_TYPE_BROADCAST)
    {
        /* Broadcast Accept Mode */
        FilterMask |= E1000_RCTL_BAM;
    }

    return FilterMask;
}

static ULONG RcvBufAllocationSize(E1000_RCVBUF_SIZE BufSize)
{
    static ULONG PredefSizes[4] = {
        2048, 1024, 512, 256,
    };
    ULONG Size;

    Size = PredefSizes[BufSize & E1000_RCVBUF_INDEXMASK];
    if (BufSize & E1000_RCVBUF_RESERVED)
    {
        ASSERT(BufSize != 2048);
        Size *= 16;
    }
    return Size;
}

static ULONG RcvBufRegisterMask(E1000_RCVBUF_SIZE BufSize)
{
    ULONG Mask = 0;

    Mask |= BufSize & E1000_RCVBUF_INDEXMASK;
    Mask <<= E1000_RCTL_BSIZE_SHIFT;
    if (BufSize & E1000_RCVBUF_RESERVED)
        Mask |= E1000_RCTL_BSEX;

    return Mask;
}

static BOOLEAN E1000ReadMdic(IN PE1000_ADAPTER Adapter, IN ULONG PhyAddr, IN ULONG Address, USHORT *Result)
{
    ULONG ResultAddress;
    ULONG Mdic;
    UINT n;

    Mdic = (Address << E1000_MDIC_REGADD_SHIFT);
    Mdic |= (PhyAddr << E1000_MDIC_PHYADD_SHIFT);
    Mdic |= E1000_MDIC_OP_READ;
    E1000WriteUlong(Adapter, E1000_REG_MDIC, Mdic);

    for (n = 0; n < MAX_PHY_READ_ATTEMPTS; n++)
    {
        NdisStallExecution(50);
        E1000ReadUlong(Adapter, E1000_REG_MDIC, &Mdic);
        if (Mdic & E1000_MDIC_R)
            break;
    }
    if (!(Mdic & E1000_MDIC_R))
    {
        NDIS_DbgPrint(MIN_TRACE, ("MDI Read incomplete\n"));
        return FALSE;
    }
    if (Mdic & E1000_MDIC_E)
    {
        NDIS_DbgPrint(MIN_TRACE, ("MDI Read error\n"));
        return FALSE;
    }

    ResultAddress = (Mdic >> E1000_MDIC_REGADD_SHIFT) & MAX_PHY_REG_ADDRESS;

    if (ResultAddress!= Address)
    {
        /* Add locking? */
        NDIS_DbgPrint(MIN_TRACE, ("MDI Read got wrong address (%d instead of %d)\n",
                                  ResultAddress, Address));
        return FALSE;
    }
    *Result = (USHORT) Mdic;
    return TRUE;
}

static BOOLEAN E1000WriteMdic(IN PE1000_ADAPTER Adapter, IN ULONG PhyAddr, IN ULONG Address, USHORT Value)
{
    ULONG Mdic;
    UINT n;

    Mdic = (ULONG)Value;
    Mdic |= (Address << E1000_MDIC_REGADD_SHIFT);
    Mdic |= (PhyAddr << E1000_MDIC_PHYADD_SHIFT);
    Mdic |= E1000_MDIC_OP_WRITE;
    E1000WriteUlong(Adapter, E1000_REG_MDIC, Mdic);

    for (n = 0; n < MAX_PHY_READ_ATTEMPTS; n++)
    {
        NdisStallExecution(50);
        E1000ReadUlong(Adapter, E1000_REG_MDIC, &Mdic);
        if (Mdic & E1000_MDIC_R)
            break;
    }
    if (!(Mdic & E1000_MDIC_R) || (Mdic & E1000_MDIC_E))
        return FALSE;
    return TRUE;
}

/* Is there a PHY answering at this MDIC address? Reads the two ID registers; a real
 * PHY returns a plausible (non-zero, non-all-ones) identifier. Pure reads - safe. */
static BOOLEAN PhyProbe(IN PE1000_ADAPTER Adapter, IN ULONG PhyAddr, OUT ULONG *PhyId)
{
    USHORT Id1 = 0, Id2 = 0;

    *PhyId = 0;
    if (!E1000ReadMdic(Adapter, PhyAddr, PHY_REG_ID1, &Id1))
        return FALSE;
    E1000ReadMdic(Adapter, PhyAddr, PHY_REG_ID2, &Id2);
    *PhyId = ((ULONG)Id1 << 16) | (ULONG)Id2;

    return (Id1 != 0x0000 && Id1 != 0xFFFF);
}

/* Bring the copper PHY link up. The 82540EM does this itself via the MAC's ASDE from
 * its integrated PHY; the i217's external PHY must be driven over MDIC. We do NOT
 * touch the EXTCNF_CTRL semaphore here - on the real i217 that both failed to reach
 * the PHY and left the device unbindable, and with the ME neutered raw MDIC should
 * suffice. All PHY reads are non-destructive; we only (re)start auto-negotiation
 * once we've confirmed a PHY actually answers, and only on the i217. */
VOID
NTAPI
NICSetupPhyLink(
    IN PE1000_ADAPTER Adapter)
{
    ULONG PhyId = 0;
    USHORT Ctrl = 0;

    Adapter->Phy1Ok = PhyProbe(Adapter, 1, &PhyId);
    if (Adapter->Phy1Ok) Adapter->PhyId = PhyId;

    Adapter->Phy2Ok = PhyProbe(Adapter, 2, &PhyId);
    if (Adapter->Phy2Ok && !Adapter->Phy1Ok) Adapter->PhyId = PhyId;

    Adapter->PhyReachable = Adapter->Phy1Ok || Adapter->Phy2Ok;
    Adapter->PhyAddr = Adapter->Phy1Ok ? 1 : (Adapter->Phy2Ok ? 2 : 0);

    SerStr("PHY probe: @1=");   SerStr(Adapter->Phy1Ok ? "1" : "0");
    SerStr(" @2=");             SerStr(Adapter->Phy2Ok ? "1" : "0");
    SerStr(" id=");             SerHex(Adapter->PhyId);
    SerStr("\n");

    /* i217 only: power the PHY up and (re)start auto-negotiation at the address
     * that answered. Standard MII, non-harmful even if link was already fine. */
    if (Adapter->IsPchLan && Adapter->PhyAddr != 0)
    {
        if (E1000ReadMdic(Adapter, Adapter->PhyAddr, PHY_REG_CONTROL, &Ctrl))
        {
            Ctrl &= ~MII_CR_POWER_DOWN;
            Ctrl |= (MII_CR_AUTO_NEG_EN | MII_CR_RESTART_AUTO_NEG);
            E1000WriteMdic(Adapter, Adapter->PhyAddr, PHY_REG_CONTROL, Ctrl);
        }
    }
}


static BOOLEAN E1000ReadEeprom(IN PE1000_ADAPTER Adapter, IN UCHAR Address, USHORT *Result)
{
    ULONG Value;
    UINT n;

    E1000WriteUlong(Adapter, E1000_REG_EERD, E1000_EERD_START | ((UINT)Address << E1000_EERD_ADDR_SHIFT));

    for (n = 0; n < MAX_EEPROM_READ_ATTEMPTS; ++n)
    {
        NdisStallExecution(5);

        E1000ReadUlong(Adapter, E1000_REG_EERD, &Value);

        if (Value & E1000_EERD_DONE)
            break;
    }
    if (!(Value & E1000_EERD_DONE))
    {
        NDIS_DbgPrint(MIN_TRACE, ("EEPROM Read incomplete\n"));
        return FALSE;
    }
    *Result = (USHORT)(Value >> E1000_EERD_DATA_SHIFT);
    return TRUE;
}

BOOLEAN E1000ValidateNvmChecksum(IN PE1000_ADAPTER Adapter)
{
    USHORT Checksum = 0, Data;
    UINT n;

    /* 5.6.35 Checksum Word Calculation (Word 3Fh) */
    for (n = 0; n <= E1000_NVM_REG_CHECKSUM; n++)
    {
        if (!E1000ReadEeprom(Adapter, n, &Data))
        {
            return FALSE;
        }
        Checksum += Data;
    }

    if (Checksum != NVM_MAGIC_SUM)
    {
        NDIS_DbgPrint(MIN_TRACE, ("EEPROM has an invalid checksum of 0x%x\n", (ULONG)Checksum));
        return FALSE;
    }

    return TRUE;
}


BOOLEAN
NTAPI
NICRecognizeHardware(
    IN PE1000_ADAPTER Adapter)
{
    UINT n;
    NDIS_DbgPrint(MAX_TRACE, ("Called.\n"));

    if (Adapter->VendorID != HW_VENDOR_INTEL)
    {
        NDIS_DbgPrint(MIN_TRACE, ("Unknown vendor: 0x%x\n", Adapter->VendorID));
        return FALSE;
    }

    for (n = 0; n < ARRAYSIZE(SupportedDevices); ++n)
    {
        if (SupportedDevices[n] == Adapter->DeviceID)
        {
            Adapter->IsPchLan = IsPchLanDevice(Adapter->DeviceID);
            return TRUE;
        }
    }

    NDIS_DbgPrint(MIN_TRACE, ("Unknown device: 0x%x\n", Adapter->DeviceID));

    return FALSE;
}

NDIS_STATUS
NTAPI
NICInitializeAdapterResources(
    IN PE1000_ADAPTER Adapter,
    IN PNDIS_RESOURCE_LIST ResourceList)
{
    UINT n;
    NDIS_DbgPrint(MAX_TRACE, ("Called.\n"));

    for (n = 0; n < ResourceList->Count; n++)
    {
        PCM_PARTIAL_RESOURCE_DESCRIPTOR ResourceDescriptor = ResourceList->PartialDescriptors + n;

        switch (ResourceDescriptor->Type)
        {
        case CmResourceTypePort:
            ASSERT(Adapter->IoPortAddress == 0);
            ASSERT(ResourceDescriptor->u.Port.Start.HighPart == 0);

            Adapter->IoPortAddress = ResourceDescriptor->u.Port.Start.LowPart;
            Adapter->IoPortLength = ResourceDescriptor->u.Port.Length;

            NDIS_DbgPrint(MID_TRACE, ("I/O port range is %p to %p\n",
                                      Adapter->IoPortAddress,
                                      Adapter->IoPortAddress + Adapter->IoPortLength));
            break;
        case CmResourceTypeInterrupt:
            ASSERT(Adapter->InterruptVector == 0);
            ASSERT(Adapter->InterruptLevel == 0);

            Adapter->InterruptVector = ResourceDescriptor->u.Interrupt.Vector;
            Adapter->InterruptLevel = ResourceDescriptor->u.Interrupt.Level;
            Adapter->InterruptShared = (ResourceDescriptor->ShareDisposition == CmResourceShareShared);
            Adapter->InterruptFlags = ResourceDescriptor->Flags;

            NDIS_DbgPrint(MID_TRACE, ("IRQ vector is %d\n", Adapter->InterruptVector));
            break;
        case CmResourceTypeMemory:
            /* Internal registers and memories (including PHY) */
            if (ResourceDescriptor->u.Memory.Length ==  (128 * 1024))
            {
                ASSERT(Adapter->IoAddress.LowPart == 0);
                ASSERT(ResourceDescriptor->u.Port.Start.HighPart == 0);


                Adapter->IoAddress.QuadPart = ResourceDescriptor->u.Memory.Start.QuadPart;
                Adapter->IoLength = ResourceDescriptor->u.Memory.Length;
                NDIS_DbgPrint(MID_TRACE, ("Memory range is %I64x to %I64x\n",
                                          Adapter->IoAddress.QuadPart,
                                          Adapter->IoAddress.QuadPart + Adapter->IoLength));
            }
            break;

        default:
            NDIS_DbgPrint(MIN_TRACE, ("Unrecognized resource type: 0x%x\n", ResourceDescriptor->Type));
            break;
        }
    }

    /* The PCH LAN does its reset over MMIO and never uses the I/O BAR, so don't
     * require one for it (Win98 may not assign it). MMIO + IRQ are mandatory. */
    if (Adapter->IoAddress.QuadPart == 0 || Adapter->InterruptVector == 0 ||
        (!Adapter->IsPchLan && Adapter->IoPortAddress == 0))
    {
        NDIS_DbgPrint(MIN_TRACE, ("Adapter didn't receive enough resources\n"));
        return NDIS_STATUS_RESOURCES;
    }

    return NDIS_STATUS_SUCCESS;
}

NDIS_STATUS
NTAPI
NICAllocateIoResources(
    IN PE1000_ADAPTER Adapter)
{
    NDIS_STATUS Status;
    ULONG AllocationSize;
    UINT n;

    NDIS_DbgPrint(MAX_TRACE, ("Called.\n"));

    /* Only claim the I/O BAR if the bus gave us one. The PCH LAN path never touches
     * it (MMIO reset), so a missing I/O BAR must not fail init. */
    if (Adapter->IoPortAddress != 0)
    {
        Status = NdisMRegisterIoPortRange((PVOID*)&Adapter->IoPort,
                                          Adapter->AdapterHandle,
                                          Adapter->IoPortAddress,
                                          Adapter->IoPortLength);
        if (Status != NDIS_STATUS_SUCCESS)
        {
            NDIS_DbgPrint(MIN_TRACE, ("Unable to register IO port range (0x%x)\n", Status));
            return NDIS_STATUS_RESOURCES;
        }
    }

    Status = NdisMMapIoSpace((PVOID*)&Adapter->IoBase,
                             Adapter->AdapterHandle,
                             Adapter->IoAddress,
                             Adapter->IoLength);


    NdisMAllocateSharedMemory(Adapter->AdapterHandle,
                              sizeof(E1000_TRANSMIT_DESCRIPTOR) * NUM_TRANSMIT_DESCRIPTORS,
                              FALSE,
                              (PVOID*)&Adapter->TransmitDescriptors,
                              &Adapter->TransmitDescriptorsPa);
    if (Adapter->TransmitDescriptors == NULL)
    {
        NDIS_DbgPrint(MIN_TRACE, ("Unable to allocate transmit descriptors\n"));
        return NDIS_STATUS_RESOURCES;
    }

    for (n = 0; n < NUM_TRANSMIT_DESCRIPTORS; ++n)
    {
        PE1000_TRANSMIT_DESCRIPTOR Descriptor = Adapter->TransmitDescriptors + n;
        Descriptor->Address = 0;
        Descriptor->Length = 0;
    }

    /* TX bounce buffers (Win9x busmaster: we copy packets here and DMA from here,
     * since NdisMInitializeScatterGatherDma is unavailable on Win98). */
    NdisMAllocateSharedMemory(Adapter->AdapterHandle,
                              TRANSMIT_BUFFER_ENTRY_SIZE * NUM_TRANSMIT_DESCRIPTORS,
                              FALSE,
                              (PVOID*)&Adapter->TransmitBuffer,
                              &Adapter->TransmitBufferPa);
    if (Adapter->TransmitBuffer == NULL)
    {
        NDIS_DbgPrint(MIN_TRACE, ("Unable to allocate transmit buffers\n"));
        return NDIS_STATUS_RESOURCES;
    }

    NdisMAllocateSharedMemory(Adapter->AdapterHandle,
                              sizeof(E1000_RECEIVE_DESCRIPTOR) * NUM_RECEIVE_DESCRIPTORS,
                              FALSE,
                              (PVOID*)&Adapter->ReceiveDescriptors,
                              &Adapter->ReceiveDescriptorsPa);
    if (Adapter->ReceiveDescriptors == NULL)
    {
        NDIS_DbgPrint(MIN_TRACE, ("Unable to allocate receive descriptors\n"));
        return NDIS_STATUS_RESOURCES;
    }

    AllocationSize = RcvBufAllocationSize(Adapter->ReceiveBufferType);
    ASSERT(Adapter->ReceiveBufferEntrySize == 0 || Adapter->ReceiveBufferEntrySize == AllocationSize);
    Adapter->ReceiveBufferEntrySize = AllocationSize;

    NdisMAllocateSharedMemory(Adapter->AdapterHandle,
                              Adapter->ReceiveBufferEntrySize * NUM_RECEIVE_DESCRIPTORS,
                              FALSE,
                              (PVOID*)&Adapter->ReceiveBuffer,
                              &Adapter->ReceiveBufferPa);

    if (Adapter->ReceiveBuffer == NULL)
    {
        NDIS_DbgPrint(MIN_TRACE, ("Unable to allocate receive buffer\n"));
        return NDIS_STATUS_RESOURCES;
    }

    for (n = 0; n < NUM_RECEIVE_DESCRIPTORS; ++n)
    {
        PE1000_RECEIVE_DESCRIPTOR Descriptor = Adapter->ReceiveDescriptors + n;

        RtlZeroMemory(Descriptor, sizeof(*Descriptor));
        Descriptor->Address = Adapter->ReceiveBufferPa.QuadPart + n * Adapter->ReceiveBufferEntrySize;
    }

    return NDIS_STATUS_SUCCESS;
}

NDIS_STATUS
NTAPI
NICRegisterInterrupts(
    IN PE1000_ADAPTER Adapter)
{
    NDIS_STATUS Status;
    NDIS_DbgPrint(MAX_TRACE, ("Called.\n"));

    Status = NdisMRegisterInterrupt(&Adapter->Interrupt,
                                    Adapter->AdapterHandle,
                                    Adapter->InterruptVector,
                                    Adapter->InterruptLevel,
                                    TRUE, // We always want ISR calls
                                    Adapter->InterruptShared,
                                    (Adapter->InterruptFlags & CM_RESOURCE_INTERRUPT_LATCHED) ?
                                    NdisInterruptLatched : NdisInterruptLevelSensitive);

    if (Status == NDIS_STATUS_SUCCESS)
    {
        Adapter->InterruptRegistered = TRUE;
    }

    return Status;
}

NDIS_STATUS
NTAPI
NICUnregisterInterrupts(
    IN PE1000_ADAPTER Adapter)
{
    NDIS_DbgPrint(MAX_TRACE, ("Called.\n"));

    if (Adapter->InterruptRegistered)
    {
        NdisMDeregisterInterrupt(&Adapter->Interrupt);
        Adapter->InterruptRegistered = FALSE;
    }

    return NDIS_STATUS_SUCCESS;
}

NDIS_STATUS
NTAPI
NICReleaseIoResources(
    IN PE1000_ADAPTER Adapter)
{
    NDIS_DbgPrint(MAX_TRACE, ("Called.\n"));

    if (Adapter->ReceiveDescriptors != NULL)
    {
        /* Disassociate our shared buffer before freeing it to avoid NIC-induced memory corruption */
        if (Adapter->IoBase)
        {
            E1000WriteUlong(Adapter, E1000_REG_RDH, 0);
            E1000WriteUlong(Adapter, E1000_REG_RDT, 0);
        }

        NdisMFreeSharedMemory(Adapter->AdapterHandle,
                              sizeof(E1000_RECEIVE_DESCRIPTOR) * NUM_RECEIVE_DESCRIPTORS,
                              FALSE,
                              Adapter->ReceiveDescriptors,
                              Adapter->ReceiveDescriptorsPa);

        Adapter->ReceiveDescriptors = NULL;
    }

    if (Adapter->ReceiveBuffer != NULL)
    {
        NdisMFreeSharedMemory(Adapter->AdapterHandle,
                              Adapter->ReceiveBufferEntrySize * NUM_RECEIVE_DESCRIPTORS,
                              FALSE,
                              Adapter->ReceiveBuffer,
                              Adapter->ReceiveBufferPa);

        Adapter->ReceiveBuffer = NULL;
        Adapter->ReceiveBufferEntrySize = 0;
    }


    if (Adapter->TransmitDescriptors != NULL)
    {
        /* Disassociate our shared buffer before freeing it to avoid NIC-induced memory corruption */
        if (Adapter->IoBase)
        {
            E1000WriteUlong(Adapter, E1000_REG_TDH, 0);
            E1000WriteUlong(Adapter, E1000_REG_TDT, 0);
        }

        NdisMFreeSharedMemory(Adapter->AdapterHandle,
                              sizeof(E1000_TRANSMIT_DESCRIPTOR) * NUM_TRANSMIT_DESCRIPTORS,
                              FALSE,
                              Adapter->TransmitDescriptors,
                              Adapter->TransmitDescriptorsPa);

        Adapter->TransmitDescriptors = NULL;
    }

    if (Adapter->TransmitBuffer)
    {
        NdisMFreeSharedMemory(Adapter->AdapterHandle,
                              TRANSMIT_BUFFER_ENTRY_SIZE * NUM_TRANSMIT_DESCRIPTORS,
                              FALSE,
                              (PVOID)Adapter->TransmitBuffer,
                              Adapter->TransmitBufferPa);

        Adapter->TransmitBuffer = NULL;
    }



    if (Adapter->IoPort)
    {
        NdisMDeregisterIoPortRange(Adapter->AdapterHandle,
                                   Adapter->IoPortAddress,
                                   Adapter->IoPortLength,
                                   Adapter->IoPort);
    }

    if (Adapter->IoBase)
    {
        NdisMUnmapIoSpace(Adapter->AdapterHandle, Adapter->IoBase, Adapter->IoLength);
    }


    return NDIS_STATUS_SUCCESS;
}


NDIS_STATUS
NTAPI
NICPowerOn(
    IN PE1000_ADAPTER Adapter)
{
    NDIS_STATUS Status;
    NDIS_DbgPrint(MAX_TRACE, ("Called.\n"));

    Status = NICSoftReset(Adapter);
    if (Status != NDIS_STATUS_SUCCESS)
    {
        return Status;
    }

    /* The PCH LAN (I217/I218) NVM is a flash shadow accessed very differently from
     * the 8254x EEPROM, and with the ME neutered (me_cleaner) the checksum region
     * may not validate. We read the MAC straight from RAL0/RAH0 instead, so skip
     * the checksum entirely for these parts. */
    if (!Adapter->IsPchLan && !E1000ValidateNvmChecksum(Adapter))
    {
        return NDIS_STATUS_INVALID_DATA;
    }

    return NDIS_STATUS_SUCCESS;
}

NDIS_STATUS
NTAPI
NICSoftReset(
    IN PE1000_ADAPTER Adapter)
{
    ULONG Value, ResetAttempts;
    NDIS_DbgPrint(MAX_TRACE, ("Called.\n"));

    NICDisableInterrupts(Adapter);
    E1000WriteUlong(Adapter, E1000_REG_RCTL, 0);
    E1000WriteUlong(Adapter, E1000_REG_TCTL, 0);
    E1000ReadUlong(Adapter, E1000_REG_CTRL, &Value);
    if (Adapter->IsPchLan)
    {
        /* PCH LAN: reset via MMIO. The I/O-port write is an 8254x erratum
         * workaround and the PCH may not even expose an I/O BAR. */
        E1000WriteUlong(Adapter, E1000_REG_CTRL, Value | E1000_CTRL_RST);
    }
    else
    {
        /* Write this using IO port, some devices cannot ack this otherwise */
        E1000WriteIoUlong(Adapter, E1000_REG_CTRL, Value | E1000_CTRL_RST);
    }


    for (ResetAttempts = 0; ResetAttempts < MAX_RESET_ATTEMPTS; ResetAttempts++)
    {
        /* Wait 1us after reset (according to manual) */
        NdisStallExecution(1);
        E1000ReadUlong(Adapter, E1000_REG_CTRL, &Value);

        if (!(Value & E1000_CTRL_RST))
        {
            NDIS_DbgPrint(MAX_TRACE, ("Device is back (%u)\n", ResetAttempts));

            NICDisableInterrupts(Adapter);
            /* Clear out interrupts (the register is cleared upon read) */
            E1000ReadUlong(Adapter, E1000_REG_ICR, &Value);

            E1000ReadUlong(Adapter, E1000_REG_CTRL, &Value);
            Value &= ~(E1000_CTRL_LRST|E1000_CTRL_VME);
            Value |= (E1000_CTRL_ASDE|E1000_CTRL_SLU);
            E1000WriteUlong(Adapter, E1000_REG_CTRL, Value);

            return NDIS_STATUS_SUCCESS;
        }
    }

    NDIS_DbgPrint(MIN_TRACE, ("Device did not recover\n"));
    return NDIS_STATUS_FAILURE;
}

NDIS_STATUS
NTAPI
NICEnableTxRx(
    IN PE1000_ADAPTER Adapter)
{
    ULONG Value;

    NDIS_DbgPrint(MAX_TRACE, ("Called.\n"));
    NDIS_DbgPrint(MID_TRACE, ("Setting up transmit.\n"));

    /* Make sure the thing is disabled first. */
    E1000WriteUlong(Adapter, E1000_REG_TCTL, 0);

    /* Transmit descriptor ring buffer */
    E1000WriteUlong(Adapter, E1000_REG_TDBAH, Adapter->TransmitDescriptorsPa.HighPart);
    E1000WriteUlong(Adapter, E1000_REG_TDBAL, Adapter->TransmitDescriptorsPa.LowPart);

    /* Transmit descriptor buffer size */
    E1000WriteUlong(Adapter, E1000_REG_TDLEN, sizeof(E1000_TRANSMIT_DESCRIPTOR) * NUM_TRANSMIT_DESCRIPTORS);

    /* Transmit descriptor tail / head */
    E1000WriteUlong(Adapter, E1000_REG_TDH, 0);
    E1000WriteUlong(Adapter, E1000_REG_TDT, 0);
    Adapter->CurrentTxDesc = 0;

    /* Set up interrupt timers */
    E1000WriteUlong(Adapter, E1000_REG_TADV, 96); // value is in 1.024 of usec
    E1000WriteUlong(Adapter, E1000_REG_TIDV, 16);

    E1000WriteUlong(Adapter, E1000_REG_TCTL, E1000_TCTL_EN | E1000_TCTL_PSP);

    E1000WriteUlong(Adapter, E1000_REG_TIPG, E1000_TIPG_IPGT_DEF | E1000_TIPG_IPGR1_DEF | E1000_TIPG_IPGR2_DEF);

    NDIS_DbgPrint(MID_TRACE, ("Setting up receive.\n"));

    /* Make sure the thing is disabled first. */
    E1000WriteUlong(Adapter, E1000_REG_RCTL, 0);

    /* Receive descriptor ring buffer */
    E1000WriteUlong(Adapter, E1000_REG_RDBAH, Adapter->ReceiveDescriptorsPa.HighPart);
    E1000WriteUlong(Adapter, E1000_REG_RDBAL, Adapter->ReceiveDescriptorsPa.LowPart);

    /* Receive descriptor buffer size */
    E1000WriteUlong(Adapter, E1000_REG_RDLEN, sizeof(E1000_RECEIVE_DESCRIPTOR) * NUM_RECEIVE_DESCRIPTORS);

    /* Receive descriptor tail / head */
    E1000WriteUlong(Adapter, E1000_REG_RDH, 0);
    E1000WriteUlong(Adapter, E1000_REG_RDT, NUM_RECEIVE_DESCRIPTORS - 1);

    /* Set up interrupt timers */
    E1000WriteUlong(Adapter, E1000_REG_RADV, 96);
    E1000WriteUlong(Adapter, E1000_REG_RDTR, 16);

    /* Some defaults */
    Value = E1000_RCTL_SECRC | E1000_RCTL_EN | E1000_RCTL_BAM;

    /* Receive buffer size */
    Value |= RcvBufRegisterMask(Adapter->ReceiveBufferType);

    /* Add our current packet filter */
    Value |= PacketFilterToMask(Adapter->PacketFilter);

    E1000WriteUlong(Adapter, E1000_REG_RCTL, Value);

    return NDIS_STATUS_SUCCESS;
}

NDIS_STATUS
NTAPI
NICDisableTxRx(
    IN PE1000_ADAPTER Adapter)
{
    ULONG Value;

    NDIS_DbgPrint(MAX_TRACE, ("Called.\n"));

    E1000ReadUlong(Adapter, E1000_REG_TCTL, &Value);
    Value &= ~E1000_TCTL_EN;
    E1000WriteUlong(Adapter, E1000_REG_TCTL, Value);

    E1000ReadUlong(Adapter, E1000_REG_RCTL, &Value);
    Value &= ~E1000_RCTL_EN;
    E1000WriteUlong(Adapter, E1000_REG_RCTL, Value);

    return NDIS_STATUS_SUCCESS;
}

/* A MAC is usable as a station address if it is a real unicast address: not all
 * zero, not all 0xFF (blank flash), and not a multicast/group address (bit0). */
BOOLEAN
NTAPI
NICMacAddressIsValid(
    IN PUCHAR Mac)
{
    UINT i;
    UCHAR andAll = 0xFF, orAll = 0x00;

    for (i = 0; i < IEEE_802_ADDR_LENGTH; ++i)
    {
        andAll &= Mac[i];
        orAll  |= Mac[i];
    }
    if (orAll == 0x00) return FALSE;   /* all zero  */
    if (andAll == 0xFF) return FALSE;  /* all 0xFF  */
    if (Mac[0] & 0x01) return FALSE;   /* multicast */
    return TRUE;
}

/* Read the station MAC from RAL0/RAH0 into PermanentMacAddress. On the PCH LAN the
 * MAC is not in a readable EEPROM; coreboot programmed it into these receive-address
 * registers, so that is our source of truth. Call this BEFORE any reset. */
VOID
NTAPI
NICReadStationAddressFromRar(
    IN PE1000_ADAPTER Adapter)
{
    ULONG Ral = 0, Rah = 0;

    E1000ReadUlong(Adapter, E1000_REG_RAL, &Ral);
    E1000ReadUlong(Adapter, E1000_REG_RAH, &Rah);

    Adapter->PermanentMacAddress[0] = (UCHAR)(Ral & 0xFF);
    Adapter->PermanentMacAddress[1] = (UCHAR)((Ral >> 8) & 0xFF);
    Adapter->PermanentMacAddress[2] = (UCHAR)((Ral >> 16) & 0xFF);
    Adapter->PermanentMacAddress[3] = (UCHAR)((Ral >> 24) & 0xFF);
    Adapter->PermanentMacAddress[4] = (UCHAR)(Rah & 0xFF);
    Adapter->PermanentMacAddress[5] = (UCHAR)((Rah >> 8) & 0xFF);
}

NDIS_STATUS
NTAPI
NICGetPermanentMacAddress(
    IN PE1000_ADAPTER Adapter,
    OUT PUCHAR MacAddress)
{
    USHORT AddrWord;
    UINT n;

    NDIS_DbgPrint(MAX_TRACE, ("Called.\n"));

    if (Adapter->IsPchLan)
    {
        /* PCH LAN: the MAC lives in the receive-address registers (coreboot
         * programmed RAL0/RAH0). MiniportInitialize already captured it into
         * PermanentMacAddress *before* the reset (a reset can reload RAL0 from a
         * blank post-me_cleaner NVM). Re-read here as a fallback if that capture
         * came up empty. */
        if (!NICMacAddressIsValid(MacAddress))
        {
            NICReadStationAddressFromRar(Adapter);
        }
        /* Deliberately do NOT fail if the MAC still looks invalid: succeeding here
         * lets the adapter finish init and bind, so winipcfg shows whatever we read
         * from RAL0/RAH0 - which tells us whether the MMIO/RAR read worked at all.
         * (A zero/FF MAC won't pass traffic. */
        return NDIS_STATUS_SUCCESS;
    }

    /* Should we read from RAL/RAH first? */
    for (n = 0; n < (IEEE_802_ADDR_LENGTH / 2); ++n)
    {
        if (!E1000ReadEeprom(Adapter, (UCHAR)n, &AddrWord))
            return NDIS_STATUS_FAILURE;
        Adapter->PermanentMacAddress[n * 2 + 0] = AddrWord & 0xff;
        Adapter->PermanentMacAddress[n * 2 + 1] = (AddrWord >> 8) & 0xff;
    }

#if 0
    NDIS_DbgPrint(MIN_TRACE, ("MAC: %02x:%02x:%02x:%02x:%02x:%02x\n",
                              Adapter->PermanentMacAddress[0],
                              Adapter->PermanentMacAddress[1],
                              Adapter->PermanentMacAddress[2],
                              Adapter->PermanentMacAddress[3],
                              Adapter->PermanentMacAddress[4],
                              Adapter->PermanentMacAddress[5]));
#endif
    return NDIS_STATUS_SUCCESS;
}

NDIS_STATUS
NTAPI
NICUpdateMulticastList(
    IN PE1000_ADAPTER Adapter)
{
    UINT n;
    ULONG Ral, Rah;
    NDIS_DbgPrint(MAX_TRACE, ("Called.\n"));

    /* RA0 is the station's own unicast address. It MUST hold our MAC (with the
     * Address Valid bit) or the NIC drops every unicast frame addressed to us -
     * broadcast (e.g. DHCP) still works, which makes the bug look like "DNS/ping
     * replies never arrive". The card loads RA0 from the EEPROM at reset, but our
     * soft reset / the emulated device can leave it clear, so program it here and
     * never let the multicast list overwrite it. */
    Ral = *(ULONG *)Adapter->PermanentMacAddress;
    Rah = (*(USHORT *)&Adapter->PermanentMacAddress[4]) | E1000_RAH_AV;
    E1000WriteUlong(Adapter, E1000_REG_RAL, Ral);
    E1000WriteUlong(Adapter, E1000_REG_RAH, Rah);

    /* Multicast (and any extra unicast) addresses go in RA1..RA15. */
    for (n = 0; n < MAXIMUM_MULTICAST_ADDRESSES - 1; ++n)
    {
        ULONG Slot = n + 1;
        Ral = *(ULONG *)Adapter->MulticastList[n].MacAddress;
        Rah = *(USHORT *)&Adapter->MulticastList[n].MacAddress[4];

        if (Rah || Ral)
        {
            Rah |= E1000_RAH_AV;

            E1000WriteUlong(Adapter, E1000_REG_RAL + (8*Slot), Ral);
            E1000WriteUlong(Adapter, E1000_REG_RAH + (8*Slot), Rah);
        }
        else
        {
            E1000WriteUlong(Adapter, E1000_REG_RAH + (8*Slot), 0);
            E1000WriteUlong(Adapter, E1000_REG_RAL + (8*Slot), 0);
        }
    }

    return NDIS_STATUS_SUCCESS;
}

NDIS_STATUS
NTAPI
NICApplyPacketFilter(
    IN PE1000_ADAPTER Adapter)
{
    ULONG FilterMask;

    E1000ReadUlong(Adapter, E1000_REG_RCTL, &FilterMask);

    FilterMask &= ~E1000_RCTL_FILTER_BITS;
    FilterMask |= PacketFilterToMask(Adapter->PacketFilter);
    E1000WriteUlong(Adapter, E1000_REG_RCTL, FilterMask);

    return NDIS_STATUS_SUCCESS;
}

VOID
NTAPI
NICUpdateLinkStatus(
    IN PE1000_ADAPTER Adapter)
{
    ULONG DeviceStatus;
    SIZE_T SpeedIndex;
    static ULONG SpeedValues[] = { 10, 100, 1000, 1000 };

    NDIS_DbgPrint(MAX_TRACE, ("Called.\n"));

    E1000ReadUlong(Adapter, E1000_REG_STATUS, &DeviceStatus);
    Adapter->MediaState = (DeviceStatus & E1000_STATUS_LU) ? NdisMediaStateConnected : NdisMediaStateDisconnected;
    SpeedIndex = (DeviceStatus & E1000_STATUS_SPEEDMASK) >> E1000_STATUS_SPEEDSHIFT;
    Adapter->LinkSpeedMbps = SpeedValues[SpeedIndex];
}
