#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <netdb.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <map>
#include <set>
#include <string>
#include <vector>

typedef void *(*td_json_client_create_fn)(void);
typedef void (*td_json_client_destroy_fn)(void *);
typedef void (*td_json_client_send_fn)(void *, const char *);
typedef const char *(*td_json_client_receive_fn)(void *, double);
typedef const char *(*td_json_client_execute_fn)(void *, const char *);
typedef void (*td_set_log_verbosity_level_fn)(int);

namespace {

const char *kDefaultLogPath = "/accounts/1000/shared/misc/TGXBB10/tdlib_wrapper.log";
const char *kExportLogPath = "/accounts/1000/shared/documents/tdlib_wrapper.log";
const char *kDefaultTdlibInternalLogPath = "/accounts/1000/shared/misc/TGXBB10/tdlib_internal.log";
const char *kDefaultTdlibPath = "app/native/gcc9-runtime/tdlib-gcc9/lib/libtdjson.so.1.8.65";
const char *kHostAppToken = "TGXBB10:tdlib_wrapper:20260702";

const char *g_log_path = 0;
const char *g_events_path = 0;
std::map<long long, std::string> g_user_display_names;
std::map<long long, long long> g_user_photo_small_ids;
std::set<long long> g_deleted_user_ids;
std::set<long long> g_forum_supergroup_ids;
// secret_chat_id -> chat_id, filled from chat objects so updateSecretChat
// events can be attributed to the chat the client knows.
std::map<long long, long long> g_secret_chat_ids;
// chat_id -> secret_chat_id, the reverse lookup used when deleting a secret
// chat (it must be closed via its secret_chat_id, not the chat_id).
std::map<long long, long long> g_chat_secret_ids;
// Chats the user deleted this session. TDLib can keep re-listing a chat (a
// stubborn secret chat, a lingering last-message update), so we suppress
// re-surfacing these rows until the user opens the chat again.
std::set<long long> g_deleted_chat_ids;
long long g_self_user_id = 0;
std::map<long long, std::string> g_chat_display_names;
std::map<long long, long long> g_chat_photo_small_ids;
std::set<long long> g_pending_user_requests;
std::set<long long> g_pending_chat_requests;
std::set<std::string> g_pending_reply_requests;

std::string env_value(const char *name, const char *fallback);
std::string json_escape(const std::string &input);
void write_stdout_line(const std::string &line);

struct TdApi {
    void *handle;
    td_json_client_create_fn create;
    td_json_client_destroy_fn destroy;
    td_json_client_send_fn send;
    td_json_client_receive_fn receive;
    td_json_client_execute_fn execute;
    td_set_log_verbosity_level_fn set_log_verbosity_level;

    TdApi()
        : handle(0),
          create(0),
          destroy(0),
          send(0),
          receive(0),
          execute(0),
          set_log_verbosity_level(0)
    {
    }
};

void ensure_log_dir()
{
    mkdir("/accounts/1000/shared", 0777);
    mkdir("/accounts/1000/shared/misc", 0777);
    mkdir("/accounts/1000/shared/misc/TGXBB10", 0777);
    mkdir("/accounts/1000/shared/documents", 0777);
}

void append_to_path(const char *path, const char *line, int len)
{
    if (!path || !path[0]) {
        return;
    }
    int fd = open(path, O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (fd < 0) {
        return;
    }
    write(fd, line, len);
    close(fd);
}

void log_line(const char *fmt, ...)
{
    char buf[4096];
    va_list ap;

    ensure_log_dir();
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
    append_to_path(g_log_path ? g_log_path : kDefaultLogPath, buf, n);
    append_to_path(kExportLogPath, buf, n);
    const std::string mirror_stdout = env_value("TDLIB_WRAPPER_LOG_STDOUT", "0");
    if (mirror_stdout == "1" || mirror_stdout == "true" || mirror_stdout == "yes") {
        write(STDOUT_FILENO, buf, n);
    }
}

void reset_log_files()
{
    ensure_log_dir();
    unlink(g_log_path ? g_log_path : kDefaultLogPath);
    unlink(kExportLogPath);
    unlink(env_value("TDLIB_INTERNAL_LOG_FILE", kDefaultTdlibInternalLogPath).c_str());
}

bool path_exists(const char *path)
{
    struct stat st;
    return path && stat(path, &st) == 0;
}

bool file_exists(const std::string &path)
{
    struct stat st;
    return !path.empty() && stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

std::string get_cwd_string()
{
    char cwd[PATH_MAX];
    return getcwd(cwd, sizeof(cwd)) ? std::string(cwd) : std::string();
}

bool contains_token(const std::string &haystack, const char *needle)
{
    return needle && needle[0] && haystack.find(needle) != std::string::npos;
}

bool host_app_allowed(int argc, char **argv)
{
    const std::string disabled = env_value("TDLIB_WRAPPER_HOST_CHECK", "1");
    if (disabled == "0" || disabled == "false" || disabled == "no") {
        log_line("host check: disabled by env");
        return true;
    }

    const std::string require_token = env_value("TDLIB_WRAPPER_REQUIRE_APP_TOKEN", "0");
    if (require_token == "1" || require_token == "true" || require_token == "yes") {
        const std::string token = env_value("TDLIB_WRAPPER_APP_TOKEN", "");
        if (token != kHostAppToken) {
            log_line("host check: failed token");
            write_stdout_line("ERR unauthorized_host_app");
            return false;
        }
    }

    const std::string argv0 = argc > 0 && argv && argv[0] ? std::string(argv[0]) : std::string();
    const std::string cwd = get_cwd_string();
    const std::string db_dir = env_value("TDLIB_DB_DIR", "");
    const std::string files_dir = env_value("TDLIB_FILES_DIR", "");

    const bool wrapper_path_ok = contains_token(argv0, "app/native/gcc9-runtime/tdlib_wrapper")
            || contains_token(cwd, "/app/native")
            || contains_token(cwd, "\\app\\native")
            || contains_token(argv0, "TGXBB10");
    const bool data_path_ok = db_dir.empty()
            || contains_token(db_dir, "TGXBB10")
            || contains_token(db_dir, "/accounts/1000/shared/misc/TGXBB10")
            || contains_token(db_dir, "\\TGXBB10");
    const bool files_path_ok = files_dir.empty()
            || contains_token(files_dir, "TGXBB10")
            || contains_token(files_dir, "/accounts/1000/shared/misc/TGXBB10")
            || contains_token(files_dir, "\\TGXBB10");

    log_line("host check: argv0=%s cwd=%s db=%s files=%s path_ok=%s data_ok=%s files_ok=%s",
            argv0.c_str(), cwd.c_str(), db_dir.c_str(), files_dir.c_str(),
            wrapper_path_ok ? "yes" : "no", data_path_ok ? "yes" : "no", files_path_ok ? "yes" : "no");

    if (!wrapper_path_ok || !data_path_ok || !files_path_ok) {
        write_stdout_line("ERR unauthorized_host_app");
        return false;
    }
    return true;
}

const char *last_dl_error()
{
    const char *err = dlerror();
    return err ? err : "unknown";
}

void *load_symbol(void *handle, const char *name, bool required)
{
    dlerror();
    void *sym = dlsym(handle, name);
    const char *err = dlerror();
    if (!sym || err) {
        log_line("symbol %s: missing%s%s", name, err ? " " : "", err ? err : "");
        return 0;
    }
    log_line("symbol %s: ok", name);
    if (!required) {
        return sym;
    }
    return sym;
}

bool load_tdlib(const char *tdlib_path, TdApi *api, bool command_loop)
{
    if (!api) {
        return false;
    }

    log_line("tdlib path: %s", tdlib_path);
    log_line("tdlib exists: %s", path_exists(tdlib_path) ? "yes" : "no");
    log_line("LD_LIBRARY_PATH: %s", getenv("LD_LIBRARY_PATH") ? getenv("LD_LIBRARY_PATH") : "(unset)");

    dlerror();
    api->handle = dlopen(tdlib_path, RTLD_NOW | RTLD_LOCAL);
    if (!api->handle) {
        log_line("dlopen explicit path failed: %s", last_dl_error());
        dlerror();
        api->handle = dlopen("libtdjson.so.1.8.65", RTLD_NOW | RTLD_LOCAL);
        if (!api->handle) {
            log_line("dlopen soname failed: %s", last_dl_error());
            return false;
        }
    }
    log_line("dlopen: ok");

    api->create = reinterpret_cast<td_json_client_create_fn>(load_symbol(api->handle, "td_json_client_create", true));
    api->destroy = reinterpret_cast<td_json_client_destroy_fn>(load_symbol(api->handle, "td_json_client_destroy", true));
    api->execute = reinterpret_cast<td_json_client_execute_fn>(load_symbol(api->handle, "td_json_client_execute", true));
    api->set_log_verbosity_level = reinterpret_cast<td_set_log_verbosity_level_fn>(
            load_symbol(api->handle, "td_set_log_verbosity_level", false));

    if (command_loop) {
        api->send = reinterpret_cast<td_json_client_send_fn>(load_symbol(api->handle, "td_json_client_send", true));
        api->receive = reinterpret_cast<td_json_client_receive_fn>(load_symbol(api->handle, "td_json_client_receive", true));
    }

    return api->create && api->destroy && api->execute && (!command_loop || (api->send && api->receive));
}

std::string env_value(const char *name, const char *fallback)
{
    const char *value = getenv(name);
    return value && value[0] ? std::string(value) : std::string(fallback ? fallback : "");
}

std::string json_escape(const std::string &input)
{
    std::string out;
    out.reserve(input.size() + 8);
    for (std::string::const_iterator it = input.begin(); it != input.end(); ++it) {
        const unsigned char c = static_cast<unsigned char>(*it);
        switch (c) {
        case '\\':
            out += "\\\\";
            break;
        case '"':
            out += "\\\"";
            break;
        case '\b':
            out += "\\b";
            break;
        case '\f':
            out += "\\f";
            break;
        case '\n':
            out += "\\n";
            break;
        case '\r':
            out += "\\r";
            break;
        case '\t':
            out += "\\t";
            break;
        default:
            if (c < 0x20) {
                char tmp[8];
                snprintf(tmp, sizeof(tmp), "\\u%04x", c);
                out += tmp;
            } else {
                out += static_cast<char>(c);
            }
            break;
        }
    }
    return out;
}

int hex_digit_value(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return 10 + (c - 'a');
    }
    if (c >= 'A' && c <= 'F') {
        return 10 + (c - 'A');
    }
    return -1;
}

bool parse_json_hex4(const std::string &input, size_t pos, unsigned int *value)
{
    if (!value || pos + 4 > input.size()) {
        return false;
    }
    unsigned int out = 0;
    for (size_t i = 0; i < 4; ++i) {
        const int digit = hex_digit_value(input[pos + i]);
        if (digit < 0) {
            return false;
        }
        out = (out << 4) | static_cast<unsigned int>(digit);
    }
    *value = out;
    return true;
}

void append_utf8_codepoint(std::string *out, unsigned int codepoint)
{
    if (!out) {
        return;
    }
    if (codepoint <= 0x7f) {
        out->push_back(static_cast<char>(codepoint));
    } else if (codepoint <= 0x7ff) {
        out->push_back(static_cast<char>(0xc0 | ((codepoint >> 6) & 0x1f)));
        out->push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
    } else if (codepoint <= 0xffff) {
        out->push_back(static_cast<char>(0xe0 | ((codepoint >> 12) & 0x0f)));
        out->push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
        out->push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
    } else if (codepoint <= 0x10ffff) {
        out->push_back(static_cast<char>(0xf0 | ((codepoint >> 18) & 0x07)));
        out->push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3f)));
        out->push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
        out->push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
    } else {
        out->push_back('?');
    }
}

std::string json_unescape(const std::string &input)
{
    std::string out;
    out.reserve(input.size());
    for (size_t i = 0; i < input.size(); ++i) {
        char c = input[i];
        if (c != '\\' || i + 1 >= input.size()) {
            out += c;
            continue;
        }
        const char e = input[++i];
        switch (e) {
        case '"':
        case '\\':
        case '/':
            out += e;
            break;
        case 'b':
            out += '\b';
            break;
        case 'f':
            out += '\f';
            break;
        case 'n':
            out += '\n';
            break;
        case 'r':
            out += '\r';
            break;
        case 't':
            out += '\t';
            break;
        case 'u':
            if (i + 4 < input.size()) {
                unsigned int codepoint = 0;
                if (parse_json_hex4(input, i + 1, &codepoint)) {
                    if (codepoint >= 0xd800 && codepoint <= 0xdbff
                            && i + 10 < input.size()
                            && input[i + 5] == '\\'
                            && input[i + 6] == 'u') {
                        unsigned int low = 0;
                        if (parse_json_hex4(input, i + 7, &low)
                                && low >= 0xdc00 && low <= 0xdfff) {
                            codepoint = 0x10000
                                    + ((codepoint - 0xd800) << 10)
                                    + (low - 0xdc00);
                            append_utf8_codepoint(&out, codepoint);
                            i += 10;
                            break;
                        }
                    }
                    if (codepoint >= 0xd800 && codepoint <= 0xdfff) {
                        out += '?';
                    } else {
                        append_utf8_codepoint(&out, codepoint);
                    }
                    i += 4;
                } else {
                    out += 'u';
                }
            }
            break;
        default:
            out += e;
            break;
        }
    }
    return out;
}

size_t skip_ws(const std::string &s, size_t pos)
{
    while (pos < s.size() && isspace(static_cast<unsigned char>(s[pos]))) {
        ++pos;
    }
    return pos;
}

size_t find_value_start(const std::string &json, const std::string &key)
{
    const std::string needle = "\"" + key + "\"";
    size_t pos = 0;
    while ((pos = json.find(needle, pos)) != std::string::npos) {
        size_t colon = json.find(':', pos + needle.size());
        if (colon == std::string::npos) {
            return std::string::npos;
        }
        return skip_ws(json, colon + 1);
    }
    return std::string::npos;
}

std::string json_string_value(const std::string &json, const std::string &key)
{
    size_t pos = find_value_start(json, key);
    if (pos == std::string::npos || pos >= json.size() || json[pos] != '"') {
        return std::string();
    }
    ++pos;
    std::string raw;
    bool escape = false;
    for (; pos < json.size(); ++pos) {
        const char c = json[pos];
        if (escape) {
            raw += '\\';
            raw += c;
            escape = false;
        } else if (c == '\\') {
            escape = true;
        } else if (c == '"') {
            return json_unescape(raw);
        } else {
            raw += c;
        }
    }
    return std::string();
}

long long json_integer_value(const std::string &json, const std::string &key, bool *ok = 0)
{
    if (ok) {
        *ok = false;
    }
    size_t pos = find_value_start(json, key);
    if (pos == std::string::npos || pos >= json.size()) {
        return 0;
    }
    if (json[pos] == '"') {
        const std::string text = json_string_value(json, key);
        if (text.empty()) {
            return 0;
        }
        char *quoted_end = 0;
        const long long quoted_value = strtoll(text.c_str(), &quoted_end, 10);
        if (quoted_end && quoted_end != text.c_str() && *quoted_end == '\0') {
            if (ok) {
                *ok = true;
            }
            return quoted_value;
        }
        return 0;
    }
    char *end = 0;
    long long value = strtoll(json.c_str() + pos, &end, 10);
    if (end && end != json.c_str() + pos) {
        if (ok) {
            *ok = true;
        }
        return value;
    }
    return 0;
}

bool json_bool_value(const std::string &json, const std::string &key, bool fallback = false)
{
    size_t pos = find_value_start(json, key);
    if (pos == std::string::npos) {
        return fallback;
    }
    if (json.compare(pos, 4, "true") == 0) {
        return true;
    }
    if (json.compare(pos, 5, "false") == 0) {
        return false;
    }
    return fallback;
}

std::string bounded_json_value(const std::string &json, size_t start, char open_ch, char close_ch)
{
    if (start == std::string::npos || start >= json.size() || json[start] != open_ch) {
        return std::string();
    }
    int depth = 0;
    bool in_string = false;
    bool escape = false;
    for (size_t i = start; i < json.size(); ++i) {
        const char c = json[i];
        if (in_string) {
            if (escape) {
                escape = false;
            } else if (c == '\\') {
                escape = true;
            } else if (c == '"') {
                in_string = false;
            }
            continue;
        }
        if (c == '"') {
            in_string = true;
        } else if (c == open_ch) {
            ++depth;
        } else if (c == close_ch) {
            --depth;
            if (depth == 0) {
                return json.substr(start, i - start + 1);
            }
        }
    }
    return std::string();
}

std::string json_object_value(const std::string &json, const std::string &key)
{
    size_t pos = find_value_start(json, key);
    return bounded_json_value(json, pos, '{', '}');
}

std::string json_array_value(const std::string &json, const std::string &key)
{
    size_t pos = find_value_start(json, key);
    return bounded_json_value(json, pos, '[', ']');
}

std::vector<std::string> json_objects_from_array(const std::string &array)
{
    std::vector<std::string> out;
    if (array.empty()) {
        return out;
    }
    bool in_string = false;
    bool escape = false;
    int depth = 0;
    size_t start = std::string::npos;
    for (size_t i = 0; i < array.size(); ++i) {
        const char c = array[i];
        if (in_string) {
            if (escape) {
                escape = false;
            } else if (c == '\\') {
                escape = true;
            } else if (c == '"') {
                in_string = false;
            }
            continue;
        }
        if (c == '"') {
            in_string = true;
        } else if (c == '{') {
            if (depth == 0) {
                start = i;
            }
            ++depth;
        } else if (c == '}') {
            --depth;
            if (depth == 0 && start != std::string::npos) {
                out.push_back(array.substr(start, i - start + 1));
                start = std::string::npos;
            }
        }
    }
    return out;
}

std::vector<long long> json_ints_from_array(const std::string &array)
{
    std::vector<long long> out;
    size_t pos = 0;
    while (pos < array.size()) {
        while (pos < array.size() && !(array[pos] == '-' || isdigit(static_cast<unsigned char>(array[pos])))) {
            ++pos;
        }
        if (pos >= array.size()) {
            break;
        }
        char *end = 0;
        long long value = strtoll(array.c_str() + pos, &end, 10);
        if (end && end != array.c_str() + pos) {
            out.push_back(value);
            pos = static_cast<size_t>(end - array.c_str());
        } else {
            ++pos;
        }
    }
    return out;
}

bool is_integer_text(const std::string &value)
{
    if (value.empty()) {
        return false;
    }
    size_t pos = value[0] == '-' ? 1 : 0;
    if (pos >= value.size()) {
        return false;
    }
    for (; pos < value.size(); ++pos) {
        if (!isdigit(static_cast<unsigned char>(value[pos]))) {
            return false;
        }
    }
    return true;
}

std::string json_i64_array_from_parts(const std::vector<std::string> &parts, size_t start)
{
    std::string out = "[";
    bool first = true;
    for (size_t i = start; i < parts.size(); ++i) {
        if (!is_integer_text(parts[i])) {
            continue;
        }
        if (!first) {
            out += ",";
        }
        first = false;
        out += parts[i];
    }
    out += "]";
    return out;
}

std::string words_after_index(const std::string &line, int words_to_skip)
{
    size_t pos = 0;
    int skipped = 0;
    while (pos < line.size()) {
        pos = skip_ws(line, pos);
        if (pos >= line.size()) {
            break;
        }
        while (pos < line.size() && !isspace(static_cast<unsigned char>(line[pos]))) {
            ++pos;
        }
        ++skipped;
        if (skipped >= words_to_skip) {
            return line.substr(skip_ws(line, pos));
        }
    }
    return std::string();
}

std::string formatted_text_json(const std::string &text)
{
    return "{\"@type\":\"formattedText\",\"text\":\"" + json_escape(text) + "\",\"entities\":[]}";
}

std::string reply_to_json(long long reply_id)
{
    if (reply_id <= 0) {
        return "null";
    }
    return "{\"@type\":\"inputMessageReplyToMessage\",\"message_id\":" + std::to_string(reply_id) + "}";
}

std::string reaction_type_emoji_json(const std::string &emoji)
{
    return "{\"@type\":\"reactionTypeEmoji\",\"emoji\":\"" + json_escape(emoji) + "\"}";
}

std::string input_file_local_json(const std::string &path)
{
    return "{\"@type\":\"inputFileLocal\",\"path\":\"" + json_escape(path) + "\"}";
}

std::string input_photo_local_json(const std::string &path)
{
    return "{\"@type\":\"inputPhoto\",\"photo\":" + input_file_local_json(path)
            + ",\"thumbnail\":null,\"video\":null,\"added_sticker_file_ids\":[],\"width\":0,\"height\":0}";
}

std::string input_document_local_json(const std::string &path)
{
    return "{\"@type\":\"inputDocument\",\"document\":" + input_file_local_json(path)
            + ",\"thumbnail\":null,\"disable_content_type_detection\":false}";
}

std::string input_video_local_json(const std::string &path)
{
    return "{\"@type\":\"inputVideo\",\"video\":" + input_file_local_json(path)
            + ",\"thumbnail\":null,\"cover\":null,\"start_timestamp\":0,\"added_sticker_file_ids\":[]"
            + ",\"duration\":0,\"width\":0,\"height\":0,\"supports_streaming\":true}";
}

std::string input_profile_photo_local_json(const std::string &path)
{
    return "{\"@type\":\"inputChatPhotoStatic\",\"photo\":" + input_file_local_json(path) + "}";
}

std::string forum_topic_json(int forum_topic_id)
{
    return forum_topic_id > 0
            ? "{\"@type\":\"messageTopicForum\",\"forum_topic_id\":" + std::to_string(forum_topic_id) + "}"
            : "null";
}

void parse_optional_reply_arg(const std::vector<std::string> &parts, size_t first_payload_index,
        long long *reply_id, size_t *payload_index)
{
    *reply_id = 0;
    *payload_index = first_payload_index;
    if (parts.size() > first_payload_index + 1 && is_integer_text(parts[first_payload_index])) {
        *reply_id = atoll(parts[first_payload_index].c_str());
        *payload_index = first_payload_index + 1;
    }
}

std::string message_source_chat_history_json()
{
    return "{\"@type\":\"messageSourceChatHistory\"}";
}

std::string type_suffix(const std::string &td_type)
{
    const std::string prefix = "authorizationState";
    if (td_type.compare(0, prefix.size(), prefix) == 0) {
        return td_type.substr(prefix.size());
    }
    return td_type;
}

std::string message_content_type(const std::string &message)
{
    std::string content = json_object_value(message, "content");
    std::string type = json_string_value(content, "@type");
    return type.empty() ? json_string_value(message, "@type") : type;
}

