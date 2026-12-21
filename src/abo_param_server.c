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

#include "msgc/msgc_port.h"

/*******************************************************************************
** Constants
*******************************************************************************/

/* ABO_PARAM_SERVER_Request_t::state */
#define REQUEST_FREE      (0u)
#define REQUEST_EXECUTING (1u) /* A callback runs, or the response is being built. */
#define REQUEST_WAITING   (2u) /* A callback returned PENDING. */
#define REQUEST_SENDING   (3u) /* The response waits for room in the send queue. */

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

static uint8_t* GetResponseBytes(ABO_PARAM_SERVER_Request_t* request)
{
   return (uint8_t*)request->response;
}

/* Get: room for the value of the entry a callback is on. */
static uint32_t GetValueRoom(const ABO_PARAM_SERVER_Request_t* request)
{
   return request->room - request->responseSize - MSGC_PARAMETERSERVICE_GET_RESPONSE_VALUE_OFFSET;
}

static bool CanPend(void)
{
   return ABO_PARAM_SERVER_PENDING_MAX > 0u;
}

/* A callback's result as a status. PENDING without a place to wait, or another value above 0xFF, is ERROR_OTHER. */
static uint8_t ToStatus(uint16_t result)
{
   return (result <= 0xFFu) ? (uint8_t)result : MSGC_PARAMETERSERVICE_STATUS_ERROR_OTHER;
}

/* True when the send queue has no room yet, or the stream is not open yet. */
static bool MustSendAgain(MSGC_Status_t status)
{
   return (status == MSGC_STATUS_ERR_NO_SPACE) || (status == MSGC_STATUS_ERR_NOT_OPEN);
}

/* Answers a request before any callback; when the answer cannot go yet, asks to be handed the request again. */
static MSGC_Status_t RejectRequest(MSGC_State_t* channel, const MSGC_Command_t* command, uint8_t errorCode)
{
   MSGC_Status_t status = MSGC_SendErrorResponse(channel, command, errorCode, NULL, 0u);

   return MustSendAgain(status) ? status : MSGC_STATUS_OK;
}

static MSGC_Status_t SendResponse(ABO_PARAM_SERVER_Request_t* request)
{
   if (request->errorCode != 0u)
   {
      return MSGC_SendErrorResponse(request->channel, &request->command, request->errorCode, NULL, 0u);
   }

   return MSGC_SendResponse(request->channel,
                            &request->command,
                            MSGC_HANDLE_NONE,
                            GetResponseBytes(request),
                            (uint16_t)request->responseSize);
}

/* Sends the response, and returns what the service returns to msgc. When the send queue is full,
 * ABO_PARAM_SERVER_Process() sends it later; without places to wait msgc hands the request again. */
static MSGC_Status_t FinishRequest(ABO_PARAM_SERVER_Request_t* request)
{
   MSGC_Status_t status = SendResponse(request);

   /* A status other than NO_SPACE and NOT_OPEN is final: msgc has answered a too long response with an error, or
    * the channel is in its error state. */
   if (!MustSendAgain(status))
   {
      request->state = REQUEST_FREE;
      return MSGC_STATUS_OK;
   }

#if ABO_PARAM_SERVER_PENDING_MAX > 0
   request->state = REQUEST_SENDING;
   return MSGC_STATUS_OK;
#else
   return status;
#endif
}

/* Copies the request when it may wait, as its payload is valid during the callback only, and starts its response. */
static void StoreRequest(ABO_PARAM_SERVER_Request_t* request,
                         MSGC_State_t* channel,
                         const MSGC_Command_t* command,
                         uint16_t count,
                         uint32_t room)
{
   request->channel = channel;
   request->command = *command;
#if ABO_PARAM_SERVER_PENDING_MAX > 0
   MSGC_PORT_COPY_MEMORY(request->payload, command->payload, command->payloadLength);
   request->command.payload = (const uint8_t*)request->payload;
#endif
   request->count = count;
   request->room = room;
   request->index = 0u;
   request->requestOffset = 0u;
   request->responseSize = 0u;
   request->errorCode = 0u;
   request->state = REQUEST_EXECUTING;
}

