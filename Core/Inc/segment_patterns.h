/**
 ******************************************************************************
 * @file    segment_patterns.h
 * @brief   Table-driven recognition of special seven-segment patterns (HAL-free).
 *
 * The F103 reports every segment mask that is not a plain digit as status
 * RS485_STATUS_SEGMENT_PATTERN_FAULT, but it still sends the logical mask in
 * byte 11. Before such a frame is shown as a logical fault, the display logic
 * asks this module whether the mask is a KNOWN custom pattern (for example the
 * repair patterns "A alone", "G alone" or "D alone") and, if so, which one.
 *
 * Each table row (segment_patterns.c) has
 *     id            what the pattern means (seg_pattern_id_t)
 *     compare_mask  the segment bits that are examined
 *     expected      the value those bits must have
 *     statuses      bit set of frame statuses on which the row may match
 *     priority      higher wins when several rows match; equal -> earlier row
 * A row matches when
 *     (segment_mask & compare_mask) == expected      and the status is allowed.
 * With compare_mask = 0x7F this is an EXACT match of the seven segments ("only
 * these segments are on"); with a smaller compare_mask it is a selective match
 * ("these segments are on, the others do not matter"). Several rows may share
 * one id (the repair id has one row per segment).
 *
 * WHY THE STATUS FILTER EXISTS: rows name the statuses they may match. All rows
 * are limited to SEGMENT_PATTERN_FAULT, where the F103 has already decided the
 * mask is not a digit. Real digits, direction faults and all-inputs-active are
 * therefore never reinterpreted, whatever bits they contain.
 ******************************************************************************
 */
#ifndef SEGMENT_PATTERNS_H
#define SEGMENT_PATTERNS_H

#include <stddef.h>
#include <stdint.h>

#include "rs485_protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

/** What a recognised pattern means. Add new ids here (before nothing else). */
typedef enum
{
    SEG_PATTERN_NONE   = 0,     /* no custom pattern matched                    */
    SEG_PATTERN_REPAIR = 1,     /* repair / maintenance icon instead of a floor */
    SEG_PATTERN_FLOOR_ONE = 2,  /* segments E+F only: shown as floor 1 (like B+C) */
    SEG_PATTERN_FLOOR_ZERO = 3  /* segments A,C,D,E,F only: shown as floor 0 ("G") */
    /* , SEG_PATTERN_xxx = 4 */
} seg_pattern_id_t;

/** Bit for one frame status, for the `statuses` field: SEG_PAT_STATUS(0x03). */
#define SEG_PAT_STATUS(status)    (1u << (status))
#define SEG_PAT_ANY_STATUS        0xFFu

typedef struct
{
    uint8_t id;             /* seg_pattern_id_t                               */
    uint8_t compare_mask;   /* bits that are examined                         */
    uint8_t expected;       /* required value of the examined bits            */
    uint8_t statuses;       /* SEG_PAT_STATUS() bits on which the row may match */
    uint8_t priority;       /* higher wins; equal priority -> first table row */
} segment_pattern_t;

/**
 * @brief  Look the frame up in the built-in table (segment_patterns.c).
 * @param  status        frame status byte (rs485_status_t value)
 * @param  segment_mask  frame byte 11
 * @return the winning pattern id, or SEG_PATTERN_NONE.
 */
seg_pattern_id_t segment_pattern_match(uint8_t status, uint8_t segment_mask);

/** @brief  Same lookup in an explicit table (used by the built-in lookup). */
seg_pattern_id_t segment_pattern_match_table(const segment_pattern_t *table,
                                             size_t count,
                                             uint8_t status,
                                             uint8_t segment_mask);

#ifdef __cplusplus
}
#endif

#endif /* SEGMENT_PATTERNS_H */
