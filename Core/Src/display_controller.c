/**
 ******************************************************************************
 * @file    display_controller.c
 * @brief   Display logic (HAL-free). See display_controller.h for the policy.
 *
 * The controller remembers what it has already told the display and only
 * issues calls when something really changes, so heartbeat frames (same state,
 * new sequence number) cause no drawing and never restart an animation.
 ******************************************************************************
 */
#include "display_controller.h"

#include <stddef.h>

#define FLOOR_MAX_VALID   9u

/* ---- small helpers --------------------------------------------------------- */

static void show_floor_value(display_controller_t *dc, uint8_t floor)
{
    if (dc->floor_blank || !dc->have_floor || (dc->floor != floor))
    {
        dc->ops->show_floor(floor);
    }
    dc->have_floor   = true;
    dc->floor        = floor;
    dc->floor_blank  = false;
    dc->repair_shown = false;           /* a floor number replaced the repair icon */
}

static void blank_floor(display_controller_t *dc)
{
    if (!dc->floor_blank)
    {
        dc->ops->show_floor_unknown();
    }
    dc->floor_blank  = true;
    dc->have_floor   = false;
    dc->repair_shown = false;           /* the placeholder replaced the repair icon */
}

/* Stop the arrow animation (fades out in the direction it was moving). */
static void stop_motion_animation(display_controller_t *dc)
{
    if ((dc->motion == DC_MOTION_UP) || (dc->motion == DC_MOTION_DOWN))
    {
        dc->ops->set_motion(false, dc->last_dir);
    }
}

static void set_door_unknown(display_controller_t *dc)
{
    if (!dc->door_unknown)
    {
        dc->ops->door_unknown();
        dc->door_unknown = true;
    }
}

static void set_door_closed(display_controller_t *dc)
{
    dc->ops->door_closed();
    dc->door_unknown = false;
}

/* ---- fault / link-loss presentation --------------------------------------- */

static void apply_fault(display_controller_t *dc, bool floor_valid, uint8_t floor)
{
    if (!dc->logic_icon_on)
    {
        dc->ops->show_logic_fault(true);
        dc->logic_icon_on = true;
    }

    stop_motion_animation(dc);
    dc->motion = DC_MOTION_UNKNOWN;     /* no trusted motion: no arrival later */

    set_door_unknown(dc);

    if (floor_valid)
    {
        show_floor_value(dc, floor);
    }
    else
    {
        blank_floor(dc);
    }
}

static void enter_link_lost(display_controller_t *dc)
{
    if (!dc->link_icon_on)
    {
        dc->ops->show_link_error(true);
        dc->link_icon_on = true;
    }
    if (dc->logic_icon_on)              /* a stale logical fault is meaningless now */
    {
        dc->ops->show_logic_fault(false);
        dc->logic_icon_on = false;
    }

    stop_motion_animation(dc);
    dc->motion = DC_MOTION_UNKNOWN;

    set_door_unknown(dc);
    blank_floor(dc);                    /* never leave a stale floor on screen */
}

/* ---- normal frames ---------------------------------------------------------- */

static void apply_direction(display_controller_t *dc, uint8_t direction)
{
    if ((direction == (uint8_t)RS485_DIR_UP) || (direction == (uint8_t)RS485_DIR_DOWN))
    {
        const bool       up   = (direction == (uint8_t)RS485_DIR_UP);
        const dc_motion_t want = up ? DC_MOTION_UP : DC_MOTION_DOWN;
        const dc_dir_t    dir  = up ? DC_DIR_UP : DC_DIR_DOWN;

        if (dc->motion != want)         /* start or direction change only */
        {
            set_door_closed(dc);        /* a moving cabin is shown with closed doors */
            dc->ops->set_motion(true, dir);
            dc->motion   = want;
            dc->last_dir = dir;
        }
        return;
    }

    /* RS485_DIR_STOP */
    if ((dc->motion == DC_MOTION_UP) || (dc->motion == DC_MOTION_DOWN))
    {
        if (dc->have_floor)
        {
            dc->ops->arrive_at_floor(dc->floor);    /* stops arrow, opens door, auto-closes */
            dc->door_unknown = false;
            dc->stats.arrivals++;
        }
        else
        {
            /* Motion ended but no trusted floor is known: no arrival show. */
            dc->ops->set_motion(false, dc->last_dir);
            set_door_closed(dc);
        }
        dc->motion = DC_MOTION_STOPPED;
    }
    else if (dc->motion != DC_MOTION_STOPPED)
    {
        /* UNKNOWN -> STOPPED (start-up, or recovery after a fault/link loss):
         * no arrival, just leave the "unknown" door state. */
        if (dc->door_unknown)
        {
            set_door_closed(dc);
        }
        dc->motion = DC_MOTION_STOPPED;
    }
}

