#pragma once
#include <stdint.h>
/* The setup's picture: the game's art, a burning skateboard wheel, and how far the setup is. Pixels are 0xffBBGGRR. GPL-3.0-or-later. */
#define SCREEN_WIDTH 1920
#define SCREEN_HEIGHT 1080
typedef struct {
    const char *title, *line, *note; /* what happens now, a second line, a third one */
    float done;                      /* 0 to 1, below 0 for no bar */
    int stopped;                     /* the wheel stands still and its fire is out: the setup needs the player */
} LoadingText;
int loading_begin(const char *folder);                       /* background.raw and font.raw from the kit; 0 if they can't be read */
const uint32_t *loading_draw(double seconds, const LoadingText *t);
