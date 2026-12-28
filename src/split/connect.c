/* The app's side of the split: loads game_code.so and fills the slots that split.py's app_glue.s jumps through. GPL-3.0-or-later. */
#include "game_loader.h"
#include <string.h>
#include <unistd.h>

/* The table in game_code.so, written by split.py */
typedef struct { uint64_t abi; const void *image; uint64_t image_bytes; const uint8_t *unwind; uint64_t count; void *function[]; } GameTable;
extern const uint64_t p8_split_abi, p8_slot_count, p8_image_bytes;
extern void *p8_slots[];
extern uint8_t kPPCImageConfig[];
void *p8_game_table;
void __unw_add_dynamic_eh_frame_section(uintptr_t eh_frame);

int p8_connect_game(const char *path) {
    unlink("/app0/game_code.txt");
    const int rc = game_load(path);
    if (rc) return rc;
    const GameTable *t = p8_game_table;
    if (t->abi != p8_split_abi || t->count != p8_slot_count || t->image_bytes != p8_image_bytes)
        return game_log("this game code was built for another version of the app"), -10;
    for (uint64_t i = 0; i < t->count; i++) p8_slots[i] = t->function[i];
    memcpy(kPPCImageConfig, t->image, t->image_bytes);
    __unw_add_dynamic_eh_frame_section((uintptr_t)t->unwind);   /* a guest thread ends by throwing through game code */
    game_log("connected: %llu functions", (unsigned long long)t->count);
    return 0;
}
