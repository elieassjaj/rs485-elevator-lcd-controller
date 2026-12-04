/**
 ******************************************************************************
 * @file    rs485_rx_core.c
 * @brief   Stream parser, sequence check and link supervision (HAL-free).
 *          See rs485_rx_core.h.
 *
 * PARSER IN SHORT
 *   acc[] collects one candidate frame starting at an A5 5A header.
 *   - After 8 bytes the header fields (version, type, source, destination,
 *     payload length) are checked, so a false header is rejected early.
 *   - After 14 bytes the CRC over bytes 2..11 is checked.
 *   - A failed candidate is NOT thrown away blindly: its bytes after the first
 *     one are searched for another A5 5A, and the parser continues from there.
 *     Therefore a truncated or corrupted frame can never swallow the next
 *     good frame that follows it.
 *   - A valid frame is never re-scanned (an A5 5A inside its CRC bytes is
 *     harmless).
 ******************************************************************************
 */
#include "rs485_rx_core.h"

#include <string.h>

/* ---- helpers --------------------------------------------------------------- */

static void update_link(rs485_rx_core_t *c, uint32_t now_ms)
{
    rs485_link_state_t next;
    const bool expired = ((uint32_t)(now_ms - c->link_ref_ms) > RS485_LINK_TIMEOUT_MS);

    if (c->uart_fault || expired)
    {
        next = RS485_LINK_LOST;
    }
    else
    {
        next = c->got_frame ? RS485_LINK_OK : RS485_LINK_WAITING;
    }

    if (next != c->link_state)
    {
        if (next == RS485_LINK_LOST)
        {
            c->stats.link_timeouts++;
        }
        else if ((c->link_state == RS485_LINK_LOST) && (next == RS485_LINK_OK))
        {
            c->stats.link_recoveries++;
        }
        c->link_state = next;
    }
}

static void fifo_push(rs485_rx_core_t *c, const rs485_rx_frame_t *frame)
{
    if (c->fifo_count >= RS485_RX_FIFO_DEPTH)
    {
        c->stats.fifo_overflows++;      /* cannot happen if can_accept() is honoured */
        return;
    }
    c->fifo[c->fifo_head] = *frame;
    c->fifo_head = (uint8_t)((c->fifo_head + 1u) % RS485_RX_FIFO_DEPTH);
    c->fifo_count++;
}

/* The candidate in acc[] failed. acc[0] is its (false or damaged) SOF1; search
 * the remaining bytes for a new A5 5A and keep everything from there. */
static void drop_and_rescan(rs485_rx_core_t *c)
{
    const uint8_t n = c->acc_count;
    uint8_t i;
    uint8_t k;

    for (i = 1u; i < n; i++)
    {
        if (c->acc[i] != (uint8_t)RS485_SOF1)
        {
            continue;
        }
        /* A lone A5 as the very last byte is kept: its partner may follow. */
        if (((uint8_t)(i + 1u) < n) && (c->acc[i + 1u] != (uint8_t)RS485_SOF2))
        {
            continue;
        }

        for (k = i; k < n; k++)
        {
            c->acc[k - i] = c->acc[k];
        }
        c->stats.garbage_bytes += i;
        c->acc_count = (uint8_t)(n - i);
        return;
    }

    c->stats.garbage_bytes += n;
    c->acc_count = 0u;
}

static bool header_fields_ok(const rs485_rx_core_t *c)
{
    return (c->acc[RS485_OFS_VERSION]     == (uint8_t)RS485_PROTOCOL_VERSION) &&
           (c->acc[RS485_OFS_MSG_TYPE]    == (uint8_t)RS485_MSG_DISPLAY_STATE) &&
           (c->acc[RS485_OFS_SRC]         == (uint8_t)RS485_ADDR_CENTRAL) &&
           (c->acc[RS485_OFS_DST]         == (uint8_t)RS485_ADDR_BROADCAST) &&
           (c->acc[RS485_OFS_PAYLOAD_LEN] == (uint8_t)RS485_DISPLAY_STATE_PAYLOAD_LEN);
}

static bool crc_ok(const rs485_rx_core_t *c)
{
    const uint16_t calc = rs485_crc16_ccitt_false(&c->acc[RS485_CRC_FIRST_BYTE],
                                                  RS485_CRC_COVERED_LENGTH);
    const uint16_t recv = (uint16_t)(((uint16_t)c->acc[RS485_OFS_CRC_HI] << 8) |
                                      (uint16_t)c->acc[RS485_OFS_CRC_LO]);
    return calc == recv;
}

