#include "elevator_display.h"
#include "app_config.h"   /* FLOOR_ZERO_LABEL */
#include <stdlib.h>

/* =======================================================================
 *  Look & feel - tune these to restyle the panel without touching any
 *  rendering logic below.
 * ======================================================================= */

#define BG_COLOR         ST7796_RGB565(22, 20, 41)        /* classic black panel background   */
#define DIGIT_COLOR      ST7796_RGB565(255, 255, 255)  /* white - clean, high-contrast digits (kept white per spec) */
#define ARROW_COLOR_UP   ST7796_RGB565(0, 115, 25)     /* green = going up   */
#define ARROW_COLOR_DOWN ST7796_RGB565(255, 55, 40)    /* red   = going down */

/* Door icon palette - a light "brushed metal" panel color for the doors
 * themselves reads as clean/professional against the black background,
 * with a darker frame and an even darker "shaft" color behind the doors
 * so the open state clearly reads as a gap, not just a color change. */
#define DOOR_FRAME_COLOR      ST7796_RGB565(120, 125, 132)
#define DOOR_OPENING_COLOR    ST7796_RGB565(16, 16, 20)
#define DOOR_PANEL_COLOR      ST7796_RGB565(232, 234, 238)
#define DOOR_PANEL_SEAM_COLOR ST7796_RGB565(150, 153, 160)

/* Header / logo band palette - deliberately muted so it reads as a static
 * badge and never competes with the (colored, animated) direction arrow or
 * the (white) floor digits for attention. The steel tones intentionally
 * echo the door icon's palette so the whole panel feels like one design
 * language rather than a set of unrelated widgets bolted together. */
#define LOGO_BODY_COLOR       ST7796_RGB565(70, 76, 84)
#define LOGO_SEAM_COLOR       ST7796_RGB565(150, 155, 165)
#define CHROME_DIVIDER_COLOR  ST7796_RGB565(40, 43, 48)

/* Digit geometry (one character cell) */
#define DIGIT_WIDTH      100
#define DIGIT_HEIGHT     190
#define DIGIT_SEG_THICK   18
#define DIGIT_INSET        6
#define DIGIT_GAP         14   /* gap between the two character cells   */
#define DIGIT_SLOTS         2  /* max characters shown, e.g. "12", "P3", "H" */

/* Arrow geometry */
#define ARROW_WIDTH       60
#define ARROW_HEIGHT     140

/* Door icon geometry - shown below the floor/arrow group while the
 * elevator is dwelling at a floor (see Elevator_SetDoor() /
 * Elevator_ArriveAtFloor()). */
#define DOOR_ICON_WIDTH     80
#define DOOR_ICON_HEIGHT   100
#define DOOR_FRAME_THICK     6

/* =======================================================================
 *  Vertical layout - the panel reads top to bottom as three clearly
 *  separated bands: [header/logo] -> [floor number + arrow, as one group]
 *  -> [door icon]. TOP_GROUP_GAP and MID_GROUP_GAP are the deliberate
 *  breathing room between those bands; HEADER_DIVIDER_MARGIN controls how
 *  far the two accent lines are inset from the screen edges.
 * ======================================================================= */

#define HEADER_H              70   /* logo band height */
#define HEADER_ICON_W          34
#define HEADER_ICON_H          40
#define HEADER_FRAME_THICK      4
#define HEADER_DIVIDER_MARGIN  40  /* inset from each screen edge for both accent lines */

#define TOP_GROUP_GAP   46   /* header  -> floor/arrow group */
#define MID_GROUP_GAP   40   /* floor/arrow group -> door icon */

/* Spacing between the floor number block and the arrow (horizontal - they
 * sit side by side as one row, which is what makes them read as a single
 * group rather than two unrelated elements). */
#define GROUP_GAP         24

/* Animation: full envelope fade takes roughly (255/ALPHA_STEP)*ANIM_INTERVAL_MS ms.
 * Defaults: (255/15)*20 =~ 340 ms - quick but not abrupt. */
#define ANIM_INTERVAL_MS   20
#define ALPHA_STEP         15

/* Directional segment sweep (runs while the elevator is actually moving,
 * layered on top of the envelope fade above). The arrow's height is split
 * into ARROW_SEGMENTS bands; a soft highlight continuously travels across
 * them in the direction of motion and loops. Tuned with plain integer
 * math (no trig) to keep this cheap enough to run every animation tick.
 *   - ARROW_SEGMENTS:        3 or 4 both look good; 4 gives a slightly
 *                             finer sweep on this arrow height.
 *   - ARROW_WAVE_STEPS:      fixed-point resolution per segment.
 *   - ARROW_WAVE_INCREMENT:  how far the highlight moves per animation
 *                             tick. With the defaults below one full lap
 *                             across all segments takes roughly one second
 *                             ( (ARROW_SEGMENTS*ARROW_WAVE_STEPS) /
 *                               ARROW_WAVE_INCREMENT * ANIM_INTERVAL_MS ).
 *   - ARROW_GLOW_SPAN:       how wide (in wave units) the soft highlight
 *                             is - larger softens/blurs it across more
 *                             segments at once, smaller makes it crisper.
 *   - ARROW_BASE_ALPHA:      the "resting" brightness of a segment that
 *                             isn't currently highlighted, so the arrow's
 *                             full silhouette always stays faintly legible
 *                             between pulses instead of blacking out.
 */
#define ARROW_SEGMENTS         4
#define ARROW_WAVE_STEPS       40
#define ARROW_WAVE_RANGE       (ARROW_SEGMENTS * ARROW_WAVE_STEPS)
#define ARROW_WAVE_INCREMENT   3
#define ARROW_GLOW_SPAN        (ARROW_WAVE_STEPS + ARROW_WAVE_STEPS / 2)
#define ARROW_BASE_ALPHA       50

/* How long the door stays open after Elevator_ArriveAtFloor(). */
#define DOOR_DWELL_MS   2000

/* Negative floors only (not used by the RS-485 display node, which shows 0..9):
 * 1: basement -> "P1","P2"...   0: leading minus sign ("-1"...).
 * The label of floor 0 itself is NOT decided here any more: see
 * FLOOR_ZERO_LABEL in app_config.h. */
#define ELEVATOR_USE_HP_LABELS  1

/* =======================================================================
 *  7-segment glyph engine
 * ======================================================================= */

#define SEG_A 0x01u
#define SEG_B 0x02u
#define SEG_C 0x04u
#define SEG_D 0x08u
#define SEG_E 0x10u
#define SEG_F 0x20u
#define SEG_G 0x40u
#define SEG_GH 0x80u   /* half-length inner bar of the letter G (right half of the middle row) */
#define SEG_BLANK 0x00u

static const uint8_t s_digitSegments[10] =
{
    /* 0 */ SEG_A | SEG_B | SEG_C | SEG_D | SEG_E | SEG_F,
    /* 1 */ SEG_B | SEG_C,
    /* 2 */ SEG_A | SEG_B | SEG_G | SEG_E | SEG_D,
    /* 3 */ SEG_A | SEG_B | SEG_G | SEG_C | SEG_D,
    /* 4 */ SEG_F | SEG_G | SEG_B | SEG_C,
    /* 5 */ SEG_A | SEG_F | SEG_G | SEG_C | SEG_D,
    /* 6 */ SEG_A | SEG_F | SEG_G | SEG_E | SEG_D | SEG_C,
    /* 7 */ SEG_A | SEG_B | SEG_C,
    /* 8 */ SEG_A | SEG_B | SEG_C | SEG_D | SEG_E | SEG_F | SEG_G,
    /* 9 */ SEG_A | SEG_B | SEG_C | SEG_D | SEG_F | SEG_G,
};

