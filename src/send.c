/*
 * PROJECT:     ReactOS Intel PRO/1000 Driver
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Sending packets
 * COPYRIGHT:   Copyright 2018 Mark Jansen <mark.jansen@reactos.org>
 *              Copyright 2019 Victor Perevertkin <victor.perevertkin@reactos.org>
 */

#include "nic.h"

#include <debug.h>

/* Diagnostic trace disabled (serial I/O from the send path is a stability risk). */
#define TXDBG(s) ((void)0)

static
NDIS_STATUS
NICTransmitPacket(
    _In_ PE1000_ADAPTER Adapter,
    _In_ PHYSICAL_ADDRESS PhysicalAddress,
    _In_ ULONG Length)
{
    volatile PE1000_TRANSMIT_DESCRIPTOR TransmitDescriptor;

    NDIS_DbgPrint(MAX_TRACE, ("Called.\n"));

    TransmitDescriptor = Adapter->TransmitDescriptors + Adapter->CurrentTxDesc;
    TransmitDescriptor->Address = PhysicalAddress.QuadPart;
    TransmitDescriptor->Length = Length;
    TransmitDescriptor->ChecksumOffset = 0;
    TransmitDescriptor->Command = E1000_TDESC_CMD_RS | E1000_TDESC_CMD_IFCS |
                                  E1000_TDESC_CMD_EOP | E1000_TDESC_CMD_IDE;
    TransmitDescriptor->Status = 0;
    TransmitDescriptor->ChecksumStartField = 0;
    TransmitDescriptor->Special = 0;

    Adapter->CurrentTxDesc = (Adapter->CurrentTxDesc + 1) % NUM_TRANSMIT_DESCRIPTORS;

    E1000WriteUlong(Adapter, E1000_REG_TDT, Adapter->CurrentTxDesc);

    if (Adapter->CurrentTxDesc == Adapter->LastTxDesc)
    {
        NDIS_DbgPrint(MID_TRACE, ("All TX descriptors are full now\n"));
        Adapter->TxFull = TRUE;
    }

    return NDIS_STATUS_SUCCESS;
}

NDIS_STATUS
NTAPI
MiniportSend(
    _In_ NDIS_HANDLE MiniportAdapterContext,
    _In_ PNDIS_PACKET Packet,
    _In_ UINT Flags)
{
    PE1000_ADAPTER Adapter = (PE1000_ADAPTER)MiniportAdapterContext;
    PNDIS_BUFFER CurrentBuffer;
    PVOID BufferVa;
    UINT BufferLen, PhysBufCount, BufCount, TotalLength, Copied;
    PHYSICAL_ADDRESS BufferPa;
    PUCHAR Dest;
    NDIS_STATUS Status;

    /* No free TX descriptor/bounce-buffer slot right now: ask NDIS to retry. */
    if (Adapter->TxFull)
    {
        return NDIS_STATUS_RESOURCES;
    }

    /* Win9x busmaster: copy the packet's buffer chain into this descriptor's
     * shared-memory bounce buffer and DMA from there (no scatter/gather). */
    NdisQueryPacket(Packet, &PhysBufCount, &BufCount, &CurrentBuffer, &TotalLength);
    if (TotalLength == 0 || TotalLength > MAXIMUM_FRAME_SIZE)
    {
        NDIS_DbgPrint(MIN_TRACE, ("Bad packet length %u\n", TotalLength));
        return NDIS_STATUS_FAILURE;
    }

    Dest = (PUCHAR)Adapter->TransmitBuffer + Adapter->CurrentTxDesc * TRANSMIT_BUFFER_ENTRY_SIZE;
    Copied = 0;
    while (CurrentBuffer != NULL)
    {
        NdisQueryBuffer(CurrentBuffer, &BufferVa, &BufferLen);
        if (BufferLen == 0)
        {
            /* Zero-length buffers (common NDIS trailer/padding) carry no data and
             * may report a NULL VA - just skip them. */
            NdisGetNextBuffer(CurrentBuffer, &CurrentBuffer);
            continue;
        }
        if (BufferVa == NULL)
        {
            return NDIS_STATUS_FAILURE;
        }
        if (Copied + BufferLen > TRANSMIT_BUFFER_ENTRY_SIZE)
            BufferLen = TRANSMIT_BUFFER_ENTRY_SIZE - Copied;
        NdisMoveMemory(Dest + Copied, BufferVa, BufferLen);
        Copied += BufferLen;
        NdisGetNextBuffer(CurrentBuffer, &CurrentBuffer);
    }

    BufferPa.QuadPart = Adapter->TransmitBufferPa.QuadPart +
                        Adapter->CurrentTxDesc * TRANSMIT_BUFFER_ENTRY_SIZE;

    Status = NICTransmitPacket(Adapter, BufferPa, TotalLength);
    if (Status != NDIS_STATUS_SUCCESS)
    {
        return Status;
    }

    /* Because we copied the whole frame into our own shared-memory bounce buffer
     * above, the caller's packet is already fully consumed - complete it
     * synchronously. This avoids calling NdisMSendComplete from the interrupt DPC,
     * which resets this NDIS.VXD. The TX interrupt only reclaims descriptor slots. */
    return NDIS_STATUS_SUCCESS;
}