static void apply_normal(display_controller_t *dc, const rs485_rx_frame_t *frame)
{
    if (dc->logic_icon_on)
    {
        dc->ops->show_logic_fault(false);
        dc->logic_icon_on = false;
    }

    if (frame->status == (uint8_t)RS485_STATUS_DISPLAY_DIGIT)
    {
        show_floor_value(dc, frame->floor_value);   /* before any arrival */
    }
    else if (dc->repair_shown)
    {
        /* Back from the repair pattern, but this frame carries no floor: the
         * icon must go and there is no trusted floor to keep -> placeholder. */
        blank_floor(dc);
    }
    /* DISPLAY_NONE: floor field ignored, the last trusted floor stays. */

    apply_direction(dc, frame->direction);
}

/* ---- custom segment patterns ----------------------------------------------- */

/* Repair pattern. The icon replaces the floor number. The floor is not trusted
 * (have_floor = false), so a stop in repair mode can never start the arrival
 * sequence (door opening): apply_direction() takes its "no known floor" branch.
 * Arrows follow the direction byte exactly as for a normal frame. */
static void apply_repair(display_controller_t *dc, const rs485_rx_frame_t *frame)
{
    dc->stats.pattern_frames++;

    if (dc->logic_icon_on)              /* a pattern is not a logical fault */
    {
        dc->ops->show_logic_fault(false);
        dc->logic_icon_on = false;
    }

    if (!dc->repair_shown)              /* draw the icon once, not on every heartbeat */
    {
        dc->ops->show_repair_icon();
    }
    dc->repair_shown = true;
    dc->have_floor   = false;           /* no trusted floor while the icon is shown */
    dc->floor_blank  = false;

    apply_direction(dc, frame->direction);
}

/* A frame whose mask is a known alternative spelling of a floor is processed
 * exactly like a DISPLAY_DIGIT frame with that floor, so the floor, arrows and
 * the arrival sequence behave as for a normal floor. An impossible direction
 * byte keeps it an ordinary fault (returns false). */
static bool apply_pattern_as_floor(display_controller_t *dc,
                                   const rs485_rx_frame_t *frame,
                                   uint8_t floor)
{
    rs485_rx_frame_t as_digit;

    if (frame->direction > (uint8_t)RS485_DIR_DOWN)
    {
        return false;
    }

    as_digit = *frame;
    as_digit.status      = (uint8_t)RS485_STATUS_DISPLAY_DIGIT;
    as_digit.floor_value = floor;
    dc->stats.pattern_frames++;
    apply_normal(dc, &as_digit);
    return true;
}

/* Returns true if the frame was handled as a known custom pattern, false if the
 * normal status handling must continue (including when the pattern's frame is
 * itself inconsistent, e.g. an impossible direction byte: that stays a fault). */