#define SEG_CHAR_H     (SEG_B | SEG_C | SEG_E | SEG_F | SEG_G)   /* two stems + middle bridge */
#define SEG_CHAR_P     (SEG_A | SEG_B | SEG_E | SEG_F | SEG_G)
#define SEG_CHAR_MINUS (SEG_G)
#define SEG_CHAR_G     (SEG_A | SEG_C | SEG_D | SEG_E | SEG_F | SEG_GH)   /* "G": a 0 without the B bar, plus the inner bar */

/* Floor 0 label, selected at compile time (display layer only; the frame on
 * the wire always carries the number 0). */
#if   (FLOOR_ZERO_LABEL == 'G')
#define SEG_ZERO_LABEL  SEG_CHAR_G
#elif (FLOOR_ZERO_LABEL == 'P')
#define SEG_ZERO_LABEL  SEG_CHAR_P
#elif (FLOOR_ZERO_LABEL == 'H')
#define SEG_ZERO_LABEL  SEG_CHAR_H
#elif (FLOOR_ZERO_LABEL == '0')
#define SEG_ZERO_LABEL  (SEG_A | SEG_B | SEG_C | SEG_D | SEG_E | SEG_F)
#else
#error "FLOOR_ZERO_LABEL must be 'G', 'P', 'H' or '0'"
#endif

/* Internal "no floor to show" marker, drawn as the text "NO NUMBER". Never a real floor
 * (Elevator_SetFloor() clamps to -9..99). */
#define ELEV_FLOOR_UNKNOWN_VALUE  0x7FFE
/* Second internal marker: the repair icon is shown in the digit block instead of
 * a floor (see Elevator_SetRepairIcon()). Also never a real floor. */
#define ELEV_FLOOR_REPAIR_VALUE   0x7FFD
/* Repair status text */
#define REPAIR_TEXT_X              5
#define REPAIR_TEXT_BOTTOM_MARGIN  3
/* -----------------------------------------------------------------------
 *  Anti-aliased segment geometry
 *
 *  Every segment is a convex polygon with 45-degree pointed ends (a hexagon;
 *  the inner bar of the letter G is a pentagon with a flat left end). The
 *  outer extents are the same as before (x 6..94, y 6..184 inside the
 *  100 x 190 cell), so the layout does not change.
 *
 *  Segments lie on the centre lines of the old rectangles. Each tip is pulled
 *  back by SEG_GAP from the corner point where two centre lines meet; because
 *  the facing chamfers are parallel this leaves an even gap of
 *  2 * SEG_GAP / sqrt(2) pixels (2.8 px for SEG_GAP = 2) at every junction.
 *
 *  Coverage (0..255) of one pixel is estimated from the signed distance of the
 *  pixel centre to each edge: coverage = clamp(0.5 + distance) of the nearest
 *  edge. This is exact for the axis-aligned edges (they sit on pixel
 *  boundaries, so they stay crisp) and gives a smooth 1 px ramp on the
 *  diagonal edges. All arithmetic is integer: positions are kept in half-pixel
 *  units (pixel centre = 2*px + 1) so no fractions are needed, and the
 *  1/sqrt(2) of the diagonal edges is a constant factor (AA_K_DIAG).
 *  Pixels fully inside give 255, pixels outside give 0 (exact colours).
 * ----------------------------------------------------------------------- */

#define SEG_HALF     (DIGIT_SEG_THICK / 2)
#define SEG_GAP      2
#define SEG_CX_L     (DIGIT_INSET + SEG_HALF)                    /* left stems centre line  */
#define SEG_CX_R     (DIGIT_WIDTH - DIGIT_INSET - SEG_HALF)      /* right stems centre line */
#define SEG_CY_A     (DIGIT_INSET + SEG_HALF)                    /* top bar centre line     */
#define SEG_CY_G     (DIGIT_HEIGHT / 2)                          /* middle bar centre line  */
#define SEG_CY_D     (DIGIT_HEIGHT - DIGIT_INSET - SEG_HALF)     /* bottom bar centre line  */
#define SEG_HX0      (SEG_CX_L + SEG_GAP)                        /* horizontal bars: tips   */
#define SEG_HX1      (SEG_CX_R - SEG_GAP)
#define SEG_VY0_U    (SEG_CY_A + SEG_GAP)                        /* upper stems: tips       */
#define SEG_VY1_U    (SEG_CY_G - SEG_GAP)
#define SEG_VY0_L    (SEG_CY_G + SEG_GAP)                        /* lower stems: tips       */
#define SEG_VY1_L    (SEG_CY_D - SEG_GAP)
#define GLYPH_G_BAR_X0  (DIGIT_WIDTH / 2 - 4)                    /* flat left end of the G bar */

#define AA_K_AXIS    128   /* coverage units per half-pixel of distance, axis-aligned edge */
#define AA_K_DIAG     90   /* same for a 45-degree edge (128 / sqrt(2))                    */

/* min(cov, coverage given by one edge); v = signed distance in half-pixels
 * (> 0 inside), k = AA_K_AXIS or AA_K_DIAG. Clamping is done once at the end. */
static int32_t AaEdge(int32_t v, int32_t k, int32_t cov)
{
    const int32_t c = 128 + v * k;
    return (c < cov) ? c : cov;
}

static int32_t AaClamp(int32_t cov)
{
    if (cov < 0)   return 0;
    if (cov > 255) return 255;
    return cov;
}

/* Horizontal segment, tips (x0,cy) and (x1,cy), half thickness h. All values
 * in half-pixel units. flatLeft: vertical flat left end instead of a tip. */
static int32_t HexHCoverage(int32_t X, int32_t Y, int32_t x0, int32_t x1,
                            int32_t cy, int32_t h, uint8_t flatLeft)
{
    int32_t c = 255;

    c = AaEdge(Y - (cy - h), AA_K_AXIS, c);                  /* top edge    */
    c = AaEdge((cy + h) - Y, AA_K_AXIS, c);                  /* bottom edge */
    if (c <= 0) return 0;

    if (flatLeft)
    {
        c = AaEdge(X - x0, AA_K_AXIS, c);                    /* flat left end */
    }
    else
    {
        c = AaEdge((X + Y) - (x0 + cy), AA_K_DIAG, c);       /* upper-left chamfer  */
        c = AaEdge((X - Y) - (x0 - cy), AA_K_DIAG, c);       /* lower-left chamfer  */
    }
    c = AaEdge((x1 - cy) - (X - Y), AA_K_DIAG, c);           /* upper-right chamfer */
    c = AaEdge((x1 + cy) - (X + Y), AA_K_DIAG, c);           /* lower-right chamfer */
    return c;
}

/* Vertical segment, tips (cx,y0) and (cx,y1), half thickness h (half-pixels). */
static int32_t HexVCoverage(int32_t X, int32_t Y, int32_t cx, int32_t y0,
                            int32_t y1, int32_t h)
{
    int32_t c = 255;

    c = AaEdge(X - (cx - h), AA_K_AXIS, c);                  /* left edge   */
    c = AaEdge((cx + h) - X, AA_K_AXIS, c);                  /* right edge  */
    if (c <= 0) return 0;

    c = AaEdge((X + Y) - (cx + y0), AA_K_DIAG, c);           /* top-left chamfer     */
    c = AaEdge((cx - y0) - (X - Y), AA_K_DIAG, c);           /* top-right chamfer    */
    c = AaEdge((X - Y) - (cx - y1), AA_K_DIAG, c);           /* bottom-left chamfer  */
    c = AaEdge((cx + y1) - (X + Y), AA_K_DIAG, c);           /* bottom-right chamfer */
    return c;
}

/* The wrappers take whole-pixel geometry, skip pixels outside the segment's
 * bounding box cheaply, and return the clamped coverage 0..255. */
