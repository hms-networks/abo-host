/*
 * SPDX-License-Identifier: LicenseRef-HMS-INT-4-Clause-1.0
 * Copyright (c) 2026 HMS Industrial Networks AB
 *
 * This file is part of the HMS Anybus ONE SDK and must only be used with
 * HMS products. See the LICENSE file in the root of the SDK for full
 * license terms.
 *
 * File:        abo_settings.h
 * Description: Template of the settings of abo-host, the SPI driver and msgc
 *
 * Copy this file into a folder of your project, the one ONE_SETTINGS_DIR
 * names, and keep its include guard ABO_SETTINGS_H. Every setting has a
 * default; define one to change it. The "Settings" section of abo-host's
 * README says when each one matters.
 */

#ifndef ABO_SETTINGS_H
#define ABO_SETTINGS_H

/* Critical section around msgc's state, for when another task reads the message channel's link state or
** statistics while the SPI cycle runs. Define all three. Default: empty. */
/* #define ABO_PORT_DECLARE_CRITICAL() */
/* #define ABO_PORT_ENTER_CRITICAL() */
/* #define ABO_PORT_EXIT_CRITICAL() */

/* Alignment of the driver's wire buffers, for a port that transfers by DMA on a host with a data cache. Default: 32
** bytes, with the attribute of GCC, Clang, ARM Compiler, MSVC or C11. */
/* #define ABO_SPI_WIRE_ALIGN_BYTES 32 */
/* #define ABO_SPI_WIRE_ALIGN __attribute__((aligned(ABO_SPI_WIRE_ALIGN_BYTES))) */

/* Requests that may await their response at once: the Configuration ID check and one of the application's. */
/* #define ABO_MSGC_PENDING_REQUESTS (2u) */

/* Host parameter requests that may wait for a late answer at once, about 550 bytes of RAM each; 0 for none. */
/* #define ABO_PARAM_SERVER_PENDING_MAX (0u) */

/* Largest request payload a waiting request keeps a copy of. */
/* #define ABO_PARAM_SERVER_REQUEST_MAX (256u) */

/* Largest response the parameter server builds; a Get value can be 4 bytes less. Each place holds one, or with
** no places it is on the stack of the task that runs the SPI cycle. */
/* #define ABO_PARAM_SERVER_RESPONSE_MAX (256u) */

/* Add to a message channel counter. Needs a critical section where a 32-bit store is more than one access. */
/* #define ABO_PORT_COUNTER_ADD(counter, amount) ((counter) += (amount)) */

/* The platform's memory functions, for the SPI frames and the message channel. Default: memcpy and memset. */
/* #define ABO_PORT_COPY_MEMORY(destination, source, length) memcpy((destination), (source), (length)) */
/* #define ABO_PORT_SET_MEMORY(destination, value, length) memset((destination), (value), (length)) */

/* CRC-16/CCITT-FALSE continued from crc, 0xFFFF to start, for the SPI frames and the message channel, e.g. from
** a CRC unit. Default: in C. */
/* #define ABO_PORT_CALCULATE_CRC16(crc, data, length) MyCrc16((crc), (data), (length)) */

#endif /* ABO_SETTINGS_H */
