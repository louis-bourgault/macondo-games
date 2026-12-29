#include "mp.h"
#include "port/micropython_embed.h"
#include "display.h"
#include "input.h"
#include "program.h"
#include "py/runtime.h"
#include "py/obj.h"
#include "shared/runtime/pyexec.h"
#include "shared/runtime/interrupt_char.h"
#include "pico/stdio.h"
#include "pico/error.h"
// #include "py/mprint.h"
#include "py/nlr.h"
#include <stdio.h>
#include "py/qstr.h"
#include "lfs.h"
#include "fs.h"
#include "py/lexer.h"
#include "py/objmodule.h"
#include "py/builtin.h"


static char heap[32 * 1024];
bool game_running = true;
bool restart_requested = false;

// //TODO: change to a filesystem script
// static const char user_script[] =
// "from ferret import *\n"
// "def init():\n"
// "    fill_display(0xF800)\n"
// "    \n"
// "def update():\n"
// "    print('micropython is alive weewoo')\n";

static const char user_script[] =
"from main import init, update\n";



//FUNCTIONS FOR MICROPYTHON TO CALL
static mp_obj_t py_restart(void)
{
    game_running = false;
    restart_requested = true;
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_0(py_restart_obj, py_restart);

static mp_obj_t py_fill_display(mp_obj_t colour)
{
    uint16_t c = (uint16_t)mp_obj_get_int(colour);
    display_fill(c);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(py_fill_display_obj, py_fill_display);
static mp_obj_t py_draw_pixel(mp_obj_t x, mp_obj_t y, mp_obj_t colour)
{
    int16_t x_val = (int16_t)mp_obj_get_int(x);
    int16_t y_val = (int16_t)mp_obj_get_int(y);
    uint16_t c = (uint16_t)mp_obj_get_int(colour);
    draw_pixel(x_val, y_val, c);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_3(py_draw_pixel_obj, py_draw_pixel);
static mp_obj_t py_draw_rect(size_t n_args, const mp_obj_t *args)
{
    (void)n_args;
    int16_t x0_val = (int16_t)mp_obj_get_int(args[0]);
    int16_t y0_val = (int16_t)mp_obj_get_int(args[1]);
    int16_t x1_val = (int16_t)mp_obj_get_int(args[2]);
    int16_t y1_val = (int16_t)mp_obj_get_int(args[3]);
    uint16_t c = (uint16_t)mp_obj_get_int(args[4]);
    draw_rect(x0_val, y0_val, x1_val, y1_val, c);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(py_draw_rect_obj, 5, 5, py_draw_rect); // 5 args, min 5, max 5
static mp_obj_t py_draw_text(size_t n_args, const mp_obj_t *args)
{
    (void)n_args;
    int16_t x_val = (int16_t)mp_obj_get_int(args[0]);
    int16_t y_val = (int16_t)mp_obj_get_int(args[1]);
    const char *text_value = mp_obj_str_get_str(args[2]);
    uint16_t c = (uint16_t)mp_obj_get_int(args[3]);
    draw_text(x_val, y_val, text_value, c);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(py_draw_text_obj, 4, 4, py_draw_text);
static mp_obj_t py_button_pressed(mp_obj_t button)
{
    int btn = mp_obj_get_int(button);
    if (btn < 0 || btn >= BTN_COUNT)
    {
        mp_raise_ValueError(MP_ERROR_TEXT("that button does not exist"));
    }
    return mp_obj_new_bool(button_pressed((Button)btn));
}
static MP_DEFINE_CONST_FUN_OBJ_1(py_button_pressed_obj, py_button_pressed);
static mp_obj_t py_button_just_pressed(mp_obj_t button)
{
    int btn = mp_obj_get_int(button);
    if (btn < 0 || btn >= BTN_COUNT)
    {
        mp_raise_ValueError(MP_ERROR_TEXT("that button does not exist"));
    }
    return mp_obj_new_bool(button_just_pressed((Button)btn));
}
static MP_DEFINE_CONST_FUN_OBJ_1(py_button_just_pressed_obj, py_button_just_pressed);
static mp_obj_t py_button_just_released(mp_obj_t button)
{
    int btn = mp_obj_get_int(button);
    if (btn < 0 || btn >= BTN_COUNT)
    {
        mp_raise_ValueError(MP_ERROR_TEXT("that button does not exist"));
    }
    return mp_obj_new_bool(button_just_released((Button)btn));
}
static MP_DEFINE_CONST_FUN_OBJ_1(py_button_just_released_obj, py_button_just_released);

static uint32_t py_get_nonnegative_uint32(mp_obj_t obj)
{
    mp_int_t value = mp_obj_get_int(obj);
    if (value < 0 || (uint64_t)value > UINT32_MAX) {
        mp_raise_ValueError(MP_ERROR_TEXT("value must fit in an unsigned 32-bit integer"));
    }
    return (uint32_t)value;
}

static mp_obj_t py_file_begin(mp_obj_t filename_obj, mp_obj_t expected_size_obj)
{
    const char *filename = mp_obj_str_get_str(filename_obj);
    uint32_t expected_size = py_get_nonnegative_uint32(expected_size_obj);
    uint32_t upload_id;
    int result = file_begin(filename, expected_size, &upload_id);
    if (result < 0) {
        mp_raise_OSError(-result);
    }
    return mp_obj_new_int(upload_id);
}
static MP_DEFINE_CONST_FUN_OBJ_2(py_file_begin_obj, py_file_begin);

static mp_obj_t py_file_write(size_t n_args, const mp_obj_t *args)
{
    (void)n_args;
    uint32_t upload_id = py_get_nonnegative_uint32(args[0]);
    uint32_t offset = py_get_nonnegative_uint32(args[1]);
    mp_buffer_info_t bufinfo;
    mp_get_buffer_raise(args[2], &bufinfo, MP_BUFFER_READ);
    int result = file_write(upload_id, offset, bufinfo.buf, bufinfo.len);
    if (result < 0) {
        mp_raise_OSError(-result);
    }
    return mp_obj_new_int(result);
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(py_file_write_obj, 3, 3, py_file_write);

static mp_obj_t py_file_end(mp_obj_t upload_id_obj)
{
    uint32_t upload_id = py_get_nonnegative_uint32(upload_id_obj);
    int result = file_end(upload_id);
    if (result < 0) {
        mp_raise_OSError(-result);
    }
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(py_file_end_obj, py_file_end);

static mp_obj_t py_file_cancel(mp_obj_t upload_id_obj)
{
    uint32_t upload_id = py_get_nonnegative_uint32(upload_id_obj);
    int result = file_cancel(upload_id);
    if (result < 0) {
        mp_raise_OSError(-result);
    }
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(py_file_cancel_obj, py_file_cancel);

static char file_manifest_buffer[PROGRAM_MANIFEST_MAX];

static mp_obj_t py_file_manifest(void)
{
    int result = file_manifest(file_manifest_buffer, sizeof(file_manifest_buffer));
    if (result < 0) {
        mp_raise_OSError(-result);
    }
    return mp_obj_new_str(file_manifest_buffer, (size_t)result);
}
static MP_DEFINE_CONST_FUN_OBJ_0(py_file_manifest_obj, py_file_manifest);

static mp_obj_t py_file_delete(mp_obj_t filename_obj)
{
    int result = file_delete(mp_obj_str_get_str(filename_obj));
    if (result < 0) {
        mp_raise_OSError(-result);
    }
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(py_file_delete_obj, py_file_delete);


typedef struct { const char *name; mp_obj_t fn; } api_fn_t;
typedef struct { const char *name; int value; } api_const_t;

static const api_fn_t api_fns[] = {
    { "restart",              MP_OBJ_FROM_PTR(&py_restart_obj) },
    { "fill_display",         MP_OBJ_FROM_PTR(&py_fill_display_obj) },
    { "draw_pixel",           MP_OBJ_FROM_PTR(&py_draw_pixel_obj) },
    { "draw_rect",            MP_OBJ_FROM_PTR(&py_draw_rect_obj) },
    { "draw_text",            MP_OBJ_FROM_PTR(&py_draw_text_obj) },
    { "button_pressed",       MP_OBJ_FROM_PTR(&py_button_pressed_obj) },
    { "button_just_pressed",  MP_OBJ_FROM_PTR(&py_button_just_pressed_obj) },
    { "button_just_released", MP_OBJ_FROM_PTR(&py_button_just_released_obj) },
    { "file_begin",           MP_OBJ_FROM_PTR(&py_file_begin_obj) },
    { "file_write",           MP_OBJ_FROM_PTR(&py_file_write_obj) },
    { "file_end",             MP_OBJ_FROM_PTR(&py_file_end_obj) },
    { "file_cancel",          MP_OBJ_FROM_PTR(&py_file_cancel_obj) },
    { "file_manifest",        MP_OBJ_FROM_PTR(&py_file_manifest_obj) },
    { "file_delete",          MP_OBJ_FROM_PTR(&py_file_delete_obj) },
};

static const api_const_t api_consts[] = {
    { "BTN_A", 0 }, { "BTN_B", 1 }, { "BTN_X", 2 }, { "BTN_Y", 3 },
    { "BTN_UP", 4 }, { "BTN_DOWN", 5 }, { "BTN_LEFT", 6 }, { "BTN_RIGHT", 7 },
    { "BTN_MENU", 8 },
};

static void setup_api(void) {
    mp_obj_t mod = mp_obj_new_module(qstr_from_str("ferret"));
    mp_obj_t g = MP_OBJ_FROM_PTR(mp_obj_module_get_globals(mod));

    for (size_t i = 0; i < MP_ARRAY_SIZE(api_fns); i++) {
        mp_obj_dict_store(g, MP_OBJ_NEW_QSTR(qstr_from_str(api_fns[i].name)),
                          api_fns[i].fn);
    }
    for (size_t i = 0; i < MP_ARRAY_SIZE(api_consts); i++) {
        mp_obj_dict_store(g, MP_OBJ_NEW_QSTR(qstr_from_str(api_consts[i].name)),
                          MP_OBJ_NEW_SMALL_INT(api_consts[i].value));
    }
}

void call_py(qstr name)
{
    nlr_buf_t nlr;
    if (nlr_push(&nlr) == 0)
    {
        mp_obj_t fn = mp_load_global(name);
        mp_call_function_0(fn); // 0 args
        nlr_pop();
    }
    else
    {
        mp_obj_print_exception(&mp_plat_print, MP_OBJ_FROM_PTR(nlr.ret_val));
    }
}

void script_init(void *stack_top)
{
    mp_embed_init(&heap[0], sizeof(heap), stack_top); //pass the pointer, not the value
    setup_api();
    pyexec_event_repl_init();
    printf("script (%u bytes):\n%s\n---\n", (unsigned)strlen(user_script), user_script);
    mp_embed_exec_str(user_script);
    call_py(qstr_from_str("init"));
}

void script_update(void) {
    nlr_buf_t nlr;
    if (nlr_push(&nlr) == 0) {
        mp_obj_t fn = mp_load_global(qstr_from_str("update"));
        // Delta is expressed in milliseconds.
        mp_call_function_1(fn, MP_OBJ_NEW_SMALL_INT(100));
        nlr_pop();
    } else {
        game_running = false;
        mp_obj_print_exception(&mp_plat_print, MP_OBJ_FROM_PTR(nlr.ret_val));
    }
}

void script_deinit()
{
    mp_embed_deinit();
}

void mp_hal_stdout_tx_strn(const char *str, size_t len) {
    fwrite(str, 1, len, stdout);
    fflush(stdout);
}

typedef struct _mp_reader_lfs_t {
    lfs_file_t file;
    struct lfs_file_config file_cfg;
    uint8_t lfs_cache[LFS_CACHE_SIZE]; // Static cache for LittleFS (avoids malloc)
    uint8_t read_buf[LFS_CACHE_SIZE];  // Read-ahead buffer for MicroPython lexer
    lfs_ssize_t buf_len;
    lfs_ssize_t buf_pos;
    bool is_open;
} mp_reader_lfs_t;

static mp_uint_t lfs_reader_readbyte(void *data) {
    mp_reader_lfs_t *reader = (mp_reader_lfs_t *)data;

    if (reader->buf_pos >= reader->buf_len) {
        //if we add mutexes later, lock here
        reader->buf_len = lfs_file_read(&lfs, &reader->file, reader->read_buf, sizeof(reader->read_buf));
        //would unlock here
        if (reader->buf_len <= 0) {
            return MP_READER_EOF;
        }
        reader->buf_pos = 0;
    }

    return reader->read_buf[reader->buf_pos++];
}

static void lfs_reader_close(void *data) {
    mp_reader_lfs_t *reader = (mp_reader_lfs_t *)data;
    if (reader->is_open) {
        // mutex thing here
        lfs_file_close(&lfs, &reader->file);
        //unlock
        reader->is_open = false;
    }
}


mp_import_stat_t mp_import_stat(const char *path) {
    printf("mp_import_stat: checking path '%s'\n", path);
    struct lfs_info info;
    if (lfs_stat(&lfs, path, &info) < 0) return MP_IMPORT_STAT_NO_EXIST;
    return info.type == LFS_TYPE_DIR ? MP_IMPORT_STAT_DIR : MP_IMPORT_STAT_FILE;
}



mp_lexer_t *mp_lexer_new_from_file(qstr filename) {
    printf("mp_lexer_new_from_file: opening file '%s'\n", qstr_str(filename));
    const char *path = qstr_str(filename);

    // put it on the heap
    mp_reader_lfs_t *reader = m_new_obj(mp_reader_lfs_t);
    memset(&reader->file_cfg, 0, sizeof(struct lfs_file_config));
    reader->file_cfg.buffer = reader->lfs_cache;
    reader->buf_len = 0;
    reader->buf_pos = 0;
    reader->is_open = false;

    // mutex thing here if we add mutexes later
    int err = lfs_file_opencfg(&lfs, &reader->file, path, LFS_O_RDONLY, &reader->file_cfg);
    // release mutex

    if (err < 0) {
        mp_raise_OSError(-err);
    }

    reader->is_open = true;

    mp_reader_t mp_reader = {
        .data = reader,
        .readbyte = lfs_reader_readbyte,
        .close = lfs_reader_close,
    };

    return mp_lexer_new(filename, mp_reader);
}



// void mp_hal_stdout_tx_strn_cooked(const char *str, size_t len) {
//     for (size_t i = 0; i < len; i++) {
//         if (str[i] == '\n') {
//             mp_hal_stdout_tx_strn("\r", 1);
//         }
//         mp_hal_stdout_tx_strn(&str[i], 1);
//     }
// }

// void mp_hal_stdout_tx_str(const char *str) {
//     mp_hal_stdout_tx_strn(str, strlen(str));
// }

void repl_rx_byte(uint8_t c) {
    // MicroPython disables mp_interrupt_char outside REPL execution.
    // Ctrl-C must still pause the game while the C loop is running.
    if (c == 0x03) {
        game_running = false;
        // Let the event-driven REPL clear its current input and show a prompt.
    }
    if (pyexec_event_repl_process_char(c)) {
        //this means that its been processed by the repl and worked.
    }
}

void mp_poll(void){
    int c;
    while ((c = getchar_timeout_us(0)) != PICO_ERROR_TIMEOUT) {
        repl_rx_byte((uint8_t)c);
        if (restart_requested) {
            break;
        }
    }
    mp_handle_pending(true);
}
