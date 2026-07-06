#!/usr/bin/env bash
# selftest.sh - curl-based end-to-end test for tgxbb10-pushd.
#
# Scenario: admin create -> pair -> simple-push -> long-poll wake -> wake_ack,
# plus negative cases (reused pairing code, unknown device, bad HMAC,
# empty-queue heartbeat poll, admin test-wake).
#
# By default it starts a temporary local server instance with a scratch DB,
# runs the scenario against it, and shuts it down. To test an already-running
# server instead:
#   SELFTEST_BASE=http://127.0.0.1:8480 SELFTEST_ADMIN_TOKEN=<token> ./selftest.sh
#
# Requirements: bash, curl, python3, openssl.

set -u
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

PASS=0
FAIL=0
SERVER_PID=""
WORK_DIR=""

say()  { printf '%s\n' "$*"; }
ok()   { PASS=$((PASS+1)); say "  PASS: $*"; }
bad()  { FAIL=$((FAIL+1)); say "  FAIL: $*"; }

cleanup() {
    if [ -n "$SERVER_PID" ]; then
        kill "$SERVER_PID" 2>/dev/null
        wait "$SERVER_PID" 2>/dev/null
    fi
    if [ -n "$WORK_DIR" ]; then
        rm -rf "$WORK_DIR"
    fi
}
trap cleanup EXIT

json_get() { # json_get <field>  (reads JSON on stdin, prints string field)
    python3 -c 'import json,sys; print(json.load(sys.stdin).get(sys.argv[1], ""))' "$1"
}

hmac_sig() { # hmac_sig <method> <path> <ts> <device_id> <secret>
    printf '%s\n%s\n%s\n%s' "$1" "$2" "$3" "$4" \
        | openssl dgst -sha256 -hmac "$5" -binary | base64
}

# ---------------------------------------------------------------------------
# Start a scratch server unless SELFTEST_BASE is provided
# ---------------------------------------------------------------------------

if [ -z "${SELFTEST_BASE:-}" ]; then
    WORK_DIR="$(mktemp -d "${TMPDIR:-/tmp}/tgxbb10-selftest.XXXXXX")"
    PORT="${SELFTEST_PORT:-18480}"
    ADMIN_TOKEN="selftest-admin-$(openssl rand -hex 8)"
    BASE="http://127.0.0.1:${PORT}"

    say "Starting scratch server on ${BASE} (db in ${WORK_DIR})"
    TGXBB10_PUSH_BASE_URL="https://push.selftest.invalid" \
    TGXBB10_PUSH_DB="${WORK_DIR}/push.sqlite3" \
    TGXBB10_PUSH_ADMIN_TOKEN="${ADMIN_TOKEN}" \
    TGXBB10_PUSH_LOG_LEVEL="${SELFTEST_LOG_LEVEL:-warn}" \
    TGXBB10_PUSH_LISTEN_HOST=127.0.0.1 \
    TGXBB10_PUSH_LISTEN_PORT="${PORT}" \
    TGXBB10_PUSH_POLL_HOLD_SECONDS=2 \
    TGXBB10_PUSH_REDELIVERY_SECONDS=1 \
        python3 "${SCRIPT_DIR}/tgxbb10_pushd.py" &
    SERVER_PID=$!

    for _ in $(seq 1 50); do
        if curl -fsS -o /dev/null "${BASE}/healthz" 2>/dev/null; then break; fi
        sleep 0.1
    done
else
    BASE="${SELFTEST_BASE%/}"
    ADMIN_TOKEN="${SELFTEST_ADMIN_TOKEN:?SELFTEST_ADMIN_TOKEN is required with SELFTEST_BASE}"
fi

AUTH="Authorization: Bearer ${ADMIN_TOKEN}"

# ---------------------------------------------------------------------------
# 0. health
# ---------------------------------------------------------------------------
say "== health =="
HEALTH="$(curl -fsS "${BASE}/healthz")" \
    && ok "healthz: ${HEALTH}" \
    || bad "healthz unreachable"

# ---------------------------------------------------------------------------
# 1. admin: create device + pairing code
# ---------------------------------------------------------------------------
say "== admin create device =="
CREATED="$(curl -fsS -X POST -H "$AUTH" "${BASE}/tgxbb10/admin/devices")" \
    || bad "admin device create failed"
DEVICE_ID="$(printf '%s' "$CREATED" | json_get device_id)"
PAIRING_CODE="$(printf '%s' "$CREATED" | json_get pairing_code)"
if [ -n "$DEVICE_ID" ] && [ -n "$PAIRING_CODE" ]; then
    ok "device created: ${DEVICE_ID} (pairing code issued)"
else
    bad "device create response missing fields: ${CREATED}"
fi

# admin auth negative
CODE="$(curl -s -o /dev/null -w '%{http_code}' -X POST \
    -H 'Authorization: Bearer wrong-token' "${BASE}/tgxbb10/admin/devices")"
[ "$CODE" = "401" ] && ok "wrong admin token rejected (401)" \
                    || bad "wrong admin token gave ${CODE}"

# ---------------------------------------------------------------------------
# 2. pair: exchange pairing code for device secret
# ---------------------------------------------------------------------------
say "== pairing =="
PAIRED="$(curl -fsS -X POST -H 'Content-Type: application/json' \
    -d "{\"pairing_code\":\"${PAIRING_CODE}\"}" "${BASE}/tgxbb10/pair")" \
    || bad "pairing request failed"
SECRET="$(printf '%s' "$PAIRED" | json_get device_secret)"
SP_EP="$(printf '%s' "$PAIRED" | json_get simple_push_endpoint)"
WS_URL="$(printf '%s' "$PAIRED" | json_get wake_websocket_url)"
P_DEV="$(printf '%s' "$PAIRED" | json_get device_id)"
if [ "$P_DEV" = "$DEVICE_ID" ] && [ -n "$SECRET" ] \
        && [ -n "$SP_EP" ] && [ -n "$WS_URL" ]; then
    ok "paired: secret + simple_push_endpoint + wake_websocket_url returned"
else
    bad "pairing response incomplete: ${PAIRED}"
fi
case "$WS_URL" in
    wss://*/tgxbb10/device/"$DEVICE_ID") ok "wake_websocket_url shape ok" ;;
    *) bad "unexpected wake_websocket_url: ${WS_URL}" ;;
esac

# one-time use: the same code must now fail
CODE="$(curl -s -o /dev/null -w '%{http_code}' -X POST \
    -H 'Content-Type: application/json' \
    -d "{\"pairing_code\":\"${PAIRING_CODE}\"}" "${BASE}/tgxbb10/pair")"
if [ "$CODE" = "404" ] || [ "$CODE" = "410" ]; then
    ok "reused pairing code rejected (${CODE})"
else
    bad "reused pairing code gave ${CODE}"
fi

DEVICE_PATH="/tgxbb10/device/${DEVICE_ID}"

# ---------------------------------------------------------------------------
# 3. simple push -> long-poll wake -> wake_ack
# ---------------------------------------------------------------------------
say "== simple push -> wake -> ack =="
PUSHED="$(curl -fsS -X PUT -d 'version=42' \
    "${BASE}/tgxbb10/simple-push/${DEVICE_ID}")" \
    && ok "simple-push accepted: ${PUSHED}" \
    || bad "simple-push PUT failed"

TS="$(date +%s)"
SIG="$(hmac_sig GET "$DEVICE_PATH" "$TS" "$DEVICE_ID" "$SECRET")"
WAKE="$(curl -fsS -H "Authorization: TGXBB10-HMAC ${TS}:${SIG}" \
    -H "X-TGXBB10-Device-Id: ${DEVICE_ID}" \
    -H "X-TGXBB10-Timestamp: ${TS}" \
    -H 'X-TGXBB10-Transport: poll_fallback' \
    -H 'X-TGXBB10-Heartbeat-Seconds: 300' \
    -H 'Accept: application/json' \
    "${BASE}${DEVICE_PATH}")" \
    || bad "wake poll failed"
WAKE_TYPE="$(printf '%s' "$WAKE" | json_get type)"
WAKE_ID="$(printf '%s' "$WAKE" | json_get id)"
WAKE_VER="$(printf '%s' "$WAKE" | json_get version)"
if [ "$WAKE_TYPE" = "telegram_wake" ] && [ -n "$WAKE_ID" ] \
        && [ "$WAKE_VER" = "42" ]; then
    ok "telegram_wake received: id=${WAKE_ID} version=${WAKE_VER}"
else
    bad "unexpected wake payload: ${WAKE}"
fi
# payload must be flat strings-only JSON for the BB10 parser
if printf '%s' "$WAKE" | python3 -c '
import json, sys
obj = json.load(sys.stdin)
flat = isinstance(obj, dict) and all(isinstance(v, str) for v in obj.values())
sys.exit(0 if flat else 1)'; then
    ok "wake payload is flat strings-only JSON"
else
    bad "wake payload contains non-string values (client parser would reject)"
fi

TS="$(date +%s)"
SIG="$(hmac_sig POST "$DEVICE_PATH" "$TS" "$DEVICE_ID" "$SECRET")"
CODE="$(curl -s -o /dev/null -w '%{http_code}' -X POST \
    -H "Authorization: TGXBB10-HMAC ${TS}:${SIG}" \
    -H 'Content-Type: application/json' \
    -d "{\"type\":\"wake_ack\",\"id\":\"${WAKE_ID}\",\"status\":\"wake_received\"}" \
    "${BASE}${DEVICE_PATH}")"
[ "$CODE" = "200" ] && ok "wake_ack accepted (200)" \
                    || bad "wake_ack gave ${CODE}"

DIAG="$(curl -fsS -H "$AUTH" "${BASE}/tgxbb10/admin/devices/${DEVICE_ID}")"
LAST_ACK="$(printf '%s' "$DIAG" | json_get last_ack_at)"
PENDING="$(printf '%s' "$DIAG" | python3 -c \
    'import json,sys; print(json.load(sys.stdin).get("pending_wake_count",-1))')"
[ -n "$LAST_ACK" ] && [ "$LAST_ACK" != "None" ] \
    && ok "diagnostics: last_ack_at=${LAST_ACK}" \
    || bad "diagnostics missing last_ack_at: ${DIAG}"
[ "$PENDING" = "0" ] && ok "pending wake count back to 0" \
                     || bad "pending wake count is ${PENDING}"

# ---------------------------------------------------------------------------
# 4. empty-queue poll returns 200 with empty body (heartbeat)
# ---------------------------------------------------------------------------
say "== heartbeat poll (empty queue) =="
TS="$(date +%s)"
SIG="$(hmac_sig GET "$DEVICE_PATH" "$TS" "$DEVICE_ID" "$SECRET")"
RESP_FILE="$(mktemp "${TMPDIR:-/tmp}/tgxbb10-poll.XXXXXX")"
CODE="$(curl -s -o "$RESP_FILE" -w '%{http_code}' --max-time 30 \
    -H "Authorization: TGXBB10-HMAC ${TS}:${SIG}" \
    "${BASE}${DEVICE_PATH}")"
if [ "$CODE" = "200" ] && [ ! -s "$RESP_FILE" ]; then
    ok "empty-queue poll returned 200 with empty body"
else
    bad "empty-queue poll: status=${CODE} body=$(cat "$RESP_FILE")"
fi
rm -f "$RESP_FILE"

