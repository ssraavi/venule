/* The system's SQLite, for Linux and macOS. Windows uses Blood's own, so
 * there every call here only says so. Handles are pointers as integers. */
#include "venule.h"
#include <string.h>
#if defined(_WIN32)

int32_t venule_sql_open(const uint8_t *path, size_t path_len, uint32_t how,
                        uint64_t *db) {
    (void)path, (void)path_len, (void)how;
    *db = 0;
    return VENULE_SQL_MISSING;
}
int32_t venule_sql_close(uint64_t db) { (void)db; return 0; }
int32_t venule_sql_exec(uint64_t db, const uint8_t *sql, size_t sql_len) {
    (void)db, (void)sql, (void)sql_len;
    return VENULE_SQL_MISSING;
}
int32_t venule_sql_prepare(uint64_t db, const uint8_t *sql, size_t sql_len,
                           uint64_t *st) {
    (void)db, (void)sql, (void)sql_len;
    *st = 0;
    return VENULE_SQL_MISSING;
}
int32_t venule_sql_bind_int(uint64_t st, uint32_t at, int64_t v) {
    (void)st, (void)at, (void)v;
    return VENULE_SQL_MISSING;
}
int32_t venule_sql_bind_real(uint64_t st, uint32_t at, double v) {
    (void)st, (void)at, (void)v;
    return VENULE_SQL_MISSING;
}
int32_t venule_sql_bind_bytes(uint64_t st, uint32_t at, const uint8_t *v,
                              size_t v_len, uint32_t blob) {
    (void)st, (void)at, (void)v, (void)v_len, (void)blob;
    return VENULE_SQL_MISSING;
}
int32_t venule_sql_bind_null(uint64_t st, uint32_t at) {
    (void)st, (void)at;
    return VENULE_SQL_MISSING;
}
int32_t venule_sql_step(uint64_t st) { (void)st; return VENULE_SQL_MISSING; }
uint32_t venule_sql_columns(uint64_t st) { (void)st; return 0; }
uint32_t venule_sql_kind(uint64_t st, uint32_t col) {
    (void)st, (void)col;
    return 5;
}
int64_t venule_sql_int(uint64_t st, uint32_t col) {
    (void)st, (void)col;
    return 0;
}
double venule_sql_real(uint64_t st, uint32_t col) {
    (void)st, (void)col;
    return 0;
}
uint64_t venule_sql_size(uint64_t st, uint32_t col) {
    (void)st, (void)col;
    return 0;
}
void venule_sql_bytes(uint64_t st, uint32_t col, uint8_t *out,
                      size_t out_len) {
    (void)st, (void)col, (void)out, (void)out_len;
}
int32_t venule_sql_finish(uint64_t st) { (void)st; return 0; }
int64_t venule_sql_last_id(uint64_t db) { (void)db; return 0; }
uint64_t venule_sql_message(uint64_t db, uint8_t *out, size_t out_len) {
    (void)db, (void)out, (void)out_len;
    return 0;
}

#else
#include <sqlite3.h>

/* How long a write waits for another program, such as an AI tool's Venule,
 * to finish its own, before it is refused as busy. */
#define WAIT_MS 2000

static sqlite3 *db_of(uint64_t db) { return (sqlite3 *)(uintptr_t)db; }
static sqlite3_stmt *st_of(uint64_t st) {
    return (sqlite3_stmt *)(uintptr_t)st;
}

int32_t venule_sql_open(const uint8_t *path, size_t path_len, uint32_t how,
                        uint64_t *db) {
    *db = 0;
    char name[4096];
    if (path_len >= sizeof name || memchr(path, 0, path_len)) {
        return SQLITE_CANTOPEN;
    }
    memcpy(name, path, path_len);
    name[path_len] = 0;
    int flags = how == VENULE_SQL_READ
        ? SQLITE_OPEN_READONLY
        : SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE;
    if (how == VENULE_SQL_MEMORY) flags |= SQLITE_OPEN_MEMORY;
    sqlite3 *handle = NULL;
    int rc = sqlite3_open_v2(name, &handle, flags | SQLITE_OPEN_NOMUTEX,
                             NULL);
    if (rc != SQLITE_OK) {
        sqlite3_close(handle);
        return rc;
    }
    sqlite3_extended_result_codes(handle, 0);
    sqlite3_busy_timeout(handle, WAIT_MS);
    *db = (uint64_t)(uintptr_t)handle;
    return SQLITE_OK;
}

