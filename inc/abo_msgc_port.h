/*
 * SPDX-License-Identifier: LicenseRef-HMS-INT-4-Clause-1.0
 * Copyright (c) 2026 HMS Industrial Networks AB
 *
 * This file is part of the HMS Anybus ONE SDK and must only be used with
 * HMS products. See the LICENSE file in the root of the SDK for full
 * license terms.
 *
 * File:        abo_msgc_port.h
 * Description: msgc's port settings: the project's ABO_PORT_ functions from
 *              abo_settings.h, and the window and the streams the
 *              configuration needs
 *
 * msgc includes it as MSGC_PORT_CONFIG_FILE before its own defaults, in its own
 * files and in every file that includes a msgc header. abo-host's CMake defines
 * MSGC_PORT_CONFIG_FILE as "abo_msgc_port.h".
 */

#ifndef ABO_MSGC_PORT_H
#define ABO_MSGC_PORT_H

#include "abo_settings.h"
#include "abo_msgc_config.h"

/* The platform functions the project gives in abo_settings.h; msgc keeps its own default for the others. */
#ifdef ABO_PORT_COPY_MEMORY
#define MSGC_PORT_COPY_MEMORY(destination, source, length) ABO_PORT_COPY_MEMORY((destination), (source), (length))
#endif

#ifdef ABO_PORT_SET_MEMORY
#define MSGC_PORT_SET_MEMORY(destination, value, length) ABO_PORT_SET_MEMORY((destination), (value), (length))
#endif

#ifdef ABO_PORT_CALCULATE_CRC16
#define MSGC_PORT_CALCULATE_CRC16(crc, data, length) ABO_PORT_CALCULATE_CRC16((crc), (data), (length))
#endif

#ifdef ABO_PORT_ENTER_CRITICAL
#define MSGC_PORT_DECLARE_CRITICAL() ABO_PORT_DECLARE_CRITICAL()
#define MSGC_PORT_ENTER_CRITICAL()   ABO_PORT_ENTER_CRITICAL()
#define MSGC_PORT_EXIT_CRITICAL()    ABO_PORT_EXIT_CRITICAL()
#endif

#ifdef ABO_PORT_COUNTER_ADD
#define MSGC_PORT_COUNTER_ADD(counter, amount) ABO_PORT_COUNTER_ADD((counter), (amount))
#endif

/*
** msgc's state has the sizes these settings give it, so a msgc file built
** without MSGC_PORT_CONFIG_FILE must not link with one built with it. One
** function of each file that holds such state gets another name.
*/
#define MSGC_Init          MSGC_Init_AboMsgcPort
#define MSGC_SPILINK_Init  MSGC_SPILINK_Init_AboMsgcPort
#define msgc_StreamInit    msgc_StreamInit_AboMsgcPort
#define msgc_TransportInit msgc_TransportInit_AboMsgcPort

/** @brief Unacknowledged data segments the SPI link may have in flight, as many as the device's. */
#define ABO_SPI_MSGC_WINDOW_SEGMENTS (5u)

#ifndef MSGC_PORT_WINDOW_SEGMENTS_MAX
#define MSGC_PORT_WINDOW_SEGMENTS_MAX ABO_SPI_MSGC_WINDOW_SEGMENTS
#endif

/* One bit per stream of abo_msgc_config.h, e.g. 0x6 for streams 1 and 2. */
#define ABO_MSGC_STREAM_BIT(stream, deviceRx, hostRx) | (1u << (stream))
#define ABO_MSGC_STREAM_BITS (0u ABO_MSGC_STREAM_LIST(ABO_MSGC_STREAM_BIT))

/*
** The highest stream of abo_msgc_config.h. Each stream number up to it costs RAM in the link. A number, not an
** expression of ABO_MSGC_STREAM_LIST: it is also used inside expansions of that list.
*/
#ifndef MSGC_PORT_STREAM_NUMBER_MAX
#if (ABO_MSGC_STREAM_BITS >> 15)
#define MSGC_PORT_STREAM_NUMBER_MAX (15u)
#elif (ABO_MSGC_STREAM_BITS >> 14)
#define MSGC_PORT_STREAM_NUMBER_MAX (14u)
#elif (ABO_MSGC_STREAM_BITS >> 13)
#define MSGC_PORT_STREAM_NUMBER_MAX (13u)
#elif (ABO_MSGC_STREAM_BITS >> 12)
#define MSGC_PORT_STREAM_NUMBER_MAX (12u)
#elif (ABO_MSGC_STREAM_BITS >> 11)
#define MSGC_PORT_STREAM_NUMBER_MAX (11u)
#elif (ABO_MSGC_STREAM_BITS >> 10)
#define MSGC_PORT_STREAM_NUMBER_MAX (10u)
#elif (ABO_MSGC_STREAM_BITS >> 9)
#define MSGC_PORT_STREAM_NUMBER_MAX (9u)
#elif (ABO_MSGC_STREAM_BITS >> 8)
#define MSGC_PORT_STREAM_NUMBER_MAX (8u)
#elif (ABO_MSGC_STREAM_BITS >> 7)
#define MSGC_PORT_STREAM_NUMBER_MAX (7u)
#elif (ABO_MSGC_STREAM_BITS >> 6)
#define MSGC_PORT_STREAM_NUMBER_MAX (6u)
#elif (ABO_MSGC_STREAM_BITS >> 5)
#define MSGC_PORT_STREAM_NUMBER_MAX (5u)
#elif (ABO_MSGC_STREAM_BITS >> 4)
#define MSGC_PORT_STREAM_NUMBER_MAX (4u)
#elif (ABO_MSGC_STREAM_BITS >> 3)
#define MSGC_PORT_STREAM_NUMBER_MAX (3u)
#elif (ABO_MSGC_STREAM_BITS >> 2)
#define MSGC_PORT_STREAM_NUMBER_MAX (2u)
#else
#define MSGC_PORT_STREAM_NUMBER_MAX (1u)
#endif
#endif

#endif /* ABO_MSGC_PORT_H */
