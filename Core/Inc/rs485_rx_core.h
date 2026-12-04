/**
 ******************************************************************************
 * @file    rs485_rx_core.h
 * @brief   HAL-free receive core: stream parser, frame FIFO, sequence check
 *          and link supervision for the Phase 1 DISPLAY_STATE frame.
 *
 * Responsibilities (and nothing else):
 *   - find the A5 5A header in a byte stream and re-synchronise after garbage,
 *     truncated frames and corrupted frames (a bad candidate never swallows
 *     the next good frame: its bytes are re-scanned for a new header);
 *   - validate version, message type, source, destination, payload length and
 *     CRC-16/CCITT-FALSE (using rs485_protocol.h from Phase 1, unchanged);
 *   - drop exact sequence repeats, count sequence gaps;
 *   - supervise the link (time since the last NEW valid frame).
 *
 * Time is injected by the caller (milliseconds, e.g. HAL_GetTick()); there is
 * no hardware access, so this module is unit-testable on a PC.
 * Content checks (is the floor 0..9? is the status known?) belong to the
 * display logic, not to this transport layer.
 ******************************************************************************
 */
#ifndef RS485_RX_CORE_H
#define RS485_RX_CORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "app_config.h"
#include "rs485_protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

/** A fully validated, de-duplicated frame (payload fields only). */
typedef struct
{
    uint8_t sequence;
    uint8_t status;         /* rs485_status_t value, NOT range-checked here    */
    uint8_t floor_value;    /* 0x00..0x09 or 0xFF, NOT range-checked here      */
    uint8_t direction;      /* rs485_direction_t value, NOT range-checked here */
    uint8_t segment_mask;
} rs485_rx_frame_t;

typedef enum
{
    RS485_LINK_WAITING = 0, /* nothing accepted yet, timeout not elapsed (boot) */
    RS485_LINK_OK,          /* a new valid frame arrived within the timeout     */
    RS485_LINK_LOST         /* timeout elapsed (or UART fault)                  */
} rs485_link_state_t;

/** Diagnostic counters (read them in the debugger; nothing is printed). */
typedef struct
{
    uint32_t bytes_received;     /* every byte fed to the parser                */
    uint32_t garbage_bytes;      /* bytes discarded outside any frame           */
    uint32_t frames_valid;       /* header + CRC valid (includes repeats)       */
    uint32_t frames_accepted;    /* valid and NOT an exact sequence repeat      */
    uint32_t header_errors;      /* version/type/src/dst/length mismatch        */
    uint32_t crc_errors;         /* complete candidate with wrong CRC           */
    uint32_t incomplete_frames;  /* partial frame dropped by the byte timeout   */
    uint32_t fifo_overflows;     /* valid frame lost because the FIFO was full  */
    uint32_t seq_duplicates;     /* same sequence as the previous accepted one  */
    uint32_t seq_gaps;           /* number of jumps in the sequence             */
    uint32_t seq_lost;           /* total frames missing across all jumps       */
    uint32_t link_timeouts;      /* transitions into RS485_LINK_LOST            */
    uint32_t link_recoveries;    /* transitions LOST -> OK                      */
} rs485_rx_stats_t;

typedef struct
{
    /* parser */
    uint8_t  acc[RS485_FRAME_LENGTH];
    uint8_t  acc_count;
    uint32_t last_byte_ms;

    /* validated frames */
    rs485_rx_frame_t fifo[RS485_RX_FIFO_DEPTH];
    uint8_t  fifo_head;
    uint8_t  fifo_tail;
    uint8_t  fifo_count;

    /* sequence */
    bool     have_seq;
    uint8_t  last_seq;

    /* link supervision */
    uint32_t link_ref_ms;        /* last accepted frame, or start/restart time  */
    bool     got_frame;          /* at least one frame accepted since restart   */
    bool     uart_fault;         /* set by the HAL layer while RX is stalled    */
    rs485_link_state_t link_state;

    rs485_rx_stats_t stats;
} rs485_rx_core_t;

/** @brief  Reset everything; the link timer starts at @p now_ms. */
void rs485_rx_core_init(rs485_rx_core_t *core, uint32_t now_ms);

/** @brief  Restart only the link timer (state WAITING). Parser/FIFO are kept. */
void rs485_rx_core_restart_link(rs485_rx_core_t *core, uint32_t now_ms);

/** @brief  true if feeding one more byte can never overflow the FIFO. */
bool rs485_rx_core_can_accept(const rs485_rx_core_t *core);

/** @brief  Feed one received byte (call only if rs485_rx_core_can_accept()). */
void rs485_rx_core_feed(rs485_rx_core_t *core, uint8_t byte, uint32_t now_ms);

/**
 * @brief  Periodic housekeeping: drops a stalled partial frame and re-evaluates
 *         the link state. Call every main-loop pass after feeding bytes.
 */
void rs485_rx_core_tick(rs485_rx_core_t *core, uint32_t now_ms);

/** @brief  Pop the oldest validated frame. @return false if the FIFO is empty. */
bool rs485_rx_core_pop(rs485_rx_core_t *core, rs485_rx_frame_t *out);

/** @brief  Tell the core that UART reception is (not) working. */
void rs485_rx_core_set_uart_fault(rs485_rx_core_t *core, bool fault, uint32_t now_ms);

/** @brief  Link state as of the last feed/tick. */
rs485_link_state_t rs485_rx_core_link(const rs485_rx_core_t *core);

/** @brief  Read-only access to the counters. */
const rs485_rx_stats_t *rs485_rx_core_stats(const rs485_rx_core_t *core);

#ifdef __cplusplus
}
#endif

#endif /* RS485_RX_CORE_H */
