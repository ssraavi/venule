#include "venule.h"
#include "quickjs.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>
#if defined(_WIN32)
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#include <CoreFoundation/CoreFoundation.h>
#include <objc/message.h>
#include <objc/runtime.h>
#else
#include <unistd.h>
#endif

#define MEMORY_LIMIT (256u * 1024u * 1024u)
#define STACK_LIMIT (512u * 1024u)

static char *last_result;

static int64_t now_ms(void) {
    struct timespec t;
    timespec_get(&t, TIME_UTC);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static int past_deadline(JSContext *ctx, void *opaque) {
    (void)ctx;
    return now_ms() > *(const int64_t *)opaque;
}

static uint64_t keep(JSContext *ctx, JSValue value) {
    size_t len = 0;
    const char *text = JS_ToCStringLen(ctx, &len, value);
    if (!text) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return 0;
    }
    last_result = malloc(len ? len : 1);
    if (last_result) memcpy(last_result, text, len);
    else len = 0;
    JS_FreeCString(ctx, text);
    return len;
}

uint64_t venule_js_run(const uint8_t *code, size_t code_len,
                       const uint8_t *input, size_t input_len,
                       uint64_t limit_ms, uint32_t *ok) {
    *ok = 0;
    free(last_result);
    last_result = NULL;
    JSRuntime *rt = JS_NewRuntime();
    if (!rt) return 0;
    int64_t deadline = now_ms() + (int64_t)limit_ms;
    JS_SetMemoryLimit(rt, MEMORY_LIMIT);
    JS_SetMaxStackSize(rt, STACK_LIMIT);
    JS_SetInterruptHandler(rt, past_deadline, &deadline);
    JSContext *ctx = JS_NewContext(rt);
    uint64_t size = 0;
    char *text = malloc(code_len + 1);
    if (ctx && text) {
        /* The engine wants the code to end in a zero byte. */
        memcpy(text, code, code_len);
        text[code_len] = 0;
        JSValue global = JS_GetGlobalObject(ctx);
        JSValue given = JS_NewStringLen(ctx, (const char *)input, input_len);
        JS_SetPropertyStr(ctx, global, "__input", given);
        JSValue done = JS_Eval(ctx, text, code_len, "script",
                               JS_EVAL_TYPE_GLOBAL);
        if (JS_IsException(done)) {
            JSValue error = JS_GetException(ctx);
            size = keep(ctx, error);
            JS_FreeValue(ctx, error);
        } else {
            JSContext *each;
            while (JS_ExecutePendingJob(rt, &each) > 0) {}
            JSValue out = JS_GetPropertyStr(ctx, global, "__output");
            size = keep(ctx, out);
            JS_FreeValue(ctx, out);
            *ok = 1;
        }
        JS_FreeValue(ctx, done);
        JS_FreeValue(ctx, global);
    }
    free(text);
    if (ctx) JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
    return size;
}

void venule_js_take(uint8_t *out, size_t out_len) {
    if (last_result) memcpy(out, last_result, out_len);
    free(last_result);
    last_result = NULL;
}

uint64_t venule_own_path(uint8_t *out, size_t out_len) {
#if defined(_WIN32)
    WCHAR wide[4096];
    DWORD n = GetModuleFileNameW(NULL, wide, 4096);
    if (!n || n == 4096) return 0;
    int size = WideCharToMultiByte(CP_UTF8, 0, wide, (int)n, (char *)out,
                                   (int)out_len, NULL, NULL);
    return size > 0 ? (uint64_t)size : 0;
#elif defined(__APPLE__)
    uint32_t size = (uint32_t)out_len;
    return _NSGetExecutablePath((char *)out, &size) ? 0 : strlen((char *)out);
#else
    ssize_t n = readlink("/proc/self/exe", (char *)out, out_len);
    return n > 0 && (size_t)n < out_len ? (uint64_t)n : 0;
#endif
}

#if defined(__APPLE__)
static id ask(id to, const char *what) {
    return ((id (*)(id, SEL))objc_msgSend)(to, sel_registerName(what));
}

static void tell(id to, const char *what, id with) {
    ((void (*)(id, SEL, id))objc_msgSend)(to, sel_registerName(what), with);
}

void venule_bar_press(uint32_t clicks) {
    id app = ask((id)objc_getClass("NSApplication"), "sharedApplication");
    id event = ask(app, "currentEvent");
    id window = ask(app, "keyWindow");
    if (!window) return;
    if (clicks != 2) {
        /* 1 is a press of the left button, which is all a move starts from. */
        if (event && (long)ask(event, "type") == 1) {
            tell(window, "performWindowDragWithEvent:", event);
        }
        return;
    }
    const char *deed = "performZoom:";
    CFPropertyListRef set = CFPreferencesCopyAppValue(
        CFSTR("AppleActionOnDoubleClick"), kCFPreferencesCurrentApplication);
    if (set) {
        if (CFEqual(set, CFSTR("Minimize"))) deed = "performMiniaturize:";
        else if (CFEqual(set, CFSTR("None"))) deed = NULL;
        CFRelease(set);
    }
    if (deed) tell(window, deed, NULL);
}

void venule_give_way(void) {
    id app = ask((id)objc_getClass("NSApplication"), "sharedApplication");
    ask(app, "deactivate");
}
#else
void venule_bar_press(uint32_t clicks) { (void)clicks; }
void venule_give_way(void) {}
#endif
