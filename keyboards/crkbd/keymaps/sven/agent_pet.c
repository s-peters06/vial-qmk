// SPDX-License-Identifier: GPL-2.0-or-later
#include QMK_KEYBOARD_H
#include "agent_pet.h"
#include "agent_status.h"

// Sprites are drawn as text: '#' lights a pixel, '.' darkens it, ' ' leaves it.
#define DRAW(sprite, x, y) draw(sprite, ARRAY_SIZE(sprite), x, y)

static const char *const BODY[] = {
    "    ##                    ##    ",
    "   ####                  ####   ",
    "   #####                #####   ",
    "  #######              #######  ",
    "  ############################  ",
    " ############################## ",
    " ############################## ",
    "################################",
    "################################",
    "################################",
    "################################",
    "################################",
    "################################",
    "################################",
    "################################",
    "################################",
    "################################",
    "################################",
    "################################",
    "################################",
    " ############################## ",
    " ############################## ",
    "  ############################  ",
    "    ########        ########    ",
};
static const char *const BODY_ASLEEP[] = {
    "    ##          ##                          ",
    "   ####        ####                         ",
    "   #####      #####      ############       ",
    "  ##################.  #################    ",
    " ####################.###################   ",
    " ####################.####################  ",
    "######################.###################  ",
    "######################.#################### ",
    "######################.#################### ",
    "######################.#################### ",
    "######################.#################### ",
    "#####################.######################",
    " ####################.######################",
    "  ##################.#####################  ",
    "    ##############..####################    ",
};

static const char *const EYE_OPEN[]   = {" .. ", "....", "....", "....", " .. "};
static const char *const EYE_WIDE[]   = {" .... ", "......", "..##..", "..##..", "......", " .... "};
static const char *const EYE_HAPPY[]  = {"  ..  ", " .... ", "..  ..", ".    ."};
static const char *const EYE_CLOSED[] = {".    .", " .... "};
static const char *const MOUTH[]      = {".  .  .", " .. .. "};
static const char *const MOUTH_OPEN[] = {" .... ", "......", " .... "};
static const char *const MOUTH_GRIN[] = {".........", " ....... ", "  .....  "};

static const char *const ARM_DOWN[]     = {"#####   ", "####### ", " #######", "   #####"};
static const char *const ARM_UP_RIGHT[] = {"    ###", "    ###", "   ####", "  #### ", "#####  ", "####   ", "##     "};
static const char *const ARM_UP_LEFT[]  = {"###    ", "###    ", "####   ", " ####  ", "  #####", "   ####", "     ##"};

static const char *const LAPTOP[] = {
    " ############################ ",
    " #..........................# ",
    " #..........................# ",
    " #..........................# ",
    " #..........................# ",
    " #..........................# ",
    " #..........................# ",
    " #..........................# ",
    " #..........................# ",
    " #..........................# ",
    " #..........................# ",
    " #..........................# ",
    " ############################ ",
    "##############################",
    "##############################",
};
static const char *const EXCLAMATION[] = {
    " #### ", "######", "######", "######", "######", " #### ", " #### ", " #### ", "  ##  ", "      ", "      ", " #### ", " #### ", " #### ",
};
static const char *const CHECK_MARK[] = {
    "             ###", "            ####", "           #### ", "          ####  ", "         ####   ", "###     ####    ", "####   ####     ", " #### ####      ", "  #######       ", "   #####        ", "    ###         ",
};
static const char *const SPARKLE[] = {"  #  ", "  #  ", "## ##", "  #  ", "  #  "};
static const char *const Z_SMALL[] = {"####", "  # ", " #  ", "####"};
static const char *const Z_LARGE[] = {"#######", "     ##", "    ## ", "   ##  ", "  ##   ", " ##    ", "#######"};

static uint32_t screen[OLED_DISPLAY_WIDTH]; // one column each, bit 0 at the top

static void draw(const char *const *rows, uint8_t height, int16_t x, int16_t y) {
    for (uint8_t row = 0; row < height; row++) {
        for (uint8_t i = 0; rows[row][i]; i++) {
            int16_t column = x + i;
            int16_t line   = y + row;
            if (rows[row][i] == ' ' || column < 0 || column >= OLED_DISPLAY_WIDTH || line < 0 || line >= 32) {
                continue;
            }
            if (rows[row][i] == '#') {
                screen[column] |= 1UL << line;
            } else {
                screen[column] &= ~(1UL << line);
            }
        }
    }
}

static void draw_asleep(int16_t x, uint8_t step) {
    DRAW(BODY_ASLEEP, x + 16, 17);
    DRAW(EYE_CLOSED, x + 20, 25);
    DRAW(EYE_CLOSED, x + 30, 25);
    if (step >= 1) DRAW(Z_SMALL, x + 38, 11);
    if (step >= 2) DRAW(Z_SMALL, x + 45, 6);
    if (step >= 3) DRAW(Z_LARGE, x + 53, 0);
}

// Types on a laptop while lines of text appear on it.
static void draw_working(int16_t x, uint32_t frame) {
    static const uint8_t lengths[] = {16, 22, 10, 18};

    DRAW(BODY, x + 12, 8);
    if (frame % 16 == 0) { // blink
        DRAW(EYE_CLOSED, x + 23, 19);
        DRAW(EYE_CLOSED, x + 34, 19);
    } else {
        DRAW(EYE_OPEN, x + 25, 17);
        DRAW(EYE_OPEN, x + 36, 17);
    }
    DRAW(MOUTH, x + 29, 24);
    DRAW(ARM_DOWN, x + 43, frame % 2 ? 21 : 24);
    DRAW(LAPTOP, x + 56, 17);

    uint8_t typed = frame % 20 * 4;
    for (uint8_t line = 0; line < ARRAY_SIZE(lengths); line++) {
        for (uint8_t i = 0; i < lengths[line] && typed > 0; i++, typed--) {
            screen[x + 60 + i] |= 1UL << (19 + 3 * line);
        }
    }
}

// Hops and waves next to a blinking exclamation mark.
static void draw_waiting(int16_t x, uint32_t frame) {
    static const uint8_t hop[] = {0, 3, 5, 3};

    int16_t y = 8 - hop[frame % 4];
    DRAW(BODY, x + 28, y);
    DRAW(EYE_WIDE, x + 35, y + 8);
    DRAW(EYE_WIDE, x + 47, y + 8);
    DRAW(MOUTH_OPEN, x + 41, y + 16);
    DRAW(ARM_UP_LEFT, x + 22, y + (frame % 2 ? 5 : 8));
    DRAW(ARM_UP_RIGHT, x + 59, y + (frame % 2 ? 8 : 5));
    if (frame % 4 < 3) {
        DRAW(EXCLAMATION, x + 8, 9);
        DRAW(EXCLAMATION, x + 74, 9);
    }
}

static void draw_done(int16_t x, uint32_t frame) {
    DRAW(BODY, x + 20, 8);
    DRAW(EYE_HAPPY, x + 26, 16);
    DRAW(EYE_HAPPY, x + 40, 16);
    DRAW(MOUTH_GRIN, x + 32, 23);
    DRAW(ARM_UP_LEFT, x + 14, 12);
    DRAW(ARM_UP_RIGHT, x + 51, 12);
    DRAW(CHECK_MARK, x + 70, 14);
    DRAW(SPARKLE, x + 4, frame % 4 < 2 ? 4 : 7);
    DRAW(SPARKLE, x + 64, frame % 4 < 2 ? 5 : 2);
}

void agent_pet_render(uint8_t state, uint32_t elapsed) {
    uint32_t frame = elapsed / AGENT_FRAME_MS;
    // Moves by one pixel per minute against burn-in.
    int16_t x = 12 + elapsed / AGENT_SHIFT_MS % AGENT_SHIFT_STEPS;

    memset(screen, 0, sizeof(screen));
    switch (state) {
        case AGENT_WORKING:
            draw_working(x, frame);
            break;
        case AGENT_WAITING:
            draw_waiting(x, frame);
            break;
        case AGENT_DONE:
            draw_done(x, frame);
            break;
        default:
            draw_asleep(x, frame / 4 % 4);
            break;
    }

    // The driver only sends changed blocks.
    for (uint8_t column = 0; column < OLED_DISPLAY_WIDTH; column++) {
        for (uint8_t page = 0; page < 4; page++) {
            oled_write_raw_byte(screen[column] >> (8 * page) & 0xFF, column + page * OLED_DISPLAY_WIDTH);
        }
    }
}
