/*
 * SPDX-License-Identifier: LicenseRef-HMS-INT-4-Clause-1.0
 * Copyright (c) 2026 HMS Industrial Networks AB
 *
 * This file is part of the HMS Anybus ONE SDK and must only be used with
 * HMS products. See the LICENSE file in the root of the SDK for full
 * license terms.
 *
 * File:        abo_param_server.c
 * Description: Answers the ONE's Get and Set (msgc service 1) for the host's
 *              parameters
 */

#include "abo_param_server.h"

#include <stddef.h>

/*******************************************************************************
** Private services
*******************************************************************************/

/* The fields of a PARAMETER#: OBJ in bits 31..24, SLOT in 23..16, PARAM in 15..0. */
static uint8_t GetObject(uint32_t parameter)
{
   return (uint8_t)(parameter >> 24);
}

static uint8_t GetSlot(uint32_t parameter)
{
   return (uint8_t)(parameter >> 16);
}

static uint16_t GetNumber(uint32_t parameter)
{
   return (uint16_t)parameter;
}

/* Sends the response when the stream has room; else says what the service returns. */
static MSGC_Status_t Respond(MSGC_State_t* channel,
                             const MSGC_Command_t* request,
                             const uint8_t* payload,
                             uint32_t size)
{
   MSGC_Status_t status;

   if (!MSGC_CheckResponseSpace(channel, request, size, &status))
   {
      return status;
   }

   (void)MSGC_SendResponse(channel, request, MSGC_HANDLE_NONE, payload, (uint16_t)size);
   return MSGC_STATUS_OK;
}

/* Sends the error response; when it cannot go yet, asks to be handed the request again.
 * Every caller fails before any side effect, so repeating the request is safe. */
static MSGC_Status_t Fail(MSGC_State_t* channel, const MSGC_Command_t* request, uint8_t errorCode)
{
   MSGC_Status_t status = MSGC_SendErrorResponse(channel, request, errorCode, NULL, 0u);

   if ((status == MSGC_STATUS_ERR_NO_SPACE) || (status == MSGC_STATUS_ERR_NOT_OPEN))
   {
      return status;
   }

   return MSGC_STATUS_OK;
}

static MSGC_Status_t HandleGet(const ABO_PARAM_SERVER_t* server, MSGC_State_t* channel, const MSGC_Command_t* request)
{
   /* uint32_t, so that each entry and its value are 4-byte aligned for the callback. */
   uint32_t response[ABO_PARAM_SERVER_RESPONSE_MAX / 4u];
   uint8_t* bytes = (uint8_t*)response;
   uint32_t room = MSGC_GetPayloadMax(channel, request->stream);
   uint32_t offset = 0u;
   uint16_t count;
   uint16_t index;

   if (room == 0u)
   {
      /* The stream is not open: nothing has been done yet, so ask to be handed the request again. */
      return MSGC_STATUS_ERR_NOT_OPEN;
   }

   if (room > ABO_PARAM_SERVER_RESPONSE_MAX)
   {
      room = ABO_PARAM_SERVER_RESPONSE_MAX;
   }

   if (MSGC_PARAMETERSERVICE_CountGetRequestParameters(request->payload, request->payloadLength, &count) !=
       MSGC_STATUS_OK)
   {
      return Fail(channel, request, MSGC_ERROR_INVALID_LENGTH);
   }

   for (index = 0u; index < count; index++)
   {
      uint32_t parameter = MSGC_PARAMETERSERVICE_ReadGetRequestParameter(request->payload, index);
      uint8_t* entry = &bytes[offset];
      uint8_t status;
      uint16_t size = 0u;
      uint32_t valueRoom;

      /* Every entry needs its header, even for a parameter that fails. */
      if (offset + MSGC_PARAMETERSERVICE_CalculateGetResponseEntrySize(0u) > room)
      {
         return Fail(channel, request, MSGC_ERROR_RESPONSE_TOO_LONG);
      }

      valueRoom = room - offset - MSGC_PARAMETERSERVICE_GET_RESPONSE_VALUE_OFFSET;

      status = server->callbacks.get(server->callbacks.context,
                                     GetObject(parameter),
                                     GetSlot(parameter),
                                     GetNumber(parameter),
                                     entry + MSGC_PARAMETERSERVICE_GET_RESPONSE_VALUE_OFFSET,
                                     (uint16_t)valueRoom,
                                     &size);

      if ((status != MSGC_PARAMETERSERVICE_STATUS_OK) || (size > valueRoom))
      {
         /* A size beyond the room is the callback's mistake: report it as that parameter's failure. */
         if (status == MSGC_PARAMETERSERVICE_STATUS_OK)
         {
            status = MSGC_PARAMETERSERVICE_STATUS_ERROR_OTHER;
         }

         size = 0u;
      }

      if (offset + MSGC_PARAMETERSERVICE_CalculateGetResponseEntrySize(size) > room)
      {
         return Fail(channel, request, MSGC_ERROR_RESPONSE_TOO_LONG);
      }

      offset += MSGC_PARAMETERSERVICE_WriteGetResponseEntry(entry, status, size);
   }

   return Respond(channel, request, bytes, offset);
}

