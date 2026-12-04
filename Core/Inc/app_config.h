/**
 ******************************************************************************
 * @file    app_config.h
 * @brief   Phase 2 (STM32F411 display node) compile-time configuration.
 *
 * Every value is wrapped in #ifndef so host-side tests can override it with
 * -D<NAME>=<value>. No HAL dependency.
 ******************************************************************************
 */
#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/* ---- Ground-floor label (display layer only) ------------------------------ */
/* The RS-485 frame always carries the NUMBER 0 for the ground floor. The label
 * drawn for it is chosen here and only used by elevator_display.c:
 *   'G'  ground (default)     'P'  parking
 *   'H'  hall/lobby (old default of the G431 project)
 *   '0'  plain digit zero                                                     */
#ifndef FLOOR_ZERO_LABEL
#define FLOOR_ZERO_LABEL                'G'
#endif

/* ---- Link supervision (spec section 11) ----------------------------------- */
/* The F103 repeats the latest state every ~200 ms. If no NEW valid frame is
 * accepted for longer than this, the link is reported lost. Also applies after
 * start-up: no valid frame within this time -> link error.                    */
#ifndef RS485_LINK_TIMEOUT_MS
#define RS485_LINK_TIMEOUT_MS           600u
#endif

/* ---- Custom segment patterns (see segment_patterns.c) ----------------------- */
/* 1 = the pattern table is consulted before a "segment pattern fault" is shown;
 * 0 = table disabled, every non-digit pattern is a logical fault as before.   */
#ifndef SEGMENT_PATTERNS_ENABLE
#define SEGMENT_PATTERNS_ENABLE         1
#endif

/* Repair ("out of service") pattern: exactly ONE of the segments A, G or D is on
 * and every other segment is off. Segment mask bits: bit0=A bit1=B bit2=C bit3=D
 * bit4=E bit5=F bit6=G (bit7 reserved, ignored). One exact-match row per segment:
 *     (segment_mask & 0x7F) == 0x01     A alone
 *     (segment_mask & 0x7F) == 0x40     G alone
 *     (segment_mask & 0x7F) == 0x08     D alone
 * Two or more of them together (A+G, A+D, G+D, A+G+D) are NOT repair: such a
 * mask stays a logical fault and is shown as "NO NUMBER".                       */
#ifndef REPAIR_PATTERN_MASK
#define REPAIR_PATTERN_MASK             0x7Fu
#endif
#ifndef REPAIR_PATTERN_A_ONLY
#define REPAIR_PATTERN_A_ONLY           0x01u
#endif
#ifndef REPAIR_PATTERN_G_ONLY
#define REPAIR_PATTERN_G_ONLY           0x40u
#endif
#ifndef REPAIR_PATTERN_D_ONLY
#define REPAIR_PATTERN_D_ONLY           0x08u
#endif

/* Ground floor written as the letter G: segments A, C, D, E and F on, every other
 * segment off (B and G off, so it is not the digit 0). Exact match:
 *     (segment_mask & 0x7F) == 0x3D     (A 0x01 + C 0x04 + D 0x08 + E 0x10 + F 0x20)
 * Shown as floor 0, i.e. with the label chosen by FLOOR_ZERO_LABEL ('G' default). */
#ifndef FLOOR_ZERO_ALT_PATTERN_MASK
#define FLOOR_ZERO_ALT_PATTERN_MASK     0x7Fu
#endif
#ifndef FLOOR_ZERO_ALT_PATTERN_EXPECTED
#define FLOOR_ZERO_ALT_PATTERN_EXPECTED 0x3Du
#endif

/* Alternative "1": segments E and F on, every other segment off. The F103 sends
 * this mask as SEGMENT_PATTERN_FAULT (it is not a plain digit), so the receiver
 * recognises it from byte 11 and shows floor 1 exactly as for B+C. Exact match:
 *     (segment_mask & 0x7F) == 0x30      (bit4 = E = 0x10, bit5 = F = 0x20)
 * Bit 7 is reserved and ignored.                                               */
