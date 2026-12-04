/**
 ******************************************************************************
 * @file    app.c
 * @brief   Phase 2 display-node application: HAL/TFT glue.
 *
 * Main-loop pass (app_run), all non-blocking apart from the TFT tile pushes of
 * the existing display driver:
 *   1. rs485_receiver_poll()    bytes -> frames, CRC, sequence, link timeout
 *   2. link state               -> display_controller_on_link()
 *   3. every validated frame    -> display_controller_on_frame()
 *   4. status LED (optional)
 *   5. Elevator_Process()       existing animations (arrow fade/sweep, door dwell)
 *
 * Layering:  rs485_receiver -> display_controller -> (ops table below) ->
 *            elevator_display -> ST7796.   The controller never draws and the
 *            display layer never sees the protocol.
 ******************************************************************************
 */
#include "app.h"

#include "app_config.h"
#include "elevator_display.h"
#include "frame_throttle.h"
#include "main.h"
#include "rs485_receiver.h"

/* ---- display ops: map the controller's requests onto the existing API ------- */

static void op_show_floor(uint8_t floor)
{
    Elevator_SetFloor((int16_t)floor);              /* 0 -> FLOOR_ZERO_LABEL inside */
}

static void op_show_floor_unknown(void)
{
    Elevator_SetFloorUnknown();
}

static void op_set_motion(bool moving, dc_dir_t dir)
{
    ElevatorDir_t d = ELEV_DIR_NONE;

    if (dir == DC_DIR_UP)
    {
        d = ELEV_DIR_UP;
    }
    else if (dir == DC_DIR_DOWN)
    {
        d = ELEV_DIR_DOWN;
    }
    Elevator_SetMotion(moving ? 1u : 0u, d);
}

static void op_door_closed(void)
{
    Elevator_CancelDwell();
    Elevator_SetDoor(ELEV_DOOR_CLOSED);
}

static void op_door_unknown(void)
{
    Elevator_CancelDwell();
    Elevator_SetDoor(ELEV_DOOR_UNKNOWN);
}

static void op_arrive(uint8_t floor)
{
    Elevator_ArriveAtFloor((int16_t)floor);         /* opens, auto-closes after the dwell */
}

static void op_link_error(bool on)
{
    Elevator_ShowLinkError(on ? 1u : 0u);
}

static void op_logic_fault(bool on)
{
    Elevator_ShowLogicFault(on ? 1u : 0u);
}

static void op_show_repair_icon(void)
{
    Elevator_SetRepairIcon(1u);
}

static const display_ops_t s_ops =
{
    op_show_floor,
    op_show_floor_unknown,
    op_set_motion,
    op_door_closed,
    op_door_unknown,
    op_arrive,
    op_link_error,
    op_logic_fault,
    op_show_repair_icon
};

static display_controller_t s_ctrl;
static frame_throttle_t     s_throttle;   /* settle-time filter before the display logic */

/* ---- optional status LED (only if the CubeMX label LED exists) -------------- */

#if (APP_STATUS_LED_ENABLE != 0) && defined(LED_Pin) && defined(LED_GPIO_Port)
#define APP_HAVE_LED 1
#else
#define APP_HAVE_LED 0
#endif

#if APP_HAVE_LED
static bool s_led_known = false;
static bool s_led_on = false;

/* Slow blink: link OK and no logical fault. Fast blink: anything else. */
static void status_led_update(uint32_t now_ms)
{
    const bool attention = (s_ctrl.link != RS485_LINK_OK) ||
                           display_controller_logic_fault_active(&s_ctrl);
    const uint32_t half = attention ? APP_LED_FAST_HALF_PERIOD_MS : APP_LED_SLOW_HALF_PERIOD_MS;
    const bool on = (((now_ms / half) & 1u) == 0u);

    if (!s_led_known || (on != s_led_on))
    {
        GPIO_PinState level;

        s_led_known = true;
        s_led_on = on;
#if APP_STATUS_LED_ACTIVE_LOW
        level = on ? GPIO_PIN_RESET : GPIO_PIN_SET;
#else
        level = on ? GPIO_PIN_SET : GPIO_PIN_RESET;
#endif
        HAL_GPIO_WritePin(LED_GPIO_Port, LED_Pin, level);
    }
}
#endif /* APP_HAVE_LED */

/* ---- public API ---------------------------------------------------------------- */

void app_init(void)
{
    /* 1. Arm reception first: the TFT initialisation below blocks for about a
     *    second (HAL_Delay inside ST7796_Init, boot only) and frames that arrive
     *    meanwhile are buffered by the receive ring.
     * 2. Initialise the display (shows "NO NUMBER", no icons, closed door).
     * 3. Start the link timeout only now, so the slow init cannot cause a false
     *    "link lost" at power-up. */
    rs485_receiver_init(HAL_GetTick());
    Elevator_Init();
    display_controller_init(&s_ctrl, &s_ops);
    frame_throttle_init(&s_throttle);
    rs485_receiver_restart_link_timer(HAL_GetTick());
}

void app_run(void)
{
    const uint32_t now_ms = HAL_GetTick();
    rs485_link_state_t link;
    rs485_rx_frame_t frame;

    rs485_receiver_poll(now_ms);                                    /* 1 */

    link = rs485_receiver_link_state();                             /* 2: after the poll */
    display_controller_on_link(&s_ctrl, link);
    if (link == RS485_LINK_LOST)
    {
        /* The display logic restarts from "nothing known" after a link loss;
         * the throttle must forget the old state too, otherwise the first
         * frame after recovery would be mistaken for a repeat of it. */
        frame_throttle_reset(&s_throttle);
    }

    /* 3. Frames first go through the settle-time filter: a changed state is
     *    drawn only after it stayed unchanged for DISPLAY_UPDATE_INTERVAL_MS,
     *    so the short invalid/blank patterns seen while the elevator controller
     *    switches floors never reach the screen. */
    while (rs485_receiver_pop_frame(&frame))
    {
        frame_throttle_push(&s_throttle, &frame, now_ms);
    }
    if (frame_throttle_poll(&s_throttle, now_ms, &frame))
    {
        display_controller_on_frame(&s_ctrl, &frame);
    }

#if APP_HAVE_LED
    status_led_update(now_ms);                                      /* 4 */
#endif

    Elevator_Process();                                             /* 5 */
}

const display_controller_t *app_get_controller(void)
{
    return &s_ctrl;
}

const frame_throttle_t *app_get_throttle(void)
{
    return &s_throttle;
}
