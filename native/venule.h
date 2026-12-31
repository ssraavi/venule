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

/* The system's SQLite, on Linux and macOS (native/venule_sql.c). Each call
 * that can fail returns SQLite's result code: 0 is done, 100 a row and 101
 * the end of the rows. On Windows each says VENULE_SQL_MISSING. */
#define VENULE_SQL_WRITE 0u
#define VENULE_SQL_READ 1u
#define VENULE_SQL_MEMORY 2u
#define VENULE_SQL_MISSING (-1)
int32_t venule_sql_open(const uint8_t *path, size_t path_len, uint32_t how,
                        uint64_t *db);
int32_t venule_sql_close(uint64_t db);
/* Runs every statement in `sql`, and drops their rows. */
int32_t venule_sql_exec(uint64_t db, const uint8_t *sql, size_t sql_len);
int32_t venule_sql_prepare(uint64_t db, const uint8_t *sql, size_t sql_len,
                           uint64_t *st);
int32_t venule_sql_bind_int(uint64_t st, uint32_t at, int64_t v);
int32_t venule_sql_bind_real(uint64_t st, uint32_t at, double v);
/* Text, or a blob when `blob` is 1. */
int32_t venule_sql_bind_bytes(uint64_t st, uint32_t at, const uint8_t *v,
                              size_t v_len, uint32_t blob);
int32_t venule_sql_bind_null(uint64_t st, uint32_t at);
int32_t venule_sql_step(uint64_t st);
uint32_t venule_sql_columns(uint64_t st);
/* 1 a whole number, 2 a real one, 3 text, 4 a blob and 5 NULL. */
uint32_t venule_sql_kind(uint64_t st, uint32_t col);
int64_t venule_sql_int(uint64_t st, uint32_t col);
double venule_sql_real(uint64_t st, uint32_t col);
/* The size of a text or blob, which venule_sql_bytes then copies out. */
uint64_t venule_sql_size(uint64_t st, uint32_t col);
void venule_sql_bytes(uint64_t st, uint32_t col, uint8_t *out,
                      size_t out_len);
int32_t venule_sql_finish(uint64_t st);
int64_t venule_sql_last_id(uint64_t db);
/* Copies the last error's words out. Returns their size. */
uint64_t venule_sql_message(uint64_t db, uint8_t *out, size_t out_len);
#endif
