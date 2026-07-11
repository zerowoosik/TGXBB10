#!/usr/bin/env bash
# tools/vps_push_lab.sh - TGXBB10 VPS push local test lab (run on the Mac).
#
# Runs server/tgxbb10_pushd.py on this Mac's LAN IP and drives the whole
# wake flow without a real VPS and without Telegram:
#
#   [this script] curl PUT simple-push  (pretends to be Telegram)
#         v
#   Mac relay 0.0.0.0:8443  <--Wi-Fi LAN long-poll--  BB10 daemon / mock device
#
# Scenario A (no device needed):   start -> pair -> watch  (+ wake in another shell)
# Scenario B (real BB10 device):   start -> pair -> deploy-conf -> daemon-start
#                                  -> wake -> daemon-log
#
# State (DB, admin token, device credentials, generated push_daemon.conf)
# lives in .bb10-build/vps-push-lab/ which is gitignored and survives restarts,
# so a paired device keeps working across server restarts.
#
# Real-Telegram end-to-end still needs a public HTTPS VPS (the BB10 app refuses
# non-https pairing URLs and Telegram requires an https endpoint) - see
# docs/VPS_PUSH_DEPLOY.md. This lab covers everything below that line.

set -u

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
STATE_DIR="$ROOT/.bb10-build/vps-push-lab"
SERVER_PY="$ROOT/server/tgxbb10_pushd.py"

PORT="${LAB_PORT:-8443}"
POLL_HOLD="${LAB_POLL_HOLD:-240}"

# Windows build node (device access is always Windows PuTTY tools, never
# direct Mac->device ssh - workspace rule).
WIN_HOST="${LAB_WIN_HOST:-WOOSIK@192.168.0.9}"
WIN_KEY="${LAB_WIN_KEY:-$ROOT/../bb10_build_ed25519}"
WIN_STAGE_UNIX='C:/bb10dev/TGXBB10/.bb10-build'
WIN_STAGE_DOS='C:\bb10dev\TGXBB10\.bb10-build'
PLINK='C:\bb10dev\bb10ssh\putty\PLINK.EXE'
PSCP='C:\bb10dev\bb10ssh\putty\PSCP.EXE'
PPK='C:\bb10dev\bb10ssh\private.ppk'
DEV_MISC='/accounts/1000/shared/misc/TGXBB10'

PID_FILE="$STATE_DIR/server.pid"
LOG_FILE="$STATE_DIR/server.log"
DB_FILE="$STATE_DIR/push.sqlite3"
TOKEN_FILE="$STATE_DIR/admin_token"
DEVICE_ENV="$STATE_DIR/device.env"
CONF_FILE="$STATE_DIR/push_daemon.conf"

say() { printf '%s\n' "$*"; }
die() { say "ERROR: $*" >&2; exit 1; }

lan_ip() {
    ipconfig getifaddr en0 2>/dev/null && return 0
    ipconfig getifaddr en1 2>/dev/null && return 0
    return 1
}

json_get() { # json_get <field>   (JSON on stdin)
    python3 -c 'import json,sys; print(json.load(sys.stdin).get(sys.argv[1], ""))' "$1"
}

hmac_sig() { # hmac_sig <method> <path> <ts> <device_id> <secret>
    printf '%s\n%s\n%s\n%s' "$1" "$2" "$3" "$4" \
        | openssl dgst -sha256 -hmac "$5" -binary | base64
}

admin_auth() { say "Authorization: Bearer $(cat "$TOKEN_FILE")"; }

base_url() {
    local ip
    ip="$(lan_ip)" || die "LAN IP not found (en0/en1) - is Wi-Fi/Ethernet up?"
    say "http://${ip}:${PORT}"
}

server_alive() {
    curl -fsS -o /dev/null --max-time 2 "$(base_url)/healthz" 2>/dev/null
}

require_server() { server_alive || die "relay not running - run: $0 start"; }

require_device() {
    [ -f "$DEVICE_ENV" ] || die "no paired device - run: $0 pair"
    # shellcheck disable=SC1090
    . "$DEVICE_ENV"
}

win_ssh() { ssh -i "$WIN_KEY" "$WIN_HOST" "$@"; }

device_sh() { # device_sh <remote ksh command>
    win_ssh "$PLINK -batch -ssh root@169.254.0.1 -i $PPK \"$1\""
}

# ---------------------------------------------------------------------------

