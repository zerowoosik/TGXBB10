#include <dlfcn.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static const char *kLogDir = "/accounts/1000/shared/misc/TGXBB10";
static const char *kLogPath = "/accounts/1000/shared/misc/TGXBB10/tdlib_smoke.log";
static const char *kExportLogDir = "/accounts/1000/shared/documents";
static const char *kExportLogPath = "/accounts/1000/shared/documents/tdlib_smoke.log";

static void ensure_log_dir()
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

static void reset_logs()
{
    ensure_log_dir();
    unlink(kLogPath);
    unlink(kExportLogPath);
    int fd = open(kLogPath, O_WRONLY | O_CREAT | O_TRUNC, 0666);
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
    ensure_log_dir();
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n < 0) {
        return;
    }
    if (n > static_cast<int>(sizeof(buf)) - 2) {
        n = static_cast<int>(sizeof(buf)) - 2;
    }
    buf[n++] = '\n';
    write_line_to_path(kLogPath, buf, n);
    write_line_to_path(kExportLogPath, buf, n);
}

static void crash_handler(int sig)
{
    log_line("TDPROBE_CRASH signal %d", sig);
    signal(sig, SIG_DFL);
    raise(sig);
}

static const char *last_dl_error()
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
    log_line("preload candidate %s exists=%s", path, exists(path) ? "yes" : "no");
    log_line("preload begin %s", path);
    dlerror();
    void *h = dlopen(path, RTLD_LAZY | RTLD_GLOBAL);
    log_line("preload %s: %s", path, h ? "ok" : last_dl_error());
    return h;
}

static int check_symbol(void *handle, const char *name)
{
    dlerror();
    void *sym = dlsym(handle, name);
    const char *err = dlerror();
    int found = sym != 0 && err == 0;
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
    for (int i = 0; runtime_symbols[i]; ++i) {
        runtime_ok = check_symbol(runtime, runtime_symbols[i]) && runtime_ok;
    }
    return runtime_ok;
}

int main()
{
    signal(SIGSEGV, crash_handler);
    signal(SIGBUS, crash_handler);
    signal(SIGABRT, crash_handler);
    signal(SIGILL, crash_handler);

    reset_logs();
    log_line("TGXBB10 tdprobe");
    log_line("probe build: %s %s", __DATE__, __TIME__);
    log_line("log: %s", kLogPath);
    log_line("export log: %s", kExportLogPath);

    preload("libz.so.2");
    const int has_libstdcpp_in_lib = exists("app/native/lib/libstdc++.so.6");
    const int has_libstdcpp_in_native = exists("app/native/libstdc++.so.6");
    log_line("runtime app/native/lib/libstdc++.so.6 exists=%s", has_libstdcpp_in_lib ? "yes" : "no");
    log_line("runtime app/native/libstdc++.so.6 exists=%s", has_libstdcpp_in_native ? "yes" : "no");

    const char *runtime_candidates[] = {
        "app/native/lib/libstdc++.so.6",
        "app/native/libstdc++.so.6",
        "libstdc++.so.6",
        0
    };

    int saw_runtime = 0;
    int saw_compatible_runtime = 0;

    for (int i = 0; runtime_candidates[i]; ++i) {
        const char *candidate = runtime_candidates[i];
        if (strncmp(candidate, "app/", 4) == 0 && !exists(candidate)) {
            log_line("runtime candidate skip %s: not packaged", candidate);
            continue;
        }

        void *runtime = preload(candidate);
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

    if (!saw_runtime) {
        log_line("runtime summary: no libstdc++.so.6 candidate loaded");
    } else if (!saw_compatible_runtime) {
        log_line("runtime summary: loaded libstdc++.so.6 is not GCC9-complete; continuing with RTLD_LAZY like TBBX");
    } else {
        log_line("runtime summary: GCC9-complete libstdc++.so.6 found");
    }

    const char *tdlib_path = "app/native/libtdjson.so.1.8.61";
    log_line("try: %s exists=%s", tdlib_path, exists(tdlib_path) ? "yes" : "no");
    log_line("dlopen begin LAZY %s", tdlib_path);
    dlerror();
    void *handle = dlopen(tdlib_path, RTLD_LAZY | RTLD_GLOBAL);
    if (!handle) {
        log_line("dlopen LAZY %s: %s", tdlib_path, last_dl_error());
        log_line("PACKAGE_SMOKE: PASS");
        log_line("TDLIB_LOAD: FAIL");
        log_line("RESULT: TDLIB_DLOPEN_LAZY_FAIL");
        return 2;
    }

    log_line("dlopen LAZY %s: ok", tdlib_path);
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
    for (int i = 0; symbols[i]; ++i) {
        dlerror();
        void *sym = dlsym(handle, symbols[i]);
        const char *err = dlerror();
        int found = sym != 0 && err == 0;
        ok = ok && found;
        log_line("symbol %s: %s", symbols[i], found ? "ok" : "missing");
        if (!found && err) {
            log_line("  %s", err);
        }
    }

    log_line("TDLIB_LOAD: %s", ok ? "PASS" : "FAIL");
    log_line("RESULT: %s", ok ? "PASS" : "FAIL");
    return ok ? 0 : 3;
}
