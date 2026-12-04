/**
 ******************************************************************************
 * @file    segment_patterns.c
 * @brief   Pattern table and lookup (HAL-free). See segment_patterns.h.
 ******************************************************************************
 */
#include "segment_patterns.h"

#include "app_config.h"

/* =============================================================================
 *  CONFIGURATION TABLE - to add a pattern: (1) add an id in segment_patterns.h,
 *  (2) add a row here, (3) handle the id in apply_custom_pattern() in
 *  display_controller.c.
 *
 *  Segment mask bits: bit0=A bit1=B bit2=C bit3=D bit4=E bit5=F bit6=G.
 * ========================================================================== */
#if SEGMENT_PATTERNS_ENABLE
static const segment_pattern_t k_segment_patterns[] =
{
    /*  id                  compare_mask             expected                 statuses                                              priority */
    /* Repair: exactly one of A, G, D on, everything else off. One row per segment,
     * all with the same id. A+G, A+D, G+D and A+G+D match nothing -> logical fault
     * ("NO NUMBER"). */
    {   SEG_PATTERN_REPAIR,     REPAIR_PATTERN_MASK,          REPAIR_PATTERN_A_ONLY,           SEG_PAT_STATUS(RS485_STATUS_SEGMENT_PATTERN_FAULT),   10u },
    {   SEG_PATTERN_REPAIR,     REPAIR_PATTERN_MASK,          REPAIR_PATTERN_G_ONLY,           SEG_PAT_STATUS(RS485_STATUS_SEGMENT_PATTERN_FAULT),   10u },
    {   SEG_PATTERN_REPAIR,     REPAIR_PATTERN_MASK,          REPAIR_PATTERN_D_ONLY,           SEG_PAT_STATUS(RS485_STATUS_SEGMENT_PATTERN_FAULT),   10u },
    /* Floor 1 written as segments E+F: exact match (all other segments off). */
    {   SEG_PATTERN_FLOOR_ONE,  FLOOR_ONE_ALT_PATTERN_MASK,   FLOOR_ONE_ALT_PATTERN_EXPECTED,   SEG_PAT_STATUS(RS485_STATUS_SEGMENT_PATTERN_FAULT),   20u },
    /* Ground floor written as the letter G (segments A,C,D,E,F): exact match. */
    {   SEG_PATTERN_FLOOR_ZERO, FLOOR_ZERO_ALT_PATTERN_MASK,  FLOOR_ZERO_ALT_PATTERN_EXPECTED,  SEG_PAT_STATUS(RS485_STATUS_SEGMENT_PATTERN_FAULT),   20u }
    /* All expected values above are different and every row is an exact match, so
     * no two rows can match the same mask; the priorities only make the order
     * explicit for rows you add later. */
    /* Example (not active): segments A and D only, exact match, same statuses:
     * {   <new id>,       0x7Fu,                   0x09u,                   SEG_PAT_STATUS(RS485_STATUS_SEGMENT_PATTERN_FAULT),   5u }, */
};
#define SEGMENT_PATTERN_COUNT   (sizeof(k_segment_patterns) / sizeof(k_segment_patterns[0]))
#endif

seg_pattern_id_t segment_pattern_match_table(const segment_pattern_t *table,
                                             size_t count,
                                             uint8_t status,
                                             uint8_t segment_mask)
{
    seg_pattern_id_t best = SEG_PATTERN_NONE;
    uint8_t best_priority = 0u;
    size_t i;

    if ((table == NULL) || (status > 7u))
    {
        return SEG_PATTERN_NONE;                /* unknown statuses never match */
    }

    for (i = 0u; i < count; i++)
    {
        const segment_pattern_t *p = &table[i];

        if ((p->statuses & (uint8_t)SEG_PAT_STATUS(status)) == 0u)
        {
            continue;                           /* not allowed on this status */
        }

        /* Selective comparison: only the bits in compare_mask are examined.
         * For a repair row this is (segment_mask & 0x7F) == 0x01, 0x40 or 0x08. */
        if ((uint8_t)(segment_mask & p->compare_mask) != p->expected)
        {
            continue;
        }

        /* Several rows may match: higher priority wins, on a tie the row that
         * comes first in the table wins (strict '>' keeps the earlier one). */
        if ((best == SEG_PATTERN_NONE) || (p->priority > best_priority))
        {
            best = (seg_pattern_id_t)p->id;
            best_priority = p->priority;
        }
    }
    return best;
}

seg_pattern_id_t segment_pattern_match(uint8_t status, uint8_t segment_mask)
{
#if SEGMENT_PATTERNS_ENABLE
    return segment_pattern_match_table(k_segment_patterns, SEGMENT_PATTERN_COUNT,
                                       status, segment_mask);
#else
    (void)status;
    (void)segment_mask;
    return SEG_PATTERN_NONE;
#endif
}