static bool apply_custom_pattern(display_controller_t *dc, const rs485_rx_frame_t *frame)
{
    switch (segment_pattern_match(frame->status, frame->segment_mask))
    {
        case SEG_PATTERN_REPAIR:
            if (frame->direction > (uint8_t)RS485_DIR_DOWN)
            {
                return false;
            }
            apply_repair(dc, frame);
            return true;

        case SEG_PATTERN_FLOOR_ONE:
            /* Segments E+F: the same floor 1 as the digit pattern B+C. */
            return apply_pattern_as_floor(dc, frame, 1u);

        case SEG_PATTERN_FLOOR_ZERO:
            /* Segments A,C,D,E,F: the ground floor, drawn with FLOOR_ZERO_LABEL. */
            return apply_pattern_as_floor(dc, frame, 0u);

        case SEG_PATTERN_NONE:
        default:
            return false;
    }
}

/* ---- public API ------------------------------------------------------------- */

void display_controller_init(display_controller_t *dc, const display_ops_t *ops)
{
    dc->ops           = ops;
    dc->link          = RS485_LINK_WAITING;
    dc->link_icon_on  = false;
    dc->logic_icon_on = false;
    dc->have_floor    = false;
    dc->floor         = 0u;
    dc->floor_blank   = true;           /* start-up screen shows "NO NUMBER" */
    dc->repair_shown  = false;
    dc->motion        = DC_MOTION_UNKNOWN;
    dc->last_dir      = DC_DIR_NONE;
    dc->door_unknown  = false;          /* start-up door icon is "closed" */

    dc->stats.frames_applied  = 0u;
    dc->stats.logic_faults    = 0u;
    dc->stats.content_invalid = 0u;
    dc->stats.arrivals        = 0u;
    dc->stats.pattern_frames  = 0u;
}

void display_controller_on_link(display_controller_t *dc, rs485_link_state_t state)
{
    if (state == dc->link)
    {
        return;
    }
    dc->link = state;

    if (state == RS485_LINK_LOST)
    {
        enter_link_lost(dc);
    }
    else if (state == RS485_LINK_OK)
    {
        if (dc->link_icon_on)
        {
            dc->ops->show_link_error(false);
            dc->link_icon_on = false;
        }
    }
    /* RS485_LINK_WAITING: start-up grace period, nothing to show yet. */
}

void display_controller_on_frame(display_controller_t *dc, const rs485_rx_frame_t *frame)
{
    dc->stats.frames_applied++;

    /* Known custom patterns are checked BEFORE the status handling below, so a
     * SEGMENT_PATTERN_FAULT frame whose mask is a known pattern (repair) is
     * never shown as a logical fault. Real digits, direction faults and
     * all-inputs-active are excluded by the status filter in the pattern table. */
    if (apply_custom_pattern(dc, frame))
    {
        return;
    }

    switch (frame->status)
    {
        case RS485_STATUS_DISPLAY_DIGIT:
            if ((frame->floor_value <= FLOOR_MAX_VALID) &&
                (frame->direction <= (uint8_t)RS485_DIR_DOWN))
            {
                apply_normal(dc, frame);
            }
            else
            {
                dc->stats.content_invalid++;
                dc->stats.logic_faults++;
                apply_fault(dc, false, 0u);
            }
            break;

        case RS485_STATUS_DISPLAY_NONE:
            if (frame->direction <= (uint8_t)RS485_DIR_DOWN)
            {
                apply_normal(dc, frame);
            }
            else
            {
                dc->stats.content_invalid++;
                dc->stats.logic_faults++;
                apply_fault(dc, false, 0u);
            }
            break;

        case RS485_STATUS_DIRECTION_FAULT:
            dc->stats.logic_faults++;
            apply_fault(dc, (frame->floor_value <= FLOOR_MAX_VALID), frame->floor_value);
            break;

        case RS485_STATUS_SEGMENT_PATTERN_FAULT:
        case RS485_STATUS_ALL_INPUTS_ACTIVE_FAULT:
            dc->stats.logic_faults++;
            apply_fault(dc, false, 0u);
            break;

        default:                        /* unknown status: treated as a generic fault */
            dc->stats.content_invalid++;
            dc->stats.logic_faults++;
            apply_fault(dc, false, 0u);
            break;
    }
}

bool display_controller_logic_fault_active(const display_controller_t *dc)
{
    return dc->logic_icon_on;
}
