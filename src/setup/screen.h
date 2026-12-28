#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
int screen_open(const char **step);
int screen_show(const uint32_t *pixels);
#ifdef __cplusplus
}
#endif
