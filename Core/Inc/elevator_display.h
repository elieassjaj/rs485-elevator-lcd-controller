#ifndef ELEVATOR_DISPLAY_H
#define ELEVATOR_DISPLAY_H

#include "st7796.h"

typedef enum
{
    ELEV_DIR_NONE = 0,
    ELEV_DIR_UP,
    ELEV_DIR_DOWN
} ElevatorDir_t;

typedef enum
{
    ELEV_DOOR_CLOSED = 0,
    ELEV_DOOR_OPEN,
    ELEV_DOOR_UNKNOWN   /* neutral picture (empty shaft + dash): used while the
                         * link is lost or a logical fault is shown, so the icon
                         * suggests neither "moving" nor "standing at a floor" */
} ElevatorDoorState_t;

/* Initializes the panel and draws the static chrome (header/logo band,
 * divider lines) plus the initial (idle, floor 0, closed door) screen.
 * Call once after ST7796 wiring/SPI is otherwise ready. */
void Elevator_Init(void);

/* Sets the displayed floor number. Range -9..99 (see README for how to
 * extend to 3-character labels for very tall buildings).
 * Floor 0 is drawn with the label chosen by FLOOR_ZERO_LABEL in app_config.h
 * ('G' by default; 'P', 'H' or '0' possible). With ELEVATOR_USE_HP_LABELS
 * (default on) negative floors are drawn as "P1","P2"...
 * Redraws only when the value actually changes. */
void Elevator_SetFloor(int16_t floor);

/* moving = 0/1, dir = the arrow to show while moving.
 * While moving, the arrow is drawn as a small set of segments that sweep
 * continuously in the direction of travel - bottom to top for UP, top to
 * bottom for DOWN - fading smoothly rather than switching on/off abruptly.
 * The whole arrow also fades in as a group when motion starts and fades out
 * when it stops. Call Elevator_Process() regularly for both animations to
 * run; there is no blocking delay involved. */
void Elevator_SetMotion(uint8_t moving, ElevatorDir_t dir);

/* Shows the door icon (below the floor/arrow group) as open or closed.
 * Redraws only when the state actually changes. */
void Elevator_SetDoor(ElevatorDoorState_t state);

/* Convenience for the common "arrive, hold the door open, close it again"
 * sequence: stops motion, sets the floor, opens the door, and starts a
 * non-blocking 2 second dwell timer (see DOOR_DWELL_MS in the .c file).
 * Elevator_Process() closes the door automatically once the dwell elapses -
 * no HAL_Delay() involved, so the rest of your firmware keeps running
 * normally while the door is held open.
 * If you need different timing, an extra chime/lockout step, or a door
 * that can be re-opened by a button press, call Elevator_SetFloor() /
 * Elevator_SetDoor() directly instead and manage the timing yourself. */
void Elevator_ArriveAtFloor(int16_t floor);

/* Returns 1 while a door-open dwell started by Elevator_ArriveAtFloor() is
 * still in progress, 0 otherwise. Handy for gating "start moving again"
 * logic in your own state machine. */
uint8_t Elevator_IsDwelling(void);

/* ---- Additions for the RS-485 display node (Phase 2) ---------------------- */

/* Shows the text "NO NUMBER" instead of a floor number (no trusted floor:
 * start-up, link lost, logical fault). Redraws only on change. Elevator_Init()
 * now starts in this state instead of showing floor 0. */
void Elevator_SetFloorUnknown(void);

/* Cancels the pending automatic door close started by Elevator_ArriveAtFloor()
 * (the door icon itself is not changed). Call before forcing a door state. */
void Elevator_CancelDwell(void);

/* Repair icon (open-end wrench) in the floor area, instead of a floor number.
 * on = 1: draw it (redraws only on change). on = 0: if it is showing, replace it
 * by the "NO NUMBER" placeholder. Calling Elevator_SetFloor() also replaces it. */
void Elevator_SetRepairIcon(uint8_t on);

/* Communication-error indicator (red square with a cross, left of the logo).
 * on = 0/1. Redraws only on change. */
void Elevator_ShowLinkError(uint8_t on);

/* Logical-fault indicator (amber triangle with "!", right of the logo).
 * on = 0/1. Redraws only on change. */
void Elevator_ShowLogicFault(uint8_t on);

/* Drives every animation on the panel: the arrow group fade-in/out, the
 * arrow's directional segment sweep, and the ArriveAtFloor dwell timer.
 * Non-blocking and internally rate-limited with HAL_GetTick(), so calling
 * it every main-loop iteration is fine and recommended - this driver never
 * calls HAL_Delay(). */
void Elevator_Process(void);

#endif /* ELEVATOR_DISPLAY_H */
