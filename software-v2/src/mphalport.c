#include "pico/error.h"
#include "pico/stdlib.h"

int mp_hal_stdin_rx_chr(void)
{
    int c;
    do {
        c = getchar_timeout_us(0);
        if (c == PICO_ERROR_TIMEOUT) {
            tight_loop_contents();
        }
    } while (c == PICO_ERROR_TIMEOUT);

    return c;
}