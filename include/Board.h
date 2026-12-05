#ifndef BOARD_H
#define BOARD_H
#include <stdbool.h>
/* S32K144EVB-Q100 RGB LED cathodes on port D. */
typedef enum {
    BOARD_RGB_OFF = 0u,
    BOARD_RGB_RED = 1u << 15,
    BOARD_RGB_GREEN = 1u << 16,
    BOARD_RGB_BLUE = 1u << 0
} Board_RgbColor;
void Board_InitRgb(void);
void Board_SetRgb(Board_RgbColor color);
bool Board_CanClockAndPins(void);
#endif
