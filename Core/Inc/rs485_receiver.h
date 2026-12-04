/**
 ******************************************************************************
 * @file    rs485_receiver.h
 * @brief   USART1 receive layer (HAL): interrupt-fed byte ring + recovery,
 *          feeding the HAL-free parser in rs485_rx_core.
 *
 * Receive only. This module never transmits (no ACK, no HAL_UART_Transmit*);
 * the F411 is a listener on the half-duplex bus in this phase. The HW-0519
 * direction control is not driven by the MCU.
 *
 * Data path:  USART1 RXNE interrupt (one byte, HAL_UART_Receive_IT)
 *             -> byte ring (interrupt context, nothing else is done there)
 *             -> rs485_receiver_poll() in the main loop
 *             -> rs485_rx_core (parse, CRC, sequence, link supervision)
 *             -> rs485_receiver_pop_frame()
 *
 * Uses the CubeMX-generated handle `huart1` (extern). CubeMX must generate
 * MX_USART1_UART_Init() with the USART1 global interrupt enabled.
 ******************************************************************************
 */
#ifndef RS485_RECEIVER_H
#define RS485_RECEIVER_H

#include <stdbool.h>
#include <stdint.h>

#include "rs485_rx_core.h"

#ifdef __cplusplus
extern "C" {
#endif

/** UART-level diagnostic counters (debugger only). */
typedef struct
{
    volatile uint32_t ring_overflows;   /* byte dropped: ring full (ISR side)   */
    volatile uint32_t uart_pe;          /* HAL error callbacks by flag          */
    volatile uint32_t uart_ne;
    volatile uint32_t uart_fe;
    volatile uint32_t uart_ore;
    volatile uint32_t arm_failures;     /* HAL refused to start reception       */
    uint32_t          rearms;           /* reception re-armed from the main loop */
    uint32_t          reinits;          /* full UART DeInit/Init recoveries     */
} rs485_receiver_hw_stats_t;

/**
 * @brief  Start reception. Call after MX_USART1_UART_Init(). Arm it BEFORE the
 *         slow display initialisation so bytes are buffered meanwhile.
 */
void rs485_receiver_init(uint32_t now_ms);

/** @brief  Restart the link timer (call after the blocking display init). */
void rs485_receiver_restart_link_timer(uint32_t now_ms);

/**
 * @brief  Main-loop service: keep reception armed (recover from UART errors),
 *         move bytes from the ring into the parser, run its housekeeping.
 *         Non-blocking, bounded work per call.
 */
void rs485_receiver_poll(uint32_t now_ms);

/** @brief  Next validated frame, oldest first. @return false if none. */
bool rs485_receiver_pop_frame(rs485_rx_frame_t *out);

/** @brief  Link state as of the last rs485_receiver_poll(). */
rs485_link_state_t rs485_receiver_link_state(void);

/** @brief  Protocol-level counters. */
const rs485_rx_stats_t *rs485_receiver_stats(void);

/** @brief  UART-level counters. */
const rs485_receiver_hw_stats_t *rs485_receiver_hw_stats(void);

#ifdef __cplusplus
}
#endif

#endif /* RS485_RECEIVER_H */
