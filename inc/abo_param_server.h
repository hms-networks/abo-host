/*
 * SPDX-License-Identifier: LicenseRef-HMS-INT-4-Clause-1.0
 * Copyright (c) 2026 HMS Industrial Networks AB
 *
 * This file is part of the HMS Anybus ONE SDK and must only be used with
 * HMS products. See the LICENSE file in the root of the SDK for full
 * license terms.
 *
 * File:        abo_param_server.h
 * Description: Answers the ONE's Get and Set (msgc service 1) for the host's
 *              parameters
 *
 * The server parses the request and writes the response. It knows nothing of
 * the parameters: the application's callbacks hold the values and find the
 * parameter. The ONE checks access and the configured limits before it
 * forwards a request; a callback checks the size and what the configuration
 * cannot express. A callback returns a
 * MSGC_PARAMETERSERVICE_STATUS_*, which goes into that parameter's entry of
 * the response; one parameter failing does not stop the others.
 *
 * A callback that cannot answer at once, as the value is behind a slow path,
 * takes the request's handle with ABO_PARAM_SERVER_GetRequestHandle(),
 * returns ABO_PARAM_SERVER_PENDING and answers later with
 * ABO_PARAM_SERVER_CompleteGet() or ABO_PARAM_SERVER_CompleteSet(). Up to
 * ABO_PARAM_SERVER_PENDING_MAX requests wait at once; the others are answered
 * meanwhile. The ONE has no timeout for the response, so every PENDING must be
 * completed.
 *
 * A request that is not well formed, or a command other than Get and Set, gets
 * a msgc error response.
 *
 * Use:
 *   static ABO_PARAM_SERVER_t server;
 *   ABO_PARAM_SERVER_Init(&server, &callbacks);
 *   ABO_MSGC_Init(&channel, ABO_PARAM_SERVER_Service(&server), 1u, OnResponse, NULL);
 * The callbacks run from MSGC_Process(), in the thread that runs the link.
 * Call the Complete functions and ABO_PARAM_SERVER_Process() from that thread.
 */

#ifndef ABO_PARAM_SERVER_H
#define ABO_PARAM_SERVER_H

#include <stdint.h>

#include "msgc/msgc.h"
#include "msgc/msgc_parameterservice.h"

#ifndef ABO_MSGC_PORT_H
#error "Define MSGC_PORT_CONFIG_FILE as \"abo_msgc_port.h\" for every file, msgc's own too."
#endif

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Largest response the server builds. A larger one gets MSGC_ERROR_RESPONSE_TOO_LONG.
 *
 * A Get value can be 4 bytes less. Each place holds a response; with ABO_PARAM_SERVER_PENDING_MAX 0 it is on the
 * stack of the thread that runs the link.
 */
#ifndef ABO_PARAM_SERVER_RESPONSE_MAX
#define ABO_PARAM_SERVER_RESPONSE_MAX (256u)
#endif

/** @brief Requests that may wait for a late answer at once. 0: no late answers, and no RAM for them. */
#ifndef ABO_PARAM_SERVER_PENDING_MAX
#define ABO_PARAM_SERVER_PENDING_MAX (0u)
#endif

/**
 * @brief Largest request payload taken while ABO_PARAM_SERVER_PENDING_MAX is above 0, as each waiting request keeps
 * a copy. A larger one gets MSGC_ERROR_INVALID_LENGTH.
 */
#ifndef ABO_PARAM_SERVER_REQUEST_MAX
#define ABO_PARAM_SERVER_REQUEST_MAX (256u)
#endif

/** @brief What a callback returns to answer later. Above every MSGC_PARAMETERSERVICE_STATUS_*. */
#define ABO_PARAM_SERVER_PENDING (0x100u)

/** @brief Identifies a request that waits for a late answer. */
typedef uint8_t ABO_PARAM_SERVER_Handle_t;

/** @brief No request: ABO_PARAM_SERVER_PENDING_MAX is 0, or no callback runs. */
#define ABO_PARAM_SERVER_HANDLE_NONE (0xFFu)

/**
 * @brief Read one parameter, given by the fields of its PARAMETER# (OBJ.SLOT.PARAM).
 *
 * @param context   ABO_PARAM_SERVER_Callbacks_t::context.
 * @param object    OBJ: the parameter group, e.g. 0x0A for HPAR0.
 * @param slot      SLOT.
 * @param parameter PARAM: the parameter's number in the group.
 * @param value     Where to write the value, in the parameter's own byte order. 4-byte aligned. Valid until the
 *                  callback returns.
 * @param maxSize   Room at value.
 * @param size      Receives the value's size. Only read when OK is returned. It must be the parameter's exact size.
 * @return A MSGC_PARAMETERSERVICE_STATUS_*, or ABO_PARAM_SERVER_PENDING to answer with ABO_PARAM_SERVER_CompleteGet().
 */
typedef uint16_t (*ABO_PARAM_SERVER_GetCallback_t)(void* context,
                                                   uint8_t object,
                                                   uint8_t slot,
                                                   uint16_t parameter,
                                                   uint8_t* value,
                                                   uint16_t maxSize,
                                                   uint16_t* size);