static int32_t CovH(int16_t px, int16_t py, int32_t X, int32_t Y,
                    int32_t cy, int32_t x0, int32_t x1, uint8_t flatLeft)
{
    if (py < cy - SEG_HALF || py >= cy + SEG_HALF || px < x0 - 1 || px > x1) return 0;
    return AaClamp(HexHCoverage(X, Y, 2 * x0, 2 * x1, 2 * cy, 2 * SEG_HALF, flatLeft));
}

static int32_t CovV(int16_t px, int16_t py, int32_t X, int32_t Y,
                    int32_t cx, int32_t y0, int32_t y1)
{
    if (px < cx - SEG_HALF || px >= cx + SEG_HALF || py < y0 - 1 || py > y1) return 0;
    return AaClamp(HexVCoverage(X, Y, 2 * cx, 2 * y0, 2 * y1, 2 * SEG_HALF));
}

/* Coverage (0 = background, 255 = full segment colour) of local pixel (px,py)
 * inside a DIGIT_WIDTH x DIGIT_HEIGHT cell for the active segments of segMask.
 * Segments never overlap (they are separated by the junction gaps), so their
 * coverages simply add. */
static uint8_t GlyphCoverage(uint8_t segMask, int16_t px, int16_t py)
{
    const int32_t X = 2 * (int32_t)px + 1;      /* pixel centre, half-pixel units */
    const int32_t Y = 2 * (int32_t)py + 1;
    int32_t cov = 0;

    if (segMask == SEG_BLANK) return 0;

    if (segMask & SEG_A)  cov += CovH(px, py, X, Y, SEG_CY_A, SEG_HX0, SEG_HX1, 0);
    if (segMask & SEG_G)  cov += CovH(px, py, X, Y, SEG_CY_G, SEG_HX0, SEG_HX1, 0);
    if (segMask & SEG_D)  cov += CovH(px, py, X, Y, SEG_CY_D, SEG_HX0, SEG_HX1, 0);
    if (segMask & SEG_GH) cov += CovH(px, py, X, Y, SEG_CY_G, GLYPH_G_BAR_X0, SEG_HX1, 1);
    if (segMask & SEG_F)  cov += CovV(px, py, X, Y, SEG_CX_L, SEG_VY0_U, SEG_VY1_U);
    if (segMask & SEG_B)  cov += CovV(px, py, X, Y, SEG_CX_R, SEG_VY0_U, SEG_VY1_U);
    if (segMask & SEG_E)  cov += CovV(px, py, X, Y, SEG_CX_L, SEG_VY0_L, SEG_VY1_L);
    if (segMask & SEG_C)  cov += CovV(px, py, X, Y, SEG_CX_R, SEG_VY0_L, SEG_VY1_L);

    return (uint8_t)AaClamp(cov);
}

/* Builds up to DIGIT_SLOTS segment masks for a floor value. Returns the
 * number of characters used (1 or 2). */
static uint8_t BuildFloorLabel(int16_t floor, uint8_t slots[DIGIT_SLOTS])
{
    if (floor == 0)
    {
        slots[0] = SEG_ZERO_LABEL;
        return 1;
    }

#if ELEVATOR_USE_HP_LABELS
    if (floor < 0)
    {
        int16_t lvl = (int16_t)(-floor);
        if (lvl > 9) lvl = 9; /* clamp - see README to extend to 3-char labels */
        slots[0] = SEG_CHAR_P;
        slots[1] = s_digitSegments[lvl];
        return 2;
    }
#else
    if (floor < 0)
    {
        int16_t lvl = (int16_t)(-floor);
        if (lvl > 9) lvl = 9;
        slots[0] = SEG_CHAR_MINUS;
        slots[1] = s_digitSegments[lvl];
        return 2;
    }
#endif

    if (floor > 99) floor = 99;
    if (floor <= 9)
    {
        slots[0] = s_digitSegments[floor];
        return 1;
    }
    slots[0] = s_digitSegments[(floor / 10) % 10];
    slots[1] = s_digitSegments[floor % 10];
    return 2;
}

/* =======================================================================
 *  Layout
 * ======================================================================= */

#define DIGIT_GROUP_WIDTH  (DIGIT_SLOTS * DIGIT_WIDTH + (DIGIT_SLOTS - 1) * DIGIT_GAP)
#define TILE_MAX_WIDTH     (DIGIT_GROUP_WIDTH > ARROW_WIDTH ? DIGIT_GROUP_WIDTH : ARROW_WIDTH)
#define TILE_ROWS          10

static uint8_t s_tileBuf[TILE_MAX_WIDTH * TILE_ROWS * 2];

static uint16_t s_digitX, s_digitY;
static uint16_t s_arrowX, s_arrowY;
static uint16_t s_doorX, s_doorY;
static uint16_t s_midDividerY;

static void ComputeLayout(void)
{
    uint16_t totalWidth = DIGIT_GROUP_WIDTH + GROUP_GAP + ARROW_WIDTH;

    s_digitX = (ST7796_WIDTH - totalWidth) / 2;
    s_digitY = HEADER_H + TOP_GROUP_GAP;

    s_arrowX = s_digitX + DIGIT_GROUP_WIDTH + GROUP_GAP;
    s_arrowY = s_digitY + (DIGIT_HEIGHT - ARROW_HEIGHT) / 2;

    s_doorX = (ST7796_WIDTH - DOOR_ICON_WIDTH) / 2;
    s_doorY = (uint16_t)(s_digitY + DIGIT_HEIGHT + MID_GROUP_GAP);

    /* thin accent line centered in the mid gap, between the floor/arrow
     * group and the door icon */
    s_midDividerY = (uint16_t)(s_digitY + DIGIT_HEIGHT + MID_GROUP_GAP / 2 - 1);
}

/* =======================================================================
 *  Static chrome - header/logo band and the two accent divider lines.
 *  Drawn exactly once from Elevator_Init(); none of this ever needs to be
 *  redrawn, so it costs nothing during normal operation.
 * ======================================================================= */

static void DrawLayoutChrome(void)
{
    uint16_t iconX = (ST7796_WIDTH - HEADER_ICON_W) / 2;
    uint16_t iconY = (uint16_t)((HEADER_H - HEADER_ICON_H) / 2 - 4);

    /* Minimal elevator-cabin glyph: a solid body with an inset cutout
     * (reads as the cabin's glazed doors) split by a center seam - the
     * same visual language as the door icon lower on the screen, so the
     * header reads as "this panel belongs to the same machine" rather
     * than a generic logo slapped on top. */
    ST7796_FillRect(iconX, iconY, HEADER_ICON_W, HEADER_ICON_H, LOGO_BODY_COLOR);
    ST7796_FillRect((uint16_t)(iconX + HEADER_FRAME_THICK), (uint16_t)(iconY + HEADER_FRAME_THICK),
                     (uint16_t)(HEADER_ICON_W - 2 * HEADER_FRAME_THICK),
                     (uint16_t)(HEADER_ICON_H - 2 * HEADER_FRAME_THICK), BG_COLOR);
    ST7796_FillRect((uint16_t)(iconX + HEADER_ICON_W / 2 - 1), (uint16_t)(iconY + HEADER_FRAME_THICK),
                     2, (uint16_t)(HEADER_ICON_H - 2 * HEADER_FRAME_THICK), LOGO_SEAM_COLOR);

    /* Divider under the header */
    ST7796_FillRect(HEADER_DIVIDER_MARGIN, (uint16_t)(HEADER_H - 2),
                     (uint16_t)(ST7796_WIDTH - 2 * HEADER_DIVIDER_MARGIN), 2, CHROME_DIVIDER_COLOR);

    /* Divider between the floor/arrow group and the door icon - visually
     * ties the digits and arrow together as one panel, separate from the
     * door status below */
    ST7796_FillRect(HEADER_DIVIDER_MARGIN, s_midDividerY,
                     (uint16_t)(ST7796_WIDTH - 2 * HEADER_DIVIDER_MARGIN), 2, CHROME_DIVIDER_COLOR);
}

