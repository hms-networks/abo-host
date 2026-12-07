/*
 * SPDX-License-Identifier: LicenseRef-HMS-INT-4-Clause-1.0
 * Copyright (c) 2026 HMS Industrial Networks AB
 *
 * This file is part of the HMS Anybus ONE SDK and must only be used with
 * HMS products. See the LICENSE file in the root of the SDK for full
 * license terms.
 *
 * File:        abo_spi_msgc.h
 * Description: Glue between the Fast SPI driver (lib/abo-driver-spi) and the
 *              msgc SPI link (lib/abo-message-channel)
 *
 * The message channel area sits in both frame images at ABO_SPI_MSGC_AREA_OFFSET,
 * ABO_SPI_MSGC_AREA_SIZE bytes, as the generated abo_spi_config.h states.
 *
 * Use, from one thread:
 *   ABO_SPI_Init(&spi, &port);
 *   ABO_MSGC_Init(&channel, services, serviceCount, OnResponse, NULL);
 *   ABO_SPI_MSGC_Init(&glue, &spi, ABO_MSGC_State(&channel));
 *   loop:
 *      result = ABO_SPI_RunCycle(&spi);
 *      ABO_SPI_MSGC_AfterCycle(&glue, result);
 */

#ifndef ABO_SPI_MSGC_H
#define ABO_SPI_MSGC_H

#include <stdbool.h>
#include <stdint.h>

#include "abo_spi.h"
#include "msgc/msgc.h"
#include "msgc/msgc_spilink.h"

#ifndef ABO_SPI_MSGC_AREA_SIZE
#error "abo_spi_config.h has no message channel area: generate it from a configuration with a HOST.MSGC channel on the SPI link."
#endif

#ifndef ABO_MSGC_PORT_H
#error "Define MSGC_PORT_CONFIG_FILE as \"abo_msgc_port.h\" for every file, msgc's own too."
#endif

#if ABO_SPI_MSGC_WINDOW_SEGMENTS > MSGC_PORT_WINDOW_SEGMENTS_MAX
#error "MSGC_PORT_WINDOW_SEGMENTS_MAX is below the SPI link's window, ABO_SPI_MSGC_WINDOW_SEGMENTS."
#endif

#if ABO_SPI_MSGC_AREA_SIZE < MSGC_SPILINK_AREA_SIZE_MIN
#error "abo_spi_config.h states a message channel area below MSGC_SPILINK_AREA_SIZE_MIN."
#endif

#ifdef __cplusplus
extern "C" {
#endif

/** @brief One link between a driver handle and a msgc channel. */
typedef struct ABO_SPI_MSGC
{
   ABO_SPI_Handle_t* spi;
   MSGC_SPILINK_State_t link;
   uint8_t retransmitBuffer[ABO_SPI_MSGC_WINDOW_SEGMENTS * (ABO_SPI_MSGC_AREA_SIZE - MSGC_TRANSPORT_HEADER_SIZE)];
} ABO_SPI_MSGC_t;

/**
 * @brief Attach the SPI link to an initialised channel and compose the first area.
 *
 * Call after ABO_SPI_Init() and ABO_MSGC_Init(); ABO_SPI_Init() zeroes the images.
 *
 * @return MSGC_STATUS_OK, or the error of the link's initialisation.
 */
MSGC_Status_t ABO_SPI_MSGC_Init(ABO_SPI_MSGC_t* glue, ABO_SPI_Handle_t* spi, MSGC_State_t* channel);

/**
 * @brief Do after every ABO_SPI_RunCycle(): hand the area to the link, let msgc process what arrived, and compose the
 * area of the next frame.
 *
 * A cycle that was not due, or whose transfer failed, did not exchange a frame: nothing is received and nothing is
 * composed, so the area still waiting to be sent is not overwritten.
 */
void ABO_SPI_MSGC_AfterCycle(ABO_SPI_MSGC_t* glue, ABO_SPI_Result_t result);

/** @brief Returns whether the message channel link is up. */
static inline bool ABO_SPI_MSGC_IsLinkUp(const ABO_SPI_MSGC_t* glue)
{
   return MSGC_SPILINK_IsLinkUp(&glue->link);
}

/** @brief Copies the counters of the link. */
static inline MSGC_Status_t ABO_SPI_MSGC_GetStatistics(const ABO_SPI_MSGC_t* glue,
                                                       MSGC_SPILINK_Statistics_t* statistics)
{
   return MSGC_SPILINK_GetStatistics(&glue->link, statistics);
}

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif
