#ifndef MP
#define MP

void script_init(void *stack_top);
void script_deinit();
void script_update();

void mp_poll(void);

#endif