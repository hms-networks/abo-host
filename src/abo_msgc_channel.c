/*
 * SPDX-License-Identifier: LicenseRef-HMS-INT-4-Clause-1.0
 * Copyright (c) 2026 HMS Industrial Networks AB
 *
 * This file is part of the HMS Anybus ONE SDK and must only be used with
 * HMS products. See the LICENSE file in the root of the SDK for full
 * license terms.
 *
 * File:        abo_msgc_channel.c
 * Description: A msgc channel built from the generated abo_msgc_config.h
 */

#include "abo_msgc_channel.h"

#include <stddef.h>

#include "msgc/msgc_port.h"

/*******************************************************************************
** Checks of the configuration, at compile time
*******************************************************************************/

#define ABO_MSGC_STATIC_ASSERT(name, condition) typedef char abo_msgc_assert_##name[(condition) ? 1 : -1]

/*
** Every stream within what msgc is built for, with buffers of 256 to 65532
** bytes, the device's a multiple of 4.
*/
#define ABO_MSGC_CHECK_STREAM(stream, deviceRx, hostRx)                                                                \
   ABO_MSGC_STATIC_ASSERT(stream_##stream,                                                                             \
                          ((stream) >= MSGC_STREAM_FIRST) && ((stream) <= MSGC_PORT_STREAM_NUMBER_MAX) &&              \
                             ((deviceRx) >= MSGC_INITIAL_CREDIT_MIN) && ((deviceRx) <= 0xFFFCu) &&                     \
                             (((deviceRx) % 4u) == 0u) && ((hostRx) >= MSGC_INITIAL_CREDIT_MIN) &&                     \
                             ((hostRx) <= 0xFFFCu));
ABO_MSGC_STREAM_LIST(ABO_MSGC_CHECK_STREAM)
#undef ABO_MSGC_CHECK_STREAM

/* Stream 1 is in every channel: service 0 goes on it. */
#define ABO_MSGC_COUNT_STREAM_1(stream, deviceRx, hostRx) +((stream) == MSGC_STREAM_FIRST)
ABO_MSGC_STATIC_ASSERT(has_stream_1, (0 ABO_MSGC_STREAM_LIST(ABO_MSGC_COUNT_STREAM_1)) == 1);
#undef ABO_MSGC_COUNT_STREAM_1