/* =======================================================================
 *  Tile rendering (digit block)
 * ======================================================================= */

/* ---- "NO NUMBER" text for the digit block ------------------------------------
 * Shown instead of a floor when no trusted floor exists (start-up, link lost,
 * logical fault). 5x7 bitmap capitals, scaled, centred in the digit block, in a
 * dimmer colour than the white digits so it cannot be mistaken for a floor. */

#define NOTEXT_SCALE      5
#define NOTEXT_COLOR      ST7796_RGB565(160, 164, 172)
#define NOTEXT_LINE_GAP   (4 * NOTEXT_SCALE)

/* One row per byte, bit 4 = leftmost column. Only the needed letters exist. */
static const uint8_t *NoTextGlyph(char c)
{
    static const uint8_t gN[7] = { 0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11 };
    static const uint8_t gO[7] = { 0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E };
    static const uint8_t gU[7] = { 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E };
    static const uint8_t gM[7] = { 0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11 };
    static const uint8_t gB[7] = { 0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E };
    static const uint8_t gE[7] = { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F };
    static const uint8_t gR[7] = { 0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11 };

    switch (c)
    {
        case 'N': return gN;
        case 'O': return gO;
        case 'U': return gU;
        case 'M': return gM;
        case 'B': return gB;
        case 'E': return gE;
        case 'R': return gR;
        default:  return 0;
    }
}

/* Colour of pixel (x,y) inside the DIGIT_GROUP_WIDTH x DIGIT_HEIGHT block:
 * line 1 "NO", line 2 "NUMBER". */
static uint16_t NoNumberPixelColor(int16_t x, int16_t y)
{
    static const char line1[] = "NO";
    static const char line2[] = "NUMBER";
    const int16_t lineH  = 7 * NOTEXT_SCALE;
    const int16_t pitch  = 6 * NOTEXT_SCALE;            /* 5 glyph columns + 1 blank */
    const int16_t totalH = (int16_t)(2 * lineH + NOTEXT_LINE_GAP);
    const int16_t top    = (int16_t)((DIGIT_HEIGHT - totalH) / 2);

    for (int16_t line = 0; line < 2; line++)
    {
        const char *text = (line == 0) ? line1 : line2;
        const int16_t n  = (line == 0) ? (int16_t)(sizeof(line1) - 1) : (int16_t)(sizeof(line2) - 1);
        const int16_t y0 = (int16_t)(top + line * (lineH + NOTEXT_LINE_GAP));

        if (y < y0 || y >= y0 + lineH) continue;

        const int16_t w  = (int16_t)(n * pitch - NOTEXT_SCALE);
        const int16_t x0 = (int16_t)((DIGIT_GROUP_WIDTH - w) / 2);
        if (x < x0 || x >= x0 + w) return BG_COLOR;

        const int16_t rx     = (int16_t)(x - x0);
        const int16_t gi     = (int16_t)(rx / pitch);
        const int16_t within = (int16_t)(rx - gi * pitch);
        if (within >= 5 * NOTEXT_SCALE) return BG_COLOR;     /* gap between letters */

        const uint8_t *g = NoTextGlyph(text[gi]);
        if (g == 0) return BG_COLOR;

        const int16_t gcol = (int16_t)(within / NOTEXT_SCALE);
        const int16_t grow = (int16_t)((y - y0) / NOTEXT_SCALE);
        return ((g[grow] >> (4 - gcol)) & 1u) ? NOTEXT_COLOR : BG_COLOR;
    }
    return BG_COLOR;
}

static void RenderNoNumberTile(void)
{
    for (uint16_t chunkStart = 0; chunkStart < DIGIT_HEIGHT; chunkStart += TILE_ROWS)
    {
        uint16_t rows = TILE_ROWS;
        if (chunkStart + rows > DIGIT_HEIGHT) rows = DIGIT_HEIGHT - chunkStart;

        for (uint16_t r = 0; r < rows; r++)
        {
            int16_t py = (int16_t)(chunkStart + r);
            for (uint16_t col = 0; col < DIGIT_GROUP_WIDTH; col++)
            {
                uint16_t color = NoNumberPixelColor((int16_t)col, py);
                uint32_t idx = ((uint32_t)r * DIGIT_GROUP_WIDTH + col) * 2;
                s_tileBuf[idx]     = (uint8_t)(color >> 8);
                s_tileBuf[idx + 1] = (uint8_t)(color & 0xFF);
            }
        }

        ST7796_SetAddressWindow(s_digitX, (uint16_t)(s_digitY + chunkStart),
                                 (uint16_t)(s_digitX + DIGIT_GROUP_WIDTH - 1),
                                 (uint16_t)(s_digitY + chunkStart + rows - 1));
        ST7796_BeginPixelStream();
        ST7796_PushPixels(s_tileBuf, (uint16_t)(DIGIT_GROUP_WIDTH * rows * 2));
        ST7796_EndPixelStream();
    }
}

/* ---- Repair icon (open-end wrench) for the digit block ------------------------
 * Drawn in the digit block instead of a floor number while the repair pattern
 * is active. Same technique as the digits: integer-only coverage (0..255) per
 * pixel from signed edge distances, blended against the background with
 * ST7796_BlendColor565(); pixels inside get the exact icon colour, pixels
 * outside the exact background colour.
 *
 * The wrench lies on the 45-degree diagonal with its jaws up-right. It is built
 * from circles and half-planes:   head disk - jaw slot  +  handle - tail hole.
 * All geometry is in half-pixel units relative to (REPAIR_CX, REPAIR_CY):
 *     u2 = dx - dy   grows toward the head   (= distance along the diagonal * sqrt2)
 *     p2 = dx + dy   sideways offset         (= distance across the diagonal * sqrt2)
 * A circle edge uses distance ~ (R^2 - r^2) / (2R); a 45-degree edge uses a
 * distance in "sqrt2 units" and the AA_K_DIAG factor of the digit engine.
 * Union = max of coverages, subtraction = min(a, 255 - b). */

/* Repair icon: metallic silver with a subtle blue accent */
#define REPAIR_ICON_COLOR       ST7796_RGB565(230, 238, 248)
#define REPAIR_ICON_SHADOW      ST7796_RGB565(167, 181, 204)
#define REPAIR_ICON_HIGHLIGHT   ST7796_RGB565(255, 255, 255)
#define REPAIR_ICON_BLUE        ST7796_RGB565(59, 130, 246)

#define REPAIR_DRAW_CX          (DIGIT_GROUP_WIDTH / 2)
#define REPAIR_DRAW_CY          55
#define REPAIR_SCALE_PERCENT    65

#define REPAIR_TEXT_SCALE       3
#define REPAIR_TEXT_COLOR       0xf9e0
#define REPAIR_TEXT_TOP         130
#define REPAIR_TEXT_LINE_GAP    6

#define WR_SQ2(n)           (((n) * 1414) / 1000)         /* n * sqrt(2), integer */

#define WR_HEAD_CX          62      /* head disk centre (31,-31) px, radius 46 px */
#define WR_HEAD_CY          (-62)
#define WR_HEAD_R           92
#define WR_SLOT_CX          70      /* jaw slot: round bottom centre (35,-35) px, half width 17 px */
#define WR_SLOT_CY          (-70)
#define WR_SLOT_R           34
#define WR_SLOT_U2          140     /* u2 of the slot's bottom centre: 70 - (-70) */
#define WR_HANDLE_W         30      /* handle half width 15 px */
#define WR_HANDLE_U2_0      (-204)  /* u2 of the tail cap centre */
#define WR_HANDLE_U2_1      57      /* u2 where the handle ends, inside the head */
#define WR_TAIL_CX          (-102)  /* tail cap centre (-51,51) px, radius 15 px */
#define WR_TAIL_CY          102
#define WR_TAIL_R           30
#define WR_HOLE_CX          (-88)   /* tail hole (-44,44) px, radius 6 px */
#define WR_HOLE_CY          88
#define WR_HOLE_R           12

static int32_t WrMin(int32_t a, int32_t b) { return (a < b) ? a : b; }
static int32_t WrMax(int32_t a, int32_t b) { return (a > b) ? a : b; }

/* Unclamped coverage of a disk (centre cx,cy, radius r; all half-pixels). */
static int32_t WrDisk(int32_t dx, int32_t dy, int32_t cx, int32_t cy, int32_t r)
{
    const int32_t ex = dx - cx;
    const int32_t ey = dy - cy;
    return 128 + (((r * r) - (ex * ex + ey * ey)) * AA_K_AXIS) / (2 * r);
}

/* Coverage 0..255 of local pixel (x,y) of the DIGIT_GROUP_WIDTH x DIGIT_HEIGHT block. */
static uint8_t RepairIconCoverage(int16_t x, int16_t y)
{
    int32_t dx, dy, u2, p2, ap2;
    int32_t head, slot, handle, hole, a, b;

    /* Smaller wrench, positioned above the status text */
    if (x < REPAIR_DRAW_CX - 51 ||
        x >= REPAIR_DRAW_CX + 51 ||
        y < REPAIR_DRAW_CY - 51 ||
        y >= REPAIR_DRAW_CY + 51)
    {
        return 0;
    }

    /* Inverse scale into the original wrench geometry */
    dx = ((2 * ((int32_t)x - REPAIR_DRAW_CX) + 1)
          * 100) / REPAIR_SCALE_PERCENT;

    dy = ((2 * ((int32_t)y - REPAIR_DRAW_CY) + 1)
          * 100) / REPAIR_SCALE_PERCENT;

    u2  = dx - dy;
    p2  = dx + dy;
    ap2 = (p2 < 0) ? -p2 : p2;

    /* Wrench head with the open jaw */
    head = AaClamp(
        WrDisk(dx, dy, WR_HEAD_CX, WR_HEAD_CY, WR_HEAD_R));

    slot = AaClamp(
        WrMin(128 + (u2 - WR_SLOT_U2) * AA_K_DIAG,
              128 + (WR_SQ2(WR_SLOT_R) - ap2) * AA_K_DIAG));

    slot = WrMax(
        slot,
        AaClamp(WrDisk(dx, dy,
                       WR_SLOT_CX, WR_SLOT_CY, WR_SLOT_R)));

    a = WrMin(head, 255 - slot);

    /* Handle with a circular end and a hollow opening */
    handle = AaClamp(
        WrMin(
            WrMin(128 + (u2 - WR_HANDLE_U2_0) * AA_K_DIAG,
                  128 + (WR_HANDLE_U2_1 - u2) * AA_K_DIAG),
            128 + (WR_SQ2(WR_HANDLE_W) - ap2) * AA_K_DIAG));

    handle = WrMax(
        handle,
        AaClamp(WrDisk(dx, dy,
                       WR_TAIL_CX, WR_TAIL_CY, WR_TAIL_R)));

    hole = AaClamp(
        WrDisk(dx, dy, WR_HOLE_CX, WR_HOLE_CY, WR_HOLE_R));

    b = WrMin(handle, 255 - hole);

    return (uint8_t)AaClamp(WrMax(a, b));
}

static const uint8_t *RepairStatusGlyph(char c)
{
    static const uint8_t gT[7] = {
        0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04
    };

    static const uint8_t gF[7] = {
        0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10
    };

    static const uint8_t gS[7] = {
        0x0E, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E
    };

    static const uint8_t gV[7] = {
        0x11, 0x11, 0x11, 0x11, 0x0A, 0x0A, 0x04
    };

    static const uint8_t gI[7] = {
        0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E
    };

    static const uint8_t gC[7] = {
        0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E
    };

    switch (c)
    {
        case 'T': return gT;
        case 'F': return gF;
        case 'S': return gS;
        case 'V': return gV;
        case 'I': return gI;
        case 'C': return gC;

        default:
            return NoTextGlyph(c);
    }
}

static uint8_t RepairStatusPixelOn(int16_t x, int16_t y)
{
    static const char line1[] = "OUT OF";
    static const char line2[] = "SERVICE";

    const int16_t scale = REPAIR_TEXT_SCALE;
    const int16_t lineH = 7 * scale;
    const int16_t pitch = 6 * scale;

    for (int16_t line = 0; line < 2; line++)
    {
        const char *str = (line == 0) ? line1 : line2;
        int16_t len = (line == 0) ? 6 : 7;

        int16_t width = len * pitch - scale;
        int16_t x0 = (DIGIT_GROUP_WIDTH - width) / 2;

        int16_t y0 = REPAIR_TEXT_TOP
                   + line * (lineH + REPAIR_TEXT_LINE_GAP);

        if (x < x0 || x >= x0 + width ||
            y < y0 || y >= y0 + lineH)
        {
            continue;
        }

        int16_t rx = x - x0;
        int16_t ry = y - y0;

        int16_t index = rx / pitch;
        int16_t gx = (rx % pitch) / scale;
        int16_t gy = ry / scale;

        if (gx >= 5 || index >= len)
            return 0;

        const uint8_t *glyph = RepairStatusGlyph(str[index]);

        if (glyph == NULL)
            return 0;

        return (uint8_t)((glyph[gy] >> (4 - gx)) & 1u);
    }

    return 0;
}


static void RenderRepairIconTile(void)
{
    for (uint16_t chunkStart = 0;
         chunkStart < DIGIT_HEIGHT;
         chunkStart += TILE_ROWS)
    {
        uint16_t rows = TILE_ROWS;

        if (chunkStart + rows > DIGIT_HEIGHT)
            rows = DIGIT_HEIGHT - chunkStart;

        for (uint16_t r = 0; r < rows; r++)
        {
            int16_t py = (int16_t)(chunkStart + r);

            for (uint16_t col = 0;
                 col < DIGIT_GROUP_WIDTH;
                 col++)
            {
                int16_t px = (int16_t)col;

                uint8_t cov = RepairIconCoverage(px, py);
                uint16_t color = BG_COLOR;

                if (cov != 0)
                {
                    /* Metallic shading along the wrench body */
                    uint16_t metal;

                    if (py < REPAIR_DRAW_CY - 15)
                        metal = REPAIR_ICON_HIGHLIGHT;
                    else if (py < REPAIR_DRAW_CY + 5)
                        metal = REPAIR_ICON_COLOR;
                    else
                        metal = REPAIR_ICON_SHADOW;

                    /* Blue accent on the outer edge */
                    if (cov < 190)
                        metal = REPAIR_ICON_BLUE;

                    color = (cov == 255)
                          ? metal
                          : ST7796_BlendColor565(
                                metal, BG_COLOR, cov);
                }

                /* Status text is rendered over the background */
                if (RepairStatusPixelOn(px, py))
                    color = REPAIR_TEXT_COLOR;

                uint32_t idx =
                    ((uint32_t)r * DIGIT_GROUP_WIDTH + col) * 2;

                s_tileBuf[idx]     = (uint8_t)(color >> 8);
                s_tileBuf[idx + 1] = (uint8_t)(color & 0xFF);
            }
        }

        ST7796_SetAddressWindow(
            s_digitX,
            (uint16_t)(s_digitY + chunkStart),
            (uint16_t)(s_digitX + DIGIT_GROUP_WIDTH - 1),
            (uint16_t)(s_digitY + chunkStart + rows - 1));

        ST7796_BeginPixelStream();

        ST7796_PushPixels(
            s_tileBuf,
            (uint16_t)(DIGIT_GROUP_WIDTH * rows * 2));

        ST7796_EndPixelStream();
    }
}

static void RenderDigitGroupTile(int16_t floor)
{
    if (floor == ELEV_FLOOR_REPAIR_VALUE)
    {
        RenderRepairIconTile();
        return;
    }
    if (floor == ELEV_FLOOR_UNKNOWN_VALUE)
    {
        RenderNoNumberTile();
        return;
    }

    uint8_t slots[DIGIT_SLOTS] = { SEG_BLANK, SEG_BLANK };
    uint8_t count = BuildFloorLabel(floor, slots);

    uint16_t contentWidth = count * DIGIT_WIDTH + (count - 1) * DIGIT_GAP;
    uint16_t startOffset = (DIGIT_GROUP_WIDTH - contentWidth) / 2; /* keeps digits
        centered inside the fixed-width group even when the label is
        shorter (e.g. "5" vs "12"), so the arrow never has to shift. */

    for (uint16_t chunkStart = 0; chunkStart < DIGIT_HEIGHT; chunkStart += TILE_ROWS)
    {
        uint16_t rows = TILE_ROWS;
        if (chunkStart + rows > DIGIT_HEIGHT) rows = DIGIT_HEIGHT - chunkStart;

        for (uint16_t r = 0; r < rows; r++)
        {
            int16_t py = (int16_t)(chunkStart + r);
            for (uint16_t col = 0; col < DIGIT_GROUP_WIDTH; col++)
            {
                uint16_t color = BG_COLOR;
                int16_t local = (int16_t)col - (int16_t)startOffset;

                if (local >= 0 && local < (int16_t)contentWidth)
                {
                    uint16_t cellPitch = DIGIT_WIDTH + DIGIT_GAP;
                    uint16_t slotIdx = local / cellPitch;
                    int16_t withinX = local - slotIdx * cellPitch;

                    if (withinX < DIGIT_WIDTH)
                    {
                        uint8_t cov = GlyphCoverage(slots[slotIdx], withinX, py);

                        if (cov == 255)
                        {
                            color = DIGIT_COLOR;                 /* fully inside: exact colour */
                        }
                        else if (cov != 0)
                        {
                            color = ST7796_BlendColor565(DIGIT_COLOR, BG_COLOR, cov);   /* edge */
                        }
                    }
                }

                uint32_t idx = ((uint32_t)r * DIGIT_GROUP_WIDTH + col) * 2;
                s_tileBuf[idx]     = (uint8_t)(color >> 8);
                s_tileBuf[idx + 1] = (uint8_t)(color & 0xFF);
            }
        }

        ST7796_SetAddressWindow(s_digitX, (uint16_t)(s_digitY + chunkStart),
                                 (uint16_t)(s_digitX + DIGIT_GROUP_WIDTH - 1),
                                 (uint16_t)(s_digitY + chunkStart + rows - 1));
        ST7796_BeginPixelStream();
        ST7796_PushPixels(s_tileBuf, (uint16_t)(DIGIT_GROUP_WIDTH * rows * 2));
        ST7796_EndPixelStream();
    }
}

/* =======================================================================
 *  Tile rendering (direction arrow, alpha-blended against BG_COLOR)
 * ======================================================================= */

static uint8_t ArrowPixelOn(ElevatorDir_t dir, int16_t px, int16_t py)
{
    if (dir == ELEV_DIR_NONE) return 0;

    int16_t rowFromTip = (dir == ELEV_DIR_UP) ? (int16_t)(py + 1) : (int16_t)(ARROW_HEIGHT - py);
    int16_t halfW = (int16_t)(((int32_t)rowFromTip * (ARROW_WIDTH / 2)) / ARROW_HEIGHT);
    if (halfW < 1) halfW = 1;

    int16_t cx = ARROW_WIDTH / 2;
    return (px >= cx - halfW && px < cx + halfW) ? 1 : 0;
}

/* Current position of the directional highlight, in fixed-point "wave
 * units" (see ARROW_WAVE_* above). Advanced by Elevator_Process() only
 * while the arrow is actually visible (moving, or still fading out) -
 * see the efficiency note in Elevator_Process(). */
static uint16_t s_wavePos = 0;

/* Blend weight (0-255) for one arrow segment at the current wave position.
 * segIndex 0 = topmost band, ARROW_SEGMENTS-1 = bottommost band (matching
 * pixel row order). "order" re-maps that into direction-of-travel order:
 * for UP the bottom segment lights first (order 0) and the top segment
 * lights last, for DOWN it's the reverse - so the highlight always seems
 * to travel the way the elevator is actually going. Everything is plain
 * integer math so this is cheap to call per segment, per animation tick. */
static uint8_t SegmentGlowAlpha(uint8_t segIndex, ElevatorDir_t dir)
{
    uint8_t order = (dir == ELEV_DIR_UP) ? (uint8_t)(ARROW_SEGMENTS - 1 - segIndex) : segIndex;
    int32_t center = (int32_t)order * ARROW_WAVE_STEPS + ARROW_WAVE_STEPS / 2;
    int32_t dist = (int32_t)s_wavePos - center;

    /* shortest signed distance on the wrapping ring, so the highlight
     * blends smoothly across the loop point instead of jumping */
    if (dist > ARROW_WAVE_RANGE / 2)         dist -= ARROW_WAVE_RANGE;
    if (dist < -(ARROW_WAVE_RANGE / 2))      dist += ARROW_WAVE_RANGE;
    if (dist < 0) dist = -dist;

    if (dist >= ARROW_GLOW_SPAN) return ARROW_BASE_ALPHA;

    int32_t peak  = 255 - ARROW_BASE_ALPHA;
    int32_t level = ARROW_BASE_ALPHA + (peak * (ARROW_GLOW_SPAN - dist)) / ARROW_GLOW_SPAN;
    return (uint8_t)level;
}

static void RenderArrowTile(ElevatorDir_t dir, uint8_t alpha)
{
    uint16_t arrowColor = (dir == ELEV_DIR_DOWN) ? ARROW_COLOR_DOWN : ARROW_COLOR_UP;
    uint8_t segAlpha[ARROW_SEGMENTS];
    uint8_t segIdx;

    for (segIdx = 0; segIdx < ARROW_SEGMENTS; segIdx++)
    {
        if (dir == ELEV_DIR_NONE)
        {
            segAlpha[segIdx] = 0;
        }
        else
        {
            uint16_t glow = SegmentGlowAlpha(segIdx, dir);
            segAlpha[segIdx] = (uint8_t)((glow * alpha) / 255);
        }
    }

    for (uint16_t chunkStart = 0; chunkStart < ARROW_HEIGHT; chunkStart += TILE_ROWS)
    {
        uint16_t rows = TILE_ROWS;
        if (chunkStart + rows > ARROW_HEIGHT) rows = ARROW_HEIGHT - chunkStart;

        for (uint16_t r = 0; r < rows; r++)
        {
            int16_t py = (int16_t)(chunkStart + r);
            uint8_t seg = (uint8_t)(((int32_t)py * ARROW_SEGMENTS) / ARROW_HEIGHT);

            for (uint16_t col = 0; col < ARROW_WIDTH; col++)
            {
                uint16_t color = BG_COLOR;
                if (ArrowPixelOn(dir, (int16_t)col, py))
                {
                    color = ST7796_BlendColor565(arrowColor, BG_COLOR, segAlpha[seg]);
                }

                uint32_t idx = ((uint32_t)r * ARROW_WIDTH + col) * 2;
                s_tileBuf[idx]     = (uint8_t)(color >> 8);
                s_tileBuf[idx + 1] = (uint8_t)(color & 0xFF);
            }
        }

        ST7796_SetAddressWindow(s_arrowX, (uint16_t)(s_arrowY + chunkStart),
                                 (uint16_t)(s_arrowX + ARROW_WIDTH - 1),
                                 (uint16_t)(s_arrowY + chunkStart + rows - 1));
        ST7796_BeginPixelStream();
        ST7796_PushPixels(s_tileBuf, (uint16_t)(ARROW_WIDTH * rows * 2));
        ST7796_EndPixelStream();
    }
}