cmd_start() {
    [ -f "$SERVER_PY" ] || die "server script missing: $SERVER_PY"
    mkdir -p "$STATE_DIR"
    if server_alive; then
        say "relay already running at $(base_url)"
        return 0
    fi
    [ -s "$TOKEN_FILE" ] || openssl rand -hex 16 > "$TOKEN_FILE"

    local base
    base="$(base_url)"
    say "starting relay at ${base} (db: $DB_FILE)"
    TGXBB10_PUSH_BASE_URL="$base" \
    TGXBB10_PUSH_DB="$DB_FILE" \
    TGXBB10_PUSH_ADMIN_TOKEN="$(cat "$TOKEN_FILE")" \
    TGXBB10_PUSH_LISTEN_HOST=0.0.0.0 \
    TGXBB10_PUSH_LISTEN_PORT="$PORT" \
    TGXBB10_PUSH_POLL_HOLD_SECONDS="$POLL_HOLD" \
    TGXBB10_PUSH_LOG_LEVEL="${LAB_LOG_LEVEL:-info}" \
        nohup python3 "$SERVER_PY" >> "$LOG_FILE" 2>&1 &
    echo $! > "$PID_FILE"

    local i
    for i in $(seq 1 50); do
        server_alive && break
        kill -0 "$(cat "$PID_FILE")" 2>/dev/null \
            || die "relay died on startup - check: tail $LOG_FILE"
        sleep 0.1
    done
    server_alive || die "relay did not become healthy - check: tail $LOG_FILE"
    say "relay up (pid $(cat "$PID_FILE"))"
    say "  simple-push (Telegram side): PUT ${base}/tgxbb10/simple-push/<device-id>"
    say "  next: $0 pair"
}

cmd_stop() {
    if [ -f "$PID_FILE" ] && kill -0 "$(cat "$PID_FILE")" 2>/dev/null; then
        kill "$(cat "$PID_FILE")" && say "relay stopped"
    else
        say "relay not running"
    fi
    rm -f "$PID_FILE"
}

cmd_pair() {
    require_server
    local base created device_id code paired secret
    base="$(base_url)"
    created="$(curl -fsS -X POST -H "$(admin_auth)" "${base}/tgxbb10/admin/devices")" \
        || die "admin device create failed"
    device_id="$(printf '%s' "$created" | json_get device_id)"
    code="$(printf '%s' "$created" | json_get pairing_code)"
    [ -n "$device_id" ] && [ -n "$code" ] || die "bad create response: $created"

    # Pair immediately, acting as the client would.
    paired="$(curl -fsS -X POST -H 'Content-Type: application/json' \
        -d "{\"pairing_code\":\"${code}\"}" "${base}/tgxbb10/pair")" \
        || die "pairing failed"
    secret="$(printf '%s' "$paired" | json_get device_secret)"
    [ -n "$secret" ] || die "pairing response missing secret: $paired"

    {
        say "DEVICE_ID=${device_id}"
        say "DEVICE_SECRET=${secret}"
    } > "$DEVICE_ENV"
    chmod 600 "$DEVICE_ENV"

    # Same format ApplicationUI::startWakeChannel exports on the device
    # (src/app_push.cpp), with the lab URL already in plain http.
    {
        say "url=${base}/tgxbb10/device/${device_id}"
        say "device_id=${device_id}"
        say "secret=${secret}"
        say "idle_delay_seconds=5"
        say "poll_timeout_seconds=300"
        say "launch_app=0"
    } > "$CONF_FILE"
    chmod 600 "$CONF_FILE"

    say "paired: device_id=${device_id}"
    say "daemon conf written: $CONF_FILE"
    say "  no device?    -> $0 watch      (mock device long-poll)"
    say "  real device?  -> $0 deploy-conf && $0 daemon-start"
}

cmd_wake() {
    require_server
    require_device
    local version="${1:-$(date +%s)}"
    say "PUT simple-push version=${version} (simulating Telegram)"
    curl -fsS -X PUT -d "version=${version}" \
        "$(base_url)/tgxbb10/simple-push/${DEVICE_ID}" \
        && say "" || die "simple-push PUT failed"
}

cmd_test_wake() {
    require_server
    require_device
    curl -fsS -X POST -H "$(admin_auth)" \
        "$(base_url)/tgxbb10/admin/devices/${DEVICE_ID}/test-wake" \
        && say "" || die "test-wake failed"
}

cmd_watch() {
    require_server
    require_device
    local base path ts sig resp wake_id
    base="$(base_url)"
    path="/tgxbb10/device/${DEVICE_ID}"
    say "mock device long-polling ${base}${path} (Ctrl-C to stop)"
    while :; do
        ts="$(date +%s)"
        sig="$(hmac_sig GET "$path" "$ts" "$DEVICE_ID" "$DEVICE_SECRET")"
        resp="$(curl -sS --max-time $((POLL_HOLD + 60)) \
            -H "Authorization: TGXBB10-HMAC ${ts}:${sig}" \
            -H 'X-TGXBB10-Transport: lab_mock' \
            "${base}${path}")" || { say "[$(date '+%H:%M:%S')] poll error, retrying in 5s"; sleep 5; continue; }
        if [ -z "$resp" ]; then
            say "[$(date '+%H:%M:%S')] heartbeat (empty queue)"
            continue
        fi
        say "[$(date '+%H:%M:%S')] WAKE: $resp"
        wake_id="$(printf '%s' "$resp" | json_get id)"
        if [ -n "$wake_id" ]; then
            ts="$(date +%s)"
            sig="$(hmac_sig POST "$path" "$ts" "$DEVICE_ID" "$DEVICE_SECRET")"
            curl -fsS -o /dev/null -X POST \
                -H "Authorization: TGXBB10-HMAC ${ts}:${sig}" \
                -H 'Content-Type: application/json' \
                -d "{\"type\":\"wake_ack\",\"id\":\"${wake_id}\",\"status\":\"wake_received\"}" \
                "${base}${path}" \
                && say "[$(date '+%H:%M:%S')] acked ${wake_id}" \
                || say "[$(date '+%H:%M:%S')] ack FAILED for ${wake_id}"
        fi
    done
}

cmd_status() {
    require_server
    local base
    base="$(base_url)"
    say "== healthz =="
    curl -fsS "${base}/healthz"; say ""
    say "== devices =="
    curl -fsS -H "$(admin_auth)" "${base}/tgxbb10/admin/devices" | python3 -m json.tool
}

cmd_events() {
    require_server
    require_device
    curl -fsS -H "$(admin_auth)" \
        "$(base_url)/tgxbb10/admin/devices/${DEVICE_ID}/events?limit=${1:-10}" \
        | python3 -m json.tool
}

cmd_logs() { tail -n "${1:-40}" "$LOG_FILE"; }

cmd_reset() {
    cmd_stop
    rm -rf "$STATE_DIR"
    say "lab state wiped: $STATE_DIR"
}

# --- real-device helpers (via the Windows node) ----------------------------

cmd_deploy_conf() {
    require_device
    [ -f "$CONF_FILE" ] || die "no conf - run: $0 pair"
    [ -f "$WIN_KEY" ] || die "windows ssh key missing: $WIN_KEY"
    say "staging conf + device helper on the Windows node"
    scp -i "$WIN_KEY" "$CONF_FILE" "$ROOT/tools/device/vps_lab_daemon.sh" \
        "${WIN_HOST}:${WIN_STAGE_UNIX}/" || die "scp to Windows failed"
    say "pushing to device ${DEV_MISC}/"
    win_ssh "$PSCP -batch -scp -i $PPK ${WIN_STAGE_DOS}\\push_daemon.conf root@169.254.0.1:${DEV_MISC}/push_daemon.conf" \
        || die "PSCP conf failed"
    win_ssh "$PSCP -batch -scp -i $PPK ${WIN_STAGE_DOS}\\vps_lab_daemon.sh root@169.254.0.1:${DEV_MISC}/vps_lab_daemon.sh" \
        || die "PSCP helper failed"
    say "deployed. next: $0 daemon-start"
}

cmd_daemon() { # start|stop|status|log|clean
    device_sh "sh ${DEV_MISC}/vps_lab_daemon.sh $1"
}

# ---------------------------------------------------------------------------

usage() {
    cat <<'EOF'
TGXBB10 VPS push local test lab

server:
  start              Mac LAN IP에 릴레이 기동 (상태 유지, 재실행 안전)
  stop               릴레이 중지
  status             healthz + 디바이스 진단 (연결/last_seen/pending)
  logs [n]           릴레이 로그 끝 n줄 (기본 40)
  reset              릴레이 중지 + 상태 전체 삭제 (페어링 무효화)

flow:
  pair               디바이스 생성+페어링, 기기용 push_daemon.conf 생성
  wake [version]     텔레그램 흉내: PUT simple-push (연결된 poll에 즉시 전달)
  test-wake          admin 합성 wake 큐잉
  watch              mock 디바이스: HMAC long-poll + 자동 ack (기기 없이 검증)
  events [n]         최근 wake 이벤트 n건 (delivered/acked 확인)

real device (Windows 노드 경유):
  deploy-conf        conf + 헬퍼 스크립트를 기기에 배포
  daemon-start       pushd 앱(launcher PPS)으로 헤드리스 데몬 기동
  daemon-stop        데몬 중지
  daemon-status      데몬 프로세스 확인 (pidin)
  daemon-log         데몬 로그 + 스풀 tail
  daemon-clean       기기 데몬 로그/스풀 비우기

env overrides: LAB_PORT (8443), LAB_POLL_HOLD (240), LAB_WIN_HOST, LAB_WIN_KEY
EOF
}

case "${1:-help}" in
    start)         cmd_start ;;
    stop)          cmd_stop ;;
    status)        cmd_status ;;
    logs)          cmd_logs "${2:-40}" ;;
    reset)         cmd_reset ;;
    pair)          cmd_pair ;;
    wake)          cmd_wake "${2:-}" ;;
    test-wake)     cmd_test_wake ;;
    watch)         cmd_watch ;;
    events)        cmd_events "${2:-10}" ;;
    deploy-conf)   cmd_deploy_conf ;;
    daemon-start)  cmd_daemon start ;;
    daemon-stop)   cmd_daemon stop ;;
    daemon-status) cmd_daemon status ;;
    daemon-log)    cmd_daemon log ;;
    daemon-clean)  cmd_daemon clean ;;
    help|-h|--help) usage ;;
    *) usage; exit 1 ;;
esac
