#include "test_card.h"
#include <stdbool.h>
#include <string.h>

typedef struct {
    unsigned first, end;
    uint8_t *rows;
} stripe_t;

static void box(stripe_t *frame, unsigned left, unsigned top,
                unsigned width, unsigned height, bool black)
{
    if (!width || left >= BW154_WIDTH || top >= frame->end || top+height <= frame->first) return;
    unsigned begin = top > frame->first ? top : frame->first;
    unsigned right = left + width > BW154_WIDTH ? BW154_WIDTH : left + width;
    for (unsigned y = begin; y < top + height && y < frame->end; ++y) {
        uint8_t *row = frame->rows + (y - frame->first)*BW154_ROW_BYTES;
        for (unsigned j = left/8; j <= (right-1)/8; ++j) {
            uint8_t bits = 0xff;
            if (j == left/8) bits &= 0xffU >> (left%8);
            if (j == (right-1)/8) bits &= 0xffU << (7 - (right-1)%8);
            if (black) row[j] &= ~bits;
            else row[j] |= bits;
        }
    }
}

/* Five-bit rows, only the glyphs used on the test card. */
static const uint8_t glyphs[][7] = {
    {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14}, {14,17,1,2,4,8,31},
    {30,1,1,14,1,1,30}, {2,6,10,18,31,2,2}, {31,16,30,1,1,17,14},
    {6,8,16,30,17,17,14}, {31,1,2,4,8,8,8}, {14,17,17,14,17,17,14},
    {14,17,17,15,1,2,12}, {0,0,0,0,0,6,6}, {0,17,10,4,10,17,0},
    {30,17,17,30,17,17,30}, {17,17,17,21,21,21,10},
};

static void label(stripe_t *frame, const char *text, unsigned top,
                  unsigned scale, bool black)
{
    if (top >= frame->end || top + 7 * scale <= frame->first) return;
    unsigned left = (BW154_WIDTH - (strlen(text) * 6U - 1U) * scale) / 2U;
    for (; *text; ++text, left += 6U * scale) {
        const unsigned i = *text == '.' ? 10U : *text == 'x' ? 11U :
                           *text == 'B' ? 12U : *text == 'W' ? 13U : (unsigned)(*text - '0');
        for (unsigned y = 0; y < 7; ++y) {
            for (unsigned x = 0; x < 5; ++x) {
                if (glyphs[i][y] & (16U >> x)) box(frame, left+x*scale, top+y*scale, scale, scale, black);
            }
        }
    }
}

void bw154_test_card(unsigned first, unsigned count, uint8_t *rows)
{
    stripe_t stripe = {first, first + count, rows};
    stripe_t *frame = &stripe;
    memset(rows, 0xff, count * BW154_ROW_BYTES);
    box(frame, 1, 1, 198, 198, true);
    box(frame, 3, 3, 194, 194, false);
    box(frame, 9, 9, 12, 12, true);
    box(frame, 179, 9, 12, 12, true);
    box(frame, 181, 11, 8, 8, false);

    label(frame, "1.54", 13, 6, true);
    label(frame, "200x200", 62, 2, true);
    box(frame, 12, 82, 176, 52, true);
    label(frame, "BW", 87, 6, false);

    for (unsigned y = 0; y < 4; ++y) {
        for (unsigned x = 0; x < 22; ++x) {
            if ((x + y) & 1U) box(frame, 12 + x*8, 140 + y*8, 8, 8, true);
        }
    }
    for (unsigned group = 0; group < 3; ++group) {
        const unsigned width = 1U << group;
        for (unsigned x = 0; x < 56; x += 2U * width) {
            box(frame, 12 + group*60 + x, 178, width, 12, true);
        }
    }
}