std::string message_text(const std::string &message)
{
    std::string content = json_object_value(message, "content");
    std::string type = json_string_value(content, "@type");
    if (type == "messageText") {
        std::string text_obj = json_object_value(content, "text");
        std::string text = json_string_value(text_obj, "text");
        if (!text.empty()) {
            return text;
        }
    }
    std::string caption_obj = json_object_value(content, "caption");
    std::string caption = json_string_value(caption_obj, "text");
    if (!caption.empty()) {
        return caption;
    }
    if (type == "messagePhoto") {
        return "Photo";
    }
    if (type == "messageDocument") {
        std::string document = json_object_value(content, "document");
        std::string file_name = json_string_value(document, "file_name");
        return file_name.empty() ? "File" : file_name;
    }
    if (type == "messageAnimatedEmoji") {
        std::string animated = json_object_value(content, "animated_emoji");
        std::string emoji = json_string_value(content, "emoji");
        if (emoji.empty()) {
            emoji = json_string_value(animated, "emoji");
        }
        if (emoji.empty()) {
            emoji = json_string_value(json_object_value(animated, "sticker"), "emoji");
        }
        if (emoji.empty()) {
            emoji = json_string_value(json_object_value(content, "sticker"), "emoji");
        }
        if (!emoji.empty()) {
            return emoji;
        }
        return "\xF0\x9F\x98\x80";
    }
    if (type == "messageSticker") {
        // Just the emoji: with a JPEG thumbnail it acts as a small caption,
        // and without one the client renders it extra large as the sticker
        // stand-in (the chat-list preview shows the bare emoji too).
        std::string sticker = json_object_value(content, "sticker");
        std::string emoji = json_string_value(sticker, "emoji");
        return emoji.empty() ? "[\xEC\x8A\xA4\xED\x8B\xB0\xEC\xBB\xA4]" : emoji;
    }
    if (type == "messageVideo") {
        return "[\xEB\x8F\x99\xEC\x98\x81\xEC\x83\x81]";
    }
    if (type == "messageAnimation") {
        return "[GIF]";
    }
    if (type == "messageVoiceNote") {
        return "[\xEC\x9D\x8C\xEC\x84\xB1 \xEB\xA9\x94\xEC\x8B\x9C\xEC\xA7\x80]";
    }
    if (type == "messageVideoNote") {
        return "[\xEC\x98\x81\xEC\x83\x81 \xEB\xA9\x94\xEC\x8B\x9C\xEC\xA7\x80]";
    }
    if (type == "messageAudio") {
        return "[\xEC\x98\xA4\xEB\x94\x94\xEC\x98\xA4]";
    }
    if (type == "messageLocation" || type == "messageVenue") {
        return "[\xEC\x9C\x84\xEC\xB9\x98]";
    }
    if (type == "messageContact") {
        return "[\xEC\x97\xB0\xEB\x9D\xBD\xEC\xB2\x98]";
    }
    if (type == "messagePoll") {
        return "[\xED\x88\xAC\xED\x91\x9C]";
    }
    if (type == "messageCall") {
        return "[\xED\x86\xB5\xED\x99\x94]";
    }
    // Service messages — render as readable Korean lines instead of raw
    // [messageXxx] placeholders.
    if (type == "messageChatAddMembers") {
        const std::vector<long long> ids = json_ints_from_array(json_array_value(content, "member_user_ids"));
        std::string names;
        for (size_t i = 0; i < ids.size(); ++i) {
            std::map<long long, std::string>::const_iterator it = g_user_display_names.find(ids[i]);
            if (it == g_user_display_names.end() || it->second.empty()) {
                continue;
            }
            if (!names.empty()) {
                names += ", ";
            }
            names += it->second;
        }
        // "님이 대화에 참여했습니다"
        return (names.empty() ? std::string("\xEC\x83\x88 \xEB\xA9\xA4\xEB\xB2\x84") : names)
                + "\xEB\x8B\x98\xEC\x9D\xB4 \xEB\x8C\x80\xED\x99\x94\xEC\x97\x90 \xEC\xB0\xB8\xEC\x97\xAC\xED\x96\x88\xEC\x8A\xB5\xEB\x8B\x88\xEB\x8B\xA4";
    }
    if (type == "messageChatDeleteMember") {
        bool ok = false;
        const long long user_id = json_integer_value(content, "user_id", &ok);
        std::string name;
        if (ok) {
            std::map<long long, std::string>::const_iterator it = g_user_display_names.find(user_id);
            if (it != g_user_display_names.end()) {
                name = it->second;
            }
        }
        // "님이 나갔습니다"
        return (name.empty() ? std::string("\xEB\xA9\xA4\xEB\xB2\x84") : name)
                + "\xEB\x8B\x98\xEC\x9D\xB4 \xEB\x82\x98\xEA\xB0\x94\xEC\x8A\xB5\xEB\x8B\x88\xEB\x8B\xA4";
    }
    if (type == "messageChatJoinByLink") {
        return "\xEC\xB4\x88\xEB\x8C\x80 \xEB\xA7\x81\xED\x81\xAC\xEB\xA1\x9C \xEC\xB0\xB8\xEC\x97\xAC\xED\x96\x88\xEC\x8A\xB5\xEB\x8B\x88\xEB\x8B\xA4"; // 초대 링크로 참여했습니다
    }
    if (type == "messageChatChangeTitle") {
        const std::string title = json_string_value(content, "title");
        // 대화방 이름을 "..."(으)로 바꿨습니다
        return "\xEB\x8C\x80\xED\x99\x94\xEB\xB0\xA9 \xEC\x9D\xB4\xEB\xA6\x84\xEC\x9D\x84 \""
                + title + "\"\xEB\xA1\x9C \xEB\xB0\x94\xEA\xBF\xA8\xEC\x8A\xB5\xEB\x8B\x88\xEB\x8B\xA4";
    }
    if (type == "messageChatChangePhoto") {
        return "\xEB\x8C\x80\xED\x99\x94\xEB\xB0\xA9 \xEC\x82\xAC\xEC\xA7\x84\xEC\x9D\x84 \xEB\xB0\x94\xEA\xBF\xA8\xEC\x8A\xB5\xEB\x8B\x88\xEB\x8B\xA4"; // 대화방 사진을 바꿨습니다
    }
    if (type == "messagePinMessage") {
        return "\xEB\xA9\x94\xEC\x8B\x9C\xEC\xA7\x80\xEB\xA5\xBC \xEA\xB3\xA0\xEC\xA0\x95\xED\x96\x88\xEC\x8A\xB5\xEB\x8B\x88\xEB\x8B\xA4"; // 메시지를 고정했습니다
    }
    if (type == "messageBasicGroupChatCreate" || type == "messageSupergroupChatCreate") {
        return "\xEB\x8C\x80\xED\x99\x94\xEB\xB0\xA9\xEC\x9D\xB4 \xEC\x83\x9D\xEC\x84\xB1\xEB\x90\x98\xEC\x97\x88\xEC\x8A\xB5\xEB\x8B\x88\xEB\x8B\xA4"; // 대화방이 생성되었습니다
    }
    if (type == "messageChatUpgradeTo" || type == "messageChatUpgradeFrom") {
        return "\xEA\xB7\xB8\xEB\xA3\xB9\xEC\x9D\xB4 \xEC\x8A\x88\xED\x8D\xBC\xEA\xB7\xB8\xEB\xA3\xB9\xEC\x9C\xBC\xEB\xA1\x9C \xEC\xA0\x84\xED\x99\x98\xEB\x90\x98\xEC\x97\x88\xEC\x8A\xB5\xEB\x8B\x88\xEB\x8B\xA4"; // 그룹이 슈퍼그룹으로 전환되었습니다
    }
    if (type == "messageContactRegistered") {
        return "\xED\x85\x94\xEB\xA0\x88\xEA\xB7\xB8\xEB\x9E\xA8\xEC\x97\x90 \xEA\xB0\x80\xEC\x9E\x85\xED\x96\x88\xEC\x8A\xB5\xEB\x8B\x88\xEB\x8B\xA4"; // 텔레그램에 가입했습니다
    }
    if (type == "messageChatSetMessageAutoDeleteTime") {
        return "\xEC\x9E\x90\xEB\x8F\x99 \xEC\x82\xAD\xEC\xA0\x9C \xEC\x84\xA4\xEC\xA0\x95\xEC\x9D\xB4 \xEB\xB3\x80\xEA\xB2\xBD\xEB\x90\x98\xEC\x97\x88\xEC\x8A\xB5\xEB\x8B\x88\xEB\x8B\xA4"; // 자동 삭제 설정이 변경되었습니다
    }
    if (!type.empty()) {
        return "[" + type + "]";
    }
    return "[message]";
}

long long message_sender_user_id(const std::string &message)
{
    std::string sender = json_object_value(message, "sender_id");
    bool ok = false;
    long long user_id = json_integer_value(sender, "user_id", &ok);
    return ok ? user_id : 0;
}

long long message_sender_chat_id(const std::string &message)
{
    std::string sender = json_object_value(message, "sender_id");
    bool ok = false;
    long long chat_id = json_integer_value(sender, "chat_id", &ok);
    return ok ? chat_id : 0;
}

long long message_reply_to_id(const std::string &message)
{
    std::string reply = json_object_value(message, "reply_to");
    bool ok = false;
    long long message_id = json_integer_value(reply, "message_id", &ok);
    return ok ? message_id : 0;
}

long long message_topic_thread_id(const std::string &message)
{
    std::string topic = json_object_value(message, "topic_id");
    if (json_string_value(topic, "@type") != "messageTopicThread") {
        return 0;
    }
    bool ok = false;
    const long long message_thread_id = json_integer_value(topic, "message_thread_id", &ok);
    return ok ? message_thread_id : 0;
}

int message_forum_topic_id(const std::string &message)
{
    std::string topic = json_object_value(message, "topic_id");
    if (json_string_value(topic, "@type") != "messageTopicForum") {
        return 0;
    }
    bool ok = false;
    const long long forum_topic_id = json_integer_value(topic, "forum_topic_id", &ok);
    return ok && forum_topic_id > 0 && forum_topic_id <= 2147483647LL ? static_cast<int>(forum_topic_id) : 0;
}

long long file_id_from_file_object(const std::string &object)
{
    bool ok = false;
    const long long direct_id = json_integer_value(object, "id", &ok);
    if (ok && direct_id > 0) {
        return direct_id;
    }
    const char *keys[] = { "file", "document", "voice", "video", "animation", "thumbnail" };
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i) {
        std::string file = json_object_value(object, keys[i]);
        const long long nested_id = file.empty() ? 0 : json_integer_value(file, "id", &ok);
        if (ok && nested_id > 0) {
            return nested_id;
        }
    }
    return 0;
}

std::string file_local_path_from_file_object(const std::string &object)
{
    std::string local = json_object_value(object, "local");
    std::string path = json_string_value(local, "path");
    if (!path.empty()) {
        return path;
    }

    const char *keys[] = { "file", "document", "voice", "video", "animation", "thumbnail" };
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i) {
        std::string file = json_object_value(object, keys[i]);
        if (file.empty()) {
            continue;
        }
        path = file_local_path_from_file_object(file);
        if (!path.empty()) {
            return path;
        }
    }
    return std::string();
}

long long file_size_from_file_object(const std::string &object)
{
    bool ok = false;
    const long long direct_size = json_integer_value(object, "expected_size", &ok);
    if (ok && direct_size > 0) {
        return direct_size;
    }
    const long long size = json_integer_value(object, "size", &ok);
    if (ok && size > 0) {
        return size;
    }

    const char *keys[] = { "file", "document", "photo", "thumbnail" };
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i) {
        std::string file = json_object_value(object, keys[i]);
        const long long nested_size = file.empty() ? 0 : file_size_from_file_object(file);
        if (nested_size > 0) {
            return nested_size;
        }
    }
    return 0;
}

std::string best_photo_local_path(const std::string &photo)
{
    std::string best_path;
    int best_area = -1;
    std::vector<std::string> sizes = json_objects_from_array(json_array_value(photo, "sizes"));
    for (size_t i = 0; i < sizes.size(); ++i) {
        bool ok_w = false;
        bool ok_h = false;
        const int width = static_cast<int>(json_integer_value(sizes[i], "width", &ok_w));
        const int height = static_cast<int>(json_integer_value(sizes[i], "height", &ok_h));
        const int area = ok_w && ok_h ? width * height : 0;
        std::string file = json_object_value(sizes[i], "photo");
        const std::string path = file.empty() ? std::string() : file_local_path_from_file_object(file);
        if (!path.empty() && area >= best_area) {
            best_area = area;
            best_path = path;
        }
    }
    return best_path;
}

long long best_photo_file_id(const std::string &photo)
{
    long long best_id = 0;
    int best_area = -1;
    std::vector<std::string> sizes = json_objects_from_array(json_array_value(photo, "sizes"));
    for (size_t i = 0; i < sizes.size(); ++i) {
        bool ok_w = false;
        bool ok_h = false;
        const int width = static_cast<int>(json_integer_value(sizes[i], "width", &ok_w));
        const int height = static_cast<int>(json_integer_value(sizes[i], "height", &ok_h));
        const int area = ok_w && ok_h ? width * height : 0;
        std::string file = json_object_value(sizes[i], "photo");
        const long long id = file_id_from_file_object(file);
        if (id > 0 && area >= best_area) {
            best_area = area;
            best_id = id;
        }
    }
    return best_id;
}

std::string message_link_preview_object(const std::string &content)
{
    std::string preview = json_object_value(content, "link_preview");
    if (preview.empty()) {
        preview = json_object_value(content, "web_page");
    }
    return preview;
}

long long preview_photo_file_id(const std::string &preview)
{
    return preview.empty() ? 0 : best_photo_file_id(json_object_value(preview, "photo"));
}

long long preview_document_file_id(const std::string &preview)
{
    return preview.empty() ? 0 : file_id_from_file_object(json_object_value(preview, "document"));
}

std::string preview_document_file_name(const std::string &preview)
{
    if (preview.empty()) {
        return std::string();
    }
    const std::string document = json_object_value(preview, "document");
    std::string file_name = json_string_value(document, "file_name");
    if (file_name.empty()) {
        file_name = json_string_value(preview, "title");
    }
    return file_name;
}

long long preview_document_file_size(const std::string &preview)
{
    return preview.empty() ? 0 : file_size_from_file_object(json_object_value(preview, "document"));
}

std::string preview_photo_local_path(const std::string &preview)
{
    return preview.empty() ? std::string() : best_photo_local_path(json_object_value(preview, "photo"));
}

std::string preview_document_local_path(const std::string &preview)
{
    return preview.empty() ? std::string() : file_local_path_from_file_object(json_object_value(preview, "document"));
}

// Stickers are webp/tgs, which BB10 cannot decode; only a JPEG thumbnail
// (when TDLib provides one) is renderable. Returns that thumbnail object
// or empty.
std::string sticker_jpeg_thumbnail(const std::string &content)
{
    const std::string sticker = json_object_value(content, "sticker");
    const std::string thumb = json_object_value(sticker, "thumbnail");
    if (thumb.empty()
            || json_string_value(json_object_value(thumb, "format"), "@type") != "thumbnailFormatJpeg") {
        return std::string();
    }
    return thumb;
}

long long message_file_id(const std::string &message)
{
    std::string content = json_object_value(message, "content");
    const std::string type = json_string_value(content, "@type");
    if (type == "messagePhoto") {
        return best_photo_file_id(json_object_value(content, "photo"));
    }
    if (type == "messageSticker") {
        const std::string thumb = sticker_jpeg_thumbnail(content);
        return thumb.empty() ? 0 : file_id_from_file_object(thumb);
    }
    if (type == "messageDocument") {
        return file_id_from_file_object(json_object_value(content, "document"));
    }
    if (type == "messageVoiceNote") {
        return file_id_from_file_object(json_object_value(content, "voice_note"));
    }
    if (type == "messageVideoNote") {
        return file_id_from_file_object(json_object_value(content, "video_note"));
    }
    if (type == "messageVideo") {
        return file_id_from_file_object(json_object_value(content, "video"));
    }
    if (type == "messageAnimation") {
        return file_id_from_file_object(json_object_value(content, "animation"));
    }
    if (type == "messageText") {
        const std::string preview = message_link_preview_object(content);
        const long long photo_id = preview_photo_file_id(preview);
        if (photo_id > 0) {
            return photo_id;
        }
        const long long document_id = preview_document_file_id(preview);
        if (document_id > 0) {
            return document_id;
        }
    }
    return 0;
}

std::string message_file_name(const std::string &message)
{
    std::string content = json_object_value(message, "content");
    const std::string type = json_string_value(content, "@type");
    if (type == "messageDocument") {
        std::string document = json_object_value(content, "document");
        return json_string_value(document, "file_name");
    }
    if (type == "messageVideo") {
        std::string video = json_object_value(content, "video");
        return json_string_value(video, "file_name");
    }
    if (type == "messageText") {
        return preview_document_file_name(message_link_preview_object(content));
    }
    return std::string();
}

long long message_file_size(const std::string &message)
{
    std::string content = json_object_value(message, "content");
    const std::string type = json_string_value(content, "@type");
    if (type == "messageDocument") {
        std::string document = json_object_value(content, "document");
        return file_size_from_file_object(document);
    }
    if (type == "messageVideo") {
        std::string video = json_object_value(content, "video");
        return file_size_from_file_object(video);
    }
    if (type == "messageText") {
        return preview_document_file_size(message_link_preview_object(content));
    }
    return 0;
}

std::string message_media_local_path(const std::string &message)
{
    std::string content = json_object_value(message, "content");
    const std::string type = json_string_value(content, "@type");
    if (type == "messagePhoto") {
        return best_photo_local_path(json_object_value(content, "photo"));
    }
    if (type == "messageSticker") {
        const std::string thumb = sticker_jpeg_thumbnail(content);
        return thumb.empty() ? std::string() : file_local_path_from_file_object(thumb);
    }
    if (type == "messageDocument") {
        return file_local_path_from_file_object(json_object_value(content, "document"));
    }
    if (type == "messageVoiceNote") {
        return file_local_path_from_file_object(json_object_value(content, "voice_note"));
    }
    if (type == "messageVideoNote") {
        return file_local_path_from_file_object(json_object_value(content, "video_note"));
    }
    if (type == "messageVideo") {
        return file_local_path_from_file_object(json_object_value(content, "video"));
    }
    if (type == "messageAnimation") {
        return file_local_path_from_file_object(json_object_value(content, "animation"));
    }
    if (type == "messageText") {
        const std::string preview = message_link_preview_object(content);
        std::string path = preview_photo_local_path(preview);
        if (!path.empty()) {
            return path;
        }
        return preview_document_local_path(preview);
    }
    return std::string();
}

std::string local_media_source_for_path(const std::string &path)
{
    return path.empty() ? std::string() : "file://" + path;
}

std::string message_media_type(const std::string &message, const std::string &content_type)
{
    if (content_type == "messagePhoto") {
        return "photo";
    }
    if (content_type == "messageSticker") {
        // Tagged only when there is a renderable JPEG thumbnail; otherwise the
        // client falls back to the emoji text.
        const std::string content = json_object_value(message, "content");
        return sticker_jpeg_thumbnail(content).empty() ? std::string() : "sticker";
    }
    if (content_type == "messageDocument") {
        return "document";
    }
    if (content_type == "messageVoiceNote") {
        return "voice";
    }
    if (content_type == "messageVideoNote") {
        return "video_note";
    }
    if (content_type == "messageVideo") {
        return "video";
    }
    if (content_type == "messageAnimation") {
        return "animation";
    }
    if (content_type == "messageText") {
        std::string content = json_object_value(message, "content");
        const std::string preview = message_link_preview_object(content);
        if (preview_photo_file_id(preview) > 0) {
            return "photo";
        }
        if (preview_document_file_id(preview) > 0) {
            return "document";
        }
    }
    return std::string();
}

std::string cached_sender_name(long long sender_user_id, long long sender_chat_id)
{
    if (sender_user_id != 0) {
        std::map<long long, std::string>::const_iterator it = g_user_display_names.find(sender_user_id);
        if (it != g_user_display_names.end() && !it->second.empty()) {
            return it->second;
        }
        return "user " + std::to_string(sender_user_id);
    }
    if (sender_chat_id != 0) {
        std::map<long long, std::string>::const_iterator it = g_chat_display_names.find(sender_chat_id);
        if (it != g_chat_display_names.end() && !it->second.empty()) {
            return it->second;
        }
        return "chat " + std::to_string(sender_chat_id);
    }
    return "Telegram";
}

std::string reactions_summary_from_info(const std::string &info)
{
    std::string out;
    const std::vector<std::string> reaction_objects = json_objects_from_array(json_array_value(info, "reactions"));
    for (size_t i = 0; i < reaction_objects.size(); ++i) {
        std::string emoji = json_string_value(reaction_objects[i], "emoji");
        if (emoji.empty()) {
            emoji = json_string_value(json_object_value(reaction_objects[i], "type"), "emoji");
        }
        if (emoji.empty()) {
            emoji = json_string_value(json_object_value(reaction_objects[i], "reaction_type"), "emoji");
        }
        bool ok = false;
        long long count = json_integer_value(reaction_objects[i], "total_count", &ok);
        if (!ok || count <= 0) {
            count = json_integer_value(reaction_objects[i], "count", &ok);
        }
        if (emoji.empty()) {
            continue;
        }
        if (!out.empty()) {
            out += "  ";
        }
        out += emoji;
        if (count > 1) {
            out += " " + std::to_string(count);
        }
    }
    if (!out.empty()) {
        return out;
    }

    size_t pos = 0;
    std::set<std::string> seen;
    while (true) {
        const size_t key = info.find("\"emoji\":\"", pos);
        if (key == std::string::npos) {
            break;
        }
        size_t e = key + 9;
        size_t end = e;
        while (end < info.size() && info[end] != '"') {
            if (info[end] == '\\') {
                ++end;
            }
            ++end;
        }
        const std::string emoji = json_unescape(info.substr(e, end - e));
        pos = end + 1;
        if (emoji.empty() || seen.count(emoji) > 0) {
            continue;
        }
        seen.insert(emoji);
        long long count = 0;
        const size_t t = info.find("\"total_count\":", end);
        const size_t c = info.find("\"count\":", end);
        if (t != std::string::npos && (c == std::string::npos || t < c)) {
            count = atoll(info.c_str() + t + 14);
        } else if (c != std::string::npos) {
            count = atoll(info.c_str() + c + 8);
        }
        if (!out.empty()) {
            out += "  ";
        }
        out += emoji;
        if (count > 1) {
            out += " " + std::to_string(count);
        }
    }
    return out;
}

std::string serialize_inline_keyboard(const std::string &message);

std::string make_message_event(const std::string &message, const char *event_type)
{
    bool ok = false;
    const long long id = json_integer_value(message, "id", &ok);
    const long long chat_id = json_integer_value(message, "chat_id", &ok);
    const long long date = json_integer_value(message, "date", &ok);
    const bool outgoing = json_bool_value(message, "is_outgoing", json_bool_value(message, "outgoing", false));
    const long long sender_user_id = message_sender_user_id(message);
    const long long sender_chat_id = message_sender_chat_id(message);
    const long long reply_to_id = message_reply_to_id(message);
    const std::string content_type = message_content_type(message);
    const std::string text = message_text(message);
    const long long file_id = message_file_id(message);
    const std::string file_name = message_file_name(message);
    const long long file_size = message_file_size(message);
    const std::string media_type = message_media_type(message, content_type);
    const std::string media_local_path = message_media_local_path(message);
    const long long thread_message_id = message_topic_thread_id(message);
    const int forum_topic_id = message_forum_topic_id(message);
    bool album_ok = false;
    const long long media_album_id = json_integer_value(message, "media_album_id", &album_ok);

    std::string out = "{\"type\":\"";
    out += event_type;
    out += "\",\"chat_id\":";
    out += std::to_string(chat_id);
    out += ",\"id\":";
    out += std::to_string(id);
    out += ",\"date\":";
    out += std::to_string(date);
    out += ",\"outgoing\":";
    out += outgoing ? "true" : "false";
    out += ",\"sender_user_id\":";
    out += std::to_string(sender_user_id);
    if (sender_chat_id != 0) {
        out += ",\"sender_chat_id\":";
        out += std::to_string(sender_chat_id);
    }
    out += ",\"sender_name\":\"";
    out += json_escape(cached_sender_name(sender_user_id, sender_chat_id));
    out += "\"";
    const std::string reactions = reactions_summary_from_info(json_object_value(message, "interaction_info"));
    if (!reactions.empty()) {
        out += ",\"reactions\":\"" + json_escape(reactions) + "\"";
    }
    if (sender_user_id != 0) {
        std::map<long long, long long>::const_iterator photo = g_user_photo_small_ids.find(sender_user_id);
        if (photo != g_user_photo_small_ids.end() && photo->second > 0) {
            out += ",\"sender_photo_small_id\":";
            out += std::to_string(photo->second);
        }
    } else if (sender_chat_id != 0) {
        std::map<long long, long long>::const_iterator photo = g_chat_photo_small_ids.find(sender_chat_id);
        if (photo != g_chat_photo_small_ids.end() && photo->second > 0) {
            out += ",\"sender_photo_small_id\":";
            out += std::to_string(photo->second);
        }
    }
    out += ",\"content_type\":\"";
    out += json_escape(content_type);
    out += "\",\"text\":\"";
    out += json_escape(text);
    out += "\"";
    if (reply_to_id != 0) {
        out += ",\"reply_to_message_id\":";
        out += std::to_string(reply_to_id);
    }
    if (thread_message_id != 0) {
        out += ",\"thread_message_id\":";
        out += std::to_string(thread_message_id);
    }
    if (forum_topic_id > 0) {
        out += ",\"forum_topic_id\":";
        out += std::to_string(forum_topic_id);
    }
    if (file_id > 0) {
        out += ",\"file_id\":";
        out += std::to_string(file_id);
    }
    if (!file_name.empty()) {
        out += ",\"file_name\":\"";
        out += json_escape(file_name);
        out += "\"";
    }
    if (file_size > 0) {
        out += ",\"file_size\":";
        out += std::to_string(file_size);
    }
    if (!media_type.empty()) {
        out += ",\"media_type\":\"";
        out += media_type;
        out += "\"";
    }
    if (!media_local_path.empty()) {
        out += ",\"media_source\":\"";
        out += json_escape(local_media_source_for_path(media_local_path));
        out += "\",\"media_local_path\":\"";
        out += json_escape(media_local_path);
        out += "\"";
    }
    if (album_ok && media_album_id != 0) {
        out += ",\"media_album_id\":";
        out += std::to_string(media_album_id);
    }
    const std::string inline_kb = serialize_inline_keyboard(message);
    if (!inline_kb.empty()) {
        out += ",\"inline_kb\":\"";
        out += json_escape(inline_kb);
        out += "\"";
    }
    out += "}";
    return out;
}

std::string last_message_text(const std::string &chat)
{
    std::string last = json_object_value(chat, "last_message");
    if (last.empty()) {
        return "No recent messages";
    }
    return message_text(last);
}

long long private_chat_peer_id(const std::string &chat)
{
    std::string type_obj = json_object_value(chat, "type");
    const std::string chat_type = json_string_value(type_obj, "@type");
    if (chat_type != "chatTypePrivate" && chat_type != "chatTypeSecret") {
        return 0;
    }
    bool ok = false;
    const long long user_id = json_integer_value(type_obj, "user_id", &ok);
    return ok ? user_id : 0;
}

bool chat_in_main_list(const std::string &chat)
{
    const std::vector<std::string> positions = json_objects_from_array(json_array_value(chat, "positions"));
    for (size_t i = 0; i < positions.size(); ++i) {
        const std::string list_type = json_string_value(json_object_value(positions[i], "list"), "@type");
        if (list_type != "chatListMain") {
            continue;
        }
        // TDLib emits int64 order either as a JSON string or a number.
        const std::string order_text = json_string_value(positions[i], "order");
        bool ok = false;
        const long long order_int = json_integer_value(positions[i], "order", &ok);
        if ((!order_text.empty() && order_text != "0") || (ok && order_int != 0)) {
            return true;
        }
    }
    return false;
}

bool chat_pinned_in_main_list(const std::string &chat)
{
    const std::vector<std::string> positions = json_objects_from_array(json_array_value(chat, "positions"));
    for (size_t i = 0; i < positions.size(); ++i) {
        const std::string list_type = json_string_value(json_object_value(positions[i], "list"), "@type");
        if (list_type == "chatListMain") {
            return json_bool_value(positions[i], "is_pinned", false);
        }
    }
    return false;
}

// Text of chat.draft_message (new-style draftMessageContentText), or empty.
std::string chat_draft_text(const std::string &chat)
{
    const std::string draft = json_object_value(chat, "draft_message");
    if (draft.empty()) {
        return std::string();
    }
    const std::string content = json_object_value(draft, "content");
    return json_string_value(json_object_value(content, "text"), "text");
}

std::string chat_event(const std::string &chat)
{
    bool ok = false;
    const long long id = json_integer_value(chat, "id", &ok);
    const std::string title = json_string_value(chat, "title");
    const long long unread = json_integer_value(chat, "unread_count", &ok);
    std::string type_obj = json_object_value(chat, "type");
    const std::string chat_type = json_string_value(type_obj, "@type");
    const bool is_private = chat_type == "chatTypePrivate" || chat_type == "chatTypeSecret";
    const long long peer_user_id = is_private ? json_integer_value(type_obj, "user_id", &ok) : 0;
    if (chat_type == "chatTypeSecret") {
        bool scOk = false;
        const long long secret_chat_id = json_integer_value(type_obj, "secret_chat_id", &scOk);
        if (scOk && secret_chat_id != 0 && id != 0) {
            g_secret_chat_ids[secret_chat_id] = id;
            g_chat_secret_ids[id] = secret_chat_id;
        }
    }
    // A private chat whose user has deleted their account comes back with an
    // empty title from TDLib; surface it as "탈퇴한 회원" with an X avatar
    // rather than the misleading "Telegram" fallback.
    std::string resolved_title = title;
    bool deleted_account = false;
    // The chat with yourself is Telegram's "Saved Messages"; show it as such.
    if (is_private && peer_user_id != 0 && peer_user_id == g_self_user_id) {
        resolved_title = "\xEC\xA0\x80\xEC\x9E\xA5\xED\x95\x9C \xEB\xA9\x94\xEC\x8B\x9C\xEC\xA7\x80";
    }
    // A known-deleted peer overrides even a stale non-empty title from TDLib.
    if (peer_user_id != 0 && g_deleted_user_ids.count(peer_user_id)) {
        resolved_title = "\xED\x83\x88\xED\x87\xB4\xED\x95\x9C \xED\x9A\x8C\xEC\x9B\x90";
        deleted_account = true;
    }
    if (resolved_title.empty() && peer_user_id != 0) {
        std::map<long long, std::string>::const_iterator nameIt = g_user_display_names.find(peer_user_id);
        if (nameIt != g_user_display_names.end() && !nameIt->second.empty()) {
            resolved_title = nameIt->second;
        }
        const std::string deleted_label = "\xED\x83\x88\xED\x87\xB4\xED\x95\x9C \xED\x9A\x8C\xEC\x9B\x90";
        if (resolved_title.empty() || resolved_title == deleted_label) {
            resolved_title = deleted_label;
            deleted_account = true;
        }
    }
    std::string last = json_object_value(chat, "last_message");
    const long long last_date = last.empty() ? 0 : json_integer_value(last, "date", &ok);
    const bool last_outgoing = last.empty() ? false : json_bool_value(last, "is_outgoing", false);
    // chat.is_forum no longer exists in this TDLib — resolve through the
    // supergroup registry populated by updateSupergroup.
    bool is_forum = json_bool_value(chat, "is_forum", false);
    if (!is_forum && chat_type == "chatTypeSupergroup") {
        bool sgOk = false;
        const long long supergroup_id = json_integer_value(type_obj, "supergroup_id", &sgOk);
        is_forum = sgOk && supergroup_id != 0 && g_forum_supergroup_ids.count(supergroup_id) > 0;
    }
    std::string photo = json_object_value(chat, "photo");
    std::string small = json_object_value(photo, "small");
    const long long photo_small_id = small.empty() ? 0 : json_integer_value(small, "id", &ok);
    std::string notification = json_object_value(chat, "notification_settings");
    const long long mute_for = notification.empty() ? 0 : json_integer_value(notification, "mute_for", &ok);

    std::string out = "{\"type\":\"chat\",\"id\":";
    out += std::to_string(id);
    out += ",\"title\":\"";
    out += json_escape(resolved_title.empty() ? "Telegram" : resolved_title);
    out += "\",\"deleted_account\":";
    out += deleted_account ? "true" : "false";
    out += ",\"last_text\":\"";
    out += json_escape(last_message_text(chat));
    out += "\",\"last_date\":";
    out += std::to_string(last_date);
    out += ",\"unread_count\":";
    out += std::to_string(unread);
    out += ",\"chat_type\":\"";
    out += json_escape(chat_type);
    // Read watermark for our own messages, so the client can show ✓✓ on
    // history that was already read before this session.
    out += "\",\"last_read_outbox_message_id\":";
    out += std::to_string(json_integer_value(chat, "last_read_outbox_message_id"));
    out += ",\"muted\":";
    out += mute_for > 0 ? "true" : "false";
    out += ",\"last_outgoing\":";
    out += last_outgoing ? "true" : "false";
    out += ",\"is_forum\":";
    out += is_forum ? "true" : "false";
    out += ",\"pinned\":";
    out += chat_pinned_in_main_list(chat) ? "true" : "false";
    const std::string draft = chat_draft_text(chat);
    if (!draft.empty()) {
        out += ",\"draft\":\"";
        out += json_escape(draft);
        out += "\"";
    }
    if (photo_small_id > 0) {
        out += ",\"photo_small_id\":";
        out += std::to_string(photo_small_id);
    }
    out += "}";
    return out;
}

// A chat row without a last message carries last_date 0 and sorts to the
// bottom of the client's list, where it looks missing — secret chats stay
// message-less until accepted. Stamp such rows with "now".
void stamp_missing_last_date(std::string *event_line)
{
    if (!event_line) {
        return;
    }
    const std::string zero_date = "\"last_date\":0,";
    const size_t date_pos = event_line->find(zero_date);
    if (date_pos != std::string::npos) {
        *event_line = event_line->substr(0, date_pos)
                + "\"last_date\":" + std::to_string(static_cast<long long>(time(0))) + ","
                + event_line->substr(date_pos + zero_date.size());
    }
}

std::string forum_topic_event(long long chat_id, const std::string &topic)
{
    std::string info = json_object_value(topic, "info");
    bool ok = false;
    const long long info_chat_id = json_integer_value(info, "chat_id", &ok);
    if (ok && info_chat_id != 0) {
        chat_id = info_chat_id;
    }
    const long long forum_topic_id = json_integer_value(info, "forum_topic_id", &ok);
    const std::string name = json_string_value(info, "name");
    const bool is_general = json_bool_value(info, "is_general", false);
    const bool is_closed = json_bool_value(info, "is_closed", false);
    const bool is_hidden = json_bool_value(info, "is_hidden", false);
    const long long unread = json_integer_value(topic, "unread_count", &ok);
    const bool pinned = json_bool_value(topic, "is_pinned", false);
    const std::string last = json_object_value(topic, "last_message");
    const long long last_date = last.empty() ? 0 : json_integer_value(last, "date", &ok);
    const std::string last_text = last.empty() ? "" : message_text(last);

    std::string out = "{\"type\":\"forum_topic\",\"chat_id\":";
    out += std::to_string(chat_id);
    out += ",\"forum_topic_id\":";
    out += std::to_string(forum_topic_id);
    out += ",\"title\":\"";
    out += json_escape(name.empty() ? (is_general ? "General" : "Topic") : name);
    out += "\",\"last_text\":\"";
    out += json_escape(last_text);
    out += "\",\"last_date\":";
    out += std::to_string(last_date);
    out += ",\"unread_count\":";
    out += std::to_string(unread);
    out += ",\"is_general\":";
    out += is_general ? "true" : "false";
    out += ",\"is_closed\":";
    out += is_closed ? "true" : "false";
    out += ",\"is_hidden\":";
    out += is_hidden ? "true" : "false";
    out += ",\"is_pinned\":";
    out += pinned ? "true" : "false";
    out += "}";
    return out;
}

long long chat_mute_for(const std::string &chat)
{
    bool ok = false;
    std::string notification = json_object_value(chat, "notification_settings");
    return notification.empty() ? 0 : json_integer_value(notification, "mute_for", &ok);
}

std::string make_chat_notification_settings(long long mute_for)
{
    std::string json = "{\"@type\":\"chatNotificationSettings\"";
    json += ",\"use_default_mute_for\":false";
    json += ",\"mute_for\":" + std::to_string(mute_for);
    json += ",\"use_default_sound\":true";
    json += ",\"sound_id\":0";
    json += ",\"use_default_show_preview\":true";
    json += ",\"show_preview\":true";
    json += ",\"use_default_disable_pinned_message_notifications\":true";
    json += ",\"disable_pinned_message_notifications\":false";
    json += ",\"use_default_disable_mention_notifications\":true";
    json += ",\"disable_mention_notifications\":false";
    json += "}";
    return json;
}

void write_stdout_line(const std::string &line)
{
    std::string with_newline = line + "\n";
    write(STDOUT_FILENO, with_newline.c_str(), with_newline.size());
}

void emit_event(const std::string &line)
{
    std::string with_newline = line + "\n";
    if (g_events_path && g_events_path[0]) {
        append_to_path(g_events_path, with_newline.c_str(), static_cast<int>(with_newline.size()));
    }
    const std::string mirror_stdout = env_value("BACKEND_EVENTS_STDOUT", "0");
    if ((!g_events_path || !g_events_path[0])
            || mirror_stdout == "1" || mirror_stdout == "true" || mirror_stdout == "yes") {
        write(STDOUT_FILENO, with_newline.c_str(), with_newline.size());
        return;
    }
    // Nudge the app over stdout so its readyRead slot polls the events file
    // immediately instead of waiting for the next timer tick (idle polling
    // is 1.5s foreground / 5s background). Rate-limited to 200ms — the write
    // is 4 bytes, and the old 1s limit made the second event of a burst wait
    // up to a full idle poll interval before appearing on screen.
    static long long last_nudge_ms = 0;
    struct timespec nudge_now;
    clock_gettime(CLOCK_MONOTONIC, &nudge_now);
    const long long now_ms = static_cast<long long>(nudge_now.tv_sec) * 1000
            + nudge_now.tv_nsec / 1000000;
    if (now_ms - last_nudge_ms >= 200 || last_nudge_ms == 0) {
        last_nudge_ms = now_ms;
        write(STDOUT_FILENO, "EVT\n", 4);
    }
}

std::vector<std::string> split_words(const std::string &line)
{
    std::vector<std::string> out;
    size_t pos = 0;
    while (pos < line.size()) {
        while (pos < line.size() && isspace(static_cast<unsigned char>(line[pos]))) {
            ++pos;
        }
        if (pos >= line.size()) {
            break;
        }
        size_t start = pos;
        while (pos < line.size() && !isspace(static_cast<unsigned char>(line[pos]))) {
            ++pos;
        }
        out.push_back(line.substr(start, pos - start));
    }
    return out;
}

std::vector<std::string> split_char(const std::string &text, char separator)
{
    std::vector<std::string> out;
    size_t start = 0;
    while (start <= text.size()) {
        const size_t pos = text.find(separator, start);
        const size_t end = pos == std::string::npos ? text.size() : pos;
        out.push_back(text.substr(start, end - start));
        if (pos == std::string::npos) {
            break;
        }
        start = pos + 1;
    }
    return out;
}

std::string lower_ascii(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
    return s;
}

bool base64_decode(const std::string &input, std::string *output)
{
    static const signed char table[256] = {
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,62,-1,-1,-1,63,
        52,53,54,55,56,57,58,59,60,61,-1,-1,-1,-2,-1,-1,
        -1,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,
        15,16,17,18,19,20,21,22,23,24,25,-1,-1,-1,-1,-1,
        -1,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,
        41,42,43,44,45,46,47,48,49,50,51,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1
    };

    output->clear();
    int val = 0;
    int valb = -8;
    for (size_t i = 0; i < input.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(input[i]);
        if (isspace(c)) {
            continue;
        }
        if (table[c] == -2) {
            break;
        }
        if (table[c] < 0) {
            return false;
        }
        val = (val << 6) + table[c];
        valb += 6;
        if (valb >= 0) {
            output->push_back(static_cast<char>((val >> valb) & 0xff));
            valb -= 8;
        }
    }
    return true;
}

std::string base64_encode(const std::string &input)
{
    static const char table[] =
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    int val = 0;
    int valb = -6;
    for (size_t i = 0; i < input.size(); ++i) {
        val = (val << 8) + static_cast<unsigned char>(input[i]);
        valb += 8;
        while (valb >= 0) {
            out.push_back(table[(val >> valb) & 0x3f]);
            valb -= 6;
        }
    }
    if (valb > -6) {
        out.push_back(table[((val << 8) >> (valb + 8)) & 0x3f]);
    }
    while (out.size() % 4) {
        out.push_back('=');
    }
    return out;
}

// Extract each top-level [...] element from an array of arrays (keyboard rows).
std::vector<std::string> json_arrays_from_array(const std::string &array)
{
    std::vector<std::string> out;
    bool in_string = false;
    bool escape = false;
    int depth = 0;
    size_t start = std::string::npos;
    for (size_t i = 0; i < array.size(); ++i) {
        const char c = array[i];
        if (in_string) {
            if (escape) {
                escape = false;
            } else if (c == '\\') {
                escape = true;
            } else if (c == '"') {
                in_string = false;
            }
            continue;
        }
        if (c == '"') {
            in_string = true;
        } else if (c == '[') {
            if (depth == 0) {
                start = i;
            }
            ++depth;
        } else if (c == ']') {
            --depth;
            if (depth == 0 && start != std::string::npos) {
                out.push_back(array.substr(start, i - start + 1));
                start = std::string::npos;
            }
        }
    }
    return out;
}

// Serialise an inline keyboard into a flat, JSON-escape-safe string the app
// can split without a full JSON parser:
//   rows separated by ';', buttons by ',', fields by ':'  ->  "k:textB64:token"
// k = c(callback) / u(url) / s(switch-inline) / o(other, inert). textB64 and
// (for url/switch) the token are base64; for callback the token is TDLib's
// already-base64 payload bytes, sent straight back to getCallbackQueryAnswer.
std::string serialize_inline_keyboard(const std::string &message)
{
    const std::string markup = json_object_value(message, "reply_markup");
    if (markup.empty()
            || json_string_value(markup, "@type") != "replyMarkupInlineKeyboard") {
        return std::string();
    }
    const std::vector<std::string> rows = json_arrays_from_array(json_array_value(markup, "rows"));
    std::string out;
    for (size_t r = 0; r < rows.size(); ++r) {
        const std::vector<std::string> buttons = json_objects_from_array(rows[r]);
        if (buttons.empty()) {
            continue;
        }
        if (!out.empty()) {
            out += ";";
        }
        for (size_t b = 0; b < buttons.size(); ++b) {
            const std::string text = json_string_value(buttons[b], "text");
            const std::string type = json_object_value(buttons[b], "type");
            const std::string ttype = json_string_value(type, "@type");
            char kind = 'o';
            std::string token;
            if (ttype == "inlineKeyboardButtonTypeCallback"
                    || ttype == "inlineKeyboardButtonTypeCallbackWithPassword") {
                kind = 'c';
                token = json_string_value(type, "data");  // already base64 bytes
            } else if (ttype == "inlineKeyboardButtonTypeUrl"
                    || ttype == "inlineKeyboardButtonTypeLoginUrl") {
                kind = 'u';
                token = base64_encode(json_string_value(type, "url"));
            } else if (ttype == "inlineKeyboardButtonTypeSwitchInline") {
                kind = 's';
                token = base64_encode(json_string_value(type, "query"));
            }
            if (b > 0) {
                out += ",";
            }
            out += kind;
            out += ":";
            out += base64_encode(text);
            out += ":";
            out += token;
        }
    }
    return out;
}

bool td_trace_enabled()
{
    static int cached = -1;
    if (cached < 0) {
        const std::string v = env_value("TDLIB_WRAPPER_TRACE", "1");
        cached = (v == "1" || v == "true" || v == "yes") ? 1 : 0;
    }
    return cached == 1;
}

void td_send_json(TdApi *api, void *client, const std::string &json)
{
    if (td_trace_enabled()) {
        log_line("TD_SEND %s", json.c_str());
    }
    api->send(client, json.c_str());
}

std::string join_display_name(const std::string &first_name, const std::string &last_name, const std::string &fallback)
{
    std::string name = first_name;
    if (!last_name.empty()) {
        if (!name.empty()) {
            name += " ";
        }
        name += last_name;
    }
    if (!name.empty()) {
        return name;
    }
    return fallback;
}

long long small_photo_id_from_profile_photo(const std::string &object)
{
    bool ok = false;
    std::string profile = json_object_value(object, "profile_photo");
    if (profile.empty()) {
        profile = json_object_value(object, "photo");
    }
    std::string small = json_object_value(profile, "small");
    const long long id = small.empty() ? 0 : json_integer_value(small, "id", &ok);
    return ok && id > 0 ? id : 0;
}

void remember_user_object(const std::string &user)
{
    bool ok = false;
    const long long id = json_integer_value(user, "id", &ok);
    if (!ok || id == 0) {
        return;
    }
    const std::string user_type = json_string_value(json_object_value(user, "type"), "@type");
    if (user_type == "userTypeDeleted" || user_type == "userTypeUnknown") {
        g_user_display_names[id] = "\xED\x83\x88\xED\x87\xB4\xED\x95\x9C \xED\x9A\x8C\xEC\x9B\x90";
        g_deleted_user_ids.insert(id);
        g_pending_user_requests.erase(id);
        return;
    }
    g_deleted_user_ids.erase(id);
    const std::string username = json_string_value(user, "username");
    const std::string fallback = username.empty() ? ("user " + std::to_string(id)) : username;
    const std::string name = join_display_name(json_string_value(user, "first_name"),
            json_string_value(user, "last_name"), fallback);
    g_user_display_names[id] = name;
    const long long photo_id = small_photo_id_from_profile_photo(user);
    if (photo_id > 0) {
        g_user_photo_small_ids[id] = photo_id;
    }
    g_pending_user_requests.erase(id);
}

std::string user_status_name(const std::string &status)
{
    const std::string t = json_string_value(status, "@type");
    if (t == "userStatusOnline") {
        return "online";
    }
    if (t == "userStatusOffline") {
        return "offline";
    }
    if (t == "userStatusRecently") {
        return "recently";
    }
    if (t == "userStatusLastWeek") {
        return "last_week";
    }
    if (t == "userStatusLastMonth") {
        return "last_month";
    }
    return "";
}

void emit_user_object_event(const std::string &user)
{
    bool ok = false;
    const long long id = json_integer_value(user, "id", &ok);
    if (!ok || id == 0) {
        return;
    }
    remember_user_object(user);
    const long long photo_id = g_user_photo_small_ids[id];
    const bool is_bot = json_string_value(json_object_value(user, "type"), "@type") == "userTypeBot";
    const std::string status = user_status_name(json_object_value(user, "status"));
    emit_event("{\"type\":\"user\",\"id\":" + std::to_string(id)
            + ",\"name\":\"" + json_escape(g_user_display_names[id]) + "\""
            + (photo_id > 0 ? ",\"photo_small_id\":" + std::to_string(photo_id) : "")
            + std::string(",\"is_bot\":") + (is_bot ? "true" : "false")
            + (status.empty() ? "" : ",\"status\":\"" + status + "\"")
            + "}");
}

void remember_sender_chat_object(const std::string &chat)
{
    bool ok = false;
    const long long id = json_integer_value(chat, "id", &ok);
    if (!ok || id == 0) {
        return;
    }
    const std::string title = json_string_value(chat, "title");
    g_chat_display_names[id] = title.empty() ? ("chat " + std::to_string(id)) : title;
    const long long photo_id = small_photo_id_from_profile_photo(chat);
    if (photo_id > 0) {
        g_chat_photo_small_ids[id] = photo_id;
    }
    g_pending_chat_requests.erase(id);
}

void emit_sender_chat_event(const std::string &chat)
{
    bool ok = false;
    const long long id = json_integer_value(chat, "id", &ok);
    if (!ok || id == 0) {
        return;
    }
    remember_sender_chat_object(chat);
    const long long photo_id = g_chat_photo_small_ids[id];
    emit_event("{\"type\":\"sender_chat\",\"id\":" + std::to_string(id)
            + ",\"name\":\"" + json_escape(g_chat_display_names[id]) + "\""
            + (photo_id > 0 ? ",\"photo_small_id\":" + std::to_string(photo_id) : "")
            + "}");
}

void request_sender_details_for_message(TdApi *api, void *client, const std::string &message)
{
    if (!api || !client || message.empty()) {
        return;
    }
    const long long user_id = message_sender_user_id(message);
    if (user_id != 0
            && g_user_display_names.find(user_id) == g_user_display_names.end()
            && g_pending_user_requests.find(user_id) == g_pending_user_requests.end()) {
        g_pending_user_requests.insert(user_id);
        td_send_json(api, client, "{\"@type\":\"getUser\",\"user_id\":" + std::to_string(user_id)
                + ",\"@extra\":\"user:" + std::to_string(user_id) + "\"}");
    }

    const long long chat_id = message_sender_chat_id(message);
    if (chat_id != 0
            && g_chat_display_names.find(chat_id) == g_chat_display_names.end()
            && g_pending_chat_requests.find(chat_id) == g_pending_chat_requests.end()) {
        g_pending_chat_requests.insert(chat_id);
        td_send_json(api, client, "{\"@type\":\"getChat\",\"chat_id\":" + std::to_string(chat_id)
                + ",\"@extra\":\"senderchat:" + std::to_string(chat_id) + "\"}");
    }
}

void request_reply_preview_for_message(TdApi *api, void *client, const std::string &message)
{
    if (!api || !client || message.empty()) {
        return;
    }

    bool ok = false;
    const long long chat_id = json_integer_value(message, "chat_id", &ok);
    if (!ok || chat_id == 0) {
        return;
    }
    const long long message_id = json_integer_value(message, "id", &ok);
    if (!ok || message_id == 0) {
        return;
    }
    const long long reply_to_id = message_reply_to_id(message);
    if (reply_to_id == 0) {
        return;
    }

    const std::string key = std::to_string(chat_id) + ":" + std::to_string(message_id) + ":" + std::to_string(reply_to_id);
    if (g_pending_reply_requests.find(key) != g_pending_reply_requests.end()) {
        return;
    }
    g_pending_reply_requests.insert(key);
    td_send_json(api, client, "{\"@type\":\"getMessage\",\"chat_id\":" + std::to_string(chat_id)
            + ",\"message_id\":" + std::to_string(reply_to_id)
            + ",\"@extra\":\"reply:" + key + "\"}");
}

void emit_reply_preview_event(const std::string &extra, const std::string &message)
{
    const std::string rest = extra.substr(6);
    g_pending_reply_requests.erase(rest);

    const size_t first = rest.find(':');
    const size_t second = first == std::string::npos ? std::string::npos : rest.find(':', first + 1);
    if (first == std::string::npos || second == std::string::npos || message.empty()) {
        return;
    }

    const std::string chat_id = rest.substr(0, first);
    const std::string original_message_id = rest.substr(first + 1, second - first - 1);
    const long long reply_sender_user_id = message_sender_user_id(message);
    const long long reply_sender_chat_id = message_sender_chat_id(message);
    const std::string reply_sender = cached_sender_name(reply_sender_user_id, reply_sender_chat_id);
    const std::string reply_text = message_text(message);

    emit_event("{\"type\":\"reply_preview\",\"chat_id\":" + chat_id
            + ",\"message_id\":" + original_message_id
            + ",\"reply_sender\":\"" + json_escape(reply_sender) + "\""
            + ",\"reply_text\":\"" + json_escape(reply_text) + "\""
            + ",\"reply_sender_user_id\":" + std::to_string(reply_sender_user_id)
            + (reply_sender_chat_id != 0 ? ",\"reply_sender_chat_id\":" + std::to_string(reply_sender_chat_id) : "")
            + "}");
}

const char *td_execute_json(TdApi *api, void *client, const std::string &json)
{
    log_line("TD_EXEC %s", json.c_str());
    const char *result = api && api->execute ? api->execute(client, json.c_str()) : 0;
    log_line("TD_EXEC_RESULT %s", result ? result : "(null)");
    return result;
}

void configure_tdlib_internal_logging(TdApi *api, void *client)
{
    const std::string path = env_value("TDLIB_INTERNAL_LOG_FILE", kDefaultTdlibInternalLogPath);
    const int verbosity = atoi(env_value("TDLIB_INTERNAL_LOG_VERBOSITY", "4").c_str());
    if (path.empty()) {
        log_line("tdlib internal log: disabled");
        return;
    }

    std::string request = "{\"@type\":\"setLogStream\",\"log_stream\":{\"@type\":\"logStreamFile\",\"path\":\""
            + json_escape(path)
            + "\",\"max_file_size\":8388608,\"redirect_stderr\":false}}";
    td_execute_json(api, client, request);
    td_execute_json(api, client, "{\"@type\":\"setLogVerbosityLevel\",\"new_verbosity_level\":"
            + std::to_string(verbosity) + "}");
    log_line("tdlib internal log: %s verbosity=%d", path.c_str(), verbosity);
}

std::string bool_json_env(const char *name, bool fallback)
{
    std::string value = lower_ascii(env_value(name, fallback ? "1" : "0"));
    return (value == "1" || value == "true" || value == "yes") ? "true" : "false";
}

std::string make_tdlib_parameters()
{
    std::string api_id = env_value("TG_API_ID", "");
    std::string api_hash = env_value("TG_API_HASH", "");
    if (api_id.empty() || api_hash.empty()) {
        return std::string();
    }

    std::string json = "{\"@type\":\"setTdlibParameters\"";
    json += ",\"use_test_dc\":false";
    json += ",\"database_directory\":\"" + json_escape(env_value("TDLIB_DB_DIR", "tdlib-db")) + "\"";
    json += ",\"files_directory\":\"" + json_escape(env_value("TDLIB_FILES_DIR", "tdlib-files")) + "\"";
    json += ",\"database_encryption_key\":\"\"";
    json += ",\"use_file_database\":" + bool_json_env("TD_USE_FILE_DATABASE", true);
    json += ",\"use_chat_info_database\":" + bool_json_env("TD_USE_CHAT_INFO_DATABASE", true);
    json += ",\"use_message_database\":" + bool_json_env("TD_USE_MESSAGE_DATABASE", true);
    json += ",\"use_secret_chats\":" + bool_json_env("TD_USE_SECRET_CHATS", false);
    json += ",\"api_id\":" + api_id;
    json += ",\"api_hash\":\"" + json_escape(api_hash) + "\"";
    json += ",\"system_language_code\":\"" + json_escape(env_value("TD_SYSTEM_LANGUAGE_CODE", "en")) + "\"";
    json += ",\"device_model\":\"" + json_escape(env_value("TD_DEVICE_MODEL", "BlackBerry 10")) + "\"";
    json += ",\"system_version\":\"" + json_escape(env_value("TD_SYSTEM_VERSION", "10.3")) + "\"";
    json += ",\"application_version\":\"" + json_escape(env_value("TD_APPLICATION_VERSION", "TGXBB10 tdlib_wrapper")) + "\"";
    json += ",\"@extra\":\"params\"}";
    return json;
}

std::string code_delivery_name(const std::string &code_type_json)
{
    const std::string t = json_string_value(code_type_json, "@type");
    if (t == "authenticationCodeTypeTelegramMessage") {
        return "telegram_message";
    }
    if (t == "authenticationCodeTypeSms") {
        return "sms";
    }
    if (t == "authenticationCodeTypeCall") {
        return "call";
    }
    if (t == "authenticationCodeTypeFlashCall") {
        return "flash_call";
    }
    if (t == "authenticationCodeTypeMissedCall") {
        return "missed_call";
    }
    if (t == "authenticationCodeTypeFragment") {
        return "fragment";
    }
    if (t.empty()) {
        return "";
    }
    return "other";
}

void emit_auth_state(const std::string &state_type, const std::string &state_json)
{
    const std::string state = type_suffix(state_type);
    emit_event("{\"type\":\"auth_state\",\"state\":\"" + json_escape(state) + "\",\"raw_state\":\"" + json_escape(state_type) + "\"}");
    write_stdout_line(state_type);

    if (state == "WaitTdlibParameters") {
        emit_event("{\"type\":\"need\",\"what\":\"tdlib_parameters\"}");
    } else if (state == "WaitCode") {
        const std::string code_info = json_object_value(state_json, "code_info");
        std::string delivery = code_delivery_name(json_object_value(code_info, "type"));
        std::string next_delivery = code_delivery_name(json_object_value(code_info, "next_type"));
        long long timeout = json_integer_value(code_info, "timeout");
        if (delivery.empty()) {
            delivery = "unknown";
        }
        if (next_delivery.empty()) {
            next_delivery = "none";
        }
        if (timeout < 0) {
            timeout = 0;
        }
        emit_event("{\"type\":\"need\",\"what\":\"code\",\"delivery\":\"" + delivery
                + "\",\"next_delivery\":\"" + next_delivery
                + "\",\"timeout\":" + std::to_string(timeout) + "}");
        write_stdout_line("CODE_INFO type=" + delivery + " next=" + next_delivery
                + " timeout=" + std::to_string(timeout));
    } else if (state == "WaitPhoneNumber") {
        emit_event("{\"type\":\"need\",\"what\":\"phone\"}");
    } else if (state == "WaitPassword") {
        emit_event("{\"type\":\"need\",\"what\":\"password\"}");
    }
}

void emit_file_event(const std::string &file)
{
    bool ok = false;
    const long long id = json_integer_value(file, "id", &ok);
    std::string local = json_object_value(file, "local");
    std::string path = json_string_value(local, "path");
    const bool complete = json_bool_value(local, "is_downloading_completed", false);
    const bool active = json_bool_value(local, "is_downloading_active", false);
    const long long downloaded = json_integer_value(local, "downloaded_size", &ok);
    const long long total = json_integer_value(file, "expected_size", &ok);
    if (id > 0) {
        emit_event("{\"type\":\"file_progress\",\"id\":" + std::to_string(id)
                + ",\"downloaded\":" + std::to_string(downloaded)
                + ",\"total\":" + std::to_string(total)
                + ",\"active\":" + (active ? "true" : "false") + "}");
    }
    if (id > 0 && complete && !path.empty()) {
        emit_event("{\"type\":\"file\",\"id\":" + std::to_string(id) + ",\"path\":\"" + json_escape(path) + "\"}");
    }
}

struct WrapperState {
    int pending_chats;
    int wait_tdlib_parameters_after_params;
    int params_lock_retries;
    bool params_sent;
    bool params_requested;
    bool params_ok;
    bool params_stuck_emitted;
    bool wait_tdlib_parameters_seen;
    bool auth_ready_hint_emitted;
    std::string auth_state_name;
    std::map<std::string, long long> history_chat_by_extra;
    std::map<long long, int> history_limit_by_chat_id;
    std::map<long long, long long> chat_last_message_ids;
    std::map<long long, long long> chat_last_thread_message_ids;
    std::map<long long, int> chat_last_forum_topic_ids;

    WrapperState()
        : pending_chats(0),
          wait_tdlib_parameters_after_params(0),
          params_lock_retries(0),
          params_sent(false),
          params_requested(false),
          params_ok(false),
          params_stuck_emitted(false),
          wait_tdlib_parameters_seen(false),
          auth_ready_hint_emitted(false),
          auth_state_name()
    {
    }
};

int remembered_history_limit(const WrapperState *state, long long chat_id)
{
    if (!state) {
        return 50;
    }
    std::map<long long, int>::const_iterator it = state->history_limit_by_chat_id.find(chat_id);
    if (it == state->history_limit_by_chat_id.end() || it->second <= 0) {
        return 50;
    }
    return it->second;
}

void request_history_search_fallback(TdApi *api, void *client, long long chat_id, int limit)
{
    if (!api || !client || chat_id == 0) {
        return;
    }
    if (limit <= 0) {
        limit = 50;
    }
    const std::string request = "{\"@type\":\"searchChatMessages\",\"chat_id\":" + std::to_string(chat_id)
            + ",\"query\":\"\",\"sender_id\":null,\"from_message_id\":0"
            + ",\"offset\":0,\"limit\":" + std::to_string(limit)
            + ",\"filter\":null,\"@extra\":\"historysearch:" + std::to_string(chat_id) + "\"}";
    td_send_json(api, client, request);
}

void remember_chat_last_topic(WrapperState *state, long long chat_id, long long message_id, const std::string &message)
{
    if (!state || chat_id == 0 || message_id <= 0) {
        return;
    }
    std::map<long long, long long>::const_iterator current = state->chat_last_message_ids.find(chat_id);
    if (current != state->chat_last_message_ids.end() && message_id < current->second) {
        return;
    }

    const long long thread_id = message_topic_thread_id(message);
    const int forum_topic_id = message_forum_topic_id(message);
    if (thread_id > 0) {
        state->chat_last_thread_message_ids[chat_id] = thread_id;
        state->chat_last_forum_topic_ids.erase(chat_id);
    } else if (forum_topic_id > 0) {
        state->chat_last_forum_topic_ids[chat_id] = forum_topic_id;
        state->chat_last_thread_message_ids.erase(chat_id);
    } else {
        state->chat_last_thread_message_ids.erase(chat_id);
        state->chat_last_forum_topic_ids.erase(chat_id);
    }
}

void remember_chat_last_message_id(WrapperState *state, long long chat_id, long long message_id)
{
    if (!state || chat_id == 0 || message_id <= 0) {
        return;
    }
    long long &stored = state->chat_last_message_ids[chat_id];
    if (message_id > stored) {
        stored = message_id;
    }
}

void remember_chat_last_from_chat(WrapperState *state, const std::string &chat)
{
    remember_sender_chat_object(chat);
    bool ok = false;
    const long long chat_id = json_integer_value(chat, "id", &ok);
    std::string last = json_object_value(chat, "last_message");
    const long long message_id = last.empty() ? 0 : json_integer_value(last, "id", &ok);
    remember_chat_last_topic(state, chat_id, message_id, last);
    remember_chat_last_message_id(state, chat_id, message_id);
}

void remember_chat_last_from_message(WrapperState *state, const std::string &message)
{
    bool ok = false;
    const long long chat_id = json_integer_value(message, "chat_id", &ok);
    const long long message_id = json_integer_value(message, "id", &ok);
    remember_chat_last_topic(state, chat_id, message_id, message);
    remember_chat_last_message_id(state, chat_id, message_id);
}

bool send_tdlib_parameters(TdApi *api, void *client, WrapperState *state)
{
    if (state && state->params_sent) {
        return true;
    }
    std::string params = make_tdlib_parameters();
    if (params.empty()) {
        write_stdout_line("ERR missing_api_env");
        emit_event("{\"type\":\"td_error\",\"extra\":\"params\",\"message\":\"missing_api_env\"}");
        return false;
    }
    td_send_json(api, client, params);
    if (state) {
        state->params_sent = true;
    }
    write_stdout_line("OK params");
    return true;
}

void handle_auth_state(TdApi *api, void *client, WrapperState *state, const std::string &state_type,
        const std::string &state_json)
{
    emit_auth_state(state_type, state_json);
    const std::string state_name = type_suffix(state_type);
    if (state) {
        state->auth_state_name = state_name;
    }
    const std::string auto_params = lower_ascii(env_value("TD_AUTO_SET_PARAMS", "1"));
    const bool should_auto_params = auto_params == "1" || auto_params == "true" || auto_params == "yes";
    if (state_name == "WaitTdlibParameters" && state) {
        state->wait_tdlib_parameters_seen = true;
        if ((should_auto_params || state->params_requested) && !state->params_sent) {
            send_tdlib_parameters(api, client, state);
        } else if (state->params_sent && !state->params_ok) {
            ++state->wait_tdlib_parameters_after_params;
            const int emit_after = atoi(env_value("TDLIB_PARAMS_STUCK_EVENT_AFTER", "40").c_str());
            if (!state->params_stuck_emitted && state->wait_tdlib_parameters_after_params >= emit_after) {
                const std::string tdlib_log = env_value("TDLIB_INTERNAL_LOG_FILE", kDefaultTdlibInternalLogPath);
                log_line("TD_DIAGNOSTIC params_stuck count=%d log=%s",
                        state->wait_tdlib_parameters_after_params, tdlib_log.c_str());
                emit_event("{\"type\":\"td_diagnostic\",\"stage\":\"params_stuck\",\"message\":\"TDLib still waits for parameters after setTdlibParameters\",\"tdlib_log\":\""
                        + json_escape(tdlib_log) + "\"}");
                write_stdout_line("WARN params_stuck");
                state->params_stuck_emitted = true;
            }
        }
    } else if (state && state_name != "WaitTdlibParameters") {
        state->wait_tdlib_parameters_after_params = 0;
    }
}

std::string connection_state_name(const std::string &state)
{
    const std::string type = json_string_value(state, "@type");
    if (type == "connectionStateReady") {
        return "ready";
    }
    if (type == "connectionStateWaitingForNetwork") {
        return "waiting_for_network";
    }
    if (type == "connectionStateConnecting") {
        return "connecting";
    }
    if (type == "connectionStateConnectingToProxy") {
        return "connecting_to_proxy";
    }
    if (type == "connectionStateUpdating") {
        return "updating";
    }
    return type.empty() ? "unknown" : type;
}

void emit_message_content_update(const std::string &json)
{
    bool ok = false;
    const long long chat_id = json_integer_value(json, "chat_id", &ok);
    const long long message_id = json_integer_value(json, "message_id", &ok);
    const std::string content = json_object_value(json, "new_content");
    const std::string content_type = json_string_value(content, "@type");
    const std::string fake_message = "{\"content\":" + content + "}";
    emit_event("{\"type\":\"message_update\",\"chat_id\":" + std::to_string(chat_id)
            + ",\"id\":" + std::to_string(message_id)
            + ",\"content_type\":\"" + json_escape(content_type)
            + "\",\"text\":\"" + json_escape(message_text(fake_message)) + "\"}");
}

void emit_message_reactions_update(const std::string &json)
{
    bool ok = false;
    const long long chat_id = json_integer_value(json, "chat_id", &ok);
    const long long message_id = json_integer_value(json, "message_id", &ok);
    const std::string info = json_object_value(json, "interaction_info");
    emit_event("{\"type\":\"message_reactions\",\"chat_id\":" + std::to_string(chat_id)
            + ",\"id\":" + std::to_string(message_id)
            + ",\"reactions\":\"" + json_escape(reactions_summary_from_info(info)) + "\"}");
}

void emit_messages_deleted_update(const std::string &json)
{
    bool ok = false;
    const long long chat_id = json_integer_value(json, "chat_id", &ok);
    const std::string ids = json_array_value(json, "message_ids");
    emit_event("{\"type\":\"messages_deleted\",\"chat_id\":" + std::to_string(chat_id)
            + ",\"message_ids\":" + (ids.empty() ? "[]" : ids) + "}");
}

void emit_chat_notify_update(const std::string &json)
{
    bool ok = false;
    const long long chat_id = json_integer_value(json, "chat_id", &ok);
    const std::string settings = json_object_value(json, "notification_settings");
    const long long mute_for = settings.empty() ? 0 : json_integer_value(settings, "mute_for", &ok);
    const bool use_default = settings.empty() ? true : json_bool_value(settings, "use_default_mute_for", true);
    emit_event("{\"type\":\"chat_notify\",\"chat_id\":" + std::to_string(chat_id)
            + ",\"mute_for\":" + std::to_string(mute_for)
            + ",\"muted\":" + (mute_for > 0 ? "true" : "false")
            + ",\"use_default_mute_for\":" + (use_default ? "true" : "false") + "}");
}

void emit_scope_update(const std::string &json)
{
    std::string scope = json_object_value(json, "scope");
    std::string scope_type = json_string_value(scope, "@type");
    if (scope_type == "notificationSettingsScopePrivateChats") {
        scope_type = "private";
    } else if (scope_type == "notificationSettingsScopeGroupChats") {
        scope_type = "group";
    } else if (scope_type == "notificationSettingsScopeChannelChats") {
        scope_type = "channel";
    }
    emit_event("{\"type\":\"scope_update\",\"scope\":\"" + json_escape(scope_type) + "\"}");
}

void emit_pinned_message(long long chat_id, const std::string &message)
{
    if (message.empty()) {
        emit_event("{\"type\":\"pinned_none\",\"chat_id\":" + std::to_string(chat_id) + "}");
        return;
    }
    emit_event("{\"type\":\"pinned_message\",\"chat_id\":" + std::to_string(chat_id)
            + ",\"message\":" + make_message_event(message, "message") + "}");
}

void process_td_json(TdApi *api, void *client, WrapperState *state, const std::string &json)
{
    if (json.empty()) {
        return;
    }
    if (td_trace_enabled()) {
        log_line("TD_RECV %s", json.c_str());
    }

    const std::string type = json_string_value(json, "@type");
    const std::string extra = json_string_value(json, "@extra");

    if (type == "error") {
        const long long code = json_integer_value(json, "code");
        const std::string message = json_string_value(json, "message");
        if (extra == "params" && message.find("Can't lock file") != std::string::npos) {
            const int max_retries = atoi(env_value("TDLIB_PARAMS_LOCK_RETRIES", "12").c_str());
            const int attempt = state ? ++state->params_lock_retries : max_retries + 1;
            if (attempt <= max_retries) {
                log_line("TD_PARAMS_LOCK retry %d/%d", attempt, max_retries);
                emit_event("{\"type\":\"td_diagnostic\",\"stage\":\"params_lock_retry\",\"attempt\":"
                        + std::to_string(attempt) + ",\"max\":" + std::to_string(max_retries) + "}");
                sleep(1);
                if (state) {
                    state->params_sent = false;
                }
                send_tdlib_parameters(api, client, state);
                return;
            }
            log_line("TD_PARAMS_LOCK giving up after %d attempts", max_retries);
            write_stdout_line("FATAL tdlib db locked");
            emit_event("{\"type\":\"td_error\",\"extra\":\"params\",\"code\":" + std::to_string(code)
                    + ",\"message\":\"" + json_escape(message) + "\"}");
            return;
        }
        write_stdout_line("TD_ERROR " + json);
        if (extra.compare(0, 14, "historysearch:") == 0) {
            const long long chat_id = atoll(extra.c_str() + 14);
            emit_event("{\"type\":\"history_end\",\"chat_id\":" + std::to_string(chat_id)
                    + ",\"source\":\"search\",\"count\":0,\"error\":\"" + json_escape(message) + "\"}");
        } else if (extra.compare(0, 8, "history:") == 0 || extra.compare(0, 13, "historylocal:") == 0) {
            const bool local = extra.compare(0, 13, "historylocal:") == 0;
            const long long chat_id = local
                    ? atoll(extra.c_str() + 13)
                    : atoll(extra.c_str() + 8);
            emit_event(std::string("{\"type\":\"") + (local ? "history_local_end" : "history_end")
                    + "\",\"chat_id\":" + std::to_string(chat_id)
                    + ",\"error\":\"" + json_escape(message) + "\"}");
        } else if (extra.compare(0, 6, "reply:") == 0) {
            g_pending_reply_requests.erase(extra.substr(6));
        } else if (extra.compare(0, 5, "user:") == 0 || extra.compare(0, 13, "contact_user:") == 0
                || extra.compare(0, 9, "chatuser:") == 0) {
            std::string id_text;
            if (extra.compare(0, 5, "user:") == 0) {
                id_text = extra.substr(5);
            } else if (extra.compare(0, 13, "contact_user:") == 0) {
                id_text = extra.substr(13);
            } else {
                id_text = extra.substr(9);
            }
            const long long user_id = atoll(id_text.c_str());
            if (user_id != 0) {
                g_user_display_names[user_id] = "\xED\x83\x88\xED\x87\xB4\xED\x95\x9C \xED\x9A\x8C\xEC\x9B\x90";
                g_deleted_user_ids.insert(user_id);
                g_pending_user_requests.erase(user_id);
                emit_event("{\"type\":\"user\",\"id\":" + std::to_string(user_id)
                        + ",\"name\":\"" + json_escape(g_user_display_names[user_id])
                        + "\",\"is_bot\":false}");
                if (extra.compare(0, 9, "chatuser:") == 0) {
                    td_send_json(api, client, "{\"@type\":\"getChat\",\"chat_id\":" + std::to_string(user_id)
                            + ",\"@extra\":\"chatrefresh:" + std::to_string(user_id) + "\"}");
                }
            }
        } else if (extra == "chats") {
            emit_event("{\"type\":\"chats_end\"}");
        } else if (extra.compare(0, 7, "topics:") == 0) {
            emit_event("{\"type\":\"forum_topics_end\",\"chat_id\":" + extra.substr(7)
                    + ",\"count\":0,\"error\":\"" + json_escape(message) + "\"}");
        } else if (extra.compare(0, 7, "pinned:") == 0) {
            emit_event("{\"type\":\"pinned_none\",\"chat_id\":" + extra.substr(7) + "}");
        } else if (extra.compare(0, 12, "pinned_list:") == 0) {
            emit_event("{\"type\":\"pinned_list_end\",\"chat_id\":" + extra.substr(12)
                    + ",\"count\":0,\"error\":\"" + json_escape(message) + "\"}");
        } else if (extra.compare(0, 8, "resolve:") == 0) {
            emit_event("{\"type\":\"tg_resolve_error\",\"username\":\"" + json_escape(extra.substr(8))
                    + "\",\"code\":" + std::to_string(code)
                    + ",\"message\":\"" + json_escape(message) + "\"}");
        } else if (extra.compare(0, 7, "search:") == 0) {
            emit_event("{\"type\":\"search_end\",\"req\":\"" + json_escape(extra.substr(7))
                    + "\",\"count\":0,\"error\":\"" + json_escape(message) + "\"}");
        } else if (extra.compare(0, 12, "create_chat:") == 0) {
            emit_event("{\"type\":\"chat_create_error\",\"message\":\"" + json_escape(message) + "\"}");
        } else if (extra.compare(0, 12, "delete_chat:") == 0) {
            log_line("delete_chat error id=%s msg=%s", extra.substr(12).c_str(), message.c_str());
            emit_event("{\"type\":\"chat_delete_error\",\"chat_id\":" + extra.substr(12)
                    + ",\"message\":\"" + json_escape(message) + "\"}");
        } else if (extra.compare(0, 4, "cbq:") == 0) {
            std::string rest = extra.substr(4);
            size_t colon = rest.find(':');
            emit_event("{\"type\":\"callback_answer\",\"chat_id\":"
                    + (colon == std::string::npos ? rest : rest.substr(0, colon))
                    + ",\"message_id\":" + (colon == std::string::npos ? "0" : rest.substr(colon + 1))
                    + ",\"text\":\"" + json_escape(message) + "\",\"show_alert\":false,\"url\":\"\"}");
        } else if (extra.compare(0, 5, "send:") == 0) {
            // Direct sendMessage rejections (e.g. a secret chat still waiting
            // for the peer to accept) never produce updateMessageSendFailed.
            emit_event("{\"type\":\"message_send_failed\",\"chat_id\":" + extra.substr(5)
                    + ",\"id\":0,\"error\":\"" + json_escape(message) + "\"}");
        } else if (extra.compare(0, 7, "delete:") == 0) {
            emit_event("{\"type\":\"delete_error\",\"chat_id\":0,\"message\":\"" + json_escape(message) + "\"}");
        } else if (extra.compare(0, 6, "react:") == 0) {
            emit_event("{\"type\":\"reaction_error\",\"chat_id\":0,\"message\":\"" + json_escape(message) + "\"}");
        } else if (extra.compare(0, 5, "edit:") == 0) {
            emit_event("{\"type\":\"edit_error\",\"chat_id\":0,\"message\":\"" + json_escape(message) + "\"}");
        } else if (!extra.empty()) {
            emit_event("{\"type\":\"td_error\",\"extra\":\"" + json_escape(extra)
                    + "\",\"code\":" + std::to_string(code)
                    + ",\"message\":\"" + json_escape(message) + "\"}");
        }
        return;
    }

    if (type == "ok" && extra == "params") {
        if (state) {
            state->params_ok = true;
        }
        emit_event("{\"type\":\"td_params_ok\"}");
        write_stdout_line("OK params_result");
        return;
    }

    if (type == "updateOption" && state && state->params_sent && !state->auth_ready_hint_emitted) {
        const std::string name = json_string_value(json, "name");
        const std::string value = json_object_value(json, "value");
        bool ok = false;
        const long long int_value = json_integer_value(value, "value", &ok);
        if (ok && int_value > 0 && (name == "my_id" || name == "authorization_date")) {
            state->auth_ready_hint_emitted = true;
            state->params_ok = true;
            state->auth_state_name = "Ready";
            log_line("TD_AUTH_READY_HINT option=%s value=%lld", name.c_str(), int_value);
            emit_event("{\"type\":\"auth_state\",\"state\":\"Ready\",\"raw_state\":\"authorizationStateReadyInferred\"}");
            write_stdout_line("authorizationStateReadyInferred");
        }
    }

    if (type == "updateAuthorizationState") {
        std::string auth = json_object_value(json, "authorization_state");
        handle_auth_state(api, client, state, json_string_value(auth, "@type"), auth);
        return;
    }

    if (type == "authorizationStateReady" || type.compare(0, 18, "authorizationState") == 0) {
        handle_auth_state(api, client, state, type, json);
        return;
    }

    if (type == "updateNewMessage") {
        std::string message = json_object_value(json, "message");
        if (!message.empty()) {
            remember_chat_last_from_message(state, message);
            request_sender_details_for_message(api, client, message);
            request_reply_preview_for_message(api, client, message);
            emit_event(make_message_event(message, "message_new"));
        }
        return;
    }

    if (type == "updateUser") {
        std::string user = json_object_value(json, "user");
        emit_user_object_event(user);
        return;
    }

    if (type == "updateUserStatus") {
        bool ok = false;
        const long long user_id = json_integer_value(json, "user_id", &ok);
        const std::string status = user_status_name(json_object_value(json, "status"));
        if (ok && user_id != 0 && !status.empty()) {
            emit_event("{\"type\":\"user_status\",\"id\":" + std::to_string(user_id)
                    + ",\"status\":\"" + status + "\"}");
        }
        return;
    }

    if (type == "updateChatAction") {
        bool ok = false;
        const long long chat_id = json_integer_value(json, "chat_id", &ok);
        const std::string action = json_string_value(json_object_value(json, "action"), "@type");
        std::string label;
        if (action == "chatActionTyping") {
            label = "typing";
        } else if (action == "chatActionRecordingVoiceNote" || action == "chatActionRecordingVideoNote") {
            label = "recording";
        } else if (action == "chatActionUploadingPhoto" || action == "chatActionUploadingDocument"
                || action == "chatActionUploadingVideo" || action == "chatActionUploadingVoiceNote"
                || action == "chatActionUploadingVideoNote") {
            label = "sending";
        } else if (action == "chatActionChoosingSticker") {
            label = "choosing";
        } else if (action == "chatActionCancel") {
            label = "cancel";
        }
        if (ok && chat_id != 0 && !label.empty()) {
            emit_event("{\"type\":\"chat_action\",\"chat_id\":" + std::to_string(chat_id)
                    + ",\"action\":\"" + label + "\"}");
        }
        return;
    }

    if (type == "updateFile") {
        std::string file = json_object_value(json, "file");
        emit_file_event(file);
        return;
    }

    if (type == "updateMessageContent") {
        emit_message_content_update(json);
        return;
    }

    if (type == "updateMessageEdited") {
        // A bot editing its message (e.g. BotFather navigation) changes the
        // inline keyboard; push the new one so the buttons update in place.
        const long long mchat = json_integer_value(json, "chat_id");
        const long long mid = json_integer_value(json, "message_id");
        const std::string markup = json_object_value(json, "reply_markup");
        std::string enc;
        if (!markup.empty()) {
            // reuse serialize_inline_keyboard by wrapping the markup as a
            // pseudo-message with a reply_markup field
            enc = serialize_inline_keyboard("{\"reply_markup\":" + markup + "}");
        }
        emit_event("{\"type\":\"message_markup\",\"chat_id\":" + std::to_string(mchat)
                + ",\"id\":" + std::to_string(mid)
                + ",\"inline_kb\":\"" + json_escape(enc) + "\"}");
        return;
    }

    if (type == "updateMessageInteractionInfo") {
        emit_message_reactions_update(json);
        return;
    }

    if (type == "updateMessageSendAcknowledged") {
        emit_event("{\"type\":\"message_send_acked\",\"chat_id\":"
                + std::to_string(json_integer_value(json, "chat_id"))
                + ",\"id\":" + std::to_string(json_integer_value(json, "message_id")) + "}");
        return;
    }

    if (type == "updateMessageSendSucceeded") {
        std::string message = json_object_value(json, "message");
        remember_chat_last_from_message(state, message);
        emit_event("{\"type\":\"message_send_succeeded\",\"chat_id\":"
                + std::to_string(json_integer_value(message, "chat_id"))
                + ",\"old_id\":" + std::to_string(json_integer_value(json, "old_message_id"))
                + ",\"new_id\":" + std::to_string(json_integer_value(message, "id")) + "}");
        if (!message.empty()) {
            request_sender_details_for_message(api, client, message);
            request_reply_preview_for_message(api, client, message);
            emit_event(make_message_event(message, "message_new"));
        }
        return;
    }

    if (type == "updateNewChat") {
        // Normal chats surface through their messages; an incoming secret
        // chat has none until accepted, so forward its chat object directly
        // or the receiving side never sees the request at all.
        const std::string chat = json_object_value(json, "chat");
        const std::string new_chat_type = json_string_value(json_object_value(chat, "type"), "@type");
        const long long new_chat_id = json_integer_value(chat, "id");
        if (g_deleted_chat_ids.count(new_chat_id)) {
            return;  // user deleted it — don't resurrect
        }
        if (new_chat_type == "chatTypeSecret") {
            remember_chat_last_from_chat(state, chat);
            std::string row_event = chat_event(chat);
            stamp_missing_last_date(&row_event);
            emit_event(row_event);
        }
        return;
    }

    if (type == "updateSecretChat") {
        const std::string secret_chat = json_object_value(json, "secret_chat");
        bool scOk = false;
        const long long secret_chat_id = json_integer_value(secret_chat, "id", &scOk);
        const std::string state_type =
                json_string_value(json_object_value(secret_chat, "state"), "@type");
        if (scOk && secret_chat_id != 0 && !state_type.empty()) {
            long long chat_id = 0;
            std::map<long long, long long>::const_iterator it = g_secret_chat_ids.find(secret_chat_id);
            if (it != g_secret_chat_ids.end()) {
                chat_id = it->second;
            }
            emit_event("{\"type\":\"secret_chat_state\",\"secret_chat_id\":" + std::to_string(secret_chat_id)
                    + ",\"chat_id\":" + std::to_string(chat_id)
                    + ",\"state\":\"" + json_escape(state_type) + "\"}");
        }
        return;
    }

    if (type == "updateSupergroup") {
        // chat objects in this TDLib no longer carry is_forum — it lives on
        // the supergroup object, which TDLib always sends before any chat
        // that references it.
        const std::string supergroup = json_object_value(json, "supergroup");
        bool ok = false;
        const long long supergroup_id = json_integer_value(supergroup, "id", &ok);
        if (ok && supergroup_id != 0) {
            if (json_bool_value(supergroup, "is_forum", false)) {
                g_forum_supergroup_ids.insert(supergroup_id);
            } else {
                g_forum_supergroup_ids.erase(supergroup_id);
            }
        }
        return;
    }

    if (type == "updateChatPosition") {
        bool ok = false;
        const long long chat_id = json_integer_value(json, "chat_id", &ok);
        const std::string position = json_object_value(json, "position");
        const std::string list_type = json_string_value(json_object_value(position, "list"), "@type");
        if (ok && chat_id != 0 && list_type == "chatListMain") {
            const std::string order_text = json_string_value(position, "order");
            bool order_ok = false;
            const long long order_int = json_integer_value(position, "order", &order_ok);
            const bool removed = (order_text.empty() || order_text == "0")
                    && (!order_ok || order_int == 0);
            if (removed) {
                // Chat left the main list (left/deleted) — drop the row.
                emit_event("{\"type\":\"chat_removed\",\"chat_id\":" + std::to_string(chat_id) + "}");
            }
        }
        return;
    }

    if (type == "updateChatLastMessage") {
        const long long chat_id = json_integer_value(json, "chat_id");
        const std::string last_message = json_object_value(json, "last_message");
        const long long last_id = json_integer_value(last_message, "id");
        bool advanced = false;
        if (state && chat_id != 0 && last_id > 0) {
            std::map<long long, long long>::const_iterator it = state->chat_last_message_ids.find(chat_id);
            advanced = it == state->chat_last_message_ids.end() || last_id > it->second;
        }
        remember_chat_last_message_id(state, chat_id, last_id);
        // Refresh the chat row so the chat list updates without waiting for
        // the next full chat sync. getChat is answered from TDLib's cache.
        if (advanced && state && state->pending_chats == 0) {
            td_send_json(api, client, "{\"@type\":\"getChat\",\"chat_id\":" + std::to_string(chat_id)
                    + ",\"@extra\":\"chatrefresh:" + std::to_string(chat_id) + "\"}");
        }
        return;
    }

    if (type == "updateMessageSendFailed") {
        std::string error = json_object_value(json, "error");
        emit_event("{\"type\":\"message_send_failed\",\"chat_id\":"
                + std::to_string(json_integer_value(json, "chat_id"))
                + ",\"id\":" + std::to_string(json_integer_value(json, "message_id"))
                + ",\"error\":\"" + json_escape(json_string_value(error, "message")) + "\"}");
        return;
    }

    if (type == "updateDeleteMessages") {
        emit_messages_deleted_update(json);
        return;
    }

    if (type == "updateConnectionState") {
        std::string state = json_object_value(json, "state");
        emit_event("{\"type\":\"connection_state\",\"state\":\"" + json_escape(connection_state_name(state)) + "\"}");
        return;
    }

    if (type == "updateChatNotificationSettings") {
        emit_chat_notify_update(json);
        return;
    }

    if (type == "updateScopeNotificationSettings") {
        emit_scope_update(json);
        return;
    }

    if (type == "updateChatReadInbox") {
        emit_event("{\"type\":\"chat_unread\",\"chat_id\":" + std::to_string(json_integer_value(json, "chat_id"))
                + ",\"unread_count\":" + std::to_string(json_integer_value(json, "unread_count"))
                + ",\"last_read_inbox_message_id\":" + std::to_string(json_integer_value(json, "last_read_inbox_message_id")) + "}");
        return;
    }

    if (type == "updateChatReadOutbox") {
        emit_event("{\"type\":\"chat_read_outbox\",\"chat_id\":" + std::to_string(json_integer_value(json, "chat_id"))
                + ",\"last_read_outbox_message_id\":" + std::to_string(json_integer_value(json, "last_read_outbox_message_id")) + "}");
        return;
    }

    if (type == "updateChatTitle") {
        emit_event("{\"type\":\"chat_title\",\"chat_id\":" + std::to_string(json_integer_value(json, "chat_id"))
                + ",\"title\":\"" + json_escape(json_string_value(json, "title")) + "\"}");
        return;
    }

    if (type == "updateChatOnlineMemberCount") {
        emit_event("{\"type\":\"chat_online_count\",\"chat_id\":" + std::to_string(json_integer_value(json, "chat_id"))
                + ",\"online_member_count\":" + std::to_string(json_integer_value(json, "online_member_count")) + "}");
        return;
    }

    if (extra == "state") {
        handle_auth_state(api, client, state, type, json);
        return;
    }

    if (extra == "sessions" && type == "sessions") {
        const std::vector<std::string> sessions = json_objects_from_array(json_array_value(json, "sessions"));
        emit_event("{\"type\":\"sessions_begin\",\"count\":" + std::to_string(sessions.size()) + "}");
        for (size_t i = 0; i < sessions.size(); ++i) {
            const std::string &s = sessions[i];
            // session.id is int64 -> TDLib JSON carries it as a string
            emit_event(std::string("{\"type\":\"session\"")
                    + ",\"session_id\":\"" + json_escape(json_string_value(s, "id")) + "\""
                    + ",\"current\":" + (json_bool_value(s, "is_current", false) ? "true" : "false")
                    + ",\"app\":\"" + json_escape(json_string_value(s, "application_name")) + "\""
                    + ",\"device\":\"" + json_escape(json_string_value(s, "device_model")) + "\""
                    + ",\"platform\":\"" + json_escape(json_string_value(s, "platform")
                            + " " + json_string_value(s, "system_version")) + "\""
                    + ",\"ip\":\"" + json_escape(json_string_value(s, "ip_address")) + "\""
                    + ",\"last_active\":" + std::to_string(json_integer_value(s, "last_active_date"))
                    + "}");
        }
        emit_event("{\"type\":\"sessions_end\"}");
        return;
    }

    if (extra == "terminate_session" && type == "ok") {
        td_send_json(api, client, "{\"@type\":\"getActiveSessions\",\"@extra\":\"sessions\"}");
        return;
    }

    if (extra == "set_password" && type == "passwordState") {
        emit_event(std::string("{\"type\":\"password_state\",\"has_password\":")
                + (json_bool_value(json, "has_password", false) ? "true" : "false") + "}");
        return;
    }

    if (extra == "contacts_list" && type == "users") {
        std::vector<long long> ids = json_ints_from_array(json_array_value(json, "user_ids"));
        std::string id_list = "[";
        for (size_t i = 0; i < ids.size(); ++i) {
            if (i > 0) {
                id_list += ",";
            }
            id_list += std::to_string(ids[i]);
        }
        id_list += "]";
        emit_event("{\"type\":\"contacts\",\"user_ids\":" + id_list + "}");
        for (size_t i = 0; i < ids.size(); ++i) {
            td_send_json(api, client, "{\"@type\":\"getUser\",\"user_id\":" + std::to_string(ids[i])
                    + ",\"@extra\":\"contact_user:" + std::to_string(ids[i]) + "\"}");
        }
        return;
    }

    if (extra.compare(0, 13, "contact_user:") == 0 && type == "user") {
        emit_user_object_event(json);
        return;
    }

    if (extra == "import_contacts" && type == "importedContacts") {
        const std::vector<long long> ids = json_ints_from_array(json_array_value(json, "user_ids"));
        int found = 0;
        for (size_t i = 0; i < ids.size(); ++i) {
            if (ids[i] != 0) {
                ++found;
            }
        }
        emit_event("{\"type\":\"contacts_imported\",\"found\":" + std::to_string(found)
                + ",\"total\":" + std::to_string(ids.size()) + "}");
        // Refresh the contact list with the newly matched users.
        td_send_json(api, client, "{\"@type\":\"getContacts\",\"@extra\":\"contacts_list\"}");
        return;
    }

    if (extra == "self_info" && type == "user") {
        remember_user_object(json);
        bool ok = false;
        const long long user_id = json_integer_value(json, "id", &ok);
        if (ok && user_id != 0) {
            g_self_user_id = user_id;
            const long long photo_id = g_user_photo_small_ids[user_id];
            emit_event("{\"type\":\"self\",\"id\":" + std::to_string(user_id)
                    + ",\"name\":\"" + json_escape(g_user_display_names[user_id]) + "\""
                    + ",\"first_name\":\"" + json_escape(json_string_value(json, "first_name")) + "\""
                    + ",\"last_name\":\"" + json_escape(json_string_value(json, "last_name")) + "\""
                    + (photo_id > 0 ? ",\"photo_small_id\":" + std::to_string(photo_id) : "")
                    + "}");
            td_send_json(api, client, "{\"@type\":\"getUserFullInfo\",\"user_id\":" + std::to_string(user_id)
                    + ",\"@extra\":\"self_full\"}");
        }
        return;
    }

    if (extra == "self_full" && type == "userFullInfo") {
        const std::string bio = json_string_value(json_object_value(json, "bio"), "text");
        emit_event("{\"type\":\"self_full\",\"bio\":\"" + json_escape(bio) + "\"}");
        return;
    }

    if (extra == "open_saved_me" && type == "user") {
        bool ok = false;
        const long long user_id = json_integer_value(json, "id", &ok);
        if (ok && user_id != 0) {
            td_send_json(api, client, "{\"@type\":\"createPrivateChat\",\"user_id\":" + std::to_string(user_id)
                    + ",\"force\":false,\"@extra\":\"open_user:" + std::to_string(user_id) + "\"}");
        }
        return;
    }

    if (extra.compare(0, 10, "open_user:") == 0 && type == "chat") {
        bool ok = false;
        const long long chat_id = json_integer_value(json, "id", &ok);
        const std::string title = json_string_value(json, "title");
        emit_event("{\"type\":\"private_chat\",\"user_id\":" + extra.substr(10)
                + ",\"chat_id\":" + std::to_string(chat_id)
                + ",\"title\":\"" + json_escape(title) + "\"}");
        return;
    }

    if (extra.compare(0, 12, "create_chat:") == 0) {
        if (type == "chat") {
            remember_chat_last_from_chat(state, json);
            // Row for the chat list, then the same private_chat event the
            // open_user flow uses so the client opens the new chat.
            std::string row_event = chat_event(json);
            stamp_missing_last_date(&row_event);
            emit_event(row_event);
            bool ok = false;
            const long long chat_id = json_integer_value(json, "id", &ok);
            if (ok && chat_id != 0) {
                const std::string title = json_string_value(json, "title");
                const std::string chat_type = json_string_value(json_object_value(json, "type"), "@type");
                emit_event("{\"type\":\"private_chat\",\"user_id\":0,\"chat_id\":" + std::to_string(chat_id)
                        + ",\"chat_type\":\"" + json_escape(chat_type)
                        + "\",\"title\":\"" + json_escape(title) + "\"}");
            }
            return;
        }
        if (type == "createdBasicGroupChat") {
            // Newer TDLib returns this instead of the chat object.
            bool ok = false;
            const long long chat_id = json_integer_value(json, "chat_id", &ok);
            if (ok && chat_id != 0) {
                td_send_json(api, client, "{\"@type\":\"getChat\",\"chat_id\":" + std::to_string(chat_id)
                        + ",\"@extra\":\"create_chat:get\"}");
            }
            return;
        }
    }

    if (extra == "chats") {
        const std::vector<long long> ids = json_ints_from_array(json_array_value(json, "chat_ids"));
        std::vector<long long> wanted;
        for (size_t i = 0; i < ids.size(); ++i) {
            if (!g_deleted_chat_ids.count(ids[i])) {  // don't re-list deleted chats
                wanted.push_back(ids[i]);
            }
        }
        state->pending_chats = static_cast<int>(wanted.size());
        if (wanted.empty()) {
            emit_event("{\"type\":\"chats_end\"}");
            return;
        }
        for (size_t i = 0; i < wanted.size(); ++i) {
            std::string request = "{\"@type\":\"getChat\",\"chat_id\":" + std::to_string(wanted[i])
                    + ",\"@extra\":\"chat:" + std::to_string(wanted[i]) + "\"}";
            td_send_json(api, client, request);
        }
        return;
    }

    if (extra.compare(0, 5, "chat:") == 0 && type == "chat") {
        remember_chat_last_from_chat(state, json);
        if (g_deleted_chat_ids.count(json_integer_value(json, "id"))) {
            if (state->pending_chats > 0 && --state->pending_chats == 0) {
                emit_event("{\"type\":\"chats_end\"}");
            }
            return;
        }
        emit_event(chat_event(json));
        // Fetch unknown private peers so deleted accounts get relabeled once
        // the user object comes back (see chatuser: handler below).
        const long long peer_user_id = private_chat_peer_id(json);
        if (peer_user_id != 0
                && g_user_display_names.find(peer_user_id) == g_user_display_names.end()
                && g_pending_user_requests.find(peer_user_id) == g_pending_user_requests.end()) {
            g_pending_user_requests.insert(peer_user_id);
            td_send_json(api, client, "{\"@type\":\"getUser\",\"user_id\":" + std::to_string(peer_user_id)
                    + ",\"@extra\":\"chatuser:" + std::to_string(peer_user_id) + "\"}");
        }
        if (state->pending_chats > 0) {
            --state->pending_chats;
            if (state->pending_chats == 0) {
                emit_event("{\"type\":\"chats_end\"}");
            }
        }
        return;
    }

    if (extra.compare(0, 12, "chatrefresh:") == 0 && type == "chat") {
        remember_chat_last_from_chat(state, json);
        if (g_deleted_chat_ids.count(json_integer_value(json, "id"))) {
            emit_event("{\"type\":\"chat_removed\",\"chat_id\":"
                    + std::to_string(json_integer_value(json, "id")) + "}");
            return;
        }
        // A chat that lost its main-list position was left/deleted; tell the
        // client to drop the row instead of re-adding it.
        if (!chat_in_main_list(json)) {
            bool ok = false;
            const long long chat_id = json_integer_value(json, "id", &ok);
            if (ok && chat_id != 0) {
                emit_event("{\"type\":\"chat_removed\",\"chat_id\":" + std::to_string(chat_id) + "}");
            }
            return;
        }
        emit_event(chat_event(json));
        return;
    }

    if (extra.compare(0, 9, "chatuser:") == 0 && type == "user") {
        remember_user_object(json);
        bool ok = false;
        const long long user_id = json_integer_value(json, "id", &ok);
        if (ok && user_id != 0 && g_deleted_user_ids.count(user_id)) {
            // Re-emit the chat row with the corrected 탈퇴한 회원 title.
            td_send_json(api, client, "{\"@type\":\"getChat\",\"chat_id\":" + std::to_string(user_id)
                    + ",\"@extra\":\"chatrefresh:" + std::to_string(user_id) + "\"}");
        }
        return;
    }

    if (extra.compare(0, 7, "topics:") == 0 && type == "forumTopics") {
        const long long chat_id = atoll(extra.c_str() + 7);
        const std::vector<std::string> topics = json_objects_from_array(json_array_value(json, "topics"));
        for (size_t i = 0; i < topics.size(); ++i) {
            emit_event(forum_topic_event(chat_id, topics[i]));
        }
        emit_event("{\"type\":\"forum_topics_end\",\"chat_id\":" + std::to_string(chat_id)
                + ",\"count\":" + std::to_string(topics.size()) + "}");
        return;
    }

    if (type == "updateForumTopicInfo") {
        const std::string info = json_object_value(json, "info");
        bool ok = false;
        const long long chat_id = json_integer_value(info, "chat_id", &ok);
        emit_event(forum_topic_event(ok ? chat_id : 0, "{\"info\":" + info + "}"));
        return;
    }

    if (extra.compare(0, 5, "user:") == 0 && type == "user") {
        emit_user_object_event(json);
        return;
    }

    if (extra.compare(0, 11, "senderchat:") == 0 && type == "chat") {
        emit_sender_chat_event(json);
        return;
    }

    if (extra.compare(0, 6, "reply:") == 0 && type == "message") {
        request_sender_details_for_message(api, client, json);
        emit_reply_preview_event(extra, json);
        return;
    }

    if (extra.compare(0, 8, "resolve:") == 0 && type == "chat") {
        remember_chat_last_from_chat(state, json);
        emit_event("{\"type\":\"tg_resolve\",\"username\":\"" + json_escape(extra.substr(8))
                + "\",\"chat\":" + chat_event(json) + "}");
        return;
    }

    if (extra.compare(0, 7, "search:") == 0 && type == "chats") {
        std::vector<long long> ids = json_ints_from_array(json_array_value(json, "chat_ids"));
        for (size_t i = 0; i < ids.size(); ++i) {
            td_send_json(api, client, "{\"@type\":\"getChat\",\"chat_id\":" + std::to_string(ids[i])
                    + ",\"@extra\":\"search_chat:" + extra.substr(7) + ":" + std::to_string(i) + "\"}");
        }
        if (ids.empty()) {
            emit_event("{\"type\":\"search_end\",\"req\":\"" + json_escape(extra.substr(7)) + "\",\"count\":0}");
        }
        return;
    }

    if (extra.compare(0, 10, "searchmsg:") == 0 && type == "foundMessages") {
        const std::string req = extra.substr(10);
        const std::vector<std::string> messages = json_objects_from_array(json_array_value(json, "messages"));
        for (size_t i = 0; i < messages.size(); ++i) {
            bool ok = false;
            const long long chat_id = json_integer_value(messages[i], "chat_id", &ok);
            if (!ok || chat_id == 0) {
                continue;
            }
            const long long msg_id = json_integer_value(messages[i], "id");
            std::string chat_title;
            std::map<long long, std::string>::const_iterator it = g_chat_display_names.find(chat_id);
            if (it != g_chat_display_names.end()) {
                chat_title = it->second;
            }
            emit_event("{\"type\":\"search_message\",\"req\":\"" + json_escape(req) + "\""
                    + ",\"chat_id\":" + std::to_string(chat_id)
                    + ",\"id\":" + std::to_string(msg_id)
                    + ",\"chat_title\":\"" + json_escape(chat_title) + "\""
                    + ",\"text\":\"" + json_escape(message_text(messages[i]).substr(0, 200)) + "\""
                    + ",\"date\":" + std::to_string(json_integer_value(messages[i], "date"))
                    + "}");
        }
        return;
    }

    if (extra.compare(0, 12, "search_chat:") == 0 && type == "chat") {
        remember_chat_last_from_chat(state, json);
        std::string rest = extra.substr(12);
        size_t colon = rest.find(':');
        std::string req = colon == std::string::npos ? rest : rest.substr(0, colon);
        std::string idx = colon == std::string::npos ? "0" : rest.substr(colon + 1);
        // Emit a flat event (chat_event fields inlined) — the client parses
        // event lines with flat key scanning, so nested objects don't work.
        const std::string chat_ev = chat_event(json);
        const std::string prefix = "{\"type\":\"chat\",";
        std::string fields = chat_ev.compare(0, prefix.size(), prefix) == 0
                ? chat_ev.substr(prefix.size())
                : std::string("\"id\":0}");
        emit_event("{\"type\":\"search_result\",\"req\":\"" + json_escape(req)
                + "\",\"idx\":" + std::to_string(atoll(idx.c_str())) + "," + fields);
        return;
    }

    if ((extra.compare(0, 8, "history:") == 0 || extra.compare(0, 13, "historylocal:") == 0) && type == "messages") {
        const bool local = extra.compare(0, 13, "historylocal:") == 0;
        const long long chat_id = local ? atoll(extra.c_str() + 13) : atoll(extra.c_str() + 8);
        std::vector<std::string> messages = json_objects_from_array(json_array_value(json, "messages"));
        for (std::vector<std::string>::reverse_iterator it = messages.rbegin(); it != messages.rend(); ++it) {
            remember_chat_last_from_message(state, *it);
            request_sender_details_for_message(api, client, *it);
            request_reply_preview_for_message(api, client, *it);
            emit_event(make_message_event(*it, "message"));
        }
        if (!local && messages.empty()) {
            const int fallback_limit = remembered_history_limit(state, chat_id);
            emit_event("{\"type\":\"history_fallback_begin\",\"chat_id\":" + std::to_string(chat_id)
                    + ",\"source\":\"search\",\"limit\":" + std::to_string(fallback_limit) + "}");
            request_history_search_fallback(api, client, chat_id, fallback_limit);
            return;
        }
        emit_event(std::string("{\"type\":\"") + (local ? "history_local_end" : "history_end")
                + "\",\"chat_id\":" + std::to_string(chat_id)
                + ",\"local\":" + (local ? "true" : "false")
                + ",\"count\":" + std::to_string(messages.size()) + "}");
        return;
    }

    if (extra.compare(0, 14, "historysearch:") == 0 && (type == "foundChatMessages" || type == "messages")) {
        const long long chat_id = atoll(extra.c_str() + 14);
        std::vector<std::string> messages = json_objects_from_array(json_array_value(json, "messages"));
        for (std::vector<std::string>::reverse_iterator it = messages.rbegin(); it != messages.rend(); ++it) {
            remember_chat_last_from_message(state, *it);
            request_sender_details_for_message(api, client, *it);
            request_reply_preview_for_message(api, client, *it);
            emit_event(make_message_event(*it, "message"));
        }
        emit_event("{\"type\":\"history_end\",\"chat_id\":" + std::to_string(chat_id)
                + ",\"source\":\"search\",\"count\":" + std::to_string(messages.size()) + "}");
        return;
    }

    if (extra.compare(0, 7, "pinned:") == 0 && type == "message") {
        emit_pinned_message(atoll(extra.c_str() + 7), json);
        return;
    }

    if (extra.compare(0, 12, "pinned_list:") == 0 && (type == "foundChatMessages" || type == "messages")) {
        const long long chat_id = atoll(extra.c_str() + 12);
        const std::vector<std::string> messages = json_objects_from_array(json_array_value(json, "messages"));
        for (size_t i = 0; i < messages.size(); ++i) {
            request_sender_details_for_message(api, client, messages[i]);
            request_reply_preview_for_message(api, client, messages[i]);
            emit_event("{\"type\":\"pinned_list_item\",\"chat_id\":" + std::to_string(chat_id)
                    + ",\"message\":" + make_message_event(messages[i], "message") + "}");
        }
        emit_event("{\"type\":\"pinned_list_end\",\"chat_id\":" + std::to_string(chat_id)
                + ",\"count\":" + std::to_string(messages.size()) + "}");
        return;
    }

    if (extra.compare(0, 6, "props:") == 0 && type == "messageProperties") {
        std::string rest = extra.substr(6);
        size_t colon = rest.find(':');
        const std::string chat_id = colon == std::string::npos ? rest : rest.substr(0, colon);
        const std::string message_id = colon == std::string::npos ? "0" : rest.substr(colon + 1);
        emit_event("{\"type\":\"message_properties\",\"chat_id\":" + chat_id
                + ",\"message_id\":" + message_id
                + ",\"can_be_deleted_only_for_self\":" + (json_bool_value(json, "can_be_deleted_only_for_self") ? "true" : "false")
                + ",\"can_be_deleted_for_all_users\":" + (json_bool_value(json, "can_be_deleted_for_all_users") ? "true" : "false")
                + ",\"can_be_edited\":" + (json_bool_value(json, "can_be_edited") ? "true" : "false")
                + ",\"can_be_forwarded\":" + (json_bool_value(json, "can_be_forwarded") ? "true" : "false")
                + ",\"can_be_replied\":" + (json_bool_value(json, "can_be_replied") ? "true" : "false")
                + ",\"can_be_copied\":" + (json_bool_value(json, "can_be_copied") ? "true" : "false") + "}");
        return;
    }

    if (extra.compare(0, 5, "send:") == 0 && type == "message") {
        emit_event("{\"type\":\"send_ok\",\"chat_id\":" + extra.substr(5) + ",\"message_id\":"
                + std::to_string(json_integer_value(json, "id")) + "}");
        request_sender_details_for_message(api, client, json);
        request_reply_preview_for_message(api, client, json);
        emit_event(make_message_event(json, "message_new"));
        return;
    }

    if (extra.compare(0, 10, "sendalbum:") == 0 && type == "messages") {
        const std::vector<std::string> messages = json_objects_from_array(json_array_value(json, "messages"));
        emit_event("{\"type\":\"send_album_ok\",\"chat_id\":" + extra.substr(10)
                + ",\"count\":" + std::to_string(messages.size()) + "}");
        for (size_t i = 0; i < messages.size(); ++i) {
            request_sender_details_for_message(api, client, messages[i]);
            request_reply_preview_for_message(api, client, messages[i]);
            emit_event(make_message_event(messages[i], "message_new"));
        }
        return;
    }

    if (extra.compare(0, 9, "download:") == 0 && type == "file") {
        emit_file_event(json);
        return;
    }

    if (extra.compare(0, 4, "cbq:") == 0 && type == "callbackQueryAnswer") {
        // Bot's reply to an inline button tap: text (+ maybe an alert) or a URL
        // to open. rest = chat_id:message_id
        std::string rest = extra.substr(4);
        size_t colon = rest.find(':');
        const std::string chat_id = colon == std::string::npos ? rest : rest.substr(0, colon);
        const std::string message_id = colon == std::string::npos ? "0" : rest.substr(colon + 1);
        emit_event("{\"type\":\"callback_answer\",\"chat_id\":" + chat_id
                + ",\"message_id\":" + message_id
                + ",\"text\":\"" + json_escape(json_string_value(json, "text"))
                + "\",\"show_alert\":" + (json_bool_value(json, "show_alert", false) ? "true" : "false")
                + ",\"url\":\"" + json_escape(json_string_value(json, "url")) + "\"}");
        return;
    }

    if (type == "updateChatDraftMessage") {
        // Draft changed on another device — refresh the chat row so the
        // client's list preview and open-prefill pick it up.
        const long long chat_id = json_integer_value(json, "chat_id");
        if (chat_id != 0 && !g_deleted_chat_ids.count(chat_id)) {
            td_send_json(api, client, "{\"@type\":\"getChat\",\"chat_id\":" + std::to_string(chat_id)
                    + ",\"@extra\":\"chatrefresh:" + std::to_string(chat_id) + "\"}");
        }
        return;
    }

    if (type == "ok") {
        if (extra.compare(0, 14, "clear_history:") == 0) {
            emit_event("{\"type\":\"history_cleared\",\"chat_id\":" + extra.substr(14) + "}");
        } else if (extra.compare(0, 9, "chat_pin:") == 0) {
            // Re-fetch so the row updates (and re-sorts) with its new pin state.
            td_send_json(api, client, "{\"@type\":\"getChat\",\"chat_id\":" + extra.substr(9)
                    + ",\"@extra\":\"chatrefresh:" + extra.substr(9) + "\"}");
        } else if (extra.compare(0, 5, "join:") == 0) {
            emit_event("{\"type\":\"chat_joined\",\"chat_id\":" + extra.substr(5) + "}");
        } else if (extra.compare(0, 5, "read:") == 0) {
            emit_event("{\"type\":\"chat_read\",\"chat_id\":" + extra.substr(5) + "}");
        } else if (extra.compare(0, 6, "leave:") == 0) {
            emit_event("{\"type\":\"chat_left\",\"chat_id\":" + extra.substr(6) + "}");
        } else if (extra.compare(0, 12, "delete_chat:") == 0) {
            emit_event("{\"type\":\"chat_deleted\",\"chat_id\":" + extra.substr(12) + "}");
        } else if (extra.compare(0, 7, "delete:") == 0) {
            emit_event("{\"type\":\"delete_ok\",\"scope\":\"" + json_escape(extra.substr(7)) + "\"}");
        } else if (extra.compare(0, 6, "react:") == 0) {
            emit_event("{\"type\":\"reaction_ok\",\"scope\":\"" + json_escape(extra.substr(6)) + "\"}");
        } else if (extra.compare(0, 5, "edit:") == 0) {
            emit_event("{\"type\":\"edit_ok\",\"scope\":\"" + json_escape(extra.substr(5)) + "\"}");
        }
        return;
    }

    if (extra.compare(0, 12, "mute_toggle:") == 0 && type == "chat") {
        const long long chat_id = atoll(extra.c_str() + 12);
        const bool muted = chat_mute_for(json) > 0;
        const long long next_mute_for = muted ? 0 : 2147483647LL;
        std::string request = "{\"@type\":\"setChatNotificationSettings\",\"chat_id\":" + std::to_string(chat_id)
                + ",\"notification_settings\":" + make_chat_notification_settings(next_mute_for)
                + ",\"@extra\":\"mute_toggle_set:" + std::to_string(chat_id) + "\"}";
        td_send_json(api, client, request);
        emit_event("{\"type\":\"chat_notify\",\"chat_id\":" + std::to_string(chat_id)
                + ",\"muted\":" + (next_mute_for > 0 ? "true" : "false") + "}");
        return;
    }

    if (extra.compare(0, 16, "mute_toggle_set:") == 0) {
        emit_event("{\"type\":\"chat_notify\",\"chat_id\":" + extra.substr(16) + "}");
        return;
    }

    if (extra == "chat_info" && type == "chat") {
        remember_chat_last_from_chat(state, json);
        emit_event(chat_event(json));
    }
}

void request_history_once(TdApi *api, void *client, long long chat_id, int limit, long long from_message_id,
        int offset, bool only_local, const char *extra_prefix)
{
    std::string request = "{\"@type\":\"getChatHistory\",\"chat_id\":" + std::to_string(chat_id)
            + ",\"from_message_id\":" + std::to_string(from_message_id)
            + ",\"offset\":" + std::to_string(offset)
            + ",\"limit\":" + std::to_string(limit)
            + ",\"only_local\":" + (only_local ? "true" : "false")
            + ",\"@extra\":\"" + extra_prefix + std::to_string(chat_id) + "\"}";
    td_send_json(api, client, request);
}

void request_message_thread_history_once(TdApi *api, void *client, long long chat_id, long long thread_message_id,
        int limit, long long from_message_id, int offset, const char *extra_prefix)
{
    std::string request = "{\"@type\":\"getMessageThreadHistory\",\"chat_id\":" + std::to_string(chat_id)
            + ",\"message_id\":" + std::to_string(thread_message_id)
            + ",\"from_message_id\":" + std::to_string(from_message_id)
            + ",\"offset\":" + std::to_string(offset)
            + ",\"limit\":" + std::to_string(limit)
            + ",\"@extra\":\"" + extra_prefix + std::to_string(chat_id) + "\"}";
    td_send_json(api, client, request);
}

void request_forum_topic_history_once(TdApi *api, void *client, long long chat_id, int forum_topic_id,
        int limit, long long from_message_id, int offset, const char *extra_prefix)
{
    std::string request = "{\"@type\":\"getForumTopicHistory\",\"chat_id\":" + std::to_string(chat_id)
            + ",\"forum_topic_id\":" + std::to_string(forum_topic_id)
            + ",\"from_message_id\":" + std::to_string(from_message_id)
            + ",\"offset\":" + std::to_string(offset)
            + ",\"limit\":" + std::to_string(limit)
            + ",\"@extra\":\"" + extra_prefix + std::to_string(chat_id) + "\"}";
    td_send_json(api, client, request);
}

void request_pinned_message(TdApi *api, void *client, long long chat_id)
{
    td_send_json(api, client, "{\"@type\":\"getChatPinnedMessage\",\"chat_id\":"
            + std::to_string(chat_id) + ",\"@extra\":\"pinned:" + std::to_string(chat_id) + "\"}");
}

void request_history(TdApi *api, void *client, long long chat_id, int limit, long long from_message_id, int offset,
        bool clear, bool local_first, WrapperState *state = 0)
{
    if (state) {
        state->history_limit_by_chat_id[chat_id] = limit;
    }
    emit_event("{\"type\":\"history_begin\",\"chat_id\":" + std::to_string(chat_id)
            + ",\"clear\":" + (clear ? "true" : "false")
            + ",\"from_message_id\":" + std::to_string(from_message_id)
            + ",\"limit\":" + std::to_string(limit) + "}");
    if (local_first) {
        request_history_once(api, client, chat_id, limit, from_message_id, offset, true, "historylocal:");
    }
    request_history_once(api, client, chat_id, limit, from_message_id, offset, false, "history:");
    request_pinned_message(api, client, chat_id);
}

void request_thread_history(TdApi *api, void *client, long long chat_id, int limit, long long thread_message_id,
        long long from_message_id, int offset, bool clear, WrapperState *state = 0)
{
    if (state) {
        state->history_limit_by_chat_id[chat_id] = limit;
    }
    emit_event("{\"type\":\"history_begin\",\"chat_id\":" + std::to_string(chat_id)
            + ",\"clear\":" + (clear ? "true" : "false")
            + ",\"source\":\"thread\""
            + ",\"thread_message_id\":" + std::to_string(thread_message_id)
            + ",\"from_message_id\":" + std::to_string(from_message_id)
            + ",\"limit\":" + std::to_string(limit) + "}");
    request_message_thread_history_once(api, client, chat_id, thread_message_id, limit, from_message_id, offset, "history:");
    request_pinned_message(api, client, chat_id);
}

void request_forum_history(TdApi *api, void *client, long long chat_id, int limit, int forum_topic_id,
        long long from_message_id, int offset, bool clear, WrapperState *state = 0)
{
    if (state) {
        state->history_limit_by_chat_id[chat_id] = limit;
    }
    emit_event("{\"type\":\"history_begin\",\"chat_id\":" + std::to_string(chat_id)
            + ",\"clear\":" + (clear ? "true" : "false")
            + ",\"source\":\"forum\""
            + ",\"forum_topic_id\":" + std::to_string(forum_topic_id)
            + ",\"from_message_id\":" + std::to_string(from_message_id)
            + ",\"limit\":" + std::to_string(limit) + "}");
    request_forum_topic_history_once(api, client, chat_id, forum_topic_id, limit, from_message_id, offset, "history:");
    request_pinned_message(api, client, chat_id);
}

void handle_command(TdApi *api, void *client, WrapperState *state, const std::string &line, bool *running)
{
    std::vector<std::string> parts = split_words(line);
    if (parts.empty()) {
        return;
    }

    const std::string cmd = lower_ascii(parts[0]);
    if (cmd == "quit" || cmd == "exit") {
        write_stdout_line("OK quit");
        *running = false;
    } else if (cmd == "ping") {
        write_stdout_line("PONG");
    } else if (cmd == "version") {
        const char *result = api->execute(client, "{\"@type\":\"getOption\",\"name\":\"version\"}");
        write_stdout_line(std::string("version: ") + (result ? result : "(null)"));
    } else if (cmd == "state") {
        td_send_json(api, client, "{\"@type\":\"getAuthorizationState\",\"@extra\":\"state\"}");
        write_stdout_line("OK state");
    } else if (cmd == "params") {
        if (state) {
            state->params_requested = true;
            if (!state->wait_tdlib_parameters_seen) {
                log_line("TD_PARAMS queued until WaitTdlibParameters");
                write_stdout_line("OK params");
                return;
            }
            if (state->params_sent) {
                write_stdout_line("OK params");
                return;
            }
        }
        if (!send_tdlib_parameters(api, client, state)) {
            return;
        }
    } else if (cmd == "phone" && parts.size() >= 2) {
        if (state && state->auth_state_name != "WaitPhoneNumber") {
            log_line("AUTH_COMMAND_REJECT phone state=%s", state->auth_state_name.c_str());
            emit_event("{\"type\":\"td_error\",\"extra\":\"phone\",\"code\":400,\"message\":\"auth_not_waiting_phone:"
                    + json_escape(state->auth_state_name) + "\"}");
            write_stdout_line("ERR auth_not_waiting_phone " + state->auth_state_name);
            return;
        }
        td_send_json(api, client, "{\"@type\":\"setAuthenticationPhoneNumber\",\"phone_number\":\""
                + json_escape(parts[1]) + "\",\"settings\":null,\"@extra\":\"phone\"}");
        write_stdout_line("OK phone");
    } else if (cmd == "code" && parts.size() >= 2) {
        if (state && state->auth_state_name != "WaitCode") {
            log_line("AUTH_COMMAND_REJECT code state=%s", state->auth_state_name.c_str());
            emit_event("{\"type\":\"td_error\",\"extra\":\"code\",\"code\":400,\"message\":\"auth_not_waiting_code:"
                    + json_escape(state->auth_state_name) + "\"}");
            write_stdout_line("ERR auth_not_waiting_code " + state->auth_state_name);
            return;
        }
        td_send_json(api, client, "{\"@type\":\"checkAuthenticationCode\",\"code\":\""
                + json_escape(parts[1]) + "\",\"@extra\":\"code\"}");
        write_stdout_line("OK code");
    } else if (cmd == "password" && parts.size() >= 2) {
        if (state && state->auth_state_name != "WaitPassword") {
            log_line("AUTH_COMMAND_REJECT password state=%s", state->auth_state_name.c_str());
            emit_event("{\"type\":\"td_error\",\"extra\":\"password\",\"code\":400,\"message\":\"auth_not_waiting_password:"
                    + json_escape(state->auth_state_name) + "\"}");
            write_stdout_line("ERR auth_not_waiting_password " + state->auth_state_name);
            return;
        }
        td_send_json(api, client, "{\"@type\":\"checkAuthenticationPassword\",\"password\":\""
                + json_escape(parts[1]) + "\",\"@extra\":\"password\"}");
        write_stdout_line("OK password");
    } else if (cmd == "resend") {
        td_send_json(api, client, "{\"@type\":\"resendAuthenticationCode\",\"@extra\":\"resend\"}");
        write_stdout_line("OK resend");
    } else if (cmd == "chats") {
        emit_event("{\"type\":\"chats_begin\"}");
        td_send_json(api, client, "{\"@type\":\"getChats\",\"chat_list\":{\"@type\":\"chatListMain\"},\"limit\":50,\"@extra\":\"chats\"}");
        write_stdout_line("OK chats");
    } else if (cmd == "sessions") {
        td_send_json(api, client, "{\"@type\":\"getActiveSessions\",\"@extra\":\"sessions\"}");
        write_stdout_line("OK sessions");
    } else if (cmd == "terminate_session" && parts.size() >= 2) {
        td_send_json(api, client, "{\"@type\":\"terminateSession\",\"session_id\":\""
                + json_escape(parts[1]) + "\",\"@extra\":\"terminate_session\"}");
        write_stdout_line("OK terminate_session");
    } else if (cmd == "chat_pin" && parts.size() >= 3) {
        td_send_json(api, client, "{\"@type\":\"toggleChatIsPinned\",\"chat_list\":{\"@type\":\"chatListMain\"}"
                ",\"chat_id\":" + parts[1]
                + ",\"is_pinned\":" + (parts[2] == "1" ? "true" : "false")
                + ",\"@extra\":\"chat_pin:" + parts[1] + "\"}");
        write_stdout_line("OK chat_pin");
    } else if (cmd == "set_password64" && parts.size() >= 3) {
        std::string old_password;
        std::string new_password;
        base64_decode(parts[1], &old_password);
        base64_decode(parts[2], &new_password);
        td_send_json(api, client, "{\"@type\":\"setPassword\",\"old_password\":\"" + json_escape(old_password)
                + "\",\"new_password\":\"" + json_escape(new_password)
                + "\",\"new_hint\":\"\",\"set_recovery_email_address\":false"
                ",\"new_recovery_email_address\":\"\",\"@extra\":\"set_password\"}");
        write_stdout_line("OK set_password64");
    } else if (cmd == "draft64" && parts.size() >= 2) {
        // draft64 <chat> [<b64 text>] — empty/missing text clears the draft.
        std::string body;
        if (parts.size() >= 3) {
            base64_decode(parts[2], &body);
        }
        std::string draft_json;
        if (body.empty()) {
            draft_json = "null";
        } else {
            draft_json = "{\"@type\":\"draftMessage\",\"reply_to\":null,\"date\":0"
                    ",\"content\":{\"@type\":\"draftMessageContentText\",\"text\":"
                    + formatted_text_json(body) + ",\"link_preview_options\":null}}";
        }
        td_send_json(api, client, "{\"@type\":\"setChatDraftMessage\",\"chat_id\":" + parts[1]
                + ",\"topic_id\":null,\"draft_message\":" + draft_json
                + ",\"@extra\":\"draft:" + parts[1] + "\"}");
        write_stdout_line("OK draft64");
    } else if (cmd == "contacts") {
        td_send_json(api, client, "{\"@type\":\"getContacts\",\"@extra\":\"contacts_list\"}");
        write_stdout_line("OK contacts");
    } else if (cmd == "import64" && parts.size() >= 2) {
        std::string payload;
        if (!base64_decode(parts[1], &payload)) {
            write_stdout_line("ERR import64 bad_base64");
            return;
        }
        const std::vector<std::string> entries = json_objects_from_array(payload);
        std::string contacts = "[";
        int count = 0;
        for (size_t i = 0; i < entries.size(); ++i) {
            const std::string phone = json_string_value(entries[i], "p");
            if (phone.empty()) {
                continue;
            }
            if (count > 0) {
                contacts += ",";
            }
            contacts += "{\"@type\":\"importedContact\",\"phone_number\":\"" + json_escape(phone)
                    + "\",\"first_name\":\"" + json_escape(json_string_value(entries[i], "f"))
                    + "\",\"last_name\":\"" + json_escape(json_string_value(entries[i], "l"))
                    + "\",\"note\":null}";
            ++count;
        }
        contacts += "]";
        if (count == 0) {
            write_stdout_line("ERR import64 no_contacts");
            return;
        }
        td_send_json(api, client, "{\"@type\":\"importContacts\",\"contacts\":" + contacts
                + ",\"@extra\":\"import_contacts\"}");
        write_stdout_line("OK import64 count=" + std::to_string(count));
    } else if (cmd == "open_user" && parts.size() >= 2) {
        g_deleted_chat_ids.erase(atoll(parts[1].c_str()));  // private chat id == user id
        td_send_json(api, client, "{\"@type\":\"createPrivateChat\",\"user_id\":" + parts[1]
                + ",\"force\":false,\"@extra\":\"open_user:" + parts[1] + "\"}");
        write_stdout_line("OK open_user");
    } else if (cmd == "create_group64" && parts.size() >= 2) {
        std::string title;
        if (!base64_decode(parts[1], &title)) {
            write_stdout_line("ERR create_group64 bad_base64");
            return;
        }
        std::vector<long long> member_ids;
        if (parts.size() >= 3) {
            const std::vector<std::string> ids = split_char(parts[2], ',');
            for (size_t i = 0; i < ids.size(); ++i) {
                const long long member = atoll(ids[i].c_str());
                if (member != 0) {
                    member_ids.push_back(member);
                }
            }
        }
        if (member_ids.empty()) {
            // Basic groups need at least one member; a member-less group is
            // created as a plain (non-channel) supergroup instead.
            td_send_json(api, client, "{\"@type\":\"createNewSupergroupChat\",\"title\":\"" + json_escape(title)
                    + "\",\"is_forum\":false,\"is_channel\":false,\"description\":\"\",\"location\":null"
                    + ",\"message_auto_delete_time\":0,\"for_import\":false,\"@extra\":\"create_chat:group\"}");
        } else {
            std::string id_list = "[";
            for (size_t i = 0; i < member_ids.size(); ++i) {
                if (i > 0) {
                    id_list += ",";
                }
                id_list += std::to_string(member_ids[i]);
            }
            id_list += "]";
            td_send_json(api, client, "{\"@type\":\"createNewBasicGroupChat\",\"user_ids\":" + id_list
                    + ",\"title\":\"" + json_escape(title)
                    + "\",\"message_auto_delete_time\":0,\"@extra\":\"create_chat:group\"}");
        }
        write_stdout_line("OK create_group64");
    } else if (cmd == "create_channel64" && parts.size() >= 2) {
        std::string title;
        if (!base64_decode(parts[1], &title)) {
            write_stdout_line("ERR create_channel64 bad_base64");
            return;
        }
        td_send_json(api, client, "{\"@type\":\"createNewSupergroupChat\",\"title\":\"" + json_escape(title)
                + "\",\"is_forum\":false,\"is_channel\":true,\"description\":\"\",\"location\":null"
                + ",\"message_auto_delete_time\":0,\"for_import\":false,\"@extra\":\"create_chat:channel\"}");
        write_stdout_line("OK create_channel64");
    } else if (cmd == "create_secret" && parts.size() >= 2) {
        td_send_json(api, client, "{\"@type\":\"createNewSecretChat\",\"user_id\":" + parts[1]
                + ",\"@extra\":\"create_chat:secret\"}");
        write_stdout_line("OK create_secret");
    } else if (cmd == "open_saved") {
        td_send_json(api, client, "{\"@type\":\"getMe\",\"@extra\":\"open_saved_me\"}");
        write_stdout_line("OK open_saved");
    } else if (cmd == "me") {
        td_send_json(api, client, "{\"@type\":\"getMe\",\"@extra\":\"self_info\"}");
        write_stdout_line("OK me");
    } else if (cmd == "user_info" && parts.size() >= 2) {
        td_send_json(api, client, "{\"@type\":\"getUser\",\"user_id\":" + parts[1]
                + ",\"@extra\":\"contact_user:" + parts[1] + "\"}");
        write_stdout_line("OK user_info");
    } else if (cmd == "profile_name64" && parts.size() >= 2) {
        std::string first;
        std::string last;
        if (!base64_decode(parts[1], &first)) {
            write_stdout_line("ERR profile_name64 bad_base64");
            return;
        }
        if (parts.size() >= 3) {
            base64_decode(parts[2], &last);
        }
        td_send_json(api, client, "{\"@type\":\"setName\",\"first_name\":\"" + json_escape(first)
                + "\",\"last_name\":\"" + json_escape(last) + "\",\"@extra\":\"profile_name\"}");
        write_stdout_line("OK profile_name64");
    } else if (cmd == "profile_bio64" && parts.size() >= 2) {
        std::string bio;
        if (!base64_decode(parts[1], &bio)) {
            write_stdout_line("ERR profile_bio64 bad_base64");
            return;
        }
        td_send_json(api, client, "{\"@type\":\"setBio\",\"bio\":\"" + json_escape(bio)
                + "\",\"@extra\":\"profile_bio\"}");
        write_stdout_line("OK profile_bio64");
    } else if (cmd == "profile_photo64" && parts.size() >= 2) {
        std::string path;
        if (!base64_decode(parts[1], &path)) {
            write_stdout_line("ERR profile_photo64 bad_base64_path");
            return;
        }
        if (!file_exists(path)) {
            write_stdout_line("ERR profile_photo64 no_such_file");
            return;
        }
        td_send_json(api, client, "{\"@type\":\"setProfilePhoto\",\"photo\":"
                + input_profile_photo_local_json(path)
                + ",\"is_public\":false,\"@extra\":\"profile_photo\"}");
        write_stdout_line("OK profile_photo64");
    } else if (cmd == "resolve" && parts.size() >= 2) {
        td_send_json(api, client, "{\"@type\":\"searchPublicChat\",\"username\":\""
                + json_escape(parts[1]) + "\",\"@extra\":\"resolve:" + json_escape(parts[1]) + "\"}");
        write_stdout_line("OK resolve");
    } else if (cmd == "search_server64" && parts.size() >= 3) {
        std::string query;
        if (!base64_decode(parts[2], &query)) {
            write_stdout_line("ERR search_server64 bad_base64_query");
            return;
        }
        if (query.empty()) {
            write_stdout_line("ERR search_server64 empty_query");
            return;
        }
        const int limit = parts.size() >= 4 ? atoi(parts[3].c_str()) : 20;
        emit_event("{\"type\":\"search_begin\",\"req\":\"" + json_escape(parts[1])
                + "\",\"query\":\"" + json_escape(query) + "\"}");
        // Known chats by title (local) + public accounts by username (server);
        // both return "chats" so results merge through the same search: extra.
        td_send_json(api, client, "{\"@type\":\"searchChats\",\"query\":\""
                + json_escape(query) + "\",\"limit\":" + std::to_string(limit > 0 ? limit : 20)
                + ",\"@extra\":\"search:" + json_escape(parts[1]) + "\"}");
        td_send_json(api, client, "{\"@type\":\"searchPublicChats\",\"query\":\""
                + json_escape(query) + "\",\"@extra\":\"search:" + json_escape(parts[1]) + "\"}");
        // Global message-content search across all chats (third section of
        // the search screen).
        td_send_json(api, client, "{\"@type\":\"searchMessages\",\"chat_list\":null,\"query\":\""
                + json_escape(query) + "\",\"offset\":\"\",\"limit\":20,\"filter\":null"
                + ",\"chat_type_filter\":null,\"min_date\":0,\"max_date\":0"
                + ",\"@extra\":\"searchmsg:" + json_escape(parts[1]) + "\"}");
        write_stdout_line("OK search_server64");
    } else if ((cmd == "open" || cmd == "history") && parts.size() >= 2) {
        const long long chat_id = atoll(parts[1].c_str());
        g_deleted_chat_ids.erase(chat_id);  // re-engaging: allow it to list again
        long long anchor_id = 0;
        int limit = 50;
        bool explicit_anchor = false;
        long long thread_message_id = 0;
        if (cmd == "open" && parts.size() >= 3) {
            anchor_id = atoll(parts[2].c_str());
            explicit_anchor = anchor_id > 0;
        } else if (cmd == "history" && parts.size() >= 3) {
            limit = atoi(parts[2].c_str());
        }
        if (cmd == "open" && anchor_id <= 0 && state) {
            std::map<long long, long long>::const_iterator it = state->chat_last_message_ids.find(chat_id);
            if (it != state->chat_last_message_ids.end()) {
                anchor_id = it->second;
            }
            std::map<long long, long long>::const_iterator thread_it = state->chat_last_thread_message_ids.find(chat_id);
            if (thread_it != state->chat_last_thread_message_ids.end()) {
                thread_message_id = thread_it->second;
            }
        }
        td_send_json(api, client, "{\"@type\":\"openChat\",\"chat_id\":" + std::to_string(chat_id)
                + ",\"@extra\":\"open:" + std::to_string(chat_id) + "\"}");
        // Mark the chat read authoritatively from the tracked last message id.
        // The client's model can miss the true latest (e.g. filtered service
        // messages in the Telegram chat), leaving the unread badge stuck.
        if (cmd == "open" && state) {
            std::map<long long, long long>::const_iterator lastIt = state->chat_last_message_ids.find(chat_id);
            if (lastIt != state->chat_last_message_ids.end() && lastIt->second > 0) {
                td_send_json(api, client, "{\"@type\":\"viewMessages\",\"chat_id\":" + std::to_string(chat_id)
                        + ",\"message_ids\":[" + std::to_string(lastIt->second) + "],\"source\":"
                        + message_source_chat_history_json() + ",\"force_read\":true,\"@extra\":\"read:"
                        + std::to_string(chat_id) + "\"}");
            }
        }
        const int effective_limit = limit > 0 ? limit : 50;
        if (cmd == "open" && !explicit_anchor && thread_message_id > 0) {
            request_thread_history(api, client, chat_id, effective_limit, thread_message_id, LLONG_MAX, 0, true, state);
        } else {
            const long long from_message_id = cmd == "open" && !explicit_anchor ? LLONG_MAX : anchor_id;
            request_history(api, client, chat_id, effective_limit, from_message_id, explicit_anchor ? -25 : 0, true, true, state);
        }
        write_stdout_line(cmd == "open" ? "OK open" : "OK history");
    } else if (cmd == "topics" && parts.size() >= 2) {
        const long long chat_id = atoll(parts[1].c_str());
        emit_event("{\"type\":\"forum_topics_begin\",\"chat_id\":" + std::to_string(chat_id) + "}");
        td_send_json(api, client, "{\"@type\":\"getForumTopics\",\"chat_id\":" + std::to_string(chat_id)
                + ",\"query\":\"\",\"offset_date\":0,\"offset_message_id\":0,\"offset_forum_topic_id\":0"
                + ",\"limit\":50,\"@extra\":\"topics:" + std::to_string(chat_id) + "\"}");
        write_stdout_line("OK topics");
    } else if (cmd == "open_topic" && parts.size() >= 3) {
        const long long chat_id = atoll(parts[1].c_str());
        const int forum_topic_id = atoi(parts[2].c_str());
        const int limit = parts.size() >= 4 ? atoi(parts[3].c_str()) : 50;
        td_send_json(api, client, "{\"@type\":\"openChat\",\"chat_id\":" + std::to_string(chat_id)
                + ",\"@extra\":\"open:" + std::to_string(chat_id) + "\"}");
        request_forum_history(api, client, chat_id, limit > 0 ? limit : 50, forum_topic_id, LLONG_MAX, 0, true, state);
        write_stdout_line("OK open_topic");
    } else if (cmd == "history_more" && parts.size() >= 3) {
        const long long chat_id = atoll(parts[1].c_str());
        const long long from_id = atoll(parts[2].c_str());
        const int limit = parts.size() >= 4 ? atoi(parts[3].c_str()) : 50;
        request_history(api, client, chat_id, limit > 0 ? limit : 50, from_id, 0, false, false, state);
        write_stdout_line("OK history_more");
    } else if (cmd == "history_topic_more" && parts.size() >= 4) {
        const long long chat_id = atoll(parts[1].c_str());
        const int forum_topic_id = atoi(parts[2].c_str());
        const long long from_id = atoll(parts[3].c_str());
        const int limit = parts.size() >= 5 ? atoi(parts[4].c_str()) : 50;
        request_forum_history(api, client, chat_id, limit > 0 ? limit : 50, forum_topic_id, from_id, 0, false, state);
        write_stdout_line("OK history_topic_more");
    } else if (cmd == "history_jump" && parts.size() >= 3) {
        const long long chat_id = atoll(parts[1].c_str());
        const long long message_id = atoll(parts[2].c_str());
        const int before = parts.size() >= 4 ? atoi(parts[3].c_str()) : -25;
        const int after = parts.size() >= 5 ? atoi(parts[4].c_str()) : 25;
        const int limit = before + after > 0 ? before + after : 50;
        request_history(api, client, chat_id, limit, message_id, before, true, true, state);
        write_stdout_line("OK history_jump");
    } else if (cmd == "close" && parts.size() >= 2) {
        td_send_json(api, client, "{\"@type\":\"closeChat\",\"chat_id\":" + parts[1]
                + ",\"@extra\":\"close:" + parts[1] + "\"}");
        write_stdout_line("OK close");
    } else if (cmd == "send64" && (parts.size() == 3 || parts.size() == 4)) {
        const long long chat_id = atoll(parts[1].c_str());
        const bool has_reply = parts.size() == 4;
        const long long reply_id = has_reply ? atoll(parts[2].c_str()) : 0;
        const std::string b64 = has_reply ? parts[3] : parts[2];
        std::string body;
        if (!base64_decode(b64, &body)) {
            write_stdout_line("ERR send64 bad_base64");
            return;
        }
        std::string request = "{\"@type\":\"sendMessage\",\"chat_id\":" + std::to_string(chat_id)
                + ",\"message_thread_id\":0,\"reply_to\":" + reply_to_json(reply_id)
                + ",\"options\":null,\"reply_markup\":null"
                + ",\"input_message_content\":{\"@type\":\"inputMessageText\",\"text\":"
                + formatted_text_json(body) + ",\"disable_web_page_preview\":false,\"clear_draft\":false}"
                + ",\"@extra\":\"send:" + std::to_string(chat_id) + "\"}";
        td_send_json(api, client, request);
        write_stdout_line("OK send64");
    } else if (cmd == "send64topic" && (parts.size() == 4 || parts.size() == 5)) {
        const long long chat_id = atoll(parts[1].c_str());
        const int forum_topic_id = atoi(parts[2].c_str());
        const bool has_reply = parts.size() == 5;
        const long long reply_id = has_reply ? atoll(parts[3].c_str()) : 0;
        const std::string b64 = has_reply ? parts[4] : parts[3];
        std::string body;
        if (!base64_decode(b64, &body)) {
            write_stdout_line("ERR send64topic bad_base64");
            return;
        }
        std::string request = "{\"@type\":\"sendMessage\",\"chat_id\":" + std::to_string(chat_id)
                + ",\"topic_id\":" + forum_topic_json(forum_topic_id)
                + ",\"reply_to\":" + reply_to_json(reply_id)
                + ",\"options\":null,\"reply_markup\":null"
                + ",\"input_message_content\":{\"@type\":\"inputMessageText\",\"text\":"
                + formatted_text_json(body) + ",\"disable_web_page_preview\":false,\"clear_draft\":false}"
                + ",\"@extra\":\"send:" + std::to_string(chat_id) + "\"}";
        td_send_json(api, client, request);
        write_stdout_line("OK send64topic");
    } else if (cmd == "send" && parts.size() >= 3) {
        const long long chat_id = atoll(parts[1].c_str());
        const std::string body = words_after_index(line, 2);
        if (body.empty()) {
            write_stdout_line("ERR usage send <chat_id> <text>");
            return;
        }
        td_send_json(api, client, "{\"@type\":\"sendMessage\",\"chat_id\":" + std::to_string(chat_id)
                + ",\"message_thread_id\":0,\"reply_to\":null,\"options\":null,\"reply_markup\":null"
                + ",\"input_message_content\":{\"@type\":\"inputMessageText\",\"text\":"
                + formatted_text_json(body) + ",\"disable_web_page_preview\":false,\"clear_draft\":false}"
                + ",\"@extra\":\"send:" + std::to_string(chat_id) + "\"}");
        write_stdout_line("OK send");
    } else if (cmd == "sendphoto64" && parts.size() >= 3) {
        const long long chat_id = atoll(parts[1].c_str());
        long long reply_id = 0;
        size_t path_index = 2;
        parse_optional_reply_arg(parts, 2, &reply_id, &path_index);
        if (path_index >= parts.size()) {
            write_stdout_line("ERR usage sendphoto64 <chat_id> [reply_to_message_id] <base64_utf8_path> [base64_utf8_caption]");
            return;
        }
        std::string path;
        std::string caption;
        if (!base64_decode(parts[path_index], &path)) {
            write_stdout_line("ERR sendphoto64 bad_base64_path");
            return;
        }
        if (path_index + 1 < parts.size() && !base64_decode(parts[path_index + 1], &caption)) {
            write_stdout_line("ERR sendphoto64 bad_base64_caption");
            return;
        }
        if (!file_exists(path)) {
            write_stdout_line("ERR sendphoto64 no_such_file");
            return;
        }
        td_send_json(api, client, "{\"@type\":\"sendMessage\",\"chat_id\":" + std::to_string(chat_id)
                + ",\"message_thread_id\":0,\"reply_to\":" + reply_to_json(reply_id)
                + ",\"options\":null,\"reply_markup\":null"
                + ",\"input_message_content\":{\"@type\":\"inputMessagePhoto\",\"photo\":"
                + input_photo_local_json(path) + ",\"caption\":" + formatted_text_json(caption)
                + ",\"show_caption_above_media\":false,\"self_destruct_type\":null,\"has_spoiler\":false}"
                + ",\"@extra\":\"send:" + std::to_string(chat_id) + "\"}");
        write_stdout_line("OK sendphoto64");
    } else if (cmd == "sendphotoalbum64" && parts.size() >= 3) {
        const long long chat_id = atoll(parts[1].c_str());
        const std::vector<std::string> encoded_paths = split_char(parts[2], ',');
        std::vector<std::string> paths;
        for (size_t i = 0; i < encoded_paths.size() && i < 10; ++i) {
            if (encoded_paths[i].empty()) {
                continue;
            }
            std::string path;
            if (!base64_decode(encoded_paths[i], &path)) {
                write_stdout_line("ERR sendphotoalbum64 bad_base64_path");
                return;
            }
            if (!file_exists(path)) {
                write_stdout_line("ERR sendphotoalbum64 no_such_file");
                return;
            }
            paths.push_back(path);
        }
        if (paths.size() < 2) {
            write_stdout_line("ERR sendphotoalbum64 need_2_to_10_photos");
            return;
        }
        std::string caption;
        if (parts.size() >= 4 && !base64_decode(parts[3], &caption)) {
            write_stdout_line("ERR sendphotoalbum64 bad_base64_caption");
            return;
        }

        std::string contents = "[";
        for (size_t i = 0; i < paths.size(); ++i) {
            if (i > 0) {
                contents += ",";
            }
            contents += "{\"@type\":\"inputMessagePhoto\",\"photo\":";
            contents += input_photo_local_json(paths[i]);
            contents += ",\"caption\":";
            contents += formatted_text_json(i == 0 ? caption : "");
            contents += ",\"show_caption_above_media\":false,\"self_destruct_type\":null,\"has_spoiler\":false}";
        }
        contents += "]";

        td_send_json(api, client, "{\"@type\":\"sendMessageAlbum\",\"chat_id\":" + std::to_string(chat_id)
                + ",\"topic_id\":null,\"message_thread_id\":0,\"reply_to\":null,\"options\":null"
                + ",\"input_message_contents\":" + contents
                + ",\"@extra\":\"sendalbum:" + std::to_string(chat_id) + "\"}");
        write_stdout_line("OK sendphotoalbum64");
    } else if (cmd == "sendfile64" && parts.size() >= 3) {
        const long long chat_id = atoll(parts[1].c_str());
        long long reply_id = 0;
        size_t path_index = 2;
        parse_optional_reply_arg(parts, 2, &reply_id, &path_index);
        if (path_index >= parts.size()) {
            write_stdout_line("ERR usage sendfile64 <chat_id> [reply_to_message_id] <base64_utf8_path> [base64_utf8_caption]");
            return;
        }
        std::string path;
        std::string caption;
        if (!base64_decode(parts[path_index], &path)) {
            write_stdout_line("ERR sendfile64 bad_base64_path");
            return;
        }
        if (path_index + 1 < parts.size() && !base64_decode(parts[path_index + 1], &caption)) {
            write_stdout_line("ERR sendfile64 bad_base64_caption");
            return;
        }
        if (!file_exists(path)) {
            write_stdout_line("ERR sendfile64 no_such_file");
            return;
        }
        td_send_json(api, client, "{\"@type\":\"sendMessage\",\"chat_id\":" + std::to_string(chat_id)
                + ",\"message_thread_id\":0,\"reply_to\":" + reply_to_json(reply_id)
                + ",\"options\":null,\"reply_markup\":null"
                + ",\"input_message_content\":{\"@type\":\"inputMessageDocument\",\"document\":"
                + input_document_local_json(path) + ",\"caption\":" + formatted_text_json(caption) + "}"
                + ",\"@extra\":\"send:" + std::to_string(chat_id) + "\"}");
        write_stdout_line("OK sendfile64");
    } else if (cmd == "sendvideo64" && parts.size() >= 3) {
        const long long chat_id = atoll(parts[1].c_str());
        long long reply_id = 0;
        size_t path_index = 2;
        parse_optional_reply_arg(parts, 2, &reply_id, &path_index);
        if (path_index >= parts.size()) {
            write_stdout_line("ERR usage sendvideo64 <chat_id> [reply_to_message_id] <base64_utf8_path> [base64_utf8_caption]");
            return;
        }
        std::string path;
        std::string caption;
        if (!base64_decode(parts[path_index], &path)) {
            write_stdout_line("ERR sendvideo64 bad_base64_path");
            return;
        }
        if (path_index + 1 < parts.size() && !base64_decode(parts[path_index + 1], &caption)) {
            write_stdout_line("ERR sendvideo64 bad_base64_caption");
            return;
        }
        if (!file_exists(path)) {
            write_stdout_line("ERR sendvideo64 no_such_file");
            return;
        }
        td_send_json(api, client, "{\"@type\":\"sendMessage\",\"chat_id\":" + std::to_string(chat_id)
                + ",\"message_thread_id\":0,\"reply_to\":" + reply_to_json(reply_id)
                + ",\"options\":null,\"reply_markup\":null"
                + ",\"input_message_content\":{\"@type\":\"inputMessageVideo\",\"video\":"
                + input_video_local_json(path) + ",\"caption\":" + formatted_text_json(caption)
                + ",\"show_caption_above_media\":false,\"self_destruct_type\":null,\"has_spoiler\":false}"
                + ",\"@extra\":\"send:" + std::to_string(chat_id) + "\"}");
        write_stdout_line("OK sendvideo64");
    } else if (cmd == "sendvoice64" && (parts.size() == 4 || parts.size() == 5)) {
        const long long chat_id = atoll(parts[1].c_str());
        long long reply_id = 0;
        size_t path_index = 2;
        parse_optional_reply_arg(parts, 2, &reply_id, &path_index);
        if (path_index + 1 >= parts.size()) {
            write_stdout_line("ERR usage sendvoice64 <chat_id> [reply_to_message_id] <base64_utf8_path> <duration_sec>");
            return;
        }
        std::string path;
        if (!base64_decode(parts[path_index], &path)) {
            write_stdout_line("ERR sendvoice64 bad_base64_path");
            return;
        }
        const int duration = atoi(parts[path_index + 1].c_str());
        if (duration < 0) {
            write_stdout_line("ERR sendvoice64 bad_duration");
            return;
        }
        if (!file_exists(path)) {
            write_stdout_line("ERR sendvoice64 no_such_file");
            return;
        }
        td_send_json(api, client, "{\"@type\":\"sendMessage\",\"chat_id\":" + std::to_string(chat_id)
                + ",\"message_thread_id\":0,\"reply_to\":" + reply_to_json(reply_id)
                + ",\"options\":null,\"reply_markup\":null"
                + ",\"input_message_content\":{\"@type\":\"inputMessageVoiceNote\",\"voice_note\":{\"@type\":\"inputFileLocal\",\"path\":\""
                + json_escape(path) + "\"},\"duration\":" + std::to_string(duration)
                + ",\"waveform\":\"\",\"caption\":" + formatted_text_json("")
                + ",\"self_destruct_type\":null}"
                + ",\"@extra\":\"send:" + std::to_string(chat_id) + "\"}");
        write_stdout_line("OK sendvoice64");
    } else if (cmd == "sendvideonote64" && (parts.size() == 3 || parts.size() == 4)) {
        const long long chat_id = atoll(parts[1].c_str());
        long long reply_id = 0;
        size_t path_index = 2;
        parse_optional_reply_arg(parts, 2, &reply_id, &path_index);
        if (path_index >= parts.size()) {
            write_stdout_line("ERR usage sendvideonote64 <chat_id> [reply_to_message_id] <base64_utf8_path>");
            return;
        }
        std::string path;
        if (!base64_decode(parts[path_index], &path)) {
            write_stdout_line("ERR sendvideonote64 bad_base64_path");
            return;
        }
        if (!file_exists(path)) {
            write_stdout_line("ERR sendvideonote64 no_such_file");
            return;
        }
        td_send_json(api, client, "{\"@type\":\"sendMessage\",\"chat_id\":" + std::to_string(chat_id)
                + ",\"message_thread_id\":0,\"reply_to\":" + reply_to_json(reply_id)
                + ",\"options\":null,\"reply_markup\":null"
                + ",\"input_message_content\":{\"@type\":\"inputMessageVideoNote\",\"video_note\":{\"@type\":\"inputFileLocal\",\"path\":\""
                + json_escape(path) + "\"},\"thumbnail\":null,\"duration\":0,\"length\":0,\"self_destruct_type\":null}"
                + ",\"@extra\":\"send:" + std::to_string(chat_id) + "\"}");
        write_stdout_line("OK sendvideonote64");
    } else if (cmd == "downloadp" && parts.size() >= 2) {
        const long long file_id = atoll(parts[1].c_str());
        td_send_json(api, client, "{\"@type\":\"downloadFile\",\"file_id\":" + std::to_string(file_id)
                + ",\"priority\":1,\"offset\":0,\"limit\":0,\"synchronous\":false,\"@extra\":\"download:"
                + std::to_string(file_id) + "\"}");
        write_stdout_line("OK downloadp");
    } else if (cmd == "download" && parts.size() >= 2) {
        const long long file_id = atoll(parts[1].c_str());
        td_send_json(api, client, "{\"@type\":\"downloadFile\",\"file_id\":" + std::to_string(file_id)
                + ",\"priority\":32,\"offset\":0,\"limit\":0,\"synchronous\":false,\"@extra\":\"download:"
                + std::to_string(file_id) + "\"}");
        write_stdout_line("OK download");
    } else if (cmd == "chat_info" && parts.size() >= 2) {
        td_send_json(api, client, "{\"@type\":\"getChat\",\"chat_id\":" + parts[1] + ",\"@extra\":\"chat_info\"}");
        write_stdout_line("OK chat_info");
    } else if (cmd == "pinned_list" && parts.size() >= 2) {
        const long long chat_id = atoll(parts[1].c_str());
        const int limit = parts.size() >= 3 ? atoi(parts[2].c_str()) : 20;
        emit_event("{\"type\":\"pinned_list_begin\",\"chat_id\":" + std::to_string(chat_id) + "}");
        td_send_json(api, client, "{\"@type\":\"searchChatMessages\",\"chat_id\":" + std::to_string(chat_id)
                + ",\"query\":\"\",\"sender_id\":null,\"from_message_id\":0,\"offset\":0,\"limit\":"
                + std::to_string(limit > 0 ? limit : 20)
                + ",\"filter\":{\"@type\":\"searchMessagesFilterPinned\"},\"@extra\":\"pinned_list:"
                + std::to_string(chat_id) + "\"}");
        write_stdout_line("OK pinned_list");
    } else if (cmd == "clear_history" && parts.size() >= 2) {
        td_send_json(api, client, "{\"@type\":\"deleteChatHistory\",\"chat_id\":" + parts[1]
                + ",\"remove_from_chat_list\":false,\"revoke\":true,\"@extra\":\"clear_history:" + parts[1] + "\"}");
        write_stdout_line("OK clear_history");
    } else if (cmd == "join" && parts.size() >= 2) {
        td_send_json(api, client, "{\"@type\":\"joinChat\",\"chat_id\":" + parts[1] + ",\"@extra\":\"join:" + parts[1] + "\"}");
        write_stdout_line("OK join");
    } else if (cmd == "read" && parts.size() >= 3) {
        // "read <chat> <msg> topic" marks forum-topic history viewed — with
        // the plain chat-history source TDLib does not clear topic unread.
        const bool topic_read = parts.size() >= 4 && parts[3] == "topic";
        const std::string source = topic_read
                ? std::string("{\"@type\":\"messageSourceForumTopicHistory\"}")
                : message_source_chat_history_json();
        td_send_json(api, client, "{\"@type\":\"viewMessages\",\"chat_id\":" + parts[1]
                + ",\"message_ids\":[" + parts[2] + "],\"source\":" + source
                + ",\"force_read\":true,\"@extra\":\"read:" + parts[1] + "\"}");
        write_stdout_line("OK read");
    } else if (cmd == "callback64" && parts.size() >= 4) {
        // Inline callback button tap: parts[3] is the button's base64 payload
        // bytes; forward them to the bot and relay the answer back.
        const std::string chat_id = parts[1];
        const std::string message_id = parts[2];
        td_send_json(api, client, "{\"@type\":\"getCallbackQueryAnswer\",\"chat_id\":" + chat_id
                + ",\"message_id\":" + message_id
                + ",\"payload\":{\"@type\":\"callbackQueryPayloadData\",\"data\":\"" + json_escape(parts[3])
                + "\"},\"@extra\":\"cbq:" + chat_id + ":" + message_id + "\"}");
        write_stdout_line("OK callback64");
    } else if (cmd == "delete_chat" && parts.size() >= 2) {
        const long long del_chat_id = atoll(parts[1].c_str());
        std::map<long long, long long>::const_iterator secretIt = g_chat_secret_ids.find(del_chat_id);
        // Flags after the id: "secret" marks a secret chat (the client always
        // knows the type; the wrapper's own map may not be populated yet) and
        // "keep" deletes only our copy (revoke:false) for 1:1 chats.
        bool secret_hint = false;
        bool keep_for_peer = false;
        for (size_t p = 2; p < parts.size(); ++p) {
            if (parts[p] == "secret") {
                secret_hint = true;
            } else if (parts[p] == "keep") {
                keep_for_peer = true;
            }
        }
        const bool is_secret = secretIt != g_chat_secret_ids.end() || secret_hint;
        if (is_secret) {
            // Secret chats: close first (if we know the secret_chat_id), then
            // deleteChat — deleteChatHistory only clears messages and TDLib
            // keeps re-listing the chat on every sync (verified on device:
            // "deleted" secret chats came back after each app restart).
            if (secretIt != g_chat_secret_ids.end()) {
                td_send_json(api, client, "{\"@type\":\"closeSecretChat\",\"secret_chat_id\":"
                        + std::to_string(secretIt->second) + ",\"@extra\":\"close_secret:"
                        + parts[1] + "\"}");
            }
            td_send_json(api, client, "{\"@type\":\"deleteChat\",\"chat_id\":" + parts[1]
                    + ",\"@extra\":\"delete_chat:" + parts[1] + "\"}");
        } else {
            td_send_json(api, client, "{\"@type\":\"deleteChatHistory\",\"chat_id\":" + parts[1]
                    + ",\"remove_from_chat_list\":true,\"revoke\":" + (keep_for_peer ? "false" : "true")
                    + ",\"@extra\":\"delete_chat:" + parts[1] + "\"}");
        }
        g_deleted_chat_ids.insert(del_chat_id);
        log_line("delete_chat id=%lld secret=%d keep=%d", del_chat_id, is_secret ? 1 : 0, keep_for_peer ? 1 : 0);
        emit_event("{\"type\":\"chat_deleted\",\"chat_id\":" + parts[1] + "}");
        write_stdout_line("OK delete_chat");
    } else if (cmd == "leave" && parts.size() >= 2) {
        g_deleted_chat_ids.insert(atoll(parts[1].c_str()));
        td_send_json(api, client, "{\"@type\":\"leaveChat\",\"chat_id\":" + parts[1] + ",\"@extra\":\"leave:" + parts[1] + "\"}");
        // Leaving alone keeps the chat (and its history) in the list and it
        // pops back on the next message; drop it like the official clients'
        // "delete and leave" does. revoke=false: only our copy goes away.
        td_send_json(api, client, "{\"@type\":\"deleteChatHistory\",\"chat_id\":" + parts[1]
                + ",\"remove_from_chat_list\":true,\"revoke\":false,\"@extra\":\"leave_delete:" + parts[1] + "\"}");
        write_stdout_line("OK leave");
    } else if (cmd == "mute_toggle" && parts.size() >= 2) {
        td_send_json(api, client, "{\"@type\":\"getChat\",\"chat_id\":" + parts[1] + ",\"@extra\":\"mute_toggle:" + parts[1] + "\"}");
        write_stdout_line("OK mute_toggle");
    } else if (cmd == "forward" && parts.size() >= 4) {
        const std::string ids = json_i64_array_from_parts(parts, 3);
        td_send_json(api, client, "{\"@type\":\"forwardMessages\",\"chat_id\":" + parts[1]
                + ",\"message_thread_id\":0,\"from_chat_id\":" + parts[2]
                + ",\"message_ids\":" + ids
                + ",\"options\":null,\"send_copy\":false,\"remove_caption\":false,\"@extra\":\"forward:" + parts[1] + "\"}");
        write_stdout_line("OK forward");
    } else if ((cmd == "pin" || cmd == "unpin") && parts.size() >= 3) {
        if (cmd == "pin") {
            td_send_json(api, client, "{\"@type\":\"pinChatMessage\",\"chat_id\":" + parts[1]
                    + ",\"message_id\":" + parts[2]
                    + ",\"disable_notification\":true,\"only_for_self\":false"
                    + ",\"@extra\":\"pin:" + parts[1] + "\"}");
        } else {
            td_send_json(api, client, "{\"@type\":\"unpinChatMessage\",\"chat_id\":" + parts[1]
                    + ",\"message_id\":" + parts[2]
                    + ",\"@extra\":\"pin:" + parts[1] + "\"}");
        }
        request_pinned_message(api, client, atoll(parts[1].c_str()));
        write_stdout_line(cmd == "pin" ? "OK pin" : "OK unpin");
    } else if (cmd == "delete" && parts.size() >= 4) {
        const bool revoke = lower_ascii(parts[2]) == "all";
        const std::string ids = json_i64_array_from_parts(parts, 3);
        td_send_json(api, client, "{\"@type\":\"deleteMessages\",\"chat_id\":" + parts[1]
                + ",\"message_ids\":" + ids
                + ",\"revoke\":" + (revoke ? "true" : "false")
                + ",\"@extra\":\"delete:" + parts[1] + ":" + parts[2] + "\"}");
        write_stdout_line("OK delete");
    } else if (cmd == "react64" && parts.size() >= 5) {
        std::string emoji;
        if (!base64_decode(parts[3], &emoji)) {
            write_stdout_line("ERR react64 bad_base64");
            return;
        }
        const bool remove = lower_ascii(parts[4]) == "remove";
        td_send_json(api, client, std::string("{\"@type\":\"") + (remove ? "removeMessageReaction" : "addMessageReaction")
                + "\",\"chat_id\":" + parts[1]
                + ",\"message_id\":" + parts[2]
                + ",\"reaction_type\":" + reaction_type_emoji_json(emoji)
                + (remove ? "" : ",\"is_big\":false,\"update_recent_reactions\":true")
                + ",\"@extra\":\"react:" + parts[1] + ":" + parts[2] + "\"}");
        write_stdout_line("OK react64");
    } else if (cmd == "react" && parts.size() >= 5) {
        const bool remove = lower_ascii(parts[4]) == "remove";
        td_send_json(api, client, std::string("{\"@type\":\"") + (remove ? "removeMessageReaction" : "addMessageReaction")
                + "\",\"chat_id\":" + parts[1]
                + ",\"message_id\":" + parts[2]
                + ",\"reaction_type\":" + reaction_type_emoji_json(parts[3])
                + (remove ? "" : ",\"is_big\":false,\"update_recent_reactions\":true")
                + ",\"@extra\":\"react:" + parts[1] + ":" + parts[2] + ":" + json_escape(parts[4]) + "\"}");
        write_stdout_line("OK react");
    } else if (cmd == "props" && parts.size() >= 3) {
        td_send_json(api, client, "{\"@type\":\"getMessageProperties\",\"chat_id\":" + parts[1]
                + ",\"message_id\":" + parts[2] + ",\"@extra\":\"props:" + parts[1] + ":" + parts[2] + "\"}");
        write_stdout_line("OK props");
    } else if (cmd == "edit64" && parts.size() >= 4) {
        std::string body;
        if (!base64_decode(parts[3], &body)) {
            write_stdout_line("ERR edit64 bad_base64");
            return;
        }
        td_send_json(api, client, "{\"@type\":\"editMessageText\",\"chat_id\":" + parts[1]
                + ",\"message_id\":" + parts[2]
                + ",\"reply_markup\":null,\"input_message_content\":{\"@type\":\"inputMessageText\",\"text\":"
                + formatted_text_json(body)
                + ",\"disable_web_page_preview\":false,\"clear_draft\":false},\"@extra\":\"edit:" + parts[1] + ":" + parts[2] + "\"}");
        write_stdout_line("OK edit64");
    } else if (cmd == "call_start" || cmd == "call_accept" || cmd == "call_mute" || cmd == "call_discard") {
        write_stdout_line("ERR unsupported voip_disabled");
    } else if (cmd == "register_simple_push") {
        write_stdout_line("ERR unknown_command register_simple_push");
    } else {
        write_stdout_line("ERR unknown_command " + cmd);
    }
}

bool read_stdin_lines(std::string *buffer, std::vector<std::string> *lines, bool *running)
{
    fd_set rfds;
    FD_ZERO(&rfds);
    FD_SET(STDIN_FILENO, &rfds);
    struct timeval tv;
    tv.tv_sec = 0;
    tv.tv_usec = 0;
    int ready = select(STDIN_FILENO + 1, &rfds, 0, 0, &tv);
    if (ready <= 0 || !FD_ISSET(STDIN_FILENO, &rfds)) {
        return false;
    }

    char tmp[512];
    ssize_t n = read(STDIN_FILENO, tmp, sizeof(tmp));
    if (n == 0) {
        *running = false;
        return false;
    }
    if (n < 0) {
        if (errno != EAGAIN && errno != EINTR) {
            *running = false;
        }
        return false;
    }

    buffer->append(tmp, static_cast<size_t>(n));
    size_t newline = std::string::npos;
    while ((newline = buffer->find('\n')) != std::string::npos) {
        std::string line = buffer->substr(0, newline);
        if (!line.empty() && line[line.size() - 1] == '\r') {
            line.erase(line.size() - 1);
        }
        lines->push_back(line);
        buffer->erase(0, newline + 1);
    }
    return true;
}

int run_smoke(int argc, char **argv)
{
    const char *tdlib_path = 0;
    char cwd[512];
    char now[64];

    g_log_path = argc > 1 && argv[1] && argv[1][0] ? argv[1] : kDefaultLogPath;
    tdlib_path = argc > 2 && argv[2] && argv[2][0] ? argv[2] : getenv("TDLIB_WRAPPER_TDLIB_PATH");
    if (!tdlib_path || !tdlib_path[0]) {
        tdlib_path = kDefaultTdlibPath;
    }

    reset_log_files();
    time_t t = time(0);
    struct tm *tm_now = localtime(&t);
    if (tm_now) {
        strftime(now, sizeof(now), "%Y-%m-%d %H:%M:%S", tm_now);
    } else {
        snprintf(now, sizeof(now), "unknown-time");
    }

    log_line("TGXBB10 tdlib_wrapper smoke");
    log_line("time: %s", now);
    log_line("build: %s %s", __DATE__, __TIME__);
    log_line("cwd: %s", getcwd(cwd, sizeof(cwd)) ? cwd : "(unknown)");
    log_line("log: %s", g_log_path);
    log_line("export log: %s", kExportLogPath);

    TdApi api;
    if (!load_tdlib(tdlib_path, &api, false)) {
        log_line("RESULT: FAIL_TDLIB_DLOPEN");
        return 2;
    }

    if (api.set_log_verbosity_level) {
        api.set_log_verbosity_level(0);
        log_line("td_set_log_verbosity_level(0): ok");
    }

    void *client = api.create();
    if (!client) {
        log_line("td_json_client_create: null");
        log_line("RESULT: FAIL_TDLIB_CREATE");
        return 4;
    }
    log_line("td_json_client_create: ok");
    configure_tdlib_internal_logging(&api, client);

    const char *result = api.execute(client, "{\"@type\":\"getOption\",\"name\":\"version\"}");
    log_line("td_json_client_execute getOption(version): %s", result ? result : "(null)");

    api.destroy(client);
    log_line("td_json_client_destroy: ok");
    log_line("RESULT: PASS_TDLIB_CREATE");
    return 0;
}

int run_backend_lite(int argc, char **argv)
{
    const char *tdlib_path = argc > 2 && argv[2] && argv[2][0] ? argv[2] : getenv("TDLIB_WRAPPER_TDLIB_PATH");
    if (!tdlib_path || !tdlib_path[0]) {
        tdlib_path = kDefaultTdlibPath;
    }
    g_log_path = getenv("TDLIB_WRAPPER_LOG_FILE");
    if (!g_log_path || !g_log_path[0]) {
        g_log_path = kDefaultLogPath;
    }
    g_events_path = getenv("BACKEND_EVENTS_FILE");

    reset_log_files();
    log_line("TGXBB10 tdlib_wrapper backend-lite");
    log_line("events: %s", g_events_path && g_events_path[0] ? g_events_path : "(stdout only)");

    if (!host_app_allowed(argc, argv)) {
        log_line("RESULT: FAIL_UNAUTHORIZED_HOST_APP");
        return 13;
    }

    TdApi api;
    if (!load_tdlib(tdlib_path, &api, true)) {
        log_line("RESULT: FAIL_TDLIB_SYMBOLS");
        return 3;
    }
    if (api.set_log_verbosity_level) {
        api.set_log_verbosity_level(atoi(env_value("TDLIB_LOG_VERBOSITY", "1").c_str()));
    }

    void *client = api.create();
    if (!client) {
        log_line("td_json_client_create: null");
        return 4;
    }
    configure_tdlib_internal_logging(&api, client);

    write_stdout_line("BACKEND_READY");
    emit_event("{\"type\":\"backend_ready\",\"backend\":\"tdlib_wrapper\",\"mode\":\"backend-lite\"}");
    td_send_json(&api, client, "{\"@type\":\"getAuthorizationState\",\"@extra\":\"state\"}");

    bool running = true;
    std::string stdin_buffer;
    WrapperState state;
    time_t last_command_time = time(0);
    while (running) {
        std::vector<std::string> lines;
        if (read_stdin_lines(&stdin_buffer, &lines, &running)) {
            last_command_time = time(0);
        }
        for (size_t i = 0; i < lines.size(); ++i) {
            handle_command(&api, client, &state, lines[i], &running);
        }

        // receive() returns early when TDLib has an update; the timeout only
        // bounds how long a newly written stdin command can wait, so back off
        // when the UI has been quiet to cut idle wakeups (battery)
        const bool recently_commanded = time(0) - last_command_time < 15;
        const char *received = api.receive(client, recently_commanded ? 0.05 : 0.5);
        if (received && received[0]) {
            process_td_json(&api, client, &state, received);
        }
    }

    api.destroy(client);
    log_line("td_json_client_destroy: ok");
    return 0;
}

} // namespace

// ---------------------------------------------------------------------------
// Headless push daemon (--push-daemon)
//
// Long-polls the private VPS push relay with the same HMAC wire format the
// Cascades app uses, entirely without Qt, so it can run on a rooted device
// while the UI app is closed. See docs/VPS_PUSH_DEPLOY.md.
// ---------------------------------------------------------------------------

namespace pushdaemon {

// --- SHA-256 (FIPS 180-4, compact self-contained implementation) -----------

struct Sha256 {
    uint32_t state[8];
    uint64_t bitlen;
    unsigned char buffer[64];
    size_t buffer_len;
};

const uint32_t kSha256K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
};

inline uint32_t rotr32(uint32_t value, unsigned bits)
{
    return (value >> bits) | (value << (32 - bits));
}

void sha256_init(Sha256 *ctx)
{
    ctx->state[0] = 0x6a09e667; ctx->state[1] = 0xbb67ae85;
    ctx->state[2] = 0x3c6ef372; ctx->state[3] = 0xa54ff53a;
    ctx->state[4] = 0x510e527f; ctx->state[5] = 0x9b05688c;
    ctx->state[6] = 0x1f83d9ab; ctx->state[7] = 0x5be0cd19;
    ctx->bitlen = 0;
    ctx->buffer_len = 0;
}

void sha256_transform(Sha256 *ctx, const unsigned char block[64])
{
    uint32_t w[64];
    for (int i = 0; i < 16; ++i) {
        w[i] = (uint32_t(block[i * 4]) << 24) | (uint32_t(block[i * 4 + 1]) << 16)
                | (uint32_t(block[i * 4 + 2]) << 8) | uint32_t(block[i * 4 + 3]);
    }
    for (int i = 16; i < 64; ++i) {
        const uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        const uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = ctx->state[0], b = ctx->state[1], c = ctx->state[2], d = ctx->state[3];
    uint32_t e = ctx->state[4], f = ctx->state[5], g = ctx->state[6], h = ctx->state[7];
    for (int i = 0; i < 64; ++i) {
        const uint32_t s1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        const uint32_t ch = (e & f) ^ (~e & g);
        const uint32_t temp1 = h + s1 + ch + kSha256K[i] + w[i];
        const uint32_t s0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        const uint32_t temp2 = s0 + maj;
        h = g; g = f; f = e; e = d + temp1;
        d = c; c = b; b = a; a = temp1 + temp2;
    }
    ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d;
    ctx->state[4] += e; ctx->state[5] += f; ctx->state[6] += g; ctx->state[7] += h;
}

void sha256_update(Sha256 *ctx, const unsigned char *data, size_t len)
{
    ctx->bitlen += uint64_t(len) * 8;
    while (len > 0) {
        const size_t take = len < (64 - ctx->buffer_len) ? len : (64 - ctx->buffer_len);
        memcpy(ctx->buffer + ctx->buffer_len, data, take);
        ctx->buffer_len += take;
        data += take;
        len -= take;
        if (ctx->buffer_len == 64) {
            sha256_transform(ctx, ctx->buffer);
            ctx->buffer_len = 0;
        }
    }
}

void sha256_final(Sha256 *ctx, unsigned char digest[32])
{
    const uint64_t bitlen = ctx->bitlen;
    const unsigned char pad = 0x80;
    sha256_update(ctx, &pad, 1);
    const unsigned char zero = 0x00;
    while (ctx->buffer_len != 56) {
        sha256_update(ctx, &zero, 1);
        // bitlen must not grow from padding; rewind the counter.
        ctx->bitlen -= 8;
    }
    ctx->bitlen -= 8;
    unsigned char lenbytes[8];
    for (int i = 0; i < 8; ++i) {
        lenbytes[i] = static_cast<unsigned char>((bitlen >> (56 - i * 8)) & 0xff);
    }
    sha256_update(ctx, lenbytes, 8);
    ctx->bitlen = bitlen;
    for (int i = 0; i < 8; ++i) {
        digest[i * 4] = static_cast<unsigned char>((ctx->state[i] >> 24) & 0xff);
        digest[i * 4 + 1] = static_cast<unsigned char>((ctx->state[i] >> 16) & 0xff);
        digest[i * 4 + 2] = static_cast<unsigned char>((ctx->state[i] >> 8) & 0xff);
        digest[i * 4 + 3] = static_cast<unsigned char>(ctx->state[i] & 0xff);
    }
}

void sha256(const unsigned char *data, size_t len, unsigned char digest[32])
{
    Sha256 ctx;
    sha256_init(&ctx);
    sha256_update(&ctx, data, len);
    sha256_final(&ctx, digest);
}

void hmac_sha256(const std::string &key, const std::string &message, unsigned char digest[32])
{
    unsigned char key_block[64];
    memset(key_block, 0, sizeof(key_block));
    if (key.size() > 64) {
        sha256(reinterpret_cast<const unsigned char *>(key.data()), key.size(), key_block);
    } else {
        memcpy(key_block, key.data(), key.size());
    }
    unsigned char ipad[64];
    unsigned char opad[64];
    for (int i = 0; i < 64; ++i) {
        ipad[i] = static_cast<unsigned char>(key_block[i] ^ 0x36);
        opad[i] = static_cast<unsigned char>(key_block[i] ^ 0x5c);
    }
    Sha256 inner;
    sha256_init(&inner);
    sha256_update(&inner, ipad, 64);
    sha256_update(&inner, reinterpret_cast<const unsigned char *>(message.data()), message.size());
    unsigned char inner_digest[32];
    sha256_final(&inner, inner_digest);

    Sha256 outer;
    sha256_init(&outer);
    sha256_update(&outer, opad, 64);
    sha256_update(&outer, inner_digest, 32);
    sha256_final(&outer, digest);
}

std::string base64_encode_bytes(const unsigned char *data, size_t len)
{
    static const char *alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((len + 2) / 3) * 4);
    for (size_t i = 0; i < len; i += 3) {
        const unsigned b0 = data[i];
        const unsigned b1 = i + 1 < len ? data[i + 1] : 0;
        const unsigned b2 = i + 2 < len ? data[i + 2] : 0;
        out += alphabet[b0 >> 2];
        out += alphabet[((b0 & 0x03) << 4) | (b1 >> 4)];
        out += i + 1 < len ? alphabet[((b1 & 0x0f) << 2) | (b2 >> 6)] : '=';
        out += i + 2 < len ? alphabet[b2 & 0x3f] : '=';
    }
    return out;
}

// --- Minimal HTTP client (plain http:// only) -------------------------------

struct HttpUrl {
    std::string host;
    int port;
    std::string path;
};

bool parse_http_url(const std::string &url, HttpUrl *out)
{
    const std::string prefix = "http://";
    if (url.compare(0, prefix.size(), prefix) != 0) {
        return false;
    }
    std::string rest = url.substr(prefix.size());
    const size_t slash = rest.find('/');
    std::string hostport = slash == std::string::npos ? rest : rest.substr(0, slash);
    out->path = slash == std::string::npos ? "/" : rest.substr(slash);
    const size_t colon = hostport.find(':');
    out->host = colon == std::string::npos ? hostport : hostport.substr(0, colon);
    out->port = colon == std::string::npos ? 80 : atoi(hostport.c_str() + colon + 1);
    return !out->host.empty() && out->port > 0;
}

// Performs one blocking GET and returns the response body (empty on failure).
// status_out receives the HTTP status code or 0 on transport failure.
std::string http_get(const HttpUrl &url, const std::string &device_id,
        const std::string &secret, int timeout_seconds, int *status_out)
{
    *status_out = 0;
    char port_text[16];
    snprintf(port_text, sizeof(port_text), "%d", url.port);
    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    struct addrinfo *result = 0;
    if (getaddrinfo(url.host.c_str(), port_text, &hints, &result) != 0 || !result) {
        return std::string();
    }
    int fd = -1;
    for (struct addrinfo *rp = result; rp; rp = rp->ai_next) {
        fd = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (fd < 0) {
            continue;
        }
        if (connect(fd, rp->ai_addr, rp->ai_addrlen) == 0) {
            break;
        }
        close(fd);
        fd = -1;
    }
    freeaddrinfo(result);
    if (fd < 0) {
        return std::string();
    }

    struct timeval tv;
    tv.tv_sec = timeout_seconds;
    tv.tv_usec = 0;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    // Authorization: TGXBB10-HMAC <ts>:<base64(HMAC-SHA256(secret,
    //   "GET\n<path>\n<ts>\n<device-id>"))> — matches app_push.cpp.
    char ts_text[32];
    snprintf(ts_text, sizeof(ts_text), "%lld", static_cast<long long>(time(0)));
    const std::string message = std::string("GET\n") + url.path + "\n" + ts_text + "\n" + device_id;
    unsigned char digest[32];
    hmac_sha256(secret, message, digest);
    const std::string signature = base64_encode_bytes(digest, sizeof(digest));

    std::string request = "GET " + url.path + " HTTP/1.1\r\n"
            + "Host: " + url.host + "\r\n"
            + "Accept: application/json\r\n"
            + "Connection: close\r\n"
            + "X-TGXBB10-Transport: push_daemon\r\n"
            + "X-TGXBB10-Device-Id: " + device_id + "\r\n"
            + "X-TGXBB10-Timestamp: " + ts_text + "\r\n"
            + "Authorization: TGXBB10-HMAC " + ts_text + ":" + signature + "\r\n"
            + "\r\n";
    size_t sent = 0;
    while (sent < request.size()) {
        const ssize_t n = send(fd, request.data() + sent, request.size() - sent, 0);
        if (n <= 0) {
            close(fd);
            return std::string();
        }
        sent += static_cast<size_t>(n);
    }

    std::string response;
    char buffer[4096];
    for (;;) {
        const ssize_t n = recv(fd, buffer, sizeof(buffer), 0);
        if (n <= 0) {
            break;
        }
        response.append(buffer, static_cast<size_t>(n));
        if (response.size() > 1024 * 1024) {
            break;
        }
    }
    close(fd);

    if (response.compare(0, 5, "HTTP/") != 0) {
        return std::string();
    }
    const size_t status_pos = response.find(' ');
    if (status_pos != std::string::npos) {
        *status_out = atoi(response.c_str() + status_pos + 1);
    }
    const size_t body_pos = response.find("\r\n\r\n");
    return body_pos == std::string::npos ? std::string() : response.substr(body_pos + 4);
}

// --- Config + notification delivery -----------------------------------------

struct DaemonConfig {
    std::string url;        // http://host:port/tgxbb10/device/<device-id>
    std::string device_id;
    std::string secret;
    int idle_delay_seconds;
    int poll_timeout_seconds;
    bool launch_app;
    std::string launch_dname;

    // poll_timeout must exceed the server's poll-hold window
    // (TGXBB10_PUSH_POLL_HOLD_SECONDS, default 240s).
    DaemonConfig() : idle_delay_seconds(5), poll_timeout_seconds(300), launch_app(false) {}
};

const char *kDaemonConfigPath = "/accounts/1000/shared/misc/TGXBB10/push_daemon.conf";
const char *kDaemonSpoolPath = "/accounts/1000/shared/misc/TGXBB10/push_daemon_events.jsonl";
const char *kDaemonLogPath = "/accounts/1000/shared/misc/TGXBB10/push_daemon.log";
const char *kDaemonPidPath = "/accounts/1000/shared/misc/TGXBB10/push_daemon.pid";
const char *kDaemonLockPath = "/accounts/1000/shared/misc/TGXBB10/push_daemon.lock";

// Returns a held lock fd on success, or -1 if another instance owns the lock.
// An exclusive fcntl lock is race-free even when navigator starts several
// copies in the same second (the pid-file check alone was not).
int acquire_daemon_lock()
{
    const int fd = open(kDaemonLockPath, O_RDWR | O_CREAT, 0644);
    if (fd < 0) {
        return -1;
    }
    struct flock fl;
    memset(&fl, 0, sizeof(fl));
    fl.l_type = F_WRLCK;
    fl.l_whence = SEEK_SET;
    if (fcntl(fd, F_SETLK, &fl) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

void daemon_log(const char *fmt, ...)
{
    FILE *fp = fopen(kDaemonLogPath, "a");
    if (!fp) {
        return;
    }
    char stamp[32];
    const time_t now = time(0);
    struct tm parts;
    localtime_r(&now, &parts);
    strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &parts);
    fprintf(fp, "[%s] ", stamp);
    va_list args;
    va_start(args, fmt);
    vfprintf(fp, fmt, args);
    va_end(args);
    fprintf(fp, "\n");
    fclose(fp);
}

bool config_file_exists()
{
    FILE *fp = fopen(kDaemonConfigPath, "r");
    if (!fp) {
        return false;
    }
    fclose(fp);
    return true;
}

bool load_daemon_config(DaemonConfig *config)
{
    FILE *fp = fopen(kDaemonConfigPath, "r");
    if (!fp) {
        return false;
    }
    char line[1024];
    while (fgets(line, sizeof(line), fp)) {
        std::string text(line);
        while (!text.empty() && (text[text.size() - 1] == '\n' || text[text.size() - 1] == '\r')) {
            text.erase(text.size() - 1);
        }
        const size_t eq = text.find('=');
        if (eq == std::string::npos || text.empty() || text[0] == '#') {
            continue;
        }
        const std::string key = text.substr(0, eq);
        const std::string value = text.substr(eq + 1);
        if (key == "url") {
            config->url = value;
        } else if (key == "device_id") {
            config->device_id = value;
        } else if (key == "secret") {
            config->secret = value;
        } else if (key == "idle_delay_seconds") {
            config->idle_delay_seconds = atoi(value.c_str());
        } else if (key == "poll_timeout_seconds") {
            config->poll_timeout_seconds = atoi(value.c_str());
        } else if (key == "launch_app") {
            config->launch_app = value == "1" || value == "true";
        } else if (key == "launch_dname") {
            config->launch_dname = value;
        }
    }
    fclose(fp);
    return !config->url.empty() && !config->device_id.empty() && !config->secret.empty();
}

void spool_payload(const std::string &payload)
{
    FILE *fp = fopen(kDaemonSpoolPath, "a");
    if (!fp) {
        return;
    }
    fprintf(fp, "%s\n", payload.c_str());
    fclose(fp);
}

// Best-effort Hub notification via the PPS notify interface. The Cascades
// bb::platform::Notification path is unavailable outside the app process;
// this raw PPS write is EXPERIMENTAL and may be ignored by the Hub — the
// spool file plus optional app launch are the reliable fallbacks.
void attempt_pps_notification(const std::string &text)
{
    FILE *fp = fopen("/pps/services/notify/control", "w");
    if (!fp) {
        daemon_log("pps notify open failed errno=%d", errno);
        return;
    }
    std::string safe;
    for (size_t i = 0; i < text.size() && i < 160; ++i) {
        const char ch = text[i];
        safe += (ch == '\n' || ch == '\r') ? ' ' : ch;
    }
    fprintf(fp, "msg::notify\ndat:json:{\"title\":\"TGXBB10\",\"text\":\"%s\"}\n", safe.c_str());
    fclose(fp);
}

void launch_ui_app(const std::string &dname)
{
    if (dname.empty()) {
        return;
    }
    FILE *fp = fopen("/pps/services/launcher/control", "w");
    if (!fp) {
        daemon_log("launcher pps open failed errno=%d", errno);
        return;
    }
    fprintf(fp, "msg::start\ndat::%s\n", dname.c_str());
    fclose(fp);
    daemon_log("launch requested dname=%s", dname.c_str());
}

int run(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    // Detach from the launching app's session first (the app spawns us via
    // startDetached; a root shell cannot exec app binaries — pathtrust).
    setsid();
    const int lock_fd = acquire_daemon_lock();
    if (lock_fd < 0) {
        fprintf(stderr, "push-daemon: already running\n");
        return 0;
    }
    {
        FILE *pf = fopen(kDaemonPidPath, "w");
        if (pf) {
            fprintf(pf, "%d\n", static_cast<int>(getpid()));
            fclose(pf);
        }
    }
    DaemonConfig config;
    if (!load_daemon_config(&config)) {
        fprintf(stderr, "push-daemon: missing or incomplete %s\n", kDaemonConfigPath);
        fprintf(stderr, "expected lines: url=, device_id=, secret= (see docs/VPS_PUSH_DEPLOY.md)\n");
        daemon_log("config missing or incomplete; exiting");
        return 1;
    }
    HttpUrl url;
    if (!parse_http_url(config.url, &url)) {
        fprintf(stderr, "push-daemon: only plain http:// URLs are supported, got %s\n",
                config.url.c_str());
        return 1;
    }

    daemon_log("push daemon started url_host=%s port=%d device=%s launch_app=%d",
            url.host.c_str(), url.port, config.device_id.substr(0, 6).c_str(),
            config.launch_app ? 1 : 0);

    int consecutive_failures = 0;
    for (;;) {
        // The main app removes push_daemon.conf when the user turns VPS push
        // off; self-exit so a stale daemon never lingers after the feature is
        // disabled. (config_file_exists is cheap; checked once per poll cycle.)
        if (!config_file_exists()) {
            daemon_log("config removed; VPS push disabled — daemon exiting");
            break;
        }
        int status = 0;
        const std::string body = http_get(url, config.device_id, config.secret,
                config.poll_timeout_seconds, &status);
        if (status == 200 && !body.empty() && body != "{}"
                && body.find("\"telegram_wake\"") != std::string::npos) {
            consecutive_failures = 0;
            daemon_log("wake payload received len=%d", static_cast<int>(body.size()));
            spool_payload(body);
            attempt_pps_notification("\xEC\x83\x88 \xEB\xA9\x94\xEC\x8B\x9C\xEC\xA7\x80\xEA\xB0\x80 \xEB\x8F\x84\xEC\xB0\xA9\xED\x96\x88\xEC\x8A\xB5\xEB\x8B\x88\xEB\x8B\xA4.");
            if (config.launch_app) {
                launch_ui_app(config.launch_dname);
            }
        } else if (status == 200 || status == 204) {
            consecutive_failures = 0;
        } else {
            ++consecutive_failures;
            daemon_log("poll failed status=%d failures=%d", status, consecutive_failures);
        }

        int delay = config.idle_delay_seconds;
        if (consecutive_failures > 0) {
            delay = consecutive_failures > 6 ? 300 : (10 << (consecutive_failures - 1));
            if (delay > 300) {
                delay = 300;
            }
        }
        sleep(delay > 0 ? delay : 1);
    }
    return 0;
}

} // namespace pushdaemon

int main(int argc, char **argv)
{
    if (argc > 1 && argv[1] && strcmp(argv[1], "--backend-lite") == 0) {
        return run_backend_lite(argc, argv);
    }
    // BAR entry points can't pass argv, so the standalone headless daemon BAR
    // selects daemon mode via an env var set in its bar-descriptor.
    const char *role = getenv("TGXBB10_ROLE");
    if ((argc > 1 && argv[1] && strcmp(argv[1], "--push-daemon") == 0)
            || (role && strcmp(role, "push-daemon") == 0)) {
        return pushdaemon::run(argc, argv);
    }
    return run_smoke(argc, argv);
}
