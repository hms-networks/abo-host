/*
 * SPDX-License-Identifier: LicenseRef-HMS-INT-4-Clause-1.0
 * Copyright (c) 2026 HMS Industrial Networks AB
 *
 * This file is part of the HMS Anybus ONE SDK and must only be used with
 * HMS products. See the LICENSE file in the root of the SDK for full
 * license terms.
 *
 * File:        abo_spi_msgc.c
 * Description: Glue between the Fast SPI driver and the msgc SPI link
 */

#include "abo_spi_msgc.h"

#include <stddef.h>

/* The host composes right before each transfer. */
#define TRANSMIT_LAG (1u)

static const uint8_t* ReceivedArea(const ABO_SPI_MSGC_t* glue)
{
   return ABO_SPI_ToHostImage(glue->spi) + ABO_SPI_MSGC_AREA_OFFSET;
}

static uint8_t* AreaToSend(const ABO_SPI_MSGC_t* glue)
{
   return ABO_SPI_FromHostImage(glue->spi) + ABO_SPI_MSGC_AREA_OFFSET;
}

MSGC_Status_t ABO_SPI_MSGC_Init(ABO_SPI_MSGC_t* glue, ABO_SPI_Handle_t* spi, MSGC_State_t* channel)
{
   MSGC_SPILINK_Config_t config;
   MSGC_SPILINK_Buffers_t buffers;
   MSGC_SPILINK_Callbacks_t callbacks;
   MSGC_Status_t status;

   if ((glue == NULL) || (spi == NULL))
   {
      return MSGC_STATUS_ERR_INVALID_PARAM;
   }

   glue->spi = spi;

   config.areaSize = ABO_SPI_MSGC_AREA_SIZE;
   config.transmitLag = TRANSMIT_LAG;

   buffers.retransmitBuffer = glue->retransmitBuffer;
   buffers.retransmitBufferSize = (uint32_t)sizeof glue->retransmitBuffer;
   buffers.windowSegments = ABO_SPI_MSGC_WINDOW_SEGMENTS;

   /* MSGC_Process() runs every cycle in AfterCycle(), so nothing needs waking. */
   callbacks.wakeProcess = NULL;
   callbacks.context = NULL;

   status = MSGC_SPILINK_Init(&glue->link, &config, channel, &buffers, &callbacks);

   if (status == MSGC_STATUS_OK)
   {
      /* Down until the driver has heard from the device. */
      MSGC_SPILINK_SetPeerLost(&glue->link, !ABO_SPI_IsOnline(spi));

      /* The first frame carries the link's SYN. */
      status = MSGC_SPILINK_ComposeFrame(&glue->link, AreaToSend(glue));
   }

   return status;
}

void ABO_SPI_MSGC_AfterCycle(ABO_SPI_MSGC_t* glue, ABO_SPI_Result_t result)
{
   switch (result)
   {
      case ABO_SPI_OK:
         /* Peer state first: the area of a frame just accepted belongs to a peer that is there. */
         MSGC_SPILINK_SetPeerLost(&glue->link, !ABO_SPI_IsOnline(glue->spi));
         (void)MSGC_SPILINK_ReceiveFrame(&glue->link, ReceivedArea(glue));
         break;

      case ABO_SPI_ERR_SHORT_FRAME:
      case ABO_SPI_ERR_LAYOUT:
      case ABO_SPI_ERR_CRC:
      case ABO_SPI_ERR_IDLE:
         MSGC_SPILINK_SetPeerLost(&glue->link, !ABO_SPI_IsOnline(glue->spi));
         (void)MSGC_SPILINK_DiscardFrame(&glue->link);
         break;

      case ABO_SPI_REPEATED:
         /* Repeated frame: not reported to the link, but a transfer took place, so compose the next area. */
         MSGC_SPILINK_SetPeerLost(&glue->link, !ABO_SPI_IsOnline(glue->spi));
         (void)MSGC_SPILINK_ComposeFrame(&glue->link, AreaToSend(glue));
         return;

      case ABO_SPI_NOT_DUE:
      case ABO_SPI_ERR_TRANSFER:
      case ABO_SPI_ERR_ARGUMENT:
      default:
         /* No frame was exchanged. The peer may still have been declared lost by the timeout. */
         MSGC_SPILINK_SetPeerLost(&glue->link, !ABO_SPI_IsOnline(glue->spi));
         return;
   }

   (void)MSGC_Process(glue->link.channel);
   (void)MSGC_SPILINK_ComposeFrame(&glue->link, AreaToSend(glue));
}
