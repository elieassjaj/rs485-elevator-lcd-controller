/**
 ******************************************************************************
 * @file    rs485_protocol.h
 * @brief   Phase 1 RS-485 frame format, status enums and CRC (HAL-free).
 *
 * This header is intentionally independent of STM32 HAL so that the later
 * STM32F411 display-node firmware can reuse it unchanged.
 *
 * FRAME LAYOUT (14 bytes, protocol version 0x01, message DISPLAY_STATE)
 * ---------------------------------------------------------------------------
 *   off  size  field            Phase 1 value
 *    0    1    SOF1             0xA5
 *    1    1    SOF2             0x5A
 *    2    1    protocol version 0x01
 *    3    1    message type     0x01 = DISPLAY_STATE
 *    4    1    source address   0x00 = central converter
 *    5    1    destination      0xFF = broadcast
 *    6    1    sequence         +1 (mod 256) per frame started
 *    7    1    payload length   0x04
 *    8    1    status           rs485_status_t
 *    9    1    floor            0x00..0x09, or 0xFF = no recognised floor
 *   10    1    direction        rs485_direction_t
 *   11    1    segment mask     logical A..G mask, bit0=A..bit6=G, bit7 = 0
 *   12    1    CRC-16 high byte
 *   13    1    CRC-16 low byte
 *
 * CRC: CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF, RefIn=false,
 *      RefOut=false, XorOut=0x0000) over bytes 2..11 (10 bytes). SOF bytes and
 *      the CRC bytes are excluded. Transmitted high byte first.
 *      Reference vector: ASCII "123456789" -> 0x29B1.
 *
 * Floor 0 is the ground floor; the display node renders it as 'G'. The frame
 * carries numeric values and status codes only, never text.
 *
 * RECEIVER NOTES (future display node, spec section 9.4)
 * ---------------------------------------------------------------------------
 *   - Search the byte stream for 0xA5 0x5A.
 *   - Read version, type, src, dst, seq, payload length; validate the version,
 *     the type and that the payload length fits the receive buffer.
 *   - Verify the CRC over bytes 2..(8+payload_length-1). On any mismatch,
 *     drop the candidate and resume the SOF search from the byte after the
 *     failed SOF1, so a corrupted frame cannot swallow the next one.
 *   - Treat an unknown status code as a generic fault (new statuses may be
 *     added without changing the protocol version).
 *   - The central converter is the bus master. Nodes must never transmit
 *     spontaneously on the half-duplex bus.
 ******************************************************************************
 */
#ifndef RS485_PROTOCOL_H
#define RS485_PROTOCOL_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Fixed frame constants ------------------------------------------------ */
#define RS485_SOF1                      0xA5u
#define RS485_SOF2                      0x5Au
#define RS485_PROTOCOL_VERSION          0x01u
#define RS485_MSG_DISPLAY_STATE         0x01u
#define RS485_ADDR_CENTRAL              0x00u
#define RS485_ADDR_BROADCAST            0xFFu
#define RS485_DISPLAY_STATE_PAYLOAD_LEN 4u

/* Byte offsets inside the frame. */
#define RS485_OFS_SOF1                  0u
#define RS485_OFS_SOF2                  1u
#define RS485_OFS_VERSION               2u
#define RS485_OFS_MSG_TYPE              3u
#define RS485_OFS_SRC                   4u
#define RS485_OFS_DST                   5u
#define RS485_OFS_SEQ                   6u
#define RS485_OFS_PAYLOAD_LEN           7u
#define RS485_OFS_STATUS                8u
#define RS485_OFS_FLOOR                 9u
#define RS485_OFS_DIRECTION             10u
#define RS485_OFS_SEGMENT_MASK          11u
#define RS485_OFS_CRC_HI                12u
#define RS485_OFS_CRC_LO                13u

#define RS485_FRAME_LENGTH              14u
#define RS485_CRC_FIRST_BYTE            RS485_OFS_VERSION   /* first CRC byte  */
#define RS485_CRC_COVERED_LENGTH        10u                 /* bytes 2..11     */

/* Floor field value when no numeric floor is recognised. */
#define RS485_FLOOR_NONE                0xFFu

/* ---- Status codes (UPDATE_01 section 3.4) --------------------------------- */
typedef enum
{
    RS485_STATUS_DISPLAY_DIGIT           = 0x00, /* stable recognised digit 0..9 */
    RS485_STATUS_DISPLAY_NONE            = 0x01, /* all seven segments inactive  */
    RS485_STATUS_DIRECTION_FAULT         = 0x02, /* UP and DN both active        */
    RS485_STATUS_SEGMENT_PATTERN_FAULT   = 0x03, /* mask is not a digit, not 0   */
    RS485_STATUS_ALL_INPUTS_ACTIVE_FAULT = 0x04  /* all nine inputs active       */
} rs485_status_t;

/* ---- Direction codes ------------------------------------------------------ */
typedef enum
{
    RS485_DIR_STOP    = 0x00,
    RS485_DIR_UP      = 0x01,
    RS485_DIR_DOWN    = 0x02,
    RS485_DIR_UNKNOWN = 0xFF                    /* direction fault / unknown    */
} rs485_direction_t;

/* ---- DISPLAY_STATE payload ------------------------------------------------ */
/* Fields hold the numeric values of rs485_status_t / rs485_direction_t / the
 * floor field, stored as plain bytes so they map 1:1 onto the wire format. */
typedef struct
{
    uint8_t status;
    uint8_t floor_value;
    uint8_t direction;
    uint8_t segment_mask;
} rs485_display_state_t;

/**
 * @brief  CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF, no reflection, no xorout).
 * @param  data    bytes to process (may be NULL only if length == 0)
 * @param  length  number of bytes
 * @return CRC value. Test vector: "123456789" -> 0x29B1.
 */
uint16_t rs485_crc16_ccitt_false(const uint8_t *data, size_t length);

/**
 * @brief  Serialise one DISPLAY_STATE frame (14 bytes) into @p buffer.
 * @param  buffer       destination, at least RS485_FRAME_LENGTH bytes
 * @param  buffer_size  size of @p buffer in bytes
 * @param  sequence     value for the sequence byte
 * @param  state        payload to encode (bit 7 of segment_mask is cleared)
 * @return RS485_FRAME_LENGTH on success; 0 (buffer untouched) if an argument
 *         is NULL or the buffer is too small.
 */
size_t rs485_build_display_state_frame(uint8_t *buffer,
                                       size_t buffer_size,
                                       uint8_t sequence,
                                       const rs485_display_state_t *state);

#ifdef __cplusplus
}
#endif

#endif /* RS485_PROTOCOL_H */