int32_t venule_sql_close(uint64_t db) { return sqlite3_close(db_of(db)); }

int32_t venule_sql_exec(uint64_t db, const uint8_t *sql, size_t sql_len) {
    const char *at = (const char *)sql;
    const char *end = at + sql_len;
    while (at < end) {
        sqlite3_stmt *st = NULL;
        const char *rest = end;
        int rc = sqlite3_prepare_v2(db_of(db), at, (int)(end - at), &st,
                                    &rest);
        if (rc != SQLITE_OK) return rc;
        if (st) {
            while ((rc = sqlite3_step(st)) == SQLITE_ROW) {}
            sqlite3_finalize(st);
            if (rc != SQLITE_DONE) return rc;
        }
        if (rest <= at) break;
        at = rest;
    }
    return SQLITE_OK;
}

int32_t venule_sql_prepare(uint64_t db, const uint8_t *sql, size_t sql_len,
                           uint64_t *st) {
    sqlite3_stmt *made = NULL;
    int rc = sqlite3_prepare_v2(db_of(db), (const char *)sql, (int)sql_len,
                                &made, NULL);
    *st = (uint64_t)(uintptr_t)made;
    return rc;
}

int32_t venule_sql_bind_int(uint64_t st, uint32_t at, int64_t v) {
    return sqlite3_bind_int64(st_of(st), (int)at, v);
}

int32_t venule_sql_bind_real(uint64_t st, uint32_t at, double v) {
    return sqlite3_bind_double(st_of(st), (int)at, v);
}

int32_t venule_sql_bind_bytes(uint64_t st, uint32_t at, const uint8_t *v,
                              size_t v_len, uint32_t blob) {
    /* SQLite takes an empty value as NULL when the pointer is NULL. */
    static const uint8_t none = 0;
    const void *data = v_len ? (const void *)v : (const void *)&none;
    if (blob) {
        return sqlite3_bind_blob64(st_of(st), (int)at, data, v_len,
                                   SQLITE_TRANSIENT);
    }
    return sqlite3_bind_text64(st_of(st), (int)at, (const char *)data,
                               v_len, SQLITE_TRANSIENT, SQLITE_UTF8);
}

int32_t venule_sql_bind_null(uint64_t st, uint32_t at) {
    return sqlite3_bind_null(st_of(st), (int)at);
}

int32_t venule_sql_step(uint64_t st) { return sqlite3_step(st_of(st)); }

uint32_t venule_sql_columns(uint64_t st) {
    return (uint32_t)sqlite3_column_count(st_of(st));
}

uint32_t venule_sql_kind(uint64_t st, uint32_t col) {
    return (uint32_t)sqlite3_column_type(st_of(st), (int)col);
}

int64_t venule_sql_int(uint64_t st, uint32_t col) {
    return sqlite3_column_int64(st_of(st), (int)col);
}

double venule_sql_real(uint64_t st, uint32_t col) {
    return sqlite3_column_double(st_of(st), (int)col);
}

uint64_t venule_sql_size(uint64_t st, uint32_t col) {
    /* Asking for the bytes first keeps text in UTF-8, as it was stored. */
    if (sqlite3_column_type(st_of(st), (int)col) == SQLITE_BLOB) {
        sqlite3_column_blob(st_of(st), (int)col);
    } else {
        sqlite3_column_text(st_of(st), (int)col);
    }
    return (uint64_t)sqlite3_column_bytes(st_of(st), (int)col);
}

void venule_sql_bytes(uint64_t st, uint32_t col, uint8_t *out,
                      size_t out_len) {
    const void *data = sqlite3_column_type(st_of(st), (int)col) == SQLITE_BLOB
        ? sqlite3_column_blob(st_of(st), (int)col)
        : (const void *)sqlite3_column_text(st_of(st), (int)col);
    if (data && out_len) memcpy(out, data, out_len);
}

int32_t venule_sql_finish(uint64_t st) {
    return sqlite3_finalize(st_of(st));
}

int64_t venule_sql_last_id(uint64_t db) {
    return sqlite3_last_insert_rowid(db_of(db));
}

uint64_t venule_sql_message(uint64_t db, uint8_t *out, size_t out_len) {
    const char *text = sqlite3_errmsg(db_of(db));
    size_t size = text ? strlen(text) : 0;
    if (out && out_len) memcpy(out, text, size < out_len ? size : out_len);
    return size;
}
#endif