/* =======================================================================
 *  Tile rendering (door icon)
 * ======================================================================= */

/* Per-pixel hit test for the door icon, in local icon coordinates
 * (0,0)..(DOOR_ICON_WIDTH-1, DOOR_ICON_HEIGHT-1). A plain metal-look frame
 * around a darker "shaft" opening, with two door panels drawn either
 * meeting in the middle (closed, each with a small handle notch) or
 * retracted into a thin sliver at each side (open, revealing the dark
 * opening in between). Everything is drawn from straight axis-aligned
 * rectangles, so it stays perfectly crisp at any size - no anti-aliasing
 * needed. */
static uint16_t DoorIconPixelColor(ElevatorDoorState_t state, int16_t px, int16_t py)
{
    const int16_t w = DOOR_ICON_WIDTH, h = DOOR_ICON_HEIGHT, ft = DOOR_FRAME_THICK;

    if (px < ft || px >= w - ft || py < ft || py >= h - ft)
    {
        return DOOR_FRAME_COLOR;
    }

    int16_t ix = (int16_t)(px - ft);
    int16_t iy = (int16_t)(py - ft);
    int16_t openW = (int16_t)(w - 2 * ft);
    int16_t openH = (int16_t)(h - 2 * ft);

    if (state == ELEV_DOOR_UNKNOWN)
    {
        /* Empty dark shaft with a short center dash: deliberately neither the
         * "closed" nor the "open" picture, so it does not suggest that the
         * cabin is moving or standing at a floor. */
        if (iy >= openH / 2 - 2 && iy < openH / 2 + 2 &&
            ix >= openW / 2 - 10 && ix < openW / 2 + 10)
        {
            return DOOR_PANEL_SEAM_COLOR;
        }
        return DOOR_OPENING_COLOR;
    }

    if (state == ELEV_DOOR_OPEN)
    {
        int16_t pocket = openW / 6; /* sliver of each panel still visible, tucked at the side walls */

        if (ix < pocket)
        {
            return (ix == pocket - 1) ? DOOR_PANEL_SEAM_COLOR : DOOR_PANEL_COLOR;
        }
        if (ix >= openW - pocket)
        {
            return (ix == openW - pocket) ? DOOR_PANEL_SEAM_COLOR : DOOR_PANEL_COLOR;
        }
        return DOOR_OPENING_COLOR;
    }

    /* ELEV_DOOR_CLOSED: two panels meeting exactly in the middle */
    int16_t mid = (int16_t)(openW / 2);
    if (ix == mid - 1 || ix == mid) return DOOR_PANEL_SEAM_COLOR; /* center seam */

    /* small handle notches near vertical-center, on each panel's inner edge */
    int16_t handleY0 = (int16_t)(openH / 2 - 8);
    int16_t handleY1 = (int16_t)(openH / 2 + 8);
    if (iy >= handleY0 && iy < handleY1)
    {
        if (ix >= mid - 6 && ix < mid - 1) return DOOR_PANEL_SEAM_COLOR;
        if (ix > mid && ix <= mid + 5)     return DOOR_PANEL_SEAM_COLOR;
    }

    return DOOR_PANEL_COLOR;
}

static void RenderDoorTile(ElevatorDoorState_t state)
{
    for (uint16_t chunkStart = 0; chunkStart < DOOR_ICON_HEIGHT; chunkStart += TILE_ROWS)
    {
        uint16_t rows = TILE_ROWS;
        if (chunkStart + rows > DOOR_ICON_HEIGHT) rows = DOOR_ICON_HEIGHT - chunkStart;

        for (uint16_t r = 0; r < rows; r++)
        {
            int16_t py = (int16_t)(chunkStart + r);
            for (uint16_t col = 0; col < DOOR_ICON_WIDTH; col++)
            {
                uint16_t color = DoorIconPixelColor(state, (int16_t)col, py);

                uint32_t idx = ((uint32_t)r * DOOR_ICON_WIDTH + col) * 2;
                s_tileBuf[idx]     = (uint8_t)(color >> 8);
                s_tileBuf[idx + 1] = (uint8_t)(color & 0xFF);
            }
        }

        ST7796_SetAddressWindow(s_doorX, (uint16_t)(s_doorY + chunkStart),
                                 (uint16_t)(s_doorX + DOOR_ICON_WIDTH - 1),
                                 (uint16_t)(s_doorY + chunkStart + rows - 1));
        ST7796_BeginPixelStream();
        ST7796_PushPixels(s_tileBuf, (uint16_t)(DOOR_ICON_WIDTH * rows * 2));
        ST7796_EndPixelStream();
    }
}

/* =======================================================================
 *  Tile rendering (status icons in the header band)
 *
 *  Two small, text-free indicators on either side of the logo:
 *    left  - communication (link) error : red square with a cross
 *    right - logical fault reported by the F103 : amber triangle with "!"
 *  Drawn only when their state changes; same tile technique as the rest.
 * ======================================================================= */

#define STATUS_ICON_W       40
#define STATUS_ICON_H       40
#define STATUS_ICON_GAP     26   /* distance from the logo */
#define LINK_ERR_COLOR      ST7796_RGB565(255, 55, 40)
#define LOGIC_FAULT_COLOR   ST7796_RGB565(255, 176, 0)

static uint16_t StatusIconX(uint8_t isLink)
{
    uint16_t logoX = (uint16_t)((ST7796_WIDTH - HEADER_ICON_W) / 2);
    return isLink ? (uint16_t)(logoX - STATUS_ICON_GAP - STATUS_ICON_W)
                  : (uint16_t)(logoX + HEADER_ICON_W + STATUS_ICON_GAP);
}

static uint16_t StatusIconY(void)
{
    return (uint16_t)((HEADER_H - STATUS_ICON_H) / 2 - 4);   /* same row as the logo */
}

static uint16_t LinkIconPixelColor(int16_t px, int16_t py)
{
    const int16_t w = STATUS_ICON_W, h = STATUS_ICON_H, t = 4;

    if (px < t || px >= w - t || py < t || py >= h - t)
    {
        return LINK_ERR_COLOR;                               /* frame */
    }

    int16_t d1 = (int16_t)(px - py);                         /* "\" diagonal */
    int16_t d2 = (int16_t)(px + py - (w - 1));               /* "/" diagonal  */
    if ((d1 >= -3 && d1 <= 3) || (d2 >= -3 && d2 <= 3))
    {
        return LINK_ERR_COLOR;
    }
    return BG_COLOR;
}

static uint16_t LogicIconPixelColor(int16_t px, int16_t py)
{
    const int16_t w = STATUS_ICON_W, h = STATUS_ICON_H;
    int16_t halfW = (int16_t)(((int32_t)(py + 1) * (w / 2)) / h);
    int16_t cx = (int16_t)(w / 2);

    if (px < cx - halfW || px >= cx + halfW)
    {
        return BG_COLOR;                                     /* outside the triangle */
    }
    if (px >= cx - 2 && px < cx + 2)
    {
        if (py >= 14 && py < 28) return BG_COLOR;            /* "!" stem */
        if (py >= 31 && py < 35) return BG_COLOR;            /* "!" dot  */
    }
    return LOGIC_FAULT_COLOR;
}

