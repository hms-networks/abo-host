/*
 * SPDX-License-Identifier: LicenseRef-HMS-INT-4-Clause-1.0
 * Copyright (c) 2026 HMS Industrial Networks AB
 *
 * This file is part of the HMS Anybus ONE SDK and must only be used with
 * HMS products. See the LICENSE file in the root of the SDK for full
 * license terms.
 *
 * File:        abo_msgc_channel.h
 * Description: A msgc channel built from the generated abo_msgc_config.h
 *
 * The header states the streams and the receive buffer of each side on each,
 * so the memory msgc needs follows from it: this module holds the stream
 * buffers, the message buffer and the pending request slots, and fills
 * MSGC_Config_t. The application gives only what is its own: the services it
 * serves and the callback for its responses.
 *
 * Once the link is up, it sends Get Stream Configuration and compares the
 * device's Configuration ID with ABO_MSGC_CONFIGURATION_ID. ABO_MSGC_Poll()
 * reports a mismatch, and the application then stops.
 *
 * Link independent: attach a link binding to ABO_MSGC_State(), e.g.
 * ABO_SPI_MSGC_Init(&glue, &spi, ABO_MSGC_State(&channel)).
 *
 * Use, from the thread that runs the link:
 *   static ABO_MSGC_Channel_t channel;
 *   ABO_MSGC_Init(&channel, services, serviceCount, OnResponse, NULL);
 *   ...attach the link...
 *   loop, after the link's cycle:
 *      check = ABO_MSGC_Poll(&channel, isLinkUp);
 *      if (check == ABO_MSGC_CHECK_MISMATCH) stop;
 */

#ifndef ABO_MSGC_CHANNEL_H
#define ABO_MSGC_CHANNEL_H

#include <stdbool.h>
#include <stdint.h>

#include "abo_msgc_config.h"
#include "msgc/msgc.h"

#if !defined(ABO_MSGC_CONFIGURATION_ID) || !defined(ABO_MSGC_STREAM_LIST) || !defined(ABO_MSGC_HOST_SERVICE_LIST)
#error "abo_msgc_config.h is incomplete: generate it from a configuration with a HOST.MSGC channel."
#endif

#ifndef ABO_MSGC_PORT_H
#error "Define MSGC_PORT_CONFIG_FILE as \"abo_msgc_port.h\" for every file, msgc's own too."
#endif

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Requests that may await their response at once: the check, and one of the application's. */
#ifndef ABO_MSGC_PENDING_REQUESTS
#define ABO_MSGC_PENDING_REQUESTS (2u)
#endif

/** @brief The stream of service 0, the message channel service, in every configuration. */
#define ABO_MSGC_STREAM_CHANNEL_SERVICE MSGC_STREAM_FIRST

/*******************************************************************************
** Storage sized from the configuration
*******************************************************************************/

/* uint32_t words, so every buffer is 4-byte aligned as msgc wants of the message buffer. */
#define ABO_MSGC_WORDS(bytes) (((bytes) + 3u) / 4u)

/* Per stream: what the host receives (its own receive buffer, the initial credit it gives) and what it sends
 * (at most the device's receive buffer, the longest message the device takes on the stream). */
#define ABO_MSGC_DECLARE_STREAM_STORAGE(stream, deviceRx, hostRx) \
   uint32_t rx##stream[ABO_MSGC_WORDS(hostRx)];                  \
   uint32_t tx##stream[ABO_MSGC_WORDS(deviceRx)];

typedef struct ABO_MSGC_StreamStorage
{
   ABO_MSGC_STREAM_LIST(ABO_MSGC_DECLARE_STREAM_STORAGE)
} ABO_MSGC_StreamStorage_t;

#undef ABO_MSGC_DECLARE_STREAM_STORAGE

/* Its size is the largest host receive buffer, which the message buffer must hold. */
#define ABO_MSGC_DECLARE_HOST_RX(stream, deviceRx, hostRx) uint8_t rx##stream[hostRx];
typedef union ABO_MSGC_LargestHostRx
{
   ABO_MSGC_STREAM_LIST(ABO_MSGC_DECLARE_HOST_RX)
} ABO_MSGC_LargestHostRx_t;
#undef ABO_MSGC_DECLARE_HOST_RX

/*******************************************************************************
** Public types
*******************************************************************************/

/** @brief The Configuration ID check. */
typedef enum ABO_MSGC_Check
{
   ABO_MSGC_CHECK_NOT_DONE, /**< The link is not up yet, or the request could not be sent yet. */
   ABO_MSGC_CHECK_PENDING,  /**< Get Stream Configuration sent, no response yet. */
   ABO_MSGC_CHECK_MATCH,    /**< The device runs the configuration this host was built for. */
   ABO_MSGC_CHECK_MISMATCH, /**< It does not: the host shall stop. */
   ABO_MSGC_CHECK_FAILED    /**< The device answered with an error or a short payload. */
} ABO_MSGC_Check_t;

/** @brief A channel and its memory. Large: give it static storage. The fields are internal. */
typedef struct ABO_MSGC_Channel
{
   MSGC_State_t state;
   ABO_MSGC_Check_t check;
   uint8_t checkSourceId;
   uint32_t deviceConfigurationId;
   MSGC_ResponseCallback_t responseCallback;
   void* responseContext;
   ABO_MSGC_StreamStorage_t streams;
   uint32_t messageBuffer[ABO_MSGC_WORDS(sizeof(ABO_MSGC_LargestHostRx_t))];
   MSGC_PendingRequest_t pendingRequests[ABO_MSGC_PENDING_REQUESTS];
} ABO_MSGC_Channel_t;

/*******************************************************************************
** Public services
*******************************************************************************/

/**
 * @brief Initialise the channel from abo_msgc_config.h.
 *
 * @param services          The services the host serves. Every service of ABO_MSGC_HOST_SERVICE_LIST must be among
 *                          them. They must outlive the channel.
 * @param serviceCount      Number of services.
 * @param responseCallback  Called with the responses to the application's requests; may be NULL. The response to the
 *                          check's own request is not passed on.
 * @param responseContext   Given to responseCallback.
 * @return MSGC_STATUS_OK; MSGC_STATUS_ERR_INVALID_PARAM when a service of the configuration is missing, or the
 *         error of MSGC_Init().
 */
MSGC_Status_t ABO_MSGC_Init(ABO_MSGC_Channel_t* channel,
                            const MSGC_Service_t* services,
                            uint8_t serviceCount,
                            MSGC_ResponseCallback_t responseCallback,
                            void* responseContext);

/**
 * @brief Run the Configuration ID check: call after every cycle of the link.
 *
 * Sends Get Stream Configuration once the link is up, once per run of the program.
 *
 * @param isLinkUp Whether the link binding has its link up.
 * @return The state of the check.
 */
ABO_MSGC_Check_t ABO_MSGC_Poll(ABO_MSGC_Channel_t* channel, bool isLinkUp);

/** @brief The device's Configuration ID, valid once the check is MATCH or MISMATCH. */
static inline uint32_t ABO_MSGC_DeviceConfigurationId(const ABO_MSGC_Channel_t* channel)
{
   return channel->deviceConfigurationId;
}

/** @brief The msgc channel, for the link binding and for MSGC_SendRequest() and the like. */
static inline MSGC_State_t* ABO_MSGC_State(ABO_MSGC_Channel_t* channel)
{
   return &channel->state;
}

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* ABO_MSGC_CHANNEL_H */