# ---------------------------------------------------------------------------
# 5. admin test-wake is delivered through the poll
# ---------------------------------------------------------------------------
say "== admin test-wake =="
curl -fsS -X POST -H "$AUTH" \
    "${BASE}/tgxbb10/admin/devices/${DEVICE_ID}/test-wake" >/dev/null \
    && ok "test-wake queued" || bad "test-wake failed"
TS="$(date +%s)"
SIG="$(hmac_sig GET "$DEVICE_PATH" "$TS" "$DEVICE_ID" "$SECRET")"
WAKE="$(curl -fsS -H "Authorization: TGXBB10-HMAC ${TS}:${SIG}" \
    "${BASE}${DEVICE_PATH}")"
SRC="$(printf '%s' "$WAKE" | json_get source)"
[ "$SRC" = "test_wake" ] && ok "test wake delivered (source=test_wake)" \
                         || bad "test wake payload: ${WAKE}"
TS="$(date +%s)"
SIG="$(hmac_sig POST "$DEVICE_PATH" "$TS" "$DEVICE_ID" "$SECRET")"
WID="$(printf '%s' "$WAKE" | json_get id)"
curl -fsS -X POST -H "Authorization: TGXBB10-HMAC ${TS}:${SIG}" \
    -d "{\"type\":\"wake_ack\",\"id\":\"${WID}\",\"status\":\"wake_received\"}" \
    "${BASE}${DEVICE_PATH}" >/dev/null \
    && ok "test wake acked" || bad "test wake ack failed"

# ---------------------------------------------------------------------------
# 6. negative cases
# ---------------------------------------------------------------------------
say "== negative cases =="
CODE="$(curl -s -o /dev/null -w '%{http_code}' -X PUT -d 'version=1' \
    "${BASE}/tgxbb10/simple-push/unknown-device")"
[ "$CODE" = "404" ] && ok "unknown device simple-push rejected (404)" \
                    || bad "unknown device simple-push gave ${CODE}"

TS="$(date +%s)"
CODE="$(curl -s -o /dev/null -w '%{http_code}' \
    -H "Authorization: TGXBB10-HMAC ${TS}:bm90LWEtcmVhbC1zaWduYXR1cmU=" \
    "${BASE}${DEVICE_PATH}")"
[ "$CODE" = "401" ] && ok "bad HMAC signature rejected (401)" \
                    || bad "bad HMAC gave ${CODE}"

OLD_TS=$(( $(date +%s) - 86400 ))
SIG="$(hmac_sig GET "$DEVICE_PATH" "$OLD_TS" "$DEVICE_ID" "$SECRET")"
CODE="$(curl -s -o /dev/null -w '%{http_code}' \
    -H "Authorization: TGXBB10-HMAC ${OLD_TS}:${SIG}" \
    "${BASE}${DEVICE_PATH}")"
[ "$CODE" = "401" ] && ok "stale HMAC timestamp rejected (401)" \
                    || bad "stale timestamp gave ${CODE}"

CODE="$(curl -s -o /dev/null -w '%{http_code}' "${BASE}${DEVICE_PATH}")"
[ "$CODE" = "401" ] && ok "unauthenticated poll rejected (401)" \
                    || bad "unauthenticated poll gave ${CODE}"

# disabled device
curl -fsS -X POST -H "$AUTH" \
    "${BASE}/tgxbb10/admin/devices/${DEVICE_ID}/disable" >/dev/null
CODE="$(curl -s -o /dev/null -w '%{http_code}' -X PUT -d 'version=9' \
    "${BASE}/tgxbb10/simple-push/${DEVICE_ID}")"
[ "$CODE" = "403" ] && ok "disabled device simple-push rejected (403)" \
                    || bad "disabled device simple-push gave ${CODE}"
curl -fsS -X POST -H "$AUTH" \
    "${BASE}/tgxbb10/admin/devices/${DEVICE_ID}/enable" >/dev/null

# ---------------------------------------------------------------------------
say ""
say "Result: ${PASS} passed, ${FAIL} failed"
[ "$FAIL" -eq 0 ]