/* Writes the entry of the parameter a callback is on. False when the response gets too long. */
static bool StoreGetEntry(ABO_PARAM_SERVER_Request_t* request, uint8_t status, uint16_t size)
{
   if ((status != MSGC_PARAMETERSERVICE_STATUS_OK) || (size > GetValueRoom(request)))
   {
      /* A size beyond the room is the callback's mistake: report it as that parameter's failure. */
      if (status == MSGC_PARAMETERSERVICE_STATUS_OK)
      {
         status = MSGC_PARAMETERSERVICE_STATUS_ERROR_OTHER;
      }

      size = 0u;
   }

   if (request->responseSize + MSGC_PARAMETERSERVICE_CalculateGetResponseEntrySize(size) > request->room)
   {
      return false;
   }

   request->responseSize +=
      MSGC_PARAMETERSERVICE_WriteGetResponseEntry(&GetResponseBytes(request)[request->responseSize], status, size);
   return true;
}

/* Calls the Get callback for each entry from index on. False while one is pending, true when the response is built. */
static bool ExecuteGet(ABO_PARAM_SERVER_t* server, ABO_PARAM_SERVER_Request_t* request)
{
   for (; request->index < request->count; request->index++)
   {
      uint32_t parameter = MSGC_PARAMETERSERVICE_ReadGetRequestParameter(request->command.payload, request->index);
      uint8_t* entry = &GetResponseBytes(request)[request->responseSize];
      ABO_PARAM_SERVER_Request_t* previous = server->current;
      uint16_t result;
      uint16_t size = 0u;

      /* Every entry needs its header, even for a parameter that fails. */
      if (request->responseSize + MSGC_PARAMETERSERVICE_CalculateGetResponseEntrySize(0u) > request->room)
      {
         request->errorCode = MSGC_ERROR_RESPONSE_TOO_LONG;
         return true;
      }

      server->current = request;
      result = server->callbacks.get(server->callbacks.context,
                                     GetObject(parameter),
                                     GetSlot(parameter),
                                     GetNumber(parameter),
                                     entry + MSGC_PARAMETERSERVICE_GET_RESPONSE_VALUE_OFFSET,
                                     (uint16_t)GetValueRoom(request),
                                     &size);
      server->current = previous;

      if ((result == ABO_PARAM_SERVER_PENDING) && CanPend())
      {
         request->state = REQUEST_WAITING;
         return false;
      }

      if (!StoreGetEntry(request, ToStatus(result), size))
      {
         request->errorCode = MSGC_ERROR_RESPONSE_TOO_LONG;
         return true;
      }
   }

   return true;
}

/* Calls the Set callback for each entry from index on. False while one is pending, true when the response is built. */
static bool ExecuteSet(ABO_PARAM_SERVER_t* server, ABO_PARAM_SERVER_Request_t* request)
{
   for (; request->index < request->count; request->index++)
   {
      MSGC_PARAMETERSERVICE_SetRequestEntry_t entry;
      ABO_PARAM_SERVER_Request_t* previous = server->current;
      uint16_t result;

      (void)MSGC_PARAMETERSERVICE_ReadSetRequestEntry(request->command.payload,
                                                      request->command.payloadLength,
                                                      request->requestOffset,
                                                      &entry,
                                                      &request->requestOffset);

      server->current = request;
      result = server->callbacks.set(server->callbacks.context,
                                     GetObject(entry.parameter),
                                     GetSlot(entry.parameter),
                                     GetNumber(entry.parameter),
                                     entry.value,
                                     entry.valueSize);
      server->current = previous;

      if ((result == ABO_PARAM_SERVER_PENDING) && CanPend())
      {
         request->state = REQUEST_WAITING;
         return false;
      }

      GetResponseBytes(request)[request->index] = ToStatus(result);
   }

   request->responseSize = request->count;
   return true;
}

static bool ExecuteRequest(ABO_PARAM_SERVER_t* server, ABO_PARAM_SERVER_Request_t* request)
{
   if (request->command.code == MSGC_PARAMETERSERVICE_COMMAND_GET)
   {
      return ExecuteGet(server, request);
   }

   return ExecuteSet(server, request);
}

/* Goes on with a request after a late answer, and sends the response once it is built. */
static void ContinueRequest(ABO_PARAM_SERVER_t* server, ABO_PARAM_SERVER_Request_t* request)
{
   if (ExecuteRequest(server, request))
   {
      (void)FinishRequest(request);
   }
}

