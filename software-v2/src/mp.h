#ifndef MP
#define MP

#include <stdbool.h>
extern bool game_running;
extern bool restart_requested;

void script_init(void *stack_top);
void script_deinit();
void script_update();

void mp_poll(void);

#endif
