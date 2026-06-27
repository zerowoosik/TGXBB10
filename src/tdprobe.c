#include <dlfcn.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static const char *kLogDir = "/accounts/1000/shared/misc/TGXBB10";
static const char *kLogPath = "/accounts/1000/shared/misc/TGXBB10/tdlib_smoke.log";
static const char *kExportLogDir = "/accounts/1000/shared/documents";
static const char *kExportLogPath = "/accounts/1000/shared/documents/tdlib_smoke.log";
static int g_child_mode = 0;

void compat_delete_sized(void *p, unsigned int size) __asm__("_ZdlPvj");
void compat_delete_array_sized(void *p, unsigned int size) __asm__("_ZdaPvj");
void compat_throw_out_of_range_fmt(const char *fmt, ...) __asm__("_ZSt24__throw_out_of_range_fmtPKcz");
int compat_sp_make_shared_tag_eq(const void *a, const void *b) __asm__("_ZNSt19_Sp_make_shared_tag5_S_eqERKSt9type_info");

void compat_delete_sized(void *p, unsigned int size)
{
    (void)size;
    free(p);
}

void compat_delete_array_sized(void *p, unsigned int size)
{
    (void)size;
    free(p);
}

void compat_throw_out_of_range_fmt(const char *fmt, ...)
{
    (void)fmt;
    abort();
}

int compat_sp_make_shared_tag_eq(const void *a, const void *b)
{
    return a == b;
}

static void ensure_log_dir(void)
{
    mkdir("/accounts/1000/shared", 0777);
    mkdir("/accounts/1000/shared/misc", 0777);
    mkdir(kLogDir, 0777);
    mkdir(kExportLogDir, 0777);
}

static void write_line_to_path(const char *path, const char *line, int len)
{
    int fd = open(path, O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (fd < 0) {
        return;
    }
    write(fd, line, len);
    close(fd);
}

static void reset_logs(void)
{
    int fd;
    ensure_log_dir();
    unlink(kLogPath);
    unlink(kExportLogPath);
    fd = open(kLogPath, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) {
        close(fd);
    }
    fd = open(kExportLogPath, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) {
        close(fd);
    }
}

static void log_line(const char *fmt, ...)
{
    char buf[1024];
    va_list ap;
    int n;

    ensure_log_dir();
    va_start(ap, fmt);
    n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n < 0) {
        return;
    }
    if (n > (int)sizeof(buf) - 2) {
        n = (int)sizeof(buf) - 2;
    }
    buf[n++] = '\n';
    write_line_to_path(kLogPath, buf, n);
    write_line_to_path(kExportLogPath, buf, n);
}

static void crash_handler(int sig)
{
    log_line("TDPROBE_CRASH signal %d", sig);
    if (g_child_mode) {
        _exit(128 + sig);
    }
    signal(sig, SIG_DFL);
    raise(sig);
}

static const char *last_dl_error(void)
{
    const char *err = dlerror();
    return err ? err : "unknown";
}

static int exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

static void *preload(const char *path)
{
    void *h;
    log_line("preload candidate %s exists=%s", path, exists(path) ? "yes" : "no");
    log_line("preload begin %s", path);
    dlerror();
    h = dlopen(path, RTLD_LAZY | RTLD_GLOBAL);
    log_line("preload %s: %s", path, h ? "ok" : last_dl_error());
    return h;
}

static int check_symbol(void *handle, const char *name)
{
    void *sym;
    const char *err;
    int found;

    dlerror();
    sym = dlsym(handle, name);
    err = dlerror();
    found = sym != 0 && err == 0;
    log_line("runtime symbol %s: %s", name, found ? "ok" : "missing");
    if (!found && err) {
        log_line("  %s", err);
    }
    return found;
}

static int check_runtime_symbols(void *runtime)
{
    const char *runtime_symbols[] = {
        "_ZSt24__throw_out_of_range_fmtPKcz",
        "_ZNSt19_Sp_make_shared_tag5_S_eqERKSt9type_info",
        "_ZdlPvj",
        "_ZdaPvj",
        0
    };
    int runtime_ok = 1;
    int i;

    for (i = 0; runtime_symbols[i]; ++i) {
        runtime_ok = check_symbol(runtime, runtime_symbols[i]) && runtime_ok;
    }
    return runtime_ok;
}

static void preload_backend_like_libs(void)
{
    const char *libs[] = {
        "libsocket.so.3",
        "libm.so.2",
        "libstdc++.so.6",
        "libcrypto.so.2",
        "libasound.so.2",
        "libaudio_manager.so.1",
        "libnbutil.so.1",
        "libz.so.2",
        0
    };
    int i;

    log_line("backend-like preload begin");
    for (i = 0; libs[i]; ++i) {
        preload(libs[i]);
    }
    log_line("backend-like preload end");
}

static int resolve_tdlib_symbols(void *handle)
{
    const char *symbols[] = {
        "td_json_client_create",
        "td_json_client_send",
        "td_json_client_receive",
        "td_json_client_execute",
        "td_json_client_destroy",
        "td_set_log_verbosity_level",
        0
    };
    int ok = 1;
    int i;

    for (i = 0; symbols[i]; ++i) {
        void *sym;
        const char *err;
        int found;

        dlerror();
        sym = dlsym(handle, symbols[i]);
        err = dlerror();
        found = sym != 0 && err == 0;
        ok = ok && found;
        log_line("symbol %s: %s", symbols[i], found ? "ok" : "missing");
        if (!found && err) {
            log_line("  %s", err);
        }
    }

    return ok;
}

static int run_load_mode(const char *mode_name, int flags, int backend_like_preload)
{
    const char *tdlib_path = "app/native/libtdjson.so.1.8.61";
    void *handle;
    int ok;

    g_child_mode = 1;
    signal(SIGSEGV, crash_handler);
    signal(SIGBUS, crash_handler);
    signal(SIGABRT, crash_handler);
    signal(SIGILL, crash_handler);

    log_line("MODE_BEGIN: %s", mode_name);
    if (backend_like_preload) {
        preload_backend_like_libs();
    }

    log_line("try: %s exists=%s", tdlib_path, exists(tdlib_path) ? "yes" : "no");
    log_line("dlopen begin mode=%s flags=0x%x %s", mode_name, flags, tdlib_path);
    dlerror();
    handle = dlopen(tdlib_path, flags);
    if (!handle) {
        log_line("dlopen mode=%s: %s", mode_name, last_dl_error());
        log_line("MODE_RESULT: %s FAIL_DLOPEN", mode_name);
        return 2;
    }

    log_line("dlopen mode=%s: ok", mode_name);
    ok = resolve_tdlib_symbols(handle);
    log_line("MODE_RESULT: %s %s", mode_name, ok ? "PASS" : "FAIL_SYMBOLS");
    return ok ? 0 : 3;
}

static int run_mode_child(const char *mode_name, int flags, int backend_like_preload)
{
    pid_t pid = fork();
    int status = 0;

    if (pid < 0) {
        log_line("MODE_FORK_FAIL: %s", mode_name);
        return 99;
    }

    if (pid == 0) {
        int rc = run_load_mode(mode_name, flags, backend_like_preload);
        _exit(rc);
    }

    if (waitpid(pid, &status, 0) < 0) {
        log_line("MODE_WAIT_FAIL: %s", mode_name);
        return 98;
    }

    if (WIFEXITED(status)) {
        int rc = WEXITSTATUS(status);
        log_line("MODE_EXIT: %s rc=%d", mode_name, rc);
        return rc;
    }

    if (WIFSIGNALED(status)) {
        int sig = WTERMSIG(status);
        log_line("MODE_SIGNAL: %s signal=%d", mode_name, sig);
        return 128 + sig;
    }

    log_line("MODE_UNKNOWN_STATUS: %s status=%d", mode_name, status);
    return 97;
}

