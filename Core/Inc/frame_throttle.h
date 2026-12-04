/**
 ******************************************************************************
 * @file    frame_throttle.h
 * @brief   Holds back changed states until they have settled (HAL-free).
 *
 * Sits between the receive FIFO and the display controller:
 *     rs485_receiver -> frame_throttle -> display_controller
 *
 * A frame whose payload (status, floor, direction, segment mask) differs from
 * the last one released is only released after it has been the newest payload
 * for DISPLAY_UPDATE_INTERVAL_MS. If another payload arrives first, the
 * earlier one is dropped (a transient that was never worth drawing). Frames
 * that repeat the already released payload (heartbeats) are absorbed; the
 * display logic would ignore them anyway. The sequence number is not compared.
 *
 * DISPLAY_UPDATE_MAX_WAIT_MS bounds how long a changed state can be held back
 * while the input keeps flapping.
 *
 * Time is injected by the caller (ms). Call frame_throttle_reset() whenever the
 * display logic lost its context (link loss), otherwise the first frame after
 * recovery would be taken for a heartbeat of the old state.
 ******************************************************************************
 */
#ifndef FRAME_THROTTLE_H
#define FRAME_THROTTLE_H

#include <stdbool.h>
#include <stdint.h>

#include "app_config.h"
#include "rs485_rx_core.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct
{
    uint32_t frames_in;         /* frames pushed                                  */
    uint32_t frames_released;   /* frames handed to the display logic             */
    uint32_t transients_dropped;/* changed states replaced before they settled    */
    uint32_t forced_releases;   /* released by DISPLAY_UPDATE_MAX_WAIT_MS         */
} frame_throttle_stats_t;

typedef struct
{
    rs485_rx_frame_t candidate;     /* newest frame                               */
    bool             have_candidate;
    uint32_t         changed_ms;    /* when the candidate payload first appeared  */
    bool             pending;       /* candidate differs from the released state  */
    uint32_t         pending_since_ms; /* when "pending" last became true         */

    rs485_rx_frame_t released;      /* payload last handed out                    */
    bool             have_released;

    frame_throttle_stats_t stats;
} frame_throttle_t;

/** @brief  Clear everything including the statistics. */
void frame_throttle_init(frame_throttle_t *t);

/** @brief  Forget the released state and any waiting candidate (keeps statistics). */
void frame_throttle_reset(frame_throttle_t *t);

/** @brief  Offer a newly received, validated frame. */
void frame_throttle_push(frame_throttle_t *t, const rs485_rx_frame_t *frame, uint32_t now_ms);

/**
 * @brief  Call every main-loop pass.
 * @return true and fills @p out when a settled frame should now be applied.
 */
bool frame_throttle_poll(frame_throttle_t *t, uint32_t now_ms, rs485_rx_frame_t *out);

#ifdef __cplusplus
}
#endif

#endif /* FRAME_THROTTLE_H */
