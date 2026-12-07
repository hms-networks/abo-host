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
 * A request that is not well formed, or a command other than Get and Set, gets
 * a msgc error response.
 *
 * Use:
 *   static ABO_PARAM_SERVER_t server;
 *   ABO_PARAM_SERVER_Init(&server, &callbacks);
 *   ABO_MSGC_Init(&channel, ABO_PARAM_SERVER_Service(&server), 1u, OnResponse, NULL);
 * The callbacks run from MSGC_Process(), in the thread that runs the link.
 */

#ifndef ABO_PARAM_SERVER_H
#define ABO_PARAM_SERVER_H

#include <stdint.h>

#include "msgc/msgc.h"
#include "msgc/msgc_parameterservice.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Largest response the server builds. A larger one gets MSGC_ERROR_RESPONSE_TOO_LONG. */
#define ABO_PARAM_SERVER_RESPONSE_MAX (256u)

/**
 * @brief Read one parameter, given by the fields of its PARAMETER# (OBJ.SLOT.PARAM).
 *
 * @param context   ABO_PARAM_SERVER_Callbacks_t::context.
 * @param object    OBJ: the parameter group, e.g. 0x0A for HPAR0.
 * @param slot      SLOT.
 * @param parameter PARAM: the parameter's number in the group.
 * @param value     Where to write the value, in the parameter's own byte order. 4-byte aligned.
 * @param maxSize   Room at value.
 * @param size      Receives the value's size. Only read when OK is returned. It must be the parameter's exact size.
 * @return A MSGC_PARAMETERSERVICE_STATUS_*.
 */
typedef uint8_t (*ABO_PARAM_SERVER_GetCallback_t)(void* context,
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
 * @param value     The new value, in the parameter's own byte order. 4-byte aligned.
 * @param size      Its size, which the callback checks.
 * @return A MSGC_PARAMETERSERVICE_STATUS_*.
 */
typedef uint8_t (*ABO_PARAM_SERVER_SetCallback_t)(void* context,
                                                  uint8_t object,
                                                  uint8_t slot,
                                                  uint16_t parameter,
                                                  const uint8_t* value,
                                                  uint16_t size);

typedef struct ABO_PARAM_SERVER_Callbacks
{
   ABO_PARAM_SERVER_GetCallback_t get;
   ABO_PARAM_SERVER_SetCallback_t set;
   void* context;
} ABO_PARAM_SERVER_Callbacks_t;

typedef struct ABO_PARAM_SERVER
{
   ABO_PARAM_SERVER_Callbacks_t callbacks;
   MSGC_Service_t service;
} ABO_PARAM_SERVER_t;

/** @brief Prepare a server. The callbacks are copied. */
void ABO_PARAM_SERVER_Init(ABO_PARAM_SERVER_t* server, const ABO_PARAM_SERVER_Callbacks_t* callbacks);

/** @brief The service to give MSGC_Config_t. It points into the server, which must outlive the channel. */
const MSGC_Service_t* ABO_PARAM_SERVER_Service(const ABO_PARAM_SERVER_t* server);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif
