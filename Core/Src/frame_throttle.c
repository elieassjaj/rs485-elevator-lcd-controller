/**
 ******************************************************************************
 * @file    frame_throttle.c
 * @brief   Settle-time filter in front of the display logic (HAL-free).
 *          See frame_throttle.h.
 ******************************************************************************
 */
#include "frame_throttle.h"

#include <string.h>

static bool payload_equal(const rs485_rx_frame_t *a, const rs485_rx_frame_t *b)
{
    return (a->status == b->status) &&
           (a->floor_value == b->floor_value) &&
           (a->direction == b->direction) &&
           (a->segment_mask == b->segment_mask);
}

void frame_throttle_init(frame_throttle_t *t)
{
    memset(t, 0, sizeof(*t));
}

void frame_throttle_reset(frame_throttle_t *t)
{
    t->have_candidate  = false;
    t->pending         = false;
    t->have_released   = false;
    t->changed_ms      = 0u;
    t->pending_since_ms = 0u;
}

void frame_throttle_push(frame_throttle_t *t, const rs485_rx_frame_t *frame, uint32_t now_ms)
{
    const bool changed = (!t->have_candidate) || (!payload_equal(&t->candidate, frame));
    bool now_pending;

    t->stats.frames_in++;

    if (changed)
    {
        if (t->have_candidate && t->pending)
        {
            t->stats.transients_dropped++;      /* never settled, never drawn */
        }
        t->changed_ms = now_ms;
    }

    t->candidate      = *frame;
    t->have_candidate = true;

    now_pending = !(t->have_released && payload_equal(&t->released, frame));
    if (now_pending && !t->pending)
    {
        t->pending_since_ms = now_ms;
    }
    t->pending = now_pending;
}

bool frame_throttle_poll(frame_throttle_t *t, uint32_t now_ms, rs485_rx_frame_t *out)
{
    bool settled;
    bool forced = false;

    if ((!t->have_candidate) || (!t->pending))
    {
        return false;
    }

    settled = (DISPLAY_UPDATE_INTERVAL_MS == 0u) ||
              ((uint32_t)(now_ms - t->changed_ms) >= DISPLAY_UPDATE_INTERVAL_MS);

    if ((!settled) && (DISPLAY_UPDATE_MAX_WAIT_MS != 0u) &&
        ((uint32_t)(now_ms - t->pending_since_ms) >= DISPLAY_UPDATE_MAX_WAIT_MS))
    {
        forced = true;
    }

    if (!(settled || forced))
    {
        return false;
    }

    *out = t->candidate;
    t->released      = t->candidate;
    t->have_released = true;
    t->pending       = false;
    t->stats.frames_released++;
    if (forced)
    {
        t->stats.forced_releases++;
    }
    return true;
}