/* acc[] holds one header-valid, CRC-valid frame. */
static void accept_frame(rs485_rx_core_t *c, uint32_t now_ms)
{
    rs485_rx_frame_t frame;
    const uint8_t seq = c->acc[RS485_OFS_SEQ];

    c->stats.frames_valid++;

    if (c->have_seq)
    {
        const uint8_t delta = (uint8_t)(seq - c->last_seq);

        if (delta == 0u)
        {
            /* Exact repeat of the previous sequence number: ignored completely
             * (no display update, and it does not keep the link alive). */
            c->stats.seq_duplicates++;
            return;
        }
        if (delta != 1u)
        {
            c->stats.seq_gaps++;
            c->stats.seq_lost += (uint32_t)(delta - 1u);
        }
    }
    c->have_seq = true;
    c->last_seq = seq;

    frame.sequence     = seq;
    frame.status       = c->acc[RS485_OFS_STATUS];
    frame.floor_value  = c->acc[RS485_OFS_FLOOR];
    frame.direction    = c->acc[RS485_OFS_DIRECTION];
    frame.segment_mask = c->acc[RS485_OFS_SEGMENT_MASK];

    c->stats.frames_accepted++;
    fifo_push(c, &frame);

    c->got_frame   = true;
    c->link_ref_ms = now_ms;
    update_link(c, now_ms);
}

/* Run the checks that apply to the current acc_count; repeat after a rescan. */
static void evaluate(rs485_rx_core_t *c, uint32_t now_ms)
{
    for (;;)
    {
        if (c->acc_count >= (uint8_t)(RS485_OFS_PAYLOAD_LEN + 1u))
        {
            if (!header_fields_ok(c))
            {
                c->stats.header_errors++;
                drop_and_rescan(c);
                continue;
            }
        }

        if (c->acc_count >= (uint8_t)RS485_FRAME_LENGTH)
        {
            if (crc_ok(c))
            {
                accept_frame(c, now_ms);
                c->acc_count = 0u;
                return;
            }
            c->stats.crc_errors++;
            drop_and_rescan(c);
            continue;
        }
        return;
    }
}

/* ---- public API ------------------------------------------------------------ */

void rs485_rx_core_init(rs485_rx_core_t *core, uint32_t now_ms)
{
    memset(core->acc, 0, sizeof(core->acc));
    memset(&core->stats, 0, sizeof(core->stats));

    core->acc_count    = 0u;
    core->last_byte_ms = now_ms;

    core->fifo_head  = 0u;
    core->fifo_tail  = 0u;
    core->fifo_count = 0u;

    core->have_seq = false;
    core->last_seq = 0u;

    core->link_ref_ms = now_ms;
    core->got_frame   = false;
    core->uart_fault  = false;
    core->link_state  = RS485_LINK_WAITING;
}

void rs485_rx_core_restart_link(rs485_rx_core_t *core, uint32_t now_ms)
{
    core->link_ref_ms = now_ms;
    core->got_frame   = false;
    core->link_state  = RS485_LINK_WAITING;     /* not counted as a timeout */
    update_link(core, now_ms);                  /* honours uart_fault        */
}

bool rs485_rx_core_can_accept(const rs485_rx_core_t *core)
{
    return core->fifo_count < RS485_RX_FIFO_DEPTH;
}

void rs485_rx_core_feed(rs485_rx_core_t *core, uint8_t byte, uint32_t now_ms)
{
    core->stats.bytes_received++;
    core->last_byte_ms = now_ms;

    if (core->acc_count == 0u)
    {
        if (byte == (uint8_t)RS485_SOF1)
        {
            core->acc[0]   = byte;
            core->acc_count = 1u;
        }
        else
        {
            core->stats.garbage_bytes++;
        }
        return;
    }

    if (core->acc_count == 1u)
    {
        if (byte == (uint8_t)RS485_SOF2)
        {
            core->acc[1]   = byte;
            core->acc_count = 2u;
        }
        else
        {
            core->stats.garbage_bytes++;        /* the earlier lone A5 */
            if (byte == (uint8_t)RS485_SOF1)
            {
                core->acc[0] = byte;            /* this one may start a header */
            }
            else
            {
                core->stats.garbage_bytes++;
                core->acc_count = 0u;
            }
        }
        return;
    }

    core->acc[core->acc_count] = byte;
    core->acc_count++;
    evaluate(core, now_ms);
}

void rs485_rx_core_tick(rs485_rx_core_t *core, uint32_t now_ms)
{
    if ((core->acc_count > 0u) &&
        ((uint32_t)(now_ms - core->last_byte_ms) > RS485_RX_INTERBYTE_TIMEOUT_MS))
    {
        core->stats.incomplete_frames++;
        core->acc_count = 0u;
    }
    update_link(core, now_ms);
}

bool rs485_rx_core_pop(rs485_rx_core_t *core, rs485_rx_frame_t *out)
{
    if (core->fifo_count == 0u)
    {
        return false;
    }
    *out = core->fifo[core->fifo_tail];
    core->fifo_tail = (uint8_t)((core->fifo_tail + 1u) % RS485_RX_FIFO_DEPTH);
    core->fifo_count--;
    return true;
}

void rs485_rx_core_set_uart_fault(rs485_rx_core_t *core, bool fault, uint32_t now_ms)
{
    core->uart_fault = fault;
    update_link(core, now_ms);
}

rs485_link_state_t rs485_rx_core_link(const rs485_rx_core_t *core)
{
    return core->link_state;
}

const rs485_rx_stats_t *rs485_rx_core_stats(const rs485_rx_core_t *core)
{
    return &core->stats;
}
