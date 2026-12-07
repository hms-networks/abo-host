/*
 * SPDX-License-Identifier: LicenseRef-HMS-INT-4-Clause-1.0
 * Copyright (c) 2026 HMS Industrial Networks AB
 *
 * This file is part of the HMS Anybus ONE SDK and must only be used with
 * HMS products. See the LICENSE file in the root of the SDK for full
 * license terms.
 *
 * File:        abo_port.h
 * Description: The platform functions the application implements
 */

#ifndef ABO_PORT_H
#define ABO_PORT_H

#include <stdbool.h>

#include "abo_spi.h"

#ifndef ABO_SETTINGS_H
#error "Define ABO_SPI_SETTINGS_FILE as \"abo_settings.h\" for every file, the driver's own too."
#endif

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Fill in the callbacks the SPI driver needs, and open the SPI
 *        hardware they use.
 *
 * Call it before `ABO_SPI_Init`, and pass the same port to it.
 *
 * @param port Zeroed and filled with `transfer`, `nowUs` and `context`.
 * @return false when the hardware could not be opened.
 */
bool ABO_PORT_OpenSpi(ABO_SPI_Port_t* port);

/** @brief Release what `ABO_PORT_OpenSpi` took. Safe to call after a failed open. */
void ABO_PORT_CloseSpi(void);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* ABO_PORT_H */