/* True when a request does not fit its copy of ABO_PARAM_SERVER_REQUEST_MAX bytes; false without places to wait, as
 * nothing is copied then. */
static bool IsTooLongToCopy(const MSGC_Command_t* command)
{
   return CanPend() && (command->payloadLength > ABO_PARAM_SERVER_REQUEST_MAX);
}

/* Checks a Get request. False when it is answered or must come again: then status is what the service returns. */
static bool CheckGet(MSGC_State_t* channel,
                     const MSGC_Command_t* command,
                     uint16_t* count,
                     uint32_t* room,
                     MSGC_Status_t* status)
{
   *room = MSGC_GetPayloadMax(channel, command->stream);

   if (*room == 0u)
   {
      /* The stream is not open: nothing has been done yet, so ask to be handed the request again. */
      *status = MSGC_STATUS_ERR_NOT_OPEN;
      return false;
   }

   if (*room > ABO_PARAM_SERVER_RESPONSE_MAX)
   {
      *room = ABO_PARAM_SERVER_RESPONSE_MAX;
   }

   if (IsTooLongToCopy(command) ||
       (MSGC_PARAMETERSERVICE_CountGetRequestParameters(command->payload, command->payloadLength, count) !=
        MSGC_STATUS_OK))
   {
      *status = RejectRequest(channel, command, MSGC_ERROR_INVALID_LENGTH);
      return false;
   }

   return true;
}

/* Checks a Set request. False when it is answered or must come again: then status is what the service returns. */
static bool CheckSet(MSGC_State_t* channel, const MSGC_Command_t* command, uint16_t* count, MSGC_Status_t* status)
{
   /* Reads and checks every entry. */
   if (IsTooLongToCopy(command) ||
       (MSGC_PARAMETERSERVICE_CountSetRequestEntries(command->payload, command->payloadLength, count) !=
        MSGC_STATUS_OK))
   {
      *status = RejectRequest(channel, command, MSGC_ERROR_INVALID_LENGTH);
      return false;
   }

   if (MSGC_PARAMETERSERVICE_CalculateSetResponseSize(*count) > ABO_PARAM_SERVER_RESPONSE_MAX)
   {
      *status = RejectRequest(channel, command, MSGC_ERROR_RESPONSE_TOO_LONG);
      return false;
   }

   /* Setting has side effects: be sure of the room before the first callback. */
   return MSGC_CheckResponseSpace(channel, command, MSGC_PARAMETERSERVICE_CalculateSetResponseSize(*count), status);
}

#if ABO_PARAM_SERVER_PENDING_MAX > 0
static ABO_PARAM_SERVER_Request_t* TakeRequest(ABO_PARAM_SERVER_t* server)
{
   uint8_t i;

   for (i = 0u; i < ABO_PARAM_SERVER_PENDING_MAX; i++)
   {
      if (server->requests[i].state == REQUEST_FREE)
      {
         return &server->requests[i];
      }
   }

   return NULL;
}
#endif

static MSGC_Status_t HandleRequest(void* context, MSGC_State_t* channel, const MSGC_Command_t* command)
{
   ABO_PARAM_SERVER_t* server = (ABO_PARAM_SERVER_t*)context;
   ABO_PARAM_SERVER_Request_t* request;
   MSGC_Status_t status = MSGC_STATUS_OK;
   uint16_t count = 0u;
   uint32_t room = 0u;
#if ABO_PARAM_SERVER_PENDING_MAX == 0
   ABO_PARAM_SERVER_Request_t local;
#endif

   switch (command->code)
   {
      case MSGC_PARAMETERSERVICE_COMMAND_GET:
         if (!CheckGet(channel, command, &count, &room, &status))
         {
            return status;
         }
         break;

      case MSGC_PARAMETERSERVICE_COMMAND_SET:
         if (!CheckSet(channel, command, &count, &status))
         {
            return status;
         }
         break;

      default:
         return RejectRequest(channel, command, MSGC_ERROR_COMMAND_NOT_SUPPORTED);
   }

#if ABO_PARAM_SERVER_PENDING_MAX > 0
   request = TakeRequest(server);

   if (request == NULL)
   {
      /* Every place holds a request: the stream waits and gets this one again. */
      return MSGC_STATUS_ERR_NO_SPACE;
   }
#else
   request = &local;
#endif

   StoreRequest(request, channel, command, count, room);

   if (!ExecuteRequest(server, request))
   {
      return MSGC_STATUS_OK;
   }

   return FinishRequest(request);
}

