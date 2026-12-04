/**
 ******************************************************************************
 * @file    app.h
 * @brief   Phase 2 display-node application (STM32F411): glue between the
 *          RS-485 receiver, the display controller and the TFT display layer.
 *
 * Usage from main.c (inside USER CODE regions only):
 *     app_init();     // after MX_GPIO_Init/MX_DMA_Init/MX_SPI1_Init/MX_USART1_UART_Init
 *     while (1) { app_run(); }
 *
 * The node only listens: it never transmits on the RS-485 bus and contains no
 * elevator control or safety logic. The screen is a user-interface view of the
 * data received from the F103.
 ******************************************************************************
 */
#ifndef APP_H
#define APP_H

#include "display_controller.h"
#include "frame_throttle.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief  Start reception, initialise the TFT (blocking, once) and the logic. */
void app_init(void);

/** @brief  One non-blocking main-loop pass. Call it as often as possible. */
void app_run(void);

/** @brief  Read-only view of the display controller (debugger). */
const display_controller_t *app_get_controller(void);

/** @brief  Read-only view of the settle-time filter and its counters (debugger). */
const frame_throttle_t *app_get_throttle(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_H */