#ifndef FLOOR_ONE_ALT_PATTERN_MASK
#define FLOOR_ONE_ALT_PATTERN_MASK      0x7Fu
#endif
#ifndef FLOOR_ONE_ALT_PATTERN_EXPECTED
#define FLOOR_ONE_ALT_PATTERN_EXPECTED  0x30u
#endif

/* ---- Display update pacing (flicker suppression) --------------------------- */
/* While the elevator controller switches its floor-indicator lines, they do not
 * all change at the same instant, so for a few milliseconds invalid or blank
 * patterns appear on the wire (and the F103 reports them faithfully). Drawing
 * every one of them makes the screen flash "no number" / the fault icon.
 *
 * DISPLAY_UPDATE_INTERVAL_MS is a HOLD TIME: a changed state is drawn only
 * after it has stayed unchanged for this long. A transient shorter than this is
 * never drawn, and two drawn changes are never closer than this.
 *   0     = off, every received frame is drawn at once (old behaviour)
 *   200   = default. Calibrate on the real elevator: raise it if flashes
 *           remain, lower it if the number follows too slowly.
 * Link-loss indication is NOT delayed by this (it has its own timeout).      */
#ifndef DISPLAY_UPDATE_INTERVAL_MS
#define DISPLAY_UPDATE_INTERVAL_MS      200u
#endif

/* Safety net: if the input keeps changing (a flapping contact) and a new state
 * has been waiting this long without ever settling, the newest state is drawn
 * anyway, so a real problem can never be hidden forever. 0 = no limit.        */
#ifndef DISPLAY_UPDATE_MAX_WAIT_MS
#define DISPLAY_UPDATE_MAX_WAIT_MS      1000u
#endif

/* ---- Receive path --------------------------------------------------------- */
/* Interrupt-fed byte ring. MUST be a power of two. Sized for the longest
 * blocking TFT redraw (tens of ms; one byte every 0.26 ms at 38400 baud).     */
#ifndef RS485_RX_RING_SIZE
#define RS485_RX_RING_SIZE              512u
#endif

#if (RS485_RX_RING_SIZE < 32u) || (RS485_RX_RING_SIZE > 32768u) || \
    ((RS485_RX_RING_SIZE & (RS485_RX_RING_SIZE - 1u)) != 0u)
#error "RS485_RX_RING_SIZE must be a power of two in the range 32..32768"
#endif

/* Validated frames waiting for the display logic (the main loop empties it on
 * every pass; the parser pauses when it is full instead of dropping frames). */
#ifndef RS485_RX_FIFO_DEPTH
#define RS485_RX_FIFO_DEPTH             8u
#endif

#if (RS485_RX_FIFO_DEPTH < 1u) || (RS485_RX_FIFO_DEPTH > 255u)
#error "RS485_RX_FIFO_DEPTH must be in the range 1..255"
#endif

/* A partially received frame is dropped (and counted) if no further byte is
 * processed for longer than this. One whole frame lasts about 3.7 ms.         */
#ifndef RS485_RX_INTERBYTE_TIMEOUT_MS
#define RS485_RX_INTERBYTE_TIMEOUT_MS   30u
#endif

/* If USART1 reception cannot be re-armed for this long, the UART is
 * re-initialised and the link is reported lost meanwhile.                     */
#ifndef RS485_RX_STALL_MS
#define RS485_RX_STALL_MS               100u
#endif

/* ---- Optional status LED on PC13 (only compiled if the CubeMX label LED
 *      exists, i.e. LED_Pin and LED_GPIO_Port are defined in main.h) -------- */
#ifndef APP_STATUS_LED_ENABLE
#define APP_STATUS_LED_ENABLE           1       /* 0: LED not touched at all    */
#endif

#ifndef APP_STATUS_LED_ACTIVE_LOW
#define APP_STATUS_LED_ACTIVE_LOW       1       /* ASSUMPTION: PC13 low = on    */
#endif

#ifndef APP_LED_SLOW_HALF_PERIOD_MS
#define APP_LED_SLOW_HALF_PERIOD_MS     500u    /* link OK: 1 Hz blink          */
#endif

#ifndef APP_LED_FAST_HALF_PERIOD_MS
#define APP_LED_FAST_HALF_PERIOD_MS     100u    /* link or logic error: 5 Hz    */
#endif

#endif /* APP_CONFIG_H */