/* The device sends its requests on even streams. */
#define ABO_MSGC_CHECK_HOST_SERVICE(service, stream)                                                                   \
   ABO_MSGC_STATIC_ASSERT(host_service_##service, (((stream) % 2u) == 0u) && ((stream) <= MSGC_PORT_STREAM_NUMBER_MAX));
ABO_MSGC_HOST_SERVICE_LIST(ABO_MSGC_CHECK_HOST_SERVICE)
#undef ABO_MSGC_CHECK_HOST_SERVICE

/*******************************************************************************
** Private services
*******************************************************************************/

/* Get Stream Configuration response: the Configuration ID, a little-endian UINT32, first. */
#define CONFIGURATION_ID_OFFSET (0u)
#define CONFIGURATION_ID_SIZE   (4u)

static uint32_t ReadLittleEndian32(const uint8_t* bytes)
{
   return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) | ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

static bool HasService(const MSGC_Service_t* services, uint8_t serviceCount, uint8_t number)
{
   uint8_t i;

   for (i = 0u; i < serviceCount; i++)
   {
      if (services[i].number == number)
      {
         return true;
      }
   }

   return false;
}

static bool IsCheckResponse(const ABO_MSGC_Channel_t* channel, const MSGC_Command_t* response)
{
   return (channel->check == ABO_MSGC_CHECK_PENDING) && (response->service == MSGC_SERVICE_CHANNEL) &&
          (response->code == MSGC_COMMAND_GET_STREAM_CONFIGURATION) && (response->sourceId == channel->checkSourceId);
}

/* Every response comes here: the check's own is taken, the others go to the application. */
static void OnResponse(void* context, const MSGC_Command_t* response)
{
   ABO_MSGC_Channel_t* channel = (ABO_MSGC_Channel_t*)context;

   if (!IsCheckResponse(channel, response))
   {
      if (channel->responseCallback != NULL)
      {
         channel->responseCallback(channel->responseContext, response);
      }
      return;
   }

   if (response->isError || (response->payloadLength < (CONFIGURATION_ID_OFFSET + CONFIGURATION_ID_SIZE)))
   {
      channel->check = ABO_MSGC_CHECK_FAILED;
      return;
   }

   channel->deviceConfigurationId = ReadLittleEndian32(&response->payload[CONFIGURATION_ID_OFFSET]);
   channel->check = (channel->deviceConfigurationId == ABO_MSGC_CONFIGURATION_ID) ? ABO_MSGC_CHECK_MATCH
                                                                                   : ABO_MSGC_CHECK_MISMATCH;
}

/*******************************************************************************
** Public services
*******************************************************************************/

MSGC_Status_t ABO_MSGC_Init(ABO_MSGC_Channel_t* channel,
                            const MSGC_Service_t* services,
                            uint8_t serviceCount,
                            MSGC_ResponseCallback_t responseCallback,
                            void* responseContext)
{
   MSGC_Config_t config;

   if ((channel == NULL) || ((services == NULL) && (serviceCount > 0u)))
   {
      return MSGC_STATUS_ERR_INVALID_PARAM;
   }

   /* The device sends requests for every service in HOST.MSGC.HSRV: the host must serve each. */
#define ABO_MSGC_REQUIRE_HOST_SERVICE(service, stream)       \
   if (!HasService(services, serviceCount, (uint8_t)(service))) \
   {                                                         \
      return MSGC_STATUS_ERR_INVALID_PARAM;                  \
   }
   ABO_MSGC_HOST_SERVICE_LIST(ABO_MSGC_REQUIRE_HOST_SERVICE)
#undef ABO_MSGC_REQUIRE_HOST_SERVICE
   (void)HasService; /* Unused when the host serves no service. */

   MSGC_PORT_SET_MEMORY(channel, 0, sizeof *channel);
   channel->check = ABO_MSGC_CHECK_NOT_DONE;
   channel->responseCallback = responseCallback;
   channel->responseContext = responseContext;

   MSGC_PORT_SET_MEMORY(&config, 0, sizeof config);

#define ABO_MSGC_SET_STREAM(stream, deviceRx, hostRx)                                    \
   config.streams[stream].rxBuffer = (uint8_t*)channel->streams.rx##stream;               \
   config.streams[stream].rxBufferSize = (uint16_t)(hostRx);                              \
   config.streams[stream].txBuffer = (uint8_t*)channel->streams.tx##stream;               \
   config.streams[stream].txBufferSize = (uint16_t)(deviceRx);
   ABO_MSGC_STREAM_LIST(ABO_MSGC_SET_STREAM)
#undef ABO_MSGC_SET_STREAM

   config.isHost = true;
   config.services = services;
   config.serviceCount = serviceCount;
   config.responseCallback = OnResponse;
   config.responseContext = channel;
   config.messageBuffer = (uint8_t*)channel->messageBuffer;
   config.messageBufferSize = (uint16_t)sizeof channel->messageBuffer;
   config.pendingRequestSlots = channel->pendingRequests;
   config.pendingRequestSlotCount = (uint8_t)ABO_MSGC_PENDING_REQUESTS;

   return MSGC_Init(&channel->state, &config);
}

ABO_MSGC_Check_t ABO_MSGC_Poll(ABO_MSGC_Channel_t* channel, bool isLinkUp)
{
   if ((channel->check == ABO_MSGC_CHECK_NOT_DONE) && isLinkUp)
   {
      /* On failure (no slot, no space yet) it stays NOT_DONE and is tried again next cycle. */
      if (MSGC_SendRequest(&channel->state, ABO_MSGC_STREAM_CHANNEL_SERVICE, MSGC_SERVICE_CHANNEL,
                           MSGC_COMMAND_GET_STREAM_CONFIGURATION, MSGC_HANDLE_NONE, NULL, 0u,
                           &channel->checkSourceId) == MSGC_STATUS_OK)
      {
         channel->check = ABO_MSGC_CHECK_PENDING;
      }
   }

   return channel->check;
}