static MSGC_Status_t HandleSet(const ABO_PARAM_SERVER_t* server, MSGC_State_t* channel, const MSGC_Command_t* request)
{
   uint8_t response[ABO_PARAM_SERVER_RESPONSE_MAX];
   MSGC_PARAMETERSERVICE_SetRequestEntry_t entry;
   MSGC_Status_t status;
   uint16_t count;
   uint16_t index;
   uint16_t offset;
   uint16_t next;

   /* Reads and checks every entry. */
   if (MSGC_PARAMETERSERVICE_CountSetRequestEntries(request->payload, request->payloadLength, &count) !=
       MSGC_STATUS_OK)
   {
      return Fail(channel, request, MSGC_ERROR_INVALID_LENGTH);
   }

   if (MSGC_PARAMETERSERVICE_CalculateSetResponseSize(count) > sizeof response)
   {
      return Fail(channel, request, MSGC_ERROR_RESPONSE_TOO_LONG);
   }

   /* Setting has side effects: be sure of the room before the first callback. */
   if (!MSGC_CheckResponseSpace(channel, request, MSGC_PARAMETERSERVICE_CalculateSetResponseSize(count), &status))
   {
      return status;
   }

   for (index = 0u, offset = 0u; index < count; index++, offset = next)
   {
      (void)MSGC_PARAMETERSERVICE_ReadSetRequestEntry(request->payload, request->payloadLength, offset, &entry, &next);
      response[index] = server->callbacks.set(server->callbacks.context,
                                              GetObject(entry.parameter),
                                              GetSlot(entry.parameter),
                                              GetNumber(entry.parameter),
                                              entry.value,
                                              entry.valueSize);
   }

   (void)MSGC_SendResponse(channel, request, MSGC_HANDLE_NONE, response, (uint16_t)count);
   return MSGC_STATUS_OK;
}

static MSGC_Status_t HandleRequest(void* context, MSGC_State_t* channel, const MSGC_Command_t* request)
{
   const ABO_PARAM_SERVER_t* server = (const ABO_PARAM_SERVER_t*)context;

   switch (request->code)
   {
      case MSGC_PARAMETERSERVICE_COMMAND_GET:
         return HandleGet(server, channel, request);

      case MSGC_PARAMETERSERVICE_COMMAND_SET:
         return HandleSet(server, channel, request);

      default:
         return Fail(channel, request, MSGC_ERROR_COMMAND_NOT_SUPPORTED);
   }
}

/*******************************************************************************
** Public services
*******************************************************************************/

void ABO_PARAM_SERVER_Init(ABO_PARAM_SERVER_t* server, const ABO_PARAM_SERVER_Callbacks_t* callbacks)
{
   server->callbacks = *callbacks;
   server->service.number = MSGC_PARAMETERSERVICE_SERVICE;
   server->service.requestCallback = HandleRequest;
   server->service.context = server;
}

const MSGC_Service_t* ABO_PARAM_SERVER_Service(const ABO_PARAM_SERVER_t* server)
{
   return &server->service;
}