/* Returns the request that waits for a late answer of a callback of command code, or NULL. */
static ABO_PARAM_SERVER_Request_t* FindWaiting(ABO_PARAM_SERVER_t* server,
                                               ABO_PARAM_SERVER_Handle_t handle,
                                               uint8_t code)
{
#if ABO_PARAM_SERVER_PENDING_MAX > 0
   if ((handle < ABO_PARAM_SERVER_PENDING_MAX) && (server->requests[handle].state == REQUEST_WAITING) &&
       (server->requests[handle].command.code == code))
   {
      return &server->requests[handle];
   }
#else
   (void)server;
   (void)handle;
   (void)code;
#endif

   return NULL;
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
   server->current = NULL;
#if ABO_PARAM_SERVER_PENDING_MAX > 0
   MSGC_PORT_SET_MEMORY(server->requests, 0, sizeof server->requests);
#endif
}

const MSGC_Service_t* ABO_PARAM_SERVER_Service(const ABO_PARAM_SERVER_t* server)
{
   return &server->service;
}

ABO_PARAM_SERVER_Handle_t ABO_PARAM_SERVER_GetRequestHandle(const ABO_PARAM_SERVER_t* server)
{
#if ABO_PARAM_SERVER_PENDING_MAX > 0
   if (server->current != NULL)
   {
      return (ABO_PARAM_SERVER_Handle_t)(server->current - server->requests);
   }
#else
   (void)server;
#endif

   return ABO_PARAM_SERVER_HANDLE_NONE;
}

MSGC_Status_t ABO_PARAM_SERVER_CompleteGet(ABO_PARAM_SERVER_t* server,
                                           ABO_PARAM_SERVER_Handle_t handle,
                                           uint8_t status,
                                           const uint8_t* value,
                                           uint16_t size)
{
   ABO_PARAM_SERVER_Request_t* request = FindWaiting(server, handle, MSGC_PARAMETERSERVICE_COMMAND_GET);

   if (request == NULL)
   {
      return MSGC_STATUS_ERR_INVALID_STATE;
   }

   if ((status == MSGC_PARAMETERSERVICE_STATUS_OK) && (size > 0u) && (value == NULL))
   {
      return MSGC_STATUS_ERR_INVALID_PARAM;
   }

   if ((status == MSGC_PARAMETERSERVICE_STATUS_OK) && (size > 0u) && (size <= GetValueRoom(request)))
   {
      MSGC_PORT_COPY_MEMORY(
         &GetResponseBytes(request)[request->responseSize + MSGC_PARAMETERSERVICE_GET_RESPONSE_VALUE_OFFSET],
         value,
         size);
   }

   request->state = REQUEST_EXECUTING;

   if (StoreGetEntry(request, status, size))
   {
      request->index++;
      ContinueRequest(server, request);
   }
   else
   {
      request->errorCode = MSGC_ERROR_RESPONSE_TOO_LONG;
      (void)FinishRequest(request);
   }

   return MSGC_STATUS_OK;
}

MSGC_Status_t ABO_PARAM_SERVER_CompleteSet(ABO_PARAM_SERVER_t* server,
                                           ABO_PARAM_SERVER_Handle_t handle,
                                           uint8_t status)
{
   ABO_PARAM_SERVER_Request_t* request = FindWaiting(server, handle, MSGC_PARAMETERSERVICE_COMMAND_SET);

   if (request == NULL)
   {
      return MSGC_STATUS_ERR_INVALID_STATE;
   }

   request->state = REQUEST_EXECUTING;
   GetResponseBytes(request)[request->index] = status;
   request->index++;
   ContinueRequest(server, request);
   return MSGC_STATUS_OK;
}

void ABO_PARAM_SERVER_Process(ABO_PARAM_SERVER_t* server)
{
#if ABO_PARAM_SERVER_PENDING_MAX > 0
   uint8_t i;

   for (i = 0u; i < ABO_PARAM_SERVER_PENDING_MAX; i++)
   {
      if (server->requests[i].state == REQUEST_SENDING)
      {
         (void)FinishRequest(&server->requests[i]);
      }
   }
#else
   (void)server;
#endif
}