/**
 * @brief Write one parameter, given by the fields of its PARAMETER# (OBJ.SLOT.PARAM).
 *
 * @param context   ABO_PARAM_SERVER_Callbacks_t::context.
 * @param object    OBJ: the parameter group, e.g. 0x0A for HPAR0.
 * @param slot      SLOT.
 * @param parameter PARAM: the parameter's number in the group.
 * @param value     The new value, in the parameter's own byte order. 4-byte aligned. Valid until the parameter is
 *                  answered.
 * @param size      Its size, which the callback checks.
 * @return A MSGC_PARAMETERSERVICE_STATUS_*, or ABO_PARAM_SERVER_PENDING to answer with ABO_PARAM_SERVER_CompleteSet().
 */
typedef uint16_t (*ABO_PARAM_SERVER_SetCallback_t)(void* context,
                                                   uint8_t object,
                                                   uint8_t slot,
                                                   uint16_t parameter,
                                                   const uint8_t* value,
                                                   uint16_t size);

/**
 * @brief The application's callbacks.
 *
 * Zero the whole structure before filling it in: a later release may add members, and reads a zero one as absent.
 */
typedef struct ABO_PARAM_SERVER_Callbacks
{
   ABO_PARAM_SERVER_GetCallback_t get;
   ABO_PARAM_SERVER_SetCallback_t set;
   void* context;
} ABO_PARAM_SERVER_Callbacks_t;

/** @brief A request being answered. Its members are the server's own. */
typedef struct ABO_PARAM_SERVER_Request
{
   MSGC_State_t* channel; /* The channel the request came on. */
   MSGC_Command_t command;
   uint32_t response[(ABO_PARAM_SERVER_RESPONSE_MAX + 3u) / 4u]; /* uint32_t for the 4-byte alignment of each entry. */
   uint32_t responseSize;
   uint32_t room;          /* Get: bytes the response may have. */
   uint16_t count;         /* Entries in the request. */
   uint16_t index;         /* The entry a callback is on. */
   uint16_t requestOffset; /* Set: offset in the request of the entry after it. */
   uint8_t state;
   uint8_t errorCode; /* Not 0: the response is this msgc error. */
#if ABO_PARAM_SERVER_PENDING_MAX > 0
   uint32_t payload[(ABO_PARAM_SERVER_REQUEST_MAX + 3u) / 4u]; /* The copy command.payload points at. */
#endif
} ABO_PARAM_SERVER_Request_t;

/** @brief A server. Its members are the server's own. */
typedef struct ABO_PARAM_SERVER
{
   ABO_PARAM_SERVER_Callbacks_t callbacks;
   MSGC_Service_t service;
   ABO_PARAM_SERVER_Request_t* current; /* The request whose callback runs. */
#if ABO_PARAM_SERVER_PENDING_MAX > 0
   ABO_PARAM_SERVER_Request_t requests[ABO_PARAM_SERVER_PENDING_MAX];
#endif
} ABO_PARAM_SERVER_t;

/** @brief Prepare a server. The callbacks are copied. */
void ABO_PARAM_SERVER_Init(ABO_PARAM_SERVER_t* server, const ABO_PARAM_SERVER_Callbacks_t* callbacks);

/** @brief The service to give MSGC_Config_t. It points into the server, which must outlive the channel. */
const MSGC_Service_t* ABO_PARAM_SERVER_Service(const ABO_PARAM_SERVER_t* server);

/**
 * @brief Returns the handle of the request whose callback runs, for a callback that returns PENDING.
 *
 * @return ABO_PARAM_SERVER_HANDLE_NONE outside a callback, or when ABO_PARAM_SERVER_PENDING_MAX is 0.
 */
ABO_PARAM_SERVER_Handle_t ABO_PARAM_SERVER_GetRequestHandle(const ABO_PARAM_SERVER_t* server);

/**
 * @brief Answer the Get callback that returned PENDING, after it has returned.
 *
 * The server goes on with the request's other parameters, so callbacks may run from this call.
 *
 * @param server The server.
 * @param handle From ABO_PARAM_SERVER_GetRequestHandle() in the callback.
 * @param status A MSGC_PARAMETERSERVICE_STATUS_*.
 * @param value  The value, which is copied. Only read when status is OK.
 * @param size   The value's size, which must be the parameter's exact size.
 * @return MSGC_STATUS_ERR_INVALID_STATE when no Get callback of that request is pending, MSGC_STATUS_ERR_INVALID_PARAM
 *         when value is NULL for a size above 0, else MSGC_STATUS_OK.
 */
MSGC_Status_t ABO_PARAM_SERVER_CompleteGet(ABO_PARAM_SERVER_t* server,
                                           ABO_PARAM_SERVER_Handle_t handle,
                                           uint8_t status,
                                           const uint8_t* value,
                                           uint16_t size);

/**
 * @brief Answer the Set callback that returned PENDING, after it has returned.
 *
 * The server goes on with the request's other parameters, so callbacks may run from this call.
 *
 * @param server The server.
 * @param handle From ABO_PARAM_SERVER_GetRequestHandle() in the callback.
 * @param status A MSGC_PARAMETERSERVICE_STATUS_*.
 * @return MSGC_STATUS_ERR_INVALID_STATE when no Set callback of that request is pending, else MSGC_STATUS_OK.
 */
MSGC_Status_t ABO_PARAM_SERVER_CompleteSet(ABO_PARAM_SERVER_t* server,
                                           ABO_PARAM_SERVER_Handle_t handle,
                                           uint8_t status);

/**
 * @brief Send the late responses that wait for room in the send queue.
 *
 * Call it once per cycle, after ABO_SPI_MSGC_AfterCycle(), when ABO_PARAM_SERVER_PENDING_MAX is above 0.
 */
void ABO_PARAM_SERVER_Process(ABO_PARAM_SERVER_t* server);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif
