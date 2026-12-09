/* This file is part of the MicroPython project, http://micropython.org/
 * The MIT License (MIT)
 * Copyright (c) 2022-2023 Damien P. George
 */

// Include common MicroPython embed configuration.
#include <port/mpconfigport_common.h>

// Use the minimal starting configuration (disables all optional features).
//we could up this to BASIC_FEATURES and then we get math and randomness which might be useful
#define MICROPY_CONFIG_ROM_LEVEL                (MICROPY_CONFIG_ROM_LEVEL_MINIMUM)

// MicroPython configuration.
#define MICROPY_ENABLE_COMPILER                 (1)
#define MICROPY_ENABLE_GC                       (1)
#define MICROPY_PY_GC                           (1)
// #define MICROPY_PY_SYS                          (0)
//we doing filesystem ourselves
#define MICROPY_VFS                 (0)
#define MICROPY_READER_VFS          (0)
#define MICROPY_READER_POSIX        (0)
#define MICROPY_ERROR_REPORTING       (MICROPY_ERROR_REPORTING_NORMAL)

#define MICROPY_ENABLE_EXTERNAL_IMPORT (1)
#define MICROPY_PY_SYS                 (1) 
//our change
#define MICROPY_GCREGS_SETJMP (1)
    
#define MICROPY_PY_SYS_PLATFORM "ferret"
#define MICROPY_PY_SYS                 (1)
#define MICROPY_PY_SYS_PLATFORM        "ferret"
#define MICROPY_PY_SYS_PATH            (1)
#define MICROPY_PY_SYS_ARGV            (0)
#define MICROPY_PY_SYS_EXIT            (0)
#define MICROPY_PY_SYS_MAXSIZE         (0)
#define MICROPY_PY_SYS_STDFILES        (0)

#define MICROPY_HELPER_REPL          (1)
#define MICROPY_REPL_EVENT_DRIVEN    (1)
#define MICROPY_USE_READLINE         (1) 
#define MICROPY_KBD_EXCEPTION        (1)   
#define MICROPY_ENABLE_SCHEDULER     (1)
#define MICROPY_REPL_AUTO_INDENT     (1)

#define MP_STATE_PORT MP_STATE_VM
void mp_hal_set_interrupt_char(int c);