/**
 ******************************************************************************
 * @file    display_controller.h
 * @brief   Display logic (HAL-free): turns validated frames and link events
 *          into calls on the display layer.
 *
 * This is the middle layer between the protocol and the TFT:
 *     rs485_receiver  ->  display_controller  ->  elevator_display (TFT)
 * It contains NO protocol parsing and NO drawing. It only decides WHAT to show
 * and calls the display through the ops table, so it can be tested on a PC with
 * a fake display. It is purely a user-interface state machine: it is not
 * elevator control and not a measurement of the real elevator or its doors.
 *
 * POLICY SUMMARY
 *   Normal frame  (status DIGIT / NONE, valid fields)
 *     - DIGIT: floor shown (0 is drawn with FLOOR_ZERO_LABEL by the display layer).
 *     - NONE : last valid floor is kept; the direction byte is still applied.
 *     - Direction UP/DOWN: door icon closed, direction arrow animation on.
 *       It is started only when the direction CHANGES, never by heartbeats.
 *     - Direction STOP after valid motion and with a known floor: arrival
 *       sequence once (door opens, closes itself after the dwell time).
 *       Never at start-up, never after a fault/link loss, never on heartbeats.
 *   Logic faults (status 0x02, 0x03, 0x04, unknown status, or fields that are
 *   impossible for the status): arrows off, door icon "unknown", logic-fault
 *   icon on. A floor is shown only for 0x02 with a valid floor; otherwise the text "NO NUMBER".
 *   Custom pattern (segment_patterns.c, on a SEGMENT_PATTERN_FAULT frame): NOT a
 *   fault. Three kinds exist: segments E+F only = floor 1 and segments A,C,D,E,F
 *   only = floor 0 "G" (both processed like a digit frame with that floor), and
 *   repair (A, G or D alone). The repair icon replaces the floor number; the direction byte is still applied (arrows keep working) but
 *   no arrival sequence is ever started from a pattern frame.
 *   Link lost: link-error icon on, arrows off, door "unknown", floor "NO NUMBER".
 *   Everything clears automatically when valid normal frames return.
 ******************************************************************************
 */
#ifndef DISPLAY_CONTROLLER_H
#define DISPLAY_CONTROLLER_H

#include <stdbool.h>
#include <stdint.h>

#include "rs485_protocol.h"
#include "rs485_rx_core.h"
#include "segment_patterns.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
    DC_DIR_NONE = 0,
    DC_DIR_UP,
    DC_DIR_DOWN
} dc_dir_t;

/** Everything the controller may ask of the display. All pointers required. */
typedef struct
{
    void (*show_floor)(uint8_t floor);              /* 0..9                     */
    void (*show_floor_unknown)(void);               /* "NO NUMBER" text       */
    void (*set_motion)(bool moving, dc_dir_t dir);  /* arrow animation on/off   */
    void (*door_closed)(void);                      /* also cancels dwell timer */
    void (*door_unknown)(void);                     /* also cancels dwell timer */
    void (*arrive_at_floor)(uint8_t floor);         /* door open + auto close   */
    void (*show_link_error)(bool on);
    void (*show_logic_fault)(bool on);
    void (*show_repair_icon)(void);                 /* repair icon in the floor area */
} display_ops_t;

typedef enum
{
    DC_MOTION_UNKNOWN = 0,  /* start-up, after a fault or a link loss           */
    DC_MOTION_STOPPED,
    DC_MOTION_UP,
    DC_MOTION_DOWN
} dc_motion_t;

typedef struct
{
    uint32_t frames_applied;    /* frames handed to the controller              */
    uint32_t logic_faults;      /* frames shown as a logical fault              */
    uint32_t content_invalid;   /* CRC-valid frames with impossible fields or an
                                   unknown status (also counted in logic_faults) */
    uint32_t arrivals;          /* arrival sequences started                    */
    uint32_t pattern_frames;    /* frames handled as a custom pattern (repair, E+F = 1) */
} display_controller_stats_t;

typedef struct
{
    const display_ops_t *ops;

    rs485_link_state_t link;    /* last applied link state                       */
    bool       link_icon_on;
    bool       logic_icon_on;

    bool       have_floor;      /* a trusted floor is currently shown            */
    uint8_t    floor;
    bool       floor_blank;     /* the display currently shows "NO NUMBER"       */
    bool       repair_shown;    /* the repair icon currently replaces the floor  */

    dc_motion_t motion;         /* validated motion knowledge                    */
    dc_dir_t    last_dir;       /* last UP/DOWN, used to fade the arrow out      */
    bool        door_unknown;   /* the door icon is in the "unknown" state       */

    display_controller_stats_t stats;
} display_controller_t;

/**
 * @brief  Initialise. Assumes the display currently shows the start-up screen:
 *         "NO NUMBER" instead of a floor, no icons, door closed (Elevator_Init()).
 *         Does not draw anything.
 */
void display_controller_init(display_controller_t *dc, const display_ops_t *ops);

/** @brief  Apply a link state (idempotent; acts only on changes). */
void display_controller_on_link(display_controller_t *dc, rs485_link_state_t state);

/** @brief  Apply one validated, de-duplicated frame. */
void display_controller_on_frame(display_controller_t *dc, const rs485_rx_frame_t *frame);

/** @brief  true if a logic-fault icon is currently shown. */
bool display_controller_logic_fault_active(const display_controller_t *dc);

#ifdef __cplusplus
}
#endif

#endif /* DISPLAY_CONTROLLER_H */