static void log_runtime_context(void)
{
    const char *runtime_candidates[] = {
        "app/native/lib/libstdc++.so.6",
        "app/native/libstdc++.so.6",
        "libstdc++.so.6",
        0
    };
    int has_libstdcpp_in_lib;
    int has_libstdcpp_in_native;
    int saw_runtime = 0;
    int saw_compatible_runtime = 0;
    int i;

    preload("libz.so.2");
    has_libstdcpp_in_lib = exists("app/native/lib/libstdc++.so.6");
    has_libstdcpp_in_native = exists("app/native/libstdc++.so.6");
    log_line("runtime app/native/lib/libstdc++.so.6 exists=%s", has_libstdcpp_in_lib ? "yes" : "no");
    log_line("runtime app/native/libstdc++.so.6 exists=%s", has_libstdcpp_in_native ? "yes" : "no");

    for (i = 0; runtime_candidates[i]; ++i) {
        const char *candidate = runtime_candidates[i];
        void *runtime;

        if (strncmp(candidate, "app/", 4) == 0 && !exists(candidate)) {
            log_line("runtime candidate skip %s: not packaged", candidate);
            continue;
        }

        runtime = preload(candidate);
        if (!runtime) {
            continue;
        }
        saw_runtime = 1;
        if (check_runtime_symbols(runtime)) {
            saw_compatible_runtime = 1;
            log_line("runtime candidate %s: compatible", candidate);
            break;
        }
        log_line("runtime candidate %s: incompatible", candidate);
    }

    log_line("process symbol visibility check via RTLD_DEFAULT");
    check_runtime_symbols(RTLD_DEFAULT);

    if (!saw_runtime) {
        log_line("runtime summary: no libstdc++.so.6 candidate loaded");
    } else if (!saw_compatible_runtime) {
        log_line("runtime summary: loaded libstdc++.so.6 is not GCC9-complete; continuing with RTLD_LAZY like TBBX");
    } else {
        log_line("runtime summary: GCC9-complete libstdc++.so.6 found");
    }
}

int main(void)
{
    struct mode {
        const char *name;
        int flags;
        int backend_like_preload;
    };
    struct mode modes[] = {
        { "plain_lazy_local", RTLD_LAZY, 0 },
        { "plain_lazy_global", RTLD_LAZY | RTLD_GLOBAL, 0 },
        { "backend_lazy_local", RTLD_LAZY, 1 },
        { "backend_lazy_global", RTLD_LAZY | RTLD_GLOBAL, 1 },
        { "backend_now_global", RTLD_NOW | RTLD_GLOBAL, 1 },
        { 0, 0, 0 }
    };
    int any_pass = 0;
    int i;

    signal(SIGSEGV, crash_handler);
    signal(SIGBUS, crash_handler);
    signal(SIGABRT, crash_handler);
    signal(SIGILL, crash_handler);

    reset_logs();
    log_line("TGXBB10 tdprobe");
    log_line("probe build: %s %s", __DATE__, __TIME__);
    log_line("probe language: C");
    log_line("probe strategy: forked multi-mode loader test");
    log_line("log: %s", kLogPath);
    log_line("export log: %s", kExportLogPath);

    log_runtime_context();

    for (i = 0; modes[i].name; ++i) {
        int rc = run_mode_child(modes[i].name, modes[i].flags, modes[i].backend_like_preload);
        if (rc == 0) {
            any_pass = 1;
        }
    }

    log_line("PACKAGE_SMOKE: PASS");
    log_line("TDLIB_LOAD: %s", any_pass ? "PASS" : "FAIL");
    log_line("RESULT: %s", any_pass ? "PASS" : "FAIL_ALL_MODES");
    return any_pass ? 0 : 4;
}
