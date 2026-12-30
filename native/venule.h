#ifndef VENULE_H
#define VENULE_H
#include <stddef.h>
#include <stdint.h>

/* Runs `code` with `input` in the global `__input`. The result is the global
 * `__output`, or the error as text. Returns its size. 0 in `ok` is an
 * error. */
uint64_t venule_js_run(const uint8_t *code, size_t code_len,
                       const uint8_t *input, size_t input_len,
                       uint64_t limit_ms, uint32_t *ok);
/* Copies the last result out, and frees it. */
void venule_js_take(uint8_t *out, size_t out_len);
/* The path of this program. Returns its size, or 0. */
uint64_t venule_own_path(uint8_t *out, size_t out_len);
/* What a Mac does for a press on a window's title bar: moves the window with
 * the pointer, or, on a second click, does what the system settings say. */
void venule_bar_press(uint32_t clicks);
/* Stops being the active program, so that a dialog that another program is
 * about to show comes to the front. Newer Macs keep a program from taking
 * the front unless the one there gives way. */
void venule_give_way(void);
#endif
