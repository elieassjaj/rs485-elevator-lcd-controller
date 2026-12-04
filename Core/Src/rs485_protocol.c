/**
 ******************************************************************************
 * @file    rs485_protocol.c
 * @brief   CRC-16/CCITT-FALSE and DISPLAY_STATE frame serialisation (HAL-free).
 ******************************************************************************
 */
#include "rs485_protocol.h"

#define CRC16_POLY   0x1021u
#define CRC16_INIT   0xFFFFu

uint16_t rs485_crc16_ccitt_false(const uint8_t *data, size_t length)
{
    uint16_t crc = (uint16_t)CRC16_INIT;
    size_t   i;
    uint8_t  bit;

    for (i = 0u; i < length; i++)
    {
        crc = (uint16_t)(crc ^ (uint16_t)((uint16_t)data[i] << 8));
        for (bit = 0u; bit < 8u; bit++)
        {
            if ((crc & 0x8000u) != 0u)
            {
                crc = (uint16_t)((uint16_t)(crc << 1) ^ (uint16_t)CRC16_POLY);
            }
            else
            {
                crc = (uint16_t)(crc << 1);
            }
        }
    }
    return crc;
}

size_t rs485_build_display_state_frame(uint8_t *buffer,
                                       size_t buffer_size,
                                       uint8_t sequence,
                                       const rs485_display_state_t *state)
{
    uint16_t crc;

    if ((buffer == NULL) || (state == NULL) || (buffer_size < RS485_FRAME_LENGTH))
    {
        return 0u;
    }

    buffer[RS485_OFS_SOF1]         = (uint8_t)RS485_SOF1;
    buffer[RS485_OFS_SOF2]         = (uint8_t)RS485_SOF2;
    buffer[RS485_OFS_VERSION]      = (uint8_t)RS485_PROTOCOL_VERSION;
    buffer[RS485_OFS_MSG_TYPE]     = (uint8_t)RS485_MSG_DISPLAY_STATE;
    buffer[RS485_OFS_SRC]          = (uint8_t)RS485_ADDR_CENTRAL;
    buffer[RS485_OFS_DST]          = (uint8_t)RS485_ADDR_BROADCAST;
    buffer[RS485_OFS_SEQ]          = sequence;
    buffer[RS485_OFS_PAYLOAD_LEN]  = (uint8_t)RS485_DISPLAY_STATE_PAYLOAD_LEN;
    buffer[RS485_OFS_STATUS]       = state->status;
    buffer[RS485_OFS_FLOOR]        = state->floor_value;
    buffer[RS485_OFS_DIRECTION]    = state->direction;
    buffer[RS485_OFS_SEGMENT_MASK] = (uint8_t)(state->segment_mask & 0x7Fu); /* bit 7 always 0 */

    crc = rs485_crc16_ccitt_false(&buffer[RS485_CRC_FIRST_BYTE],
                                  RS485_CRC_COVERED_LENGTH);

    buffer[RS485_OFS_CRC_HI] = (uint8_t)(crc >> 8);      /* high byte first */
    buffer[RS485_OFS_CRC_LO] = (uint8_t)(crc & 0xFFu);

    return RS485_FRAME_LENGTH;
}
