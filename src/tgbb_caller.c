#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

typedef void *(*td_json_client_create_fn)(void);
typedef void (*td_json_client_destroy_fn)(void *);
typedef const char *(*td_json_client_execute_fn)(void *, const char *);
typedef void (*td_set_log_verbosity_level_fn)(int);

static const char *kDefaultLogPath = "/accounts/1000/shared/misc/TGXBB10/tgbb_caller.log";
static const char *kExportLogPath = "/accounts/1000/shared/documents/tgbb_caller.log";
static const char *kDefaultTdlibPath = "app/native/gcc9-runtime/tdlib-gcc9/lib/libtdjson.so.1.8.65";
static const char *g_log_path = 0;

static void ensure_log_dir(void)
{
    mkdir("/accounts/1000/shared", 0777);
    mkdir("/accounts/1000/shared/misc", 0777);
    mkdir("/accounts/1000/shared/misc/TGXBB10", 0777);
    mkdir("/accounts/1000/shared/documents", 0777);
}

static void append_to_path(const char *path, const char *line, int len)
{
    int fd = open(path, O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (fd < 0) {
        return;
    }
    write(fd, line, len);
    close(fd);
}

static void log_line(const char *fmt, ...)
{
    char buf[2048];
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
    append_to_path(g_log_path ? g_log_path : kDefaultLogPath, buf, n);
    append_to_path(kExportLogPath, buf, n);
    write(STDOUT_FILENO, buf, n);
}

static void reset_log_files(void)
{
    ensure_log_dir();
    unlink(g_log_path ? g_log_path : kDefaultLogPath);
    unlink(kExportLogPath);
}

static int path_exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

static const char *last_dl_error(void)
{
    const char *err = dlerror();
    return err ? err : "unknown";
}

static void *load_symbol(void *handle, const char *name)
{
    void *sym;
    const char *err;

    dlerror();
    sym = dlsym(handle, name);
    err = dlerror();
    if (!sym || err) {
        log_line("symbol %s: missing%s%s", name, err ? " " : "", err ? err : "");
        return 0;
    }
    log_line("symbol %s: ok", name);
    return sym;
}

int main(int argc, char **argv)
{
    const char *tdlib_path = 0;
    char cwd[512];
    char now[64];
    time_t t;
    struct tm *tm_now;
    void *handle;
    td_json_client_create_fn td_create;
    td_json_client_destroy_fn td_destroy;
    td_json_client_execute_fn td_execute;
    td_set_log_verbosity_level_fn td_set_log_verbosity_level;
    void *client;
    const char *result;

    g_log_path = argc > 1 && argv[1] && argv[1][0] ? argv[1] : kDefaultLogPath;
    tdlib_path = argc > 2 && argv[2] && argv[2][0] ? argv[2] : getenv("TGBB_TDLIB_PATH");
    if (!tdlib_path || !tdlib_path[0]) {
        tdlib_path = kDefaultTdlibPath;
    }

    reset_log_files();
    t = time(0);
    tm_now = localtime(&t);
    if (tm_now) {
        strftime(now, sizeof(now), "%Y-%m-%d %H:%M:%S", tm_now);
    } else {
        snprintf(now, sizeof(now), "unknown-time");
    }

    log_line("TGXBB10 tgbb_caller");
    log_line("time: %s", now);
    log_line("build: %s %s", __DATE__, __TIME__);
    log_line("cwd: %s", getcwd(cwd, sizeof(cwd)) ? cwd : "(unknown)");
    log_line("log: %s", g_log_path);
    log_line("export log: %s", kExportLogPath);
    log_line("tdlib path: %s", tdlib_path);
    log_line("tdlib exists: %s", path_exists(tdlib_path) ? "yes" : "no");
    log_line("LD_LIBRARY_PATH: %s", getenv("LD_LIBRARY_PATH") ? getenv("LD_LIBRARY_PATH") : "(unset)");

    dlerror();
    handle = dlopen(tdlib_path, RTLD_NOW | RTLD_LOCAL);
    if (!handle) {
        log_line("dlopen explicit path failed: %s", last_dl_error());
        dlerror();
        handle = dlopen("libtdjson.so.1.8.65", RTLD_NOW | RTLD_LOCAL);
        if (!handle) {
            log_line("dlopen soname failed: %s", last_dl_error());
            log_line("RESULT: FAIL_TDLIB_DLOPEN");
            return 2;
        }
    }
    log_line("dlopen: ok");

    td_create = (td_json_client_create_fn)load_symbol(handle, "td_json_client_create");
    td_destroy = (td_json_client_destroy_fn)load_symbol(handle, "td_json_client_destroy");
    td_execute = (td_json_client_execute_fn)load_symbol(handle, "td_json_client_execute");
    td_set_log_verbosity_level = (td_set_log_verbosity_level_fn)load_symbol(handle, "td_set_log_verbosity_level");
    if (!td_create || !td_destroy || !td_execute) {
        log_line("RESULT: FAIL_TDLIB_SYMBOLS");
        return 3;
    }

    if (td_set_log_verbosity_level) {
        td_set_log_verbosity_level(0);
        log_line("td_set_log_verbosity_level(0): ok");
    }

    client = td_create();
    if (!client) {
        log_line("td_json_client_create: null");
        log_line("RESULT: FAIL_TDLIB_CREATE");
        return 4;
    }
    log_line("td_json_client_create: ok");

    result = td_execute(client, "{\"@type\":\"getOption\",\"name\":\"version\"}");
    log_line("td_json_client_execute getOption(version): %s", result ? result : "(null)");

    td_destroy(client);
    log_line("td_json_client_destroy: ok");
    log_line("RESULT: PASS_TDLIB_CREATE");
    return 0;
}