static void RenderStatusIconTile(uint8_t isLink, uint8_t on)
{
    uint16_t x0 = StatusIconX(isLink);
    uint16_t y0 = StatusIconY();

    for (uint16_t chunkStart = 0; chunkStart < STATUS_ICON_H; chunkStart += TILE_ROWS)
    {
        uint16_t rows = TILE_ROWS;
        if (chunkStart + rows > STATUS_ICON_H) rows = STATUS_ICON_H - chunkStart;

        for (uint16_t r = 0; r < rows; r++)
        {
            int16_t py = (int16_t)(chunkStart + r);
            for (uint16_t col = 0; col < STATUS_ICON_W; col++)
            {
                uint16_t color = BG_COLOR;
                if (on)
                {
                    color = isLink ? LinkIconPixelColor((int16_t)col, py)
                                   : LogicIconPixelColor((int16_t)col, py);
                }

                uint32_t idx = ((uint32_t)r * STATUS_ICON_W + col) * 2;
                s_tileBuf[idx]     = (uint8_t)(color >> 8);
                s_tileBuf[idx + 1] = (uint8_t)(color & 0xFF);
            }
        }

        ST7796_SetAddressWindow(x0, (uint16_t)(y0 + chunkStart),
                                 (uint16_t)(x0 + STATUS_ICON_W - 1),
                                 (uint16_t)(y0 + chunkStart + rows - 1));
        ST7796_BeginPixelStream();
        ST7796_PushPixels(s_tileBuf, (uint16_t)(STATUS_ICON_W * rows * 2));
        ST7796_EndPixelStream();
    }
}

/* =======================================================================
 *  Public API / state machine
 * ======================================================================= */

static int16_t        s_lastFloor = 0x7FFF; /* sentinel so the first SetFloor always draws */
static ElevatorDir_t   s_dir = ELEV_DIR_NONE;
static uint8_t         s_alpha = 0;
static uint8_t         s_targetAlpha = 0;
static uint8_t         s_shapeDirty = 1;
static uint32_t        s_lastAnimTick = 0;
static ElevatorDoorState_t s_doorState = ELEV_DOOR_CLOSED;
static uint8_t         s_doorInitialized = 0;

static uint8_t         s_doorDwellActive = 0;
static uint32_t        s_doorDwellStart = 0;

static uint8_t         s_linkIconOn = 0;
static uint8_t         s_logicIconOn = 0;

void Elevator_Init(void)
{
    ComputeLayout();

    ST7796_Init();
    ST7796_FillScreen(BG_COLOR);
    DrawLayoutChrome();

    s_lastFloor = 0x7FFF;
    s_dir = ELEV_DIR_NONE;
    s_alpha = 0;
    s_targetAlpha = 0;
    s_shapeDirty = 1;
    s_wavePos = 0;
    s_lastAnimTick = HAL_GetTick();
    s_doorDwellActive = 0;
    s_linkIconOn = 0;    /* FillScreen above already cleared the icon areas */
    s_logicIconOn = 0;

    RenderArrowTile(s_dir, s_alpha);
    Elevator_SetFloorUnknown();   /* RS-485 node: no data yet, never a made-up floor */

    s_doorState = ELEV_DOOR_CLOSED;
    s_doorInitialized = 1;
    RenderDoorTile(s_doorState);
}

void Elevator_SetFloor(int16_t floor)
{
    if (floor < -9) floor = -9;
    if (floor > 99) floor = 99;

    if (floor == s_lastFloor) return;
    s_lastFloor = floor;

    RenderDigitGroupTile(floor);
}

void Elevator_SetMotion(uint8_t moving, ElevatorDir_t dir)
{
    if (dir != s_dir)
    {
        s_dir = dir;
        s_shapeDirty = 1;
    }

    if (moving && s_targetAlpha == 0)
    {
        s_wavePos = 0; /* start each new movement's sweep from a consistent phase */
    }

    s_targetAlpha = moving ? 255 : 0;
}

void Elevator_SetDoor(ElevatorDoorState_t state)
{
    if (s_doorInitialized && state == s_doorState) return;
    s_doorState = state;
    s_doorInitialized = 1;
    RenderDoorTile(s_doorState);
}

void Elevator_ArriveAtFloor(int16_t floor)
{
    Elevator_SetMotion(0, s_dir);
    Elevator_SetFloor(floor);
    Elevator_SetDoor(ELEV_DOOR_OPEN);

    s_doorDwellActive = 1;
    s_doorDwellStart = HAL_GetTick();
}

uint8_t Elevator_IsDwelling(void)
{
    return s_doorDwellActive;
}

void Elevator_Process(void)
{
    uint32_t now = HAL_GetTick();

    /* Door dwell timer - checked every call (not just every animation
     * tick) so the 2 second timing stays accurate regardless of
     * ANIM_INTERVAL_MS. This never blocks: it is a one-shot HAL_GetTick()
     * comparison, exactly like every other timer in this file. */
    if (s_doorDwellActive && (uint32_t)(now - s_doorDwellStart) >= DOOR_DWELL_MS)
    {
        s_doorDwellActive = 0;
        Elevator_SetDoor(ELEV_DOOR_CLOSED);
    }

    if ((uint32_t)(now - s_lastAnimTick) < ANIM_INTERVAL_MS) return;
    s_lastAnimTick = now;

    uint8_t changed = 0;

    if (s_alpha != s_targetAlpha)
    {
        int16_t diff = (int16_t)s_targetAlpha - (int16_t)s_alpha;
        if (diff > 0)
        {
            s_alpha = (diff < ALPHA_STEP) ? s_targetAlpha : (uint8_t)(s_alpha + ALPHA_STEP);
        }
        else
        {
            s_alpha = (-diff < ALPHA_STEP) ? s_targetAlpha : (uint8_t)(s_alpha - ALPHA_STEP);
        }
        changed = 1;
    }

    if (s_shapeDirty)
    {
        changed = 1;
        s_shapeDirty = 0;
    }

    /* Only keep sweeping (and therefore redrawing) the directional
     * highlight while the arrow is actually visible - i.e. while it's
     * moving, or still fading out from a stop. Once it is fully idle
     * (target and current alpha both 0) this costs nothing at all, so an
     * idle panel never redraws its arrow tile. */
    if (s_targetAlpha > 0 || s_alpha > 0)
    {
        s_wavePos = (uint16_t)((s_wavePos + ARROW_WAVE_INCREMENT) % ARROW_WAVE_RANGE);
        changed = 1;
    }

    if (changed)
    {
        RenderArrowTile(s_dir, s_alpha);
    }
}

/* =======================================================================
 *  Additions for the RS-485 display node (Phase 2)
 * ======================================================================= */

void Elevator_SetFloorUnknown(void)
{
    if (s_lastFloor == ELEV_FLOOR_UNKNOWN_VALUE) return;
    s_lastFloor = ELEV_FLOOR_UNKNOWN_VALUE;
    RenderDigitGroupTile(ELEV_FLOOR_UNKNOWN_VALUE);
}

void Elevator_CancelDwell(void)
{
    s_doorDwellActive = 0;
}

void Elevator_ShowLinkError(uint8_t on)
{
    on = on ? 1u : 0u;
    if (on == s_linkIconOn) return;
    s_linkIconOn = on;
    RenderStatusIconTile(1u, on);
}

void Elevator_ShowLogicFault(uint8_t on)
{
    on = on ? 1u : 0u;
    if (on == s_logicIconOn) return;
    s_logicIconOn = on;
    RenderStatusIconTile(0u, on);
}

/* Repair icon in the floor area. on != 0: draw it (once; repeated calls do
 * nothing). on == 0: if it is showing, replace it by the "NO NUMBER"
 * placeholder. A normal Elevator_SetFloor()/Elevator_SetFloorUnknown() call
 * also replaces the icon, because the drawn value changes. */
void Elevator_SetRepairIcon(uint8_t on)
{
    if (on)
    {
        if (s_lastFloor == ELEV_FLOOR_REPAIR_VALUE) return;
        s_lastFloor = ELEV_FLOOR_REPAIR_VALUE;
        RenderDigitGroupTile(ELEV_FLOOR_REPAIR_VALUE);
    }
    else if (s_lastFloor == ELEV_FLOOR_REPAIR_VALUE)
    {
        Elevator_SetFloorUnknown();
    }
}
