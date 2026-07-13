#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""tgxbb10-pushd - private VPS push wake relay for TGXBB10.

Single-process HTTP service, Python 3 standard library only.

Design source:
    docs/TGXBB10_VPS_PUSH_SERVER_HANDOFF.md
Client contract source (authoritative where the docs differ):
    src/applicationui.cpp
        beginWakePoll / onWakePollFinished / sendWakeAck / onWakeHeartbeat /
        addWakeAuthHeaders / wakeAckPayload / pairPrivatePushWithMockResponse /
        parseStrictFlatJsonObject

Endpoints
---------
Public (Telegram):
    PUT  /tgxbb10/simple-push/<device-id>       body: version=<opaque>

Public (BB10 pairing):
    POST /tgxbb10/pair                          body: {"pairing_code":"..."}
                                                (form pairing_code=... also accepted)

Device wake channel (HMAC authenticated, HTTPS long-poll fallback used by
the current TGXBB10 client instead of WebSocket):
    GET  /tgxbb10/device/<device-id>            long-poll for telegram_wake
    POST /tgxbb10/device/<device-id>            wake_ack / ping

Admin (Bearer token):
    GET  /healthz
    POST /tgxbb10/admin/devices
    GET  /tgxbb10/admin/devices
    GET  /tgxbb10/admin/devices/<device-id>
    POST /tgxbb10/admin/devices/<device-id>/disable
    POST /tgxbb10/admin/devices/<device-id>/enable
    POST /tgxbb10/admin/devices/<device-id>/pairing-code
    POST /tgxbb10/admin/devices/<device-id>/test-wake
    GET  /tgxbb10/admin/devices/<device-id>/events?limit=N

Client compatibility rules (must not be broken):
  * Every JSON object sent to the BB10 client must be FLAT and contain only
    STRING values. The client parser (parseStrictFlatJsonObject) rejects
    numbers, booleans, null, arrays and nested objects.
  * Long-poll responses must be HTTP 200. Empty body means "heartbeat only,
    no wake pending". Non-2xx makes the client back off and reconnect.
  * The wake message type is "telegram_wake"; the client acks with
    status "wake_received" (docs say "sync_started" - accept any string).
  * HMAC input is "METHOD\\npath[?query]\\n<unix-ts>\\n<device-id>", key is the
    raw device secret (UTF-8), digest SHA-256, signature standard base64.
"""

import base64
import hashlib
import hmac
import json
import logging
import os
import re
import secrets
import signal
import sqlite3
import sys
import threading
import time

from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlparse, parse_qs

SERVER_NAME = "tgxbb10-pushd"
SERVER_VERSION = "0.1.0"

log = logging.getLogger(SERVER_NAME)


# ---------------------------------------------------------------------------
# Configuration (docs: "Configuration" section)
# ---------------------------------------------------------------------------

def _env(name, default=None):
    value = os.environ.get(name)
    if value is None or value.strip() == "":
        return default
    return value.strip()


def _env_int(name, default):
    raw = _env(name)
    if raw is None:
        return default
    try:
        return int(raw)
    except ValueError:
        log.warning("config %s=%r is not an integer, using %s", name, raw, default)
        return default


def _parse_rate(spec, default_limit, default_window):
    """Parse '60/minute' style rate limit specs."""
    if not spec:
        return default_limit, default_window
    match = re.match(r"^\s*(\d+)\s*/\s*(second|minute|hour)\s*$", spec)
    if not match:
        log.warning("config rate limit %r invalid, using %s/%ss",
                    spec, default_limit, default_window)
        return default_limit, default_window
    limit = int(match.group(1))
    window = {"second": 1, "minute": 60, "hour": 3600}[match.group(2)]
    return limit, window


class Config(object):
    def __init__(self):
        self.base_url = (_env("TGXBB10_PUSH_BASE_URL", "https://push.example.com")
                         .rstrip("/"))
        self.db_path = _env("TGXBB10_PUSH_DB",
                            "/var/lib/tgxbb10-pushd/push.sqlite3")
        self.admin_token = _env("TGXBB10_PUSH_ADMIN_TOKEN")
        self.log_level = _env("TGXBB10_PUSH_LOG_LEVEL", "info")
        self.pairing_ttl_seconds = _env_int("TGXBB10_PUSH_PAIRING_TTL_SECONDS", 600)
        self.rl_simple_push = _parse_rate(
            _env("TGXBB10_PUSH_RATE_LIMIT_SIMPLE_PUSH"), 60, 60)
        self.rl_pairing = _parse_rate(
            _env("TGXBB10_PUSH_RATE_LIMIT_PAIRING"), 10, 60)
        self.listen_host = _env("TGXBB10_PUSH_LISTEN_HOST", "127.0.0.1")
        self.listen_port = _env_int("TGXBB10_PUSH_LISTEN_PORT", 8480)
        # How long a device long-poll is held open when no wake is pending.
        # Keep this below the reverse proxy read timeout.
        self.poll_hold_seconds = _env_int("TGXBB10_PUSH_POLL_HOLD_SECONDS", 240)
        # Delivered-but-unacked wakes become pending again after this delay
        # (at-least-once redelivery).
        self.redelivery_seconds = _env_int("TGXBB10_PUSH_REDELIVERY_SECONDS", 60)
        self.hmac_max_skew_seconds = _env_int("TGXBB10_PUSH_HMAC_MAX_SKEW_SECONDS", 300)
        self.retention_days = _env_int("TGXBB10_PUSH_RETENTION_DAYS", 14)
        self.max_body_bytes = _env_int("TGXBB10_PUSH_MAX_BODY_BYTES", 4096)
        # Set to 1 only when running behind a trusted reverse proxy that
        # always sets X-Forwarded-For.
        self.trust_proxy = _env_int("TGXBB10_PUSH_TRUST_PROXY", 0) == 1


CONFIG = Config()


# ---------------------------------------------------------------------------
# Small helpers
# ---------------------------------------------------------------------------

def utc_now_iso():
    return time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())


def iso_from_epoch(epoch):
    return time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(epoch))


def new_id(prefix):
    """Sortable-ish opaque id: <prefix>_<epoch-ms-hex><random>."""
    return "%s_%010x%s" % (prefix, int(time.time() * 1000), secrets.token_hex(6))


def new_device_id():
    return "bb10_" + base64.b32encode(secrets.token_bytes(10)).decode("ascii").rstrip("=")


def new_device_secret():
    # base64url of 32 random bytes: 43 chars, matches the client's
    # isSafeSecretValue() constraints (16..512 chars, no spaces/control chars).
    return base64.urlsafe_b64encode(secrets.token_bytes(32)).decode("ascii").rstrip("=")


_PAIRING_ALPHABET = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"  # no 0/O/1/I


def new_pairing_code():
    raw = "".join(secrets.choice(_PAIRING_ALPHABET) for _ in range(12))
    return "%s-%s-%s" % (raw[0:4], raw[4:8], raw[8:12])


def sha256_hex(text):
    return hashlib.sha256(text.encode("utf-8")).hexdigest()


def mask_device_id(device_id):
    if not device_id:
        return "<empty>"
    if len(device_id) <= 8:
        return device_id[:2] + "..."
    return device_id[:4] + "..." + device_id[-4:]


_SAFE_DEVICE_ID_RE = re.compile(r"^[A-Za-z0-9._:\-]{1,128}$")


def is_safe_device_id(device_id):
    # Mirrors client-side isSafeDeviceId().
    return bool(_SAFE_DEVICE_ID_RE.match(device_id))


def flat_json(pairs):
    """Serialize a flat dict with string values only.

    The BB10 client parser (parseStrictFlatJsonObject) accepts only a single
    flat JSON object whose values are all strings. Enforce that here so a
    future edit cannot silently break the client.
    """
    clean = {}
    for key, value in pairs.items():
        if value is None:
            continue
        if not isinstance(value, str):
            value = str(value)
        clean[key] = value
    return json.dumps(clean, ensure_ascii=True, separators=(",", ":"))


# ---------------------------------------------------------------------------
# Storage (docs: "Storage" section; SQLite, stdlib sqlite3)
# ---------------------------------------------------------------------------

SCHEMA = """
CREATE TABLE IF NOT EXISTS devices(
  device_id text PRIMARY KEY,
  secret text,
  secret_hash text,
  created_at text NOT NULL,
  last_seen_at text,
  last_wake_sent_at text,
  last_ack_at text,
  last_simple_push_received_at text,
  mode text NOT NULL DEFAULT 'private_vps_push',
  enabled integer NOT NULL DEFAULT 1
);

CREATE TABLE IF NOT EXISTS pairing_codes(
  code_hash text PRIMARY KEY,
  device_id text NOT NULL,
  created_at text NOT NULL,
  expires_at text NOT NULL,
  used_at text
);

CREATE TABLE IF NOT EXISTS simple_push_events(
  id text PRIMARY KEY,
  device_id text NOT NULL,
  source text NOT NULL DEFAULT 'simple_push',
  version text,
  received_at text NOT NULL,
  delivered_at text,
  acked_at text,
  ack_status text
);
CREATE INDEX IF NOT EXISTS idx_events_device
  ON simple_push_events(device_id, received_at);

CREATE TABLE IF NOT EXISTS delivery_log(
  id text PRIMARY KEY,
  event_id text,
  device_id text NOT NULL,
  status text NOT NULL,
  error text,
  created_at text NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_delivery_device
  ON delivery_log(device_id, created_at);
"""


class Store(object):
    """Thread-safe SQLite wrapper (single connection + lock; traffic is tiny)."""

    def __init__(self, path):
        directory = os.path.dirname(path)
        if directory and not os.path.isdir(directory):
            os.makedirs(directory, mode=0o700, exist_ok=True)
        existed = os.path.exists(path)
        self._lock = threading.Lock()
        self._conn = sqlite3.connect(path, check_same_thread=False)
        self._conn.row_factory = sqlite3.Row
        with self._lock:
            self._conn.executescript(SCHEMA)
            self._conn.commit()
        if not existed:
            try:
                os.chmod(path, 0o600)
            except OSError:
                pass

    def _exec(self, sql, params=()):
        with self._lock:
            cur = self._conn.execute(sql, params)
            self._conn.commit()
            return cur

    def _query(self, sql, params=()):
        with self._lock:
            return self._conn.execute(sql, params).fetchall()

    # -- devices ------------------------------------------------------------

    def create_device(self, device_id):
        self._exec(
            "INSERT INTO devices(device_id, created_at, mode, enabled)"
            " VALUES(?,?,?,1)",
            (device_id, utc_now_iso(), "private_vps_push"))

    def get_device(self, device_id):
        rows = self._query("SELECT * FROM devices WHERE device_id=?", (device_id,))
        return rows[0] if rows else None

    def list_devices(self):
        return self._query("SELECT * FROM devices ORDER BY created_at")

    def set_device_enabled(self, device_id, enabled):
        self._exec("UPDATE devices SET enabled=? WHERE device_id=?",
                   (1 if enabled else 0, device_id))

    def set_device_secret(self, device_id, secret):
        # NOTE (documented deviation): the client authenticates with
        # HMAC-SHA256 keyed by the RAW secret, so the server must retain the
        # raw secret to verify signatures. secret_hash is kept for
        # diagnostics/schema parity with the handoff doc. The DB file is
        # created with 0600 permissions; see README "Security notes".
        self._exec("UPDATE devices SET secret=?, secret_hash=? WHERE device_id=?",
                   (secret, sha256_hex(secret), device_id))

    def touch_device(self, device_id, column):
        assert column in ("last_seen_at", "last_wake_sent_at", "last_ack_at",
                          "last_simple_push_received_at")
        self._exec("UPDATE devices SET %s=? WHERE device_id=?" % column,
                   (utc_now_iso(), device_id))

    # -- pairing codes --------------------------------------------------------

    def create_pairing_code(self, device_id, code, ttl_seconds):
        now = time.time()
        self._exec(
            "INSERT OR REPLACE INTO pairing_codes"
            "(code_hash, device_id, created_at, expires_at, used_at)"
            " VALUES(?,?,?,?,NULL)",
            (sha256_hex(code), device_id,
             iso_from_epoch(now), iso_from_epoch(now + ttl_seconds)))

    def take_pairing_code(self, code):
        """Atomically consume a pairing code.

        Returns (device_id, error) where error is one of
        None / 'invalid' / 'expired' / 'used'.
        """
        code_hash = sha256_hex(code)
        with self._lock:
            row = self._conn.execute(
                "SELECT * FROM pairing_codes WHERE code_hash=?",
                (code_hash,)).fetchone()
            if row is None:
                return None, "invalid"
            if row["used_at"] is not None:
                return None, "used"
            if row["expires_at"] <= utc_now_iso():
                return None, "expired"
            self._conn.execute(
                "UPDATE pairing_codes SET used_at=? WHERE code_hash=?",
                (utc_now_iso(), code_hash))
            self._conn.commit()
            return row["device_id"], None

    # -- wake events ----------------------------------------------------------

    def enqueue_event(self, device_id, source, version):
        event_id = new_id("evt")
        self._exec(
            "INSERT INTO simple_push_events"
            "(id, device_id, source, version, received_at)"
            " VALUES(?,?,?,?,?)",
            (event_id, device_id, source, version, utc_now_iso()))
        return event_id

    def pending_events(self, device_id, redelivery_seconds):
        """Events never delivered, or delivered but unacked past redelivery."""
        cutoff = iso_from_epoch(time.time() - redelivery_seconds)
        return self._query(
            "SELECT * FROM simple_push_events"
            " WHERE device_id=? AND acked_at IS NULL"
            "   AND (delivered_at IS NULL OR delivered_at<=?)"
            " ORDER BY received_at, id",
            (device_id, cutoff))

    def pending_count(self, device_id):
        rows = self._query(
            "SELECT COUNT(*) AS n FROM simple_push_events"
            " WHERE device_id=? AND acked_at IS NULL", (device_id,))
        return rows[0]["n"]

    def mark_delivered(self, device_id, event_ids):
        now = utc_now_iso()
        with self._lock:
            for event_id in event_ids:
                self._conn.execute(
                    "UPDATE simple_push_events SET delivered_at=?"
                    " WHERE id=? AND device_id=?",
                    (now, event_id, device_id))
            self._conn.commit()

    def mark_acked(self, device_id, event_id, status):
        """Ack one event; also ack older delivered events (coalesced wakes).

        Acking wake id X means the device woke and synced, which covers every
        event delivered up to X. This keeps ack bookkeeping correct across
        server restarts without an in-memory coalescing map.
        """
        now = utc_now_iso()
        with self._lock:
            row = self._conn.execute(
                "SELECT received_at FROM simple_push_events"
                " WHERE id=? AND device_id=?",
                (event_id, device_id)).fetchone()
            if row is None:
                return False
            self._conn.execute(
                "UPDATE simple_push_events SET acked_at=?, ack_status=?"
                " WHERE device_id=? AND acked_at IS NULL"
                "   AND delivered_at IS NOT NULL AND received_at<=?",
                (now, status, device_id, row["received_at"]))
            self._conn.execute(
                "UPDATE simple_push_events SET acked_at=?, ack_status=?"
                " WHERE id=? AND device_id=? AND acked_at IS NULL",
                (now, status, event_id, device_id))
            self._conn.commit()
            return True

    def recent_events(self, device_id, limit):
        return self._query(
            "SELECT * FROM simple_push_events WHERE device_id=?"
            " ORDER BY received_at DESC, id DESC LIMIT ?",
            (device_id, limit))

    # -- delivery log -----------------------------------------------------------

    def log_delivery(self, device_id, event_id, status, error=None):
        self._exec(
            "INSERT INTO delivery_log(id, event_id, device_id, status, error,"
            " created_at) VALUES(?,?,?,?,?,?)",
            (new_id("dlv"), event_id, device_id, status,
             error, utc_now_iso()))

    def recent_delivery_errors(self, device_id, limit):
        return self._query(
            "SELECT * FROM delivery_log WHERE device_id=? AND error IS NOT NULL"
            " ORDER BY created_at DESC LIMIT ?",
            (device_id, limit))

    # -- retention (docs: keep 14-30 days) --------------------------------------

    def cleanup(self, retention_days):
        cutoff = iso_from_epoch(time.time() - retention_days * 86400)
        with self._lock:
            self._conn.execute(
                "DELETE FROM delivery_log WHERE created_at<?", (cutoff,))
            self._conn.execute(
                "DELETE FROM simple_push_events"
                " WHERE acked_at IS NOT NULL AND received_at<?", (cutoff,))
            self._conn.execute(
                "DELETE FROM pairing_codes WHERE expires_at<? ",
                (iso_from_epoch(time.time() - 86400),))
            self._conn.commit()


# ---------------------------------------------------------------------------
# In-memory wake hub: long-poll waiters + connected registry
# ---------------------------------------------------------------------------

class WakeHub(object):
    """Per-device condition variables for long-poll delivery.

    "allow one active connection per device / replace stale connection on
    reconnect" is implemented with a generation counter: a newer poll bumps
    the generation and wakes older waiters, which then return an empty 200.
    """

    def __init__(self):
        self._lock = threading.Lock()
        self._conds = {}
        self._generations = {}
        self._event_seq = {}
        self._holders = {}

    def _cond(self, device_id):
        with self._lock:
            if device_id not in self._conds:
                self._conds[device_id] = threading.Condition()
                self._generations[device_id] = 0
                self._event_seq[device_id] = 0
                self._holders[device_id] = 0
            return self._conds[device_id]

    def notify_event(self, device_id):
        cond = self._cond(device_id)
        with cond:
            self._event_seq[device_id] += 1
            cond.notify_all()

    def begin_poll(self, device_id):
        cond = self._cond(device_id)
        with cond:
            self._generations[device_id] += 1
            generation = self._generations[device_id]
            self._holders[device_id] += 1
            cond.notify_all()  # kick out any older waiter
            return cond, generation

    def end_poll(self, device_id):
        cond = self._cond(device_id)
        with cond:
            self._holders[device_id] = max(0, self._holders[device_id] - 1)

    def is_superseded(self, device_id, generation):
        return self._generations.get(device_id, 0) != generation

    def event_seq(self, device_id):
        return self._event_seq.get(device_id, 0)

    def is_connected(self, device_id):
        with self._lock:
            return self._holders.get(device_id, 0) > 0


# ---------------------------------------------------------------------------
# Rate limiting (fixed window, in-memory)
# ---------------------------------------------------------------------------

class RateLimiter(object):
    def __init__(self, limit, window_seconds):
        self.limit = limit
        self.window = window_seconds
        self._lock = threading.Lock()
        self._buckets = {}

    def allow(self, key):
        now = time.time()
        window_start = int(now / self.window) * self.window
        with self._lock:
            bucket_start, count = self._buckets.get(key, (window_start, 0))
            if bucket_start != window_start:
                bucket_start, count = window_start, 0
            count += 1
            self._buckets[key] = (bucket_start, count)
            if len(self._buckets) > 4096:  # bounded memory
                self._buckets = {k: v for k, v in self._buckets.items()
                                 if v[0] == window_start}
            return count <= self.limit


# ---------------------------------------------------------------------------
# HTTP handler
# ---------------------------------------------------------------------------

STORE = None
HUB = WakeHub()
RL_SIMPLE_PUSH = None
RL_PAIRING = None
STARTED_AT = utc_now_iso()

ROUTE_SIMPLE_PUSH = re.compile(r"^/tgxbb10/simple-push/([^/]+)$")
ROUTE_DEVICE = re.compile(r"^/tgxbb10/device/([^/]+)$")
ROUTE_ADMIN_DEVICES = re.compile(r"^/tgxbb10/admin/devices$")
ROUTE_ADMIN_DEVICE = re.compile(r"^/tgxbb10/admin/devices/([^/]+)$")
ROUTE_ADMIN_DEVICE_ACTION = re.compile(
    r"^/tgxbb10/admin/devices/([^/]+)/(disable|enable|pairing-code|test-wake|events)$")


def simple_push_endpoint_for(device_id):
    return "%s/tgxbb10/simple-push/%s" % (CONFIG.base_url, device_id)


def wake_websocket_url_for(device_id):
    parsed = urlparse(CONFIG.base_url)
    ws_scheme = "wss" if parsed.scheme == "https" else "ws"
    return "%s://%s/tgxbb10/device/%s" % (ws_scheme, parsed.netloc, device_id)


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    server_version = SERVER_NAME + "/" + SERVER_VERSION

    # -- plumbing -------------------------------------------------------------

    def log_message(self, fmt, *args):  # route BaseHTTPRequestHandler logs
        log.debug("http %s %s", self.client_ip(), fmt % args)

    def client_ip(self):
        if CONFIG.trust_proxy:
            forwarded = self.headers.get("X-Forwarded-For")
            if forwarded:
                return forwarded.split(",")[0].strip()
        return self.client_address[0]

    def read_body(self):
        length_header = self.headers.get("Content-Length")
        if length_header is None:
            return b""
        try:
            length = int(length_header)
        except ValueError:
            return None
        if length < 0 or length > CONFIG.max_body_bytes:
            return None
        remaining = length
        chunks = []
        while remaining > 0:
            chunk = self.rfile.read(min(remaining, 65536))
            if not chunk:
                break
            chunks.append(chunk)
            remaining -= len(chunk)
        return b"".join(chunks)

    def respond(self, status, body_text=None, content_type="application/json"):
        body = b"" if body_text is None else body_text.encode("utf-8")
        self.send_response(status)
        if body:
            self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        if body:
            try:
                self.wfile.write(body)
            except (BrokenPipeError, ConnectionResetError):
                pass

    def respond_json(self, status, pairs):
        self.respond(status, flat_json(pairs))

    def respond_error(self, status, message, extra=None):
        pairs = {"error": message}
        if extra:
            pairs.update(extra)
        self.respond_json(status, pairs)

    def respond_admin_json(self, status, obj):
        # Admin responses are consumed by curl/humans, not by the BB10 strict
        # parser, so nested objects/numbers are allowed here.
        self.respond(status, json.dumps(obj, ensure_ascii=True, indent=2) + "\n")

    # -- auth -----------------------------------------------------------------

    def check_admin(self):
        if not CONFIG.admin_token:
            self.respond_error(503, "admin token not configured")
            return False
        header = self.headers.get("Authorization", "")
        token = ""
        if header.startswith("Bearer "):
            token = header[len("Bearer "):].strip()
        elif self.headers.get("X-Admin-Token"):
            token = self.headers.get("X-Admin-Token").strip()
        if not token or not hmac.compare_digest(token, CONFIG.admin_token):
            log.warning("admin auth failed from %s", self.client_ip())
            self.respond_error(401, "unauthorized")
            return False
        return True

    def check_device_hmac(self, method, device_id):
        """Verify 'Authorization: TGXBB10-HMAC <ts>:<sig>' (client contract).

        Signature = base64(HMAC-SHA256(secret,
            "<METHOD>\\n<path[?query]>\\n<timestamp>\\n<device-id>"))
        as built by the client's addWakeAuthHeaders()/wakePathForAuth().
        Returns the device row on success, or None (response already sent).
        """
        device = STORE.get_device(device_id)
        if device is None:
            self.respond_error(404, "unknown device")
            return None
        if not device["enabled"]:
            self.respond_error(403, "device disabled")
            return None
        if not device["secret"]:
            self.respond_error(403, "device not paired")
            return None

        header = self.headers.get("Authorization", "")
        prefix = "TGXBB10-HMAC "
        if not header.startswith(prefix):
            self.respond_error(401, "missing TGXBB10-HMAC authorization")
            return None
        try:
            timestamp_text, signature = header[len(prefix):].strip().split(":", 1)
            timestamp = int(timestamp_text)
        except ValueError:
            self.respond_error(401, "malformed authorization header")
            return None

        if abs(time.time() - timestamp) > CONFIG.hmac_max_skew_seconds:
            log.warning("hmac timestamp skew device=%s from=%s",
                        mask_device_id(device_id), self.client_ip())
            self.respond_error(401, "timestamp out of range")
            return None

        header_device_id = self.headers.get("X-TGXBB10-Device-Id")
        if header_device_id is not None and header_device_id != device_id:
            self.respond_error(401, "device id mismatch")
            return None

        # self.path is the raw request target: path plus ?query if present,
        # exactly what the client signs via wakePathForAuth().
        message = "%s\n%s\n%s\n%s" % (
            method.upper(), self.path, timestamp_text, device_id)
        expected = base64.b64encode(
            hmac.new(device["secret"].encode("utf-8"),
                     message.encode("utf-8"),
                     hashlib.sha256).digest()).decode("ascii")
        if not hmac.compare_digest(expected, signature.strip()):
            log.warning("hmac signature mismatch device=%s from=%s",
                        mask_device_id(device_id), self.client_ip())
            self.respond_error(401, "invalid signature")
            return None
        return device

    # -- HTTP verbs ------------------------------------------------------------

    def do_GET(self):
        path = urlparse(self.path).path
        if path == "/healthz":
            self.respond_json(200, {"status": "ok",
                                    "server": SERVER_NAME,
                                    "version": SERVER_VERSION,
                                    "started_at": STARTED_AT})
            return

        match = ROUTE_DEVICE.match(path)
        if match:
            self.handle_device_poll(match.group(1))
            return

        if ROUTE_ADMIN_DEVICES.match(path):
            if self.check_admin():
                self.handle_admin_list_devices()
            return

        match = ROUTE_ADMIN_DEVICE_ACTION.match(path)
        if match and match.group(2) == "events":
            if self.check_admin():
                self.handle_admin_device_events(match.group(1))
            return

        match = ROUTE_ADMIN_DEVICE.match(path)
        if match:
            if self.check_admin():
                self.handle_admin_device_show(match.group(1))
            return

        self.respond_error(404, "not found")

    def do_PUT(self):
        path = urlparse(self.path).path
        match = ROUTE_SIMPLE_PUSH.match(path)
        if match:
            self.handle_simple_push(match.group(1))
            return
        self.respond_error(404, "not found")

    def do_POST(self):
        path = urlparse(self.path).path

        if path == "/tgxbb10/pair":
            self.handle_pair()
            return

        match = ROUTE_DEVICE.match(path)
        if match:
            self.handle_device_post(match.group(1))
            return

        if ROUTE_ADMIN_DEVICES.match(path):
            if self.check_admin():
                self.handle_admin_create_device()
            return

        match = ROUTE_ADMIN_DEVICE_ACTION.match(path)
        if match:
            if self.check_admin():
                self.handle_admin_device_action(match.group(1), match.group(2))
            return

        self.respond_error(404, "not found")

    # -- public: Telegram Simple Push -------------------------------------------

    def handle_simple_push(self, device_id):
        if not is_safe_device_id(device_id):
            self.respond_error(404, "unknown device")
            return
        if not RL_SIMPLE_PUSH.allow("sp:%s:%s" % (self.client_ip(), device_id)):
            log.warning("simple-push rate limited device=%s from=%s",
                        mask_device_id(device_id), self.client_ip())
            self.respond_error(429, "rate limited")
            return

        device = STORE.get_device(device_id)
        if device is None:
            self.respond_error(404, "unknown device")
            return
        if not device["enabled"]:
            self.respond_error(403, "device disabled")
            return

        body = self.read_body()
        if body is None:
            self.respond_error(413, "body too large")
            return

        # Expected body: "version=<opaque>". The value is opaque; store it for
        # diagnostics only (docs: do not treat it as a Telegram message id).
        version = None
        try:
            text = body.decode("utf-8", "replace")
            fields = parse_qs(text, keep_blank_values=True)
            if "version" in fields and fields["version"]:
                version = fields["version"][0][:256]
            elif text.strip():
                version = text.strip()[:256]
        except Exception:
            version = None

        event_id = STORE.enqueue_event(device_id, "simple_push", version)
        STORE.touch_device(device_id, "last_simple_push_received_at")
        STORE.log_delivery(device_id, event_id, "queued")
        HUB.notify_event(device_id)
        log.info("simple-push accepted device=%s event=%s version_len=%d",
                 mask_device_id(device_id), event_id,
                 len(version) if version else 0)
        # Return 200 quickly; never block on the BB10 being online.
        self.respond_json(200, {"status": "accepted", "id": event_id})

    # -- public: pairing ----------------------------------------------------------

    def handle_pair(self):
        if not RL_PAIRING.allow("pair:%s" % self.client_ip()):
            log.warning("pairing rate limited from=%s", self.client_ip())
            self.respond_error(429, "rate limited")
            return

        body = self.read_body()
        if body is None:
            self.respond_error(413, "body too large")
            return

        pairing_code = None
        text = body.decode("utf-8", "replace").strip()
        if text.startswith("{"):
            try:
                parsed = json.loads(text)
                if isinstance(parsed, dict) and isinstance(
                        parsed.get("pairing_code"), str):
                    pairing_code = parsed["pairing_code"].strip()
            except ValueError:
                pass
        else:
            fields = parse_qs(text, keep_blank_values=True)
            if fields.get("pairing_code"):
                pairing_code = fields["pairing_code"][0].strip()

        if not pairing_code or len(pairing_code) > 128:
            self.respond_error(400, "missing pairing_code")
            return

        device_id, error = STORE.take_pairing_code(pairing_code)
        if error is not None:
            # Flat strings-only error body; the client maps "expired"/"invalid"
            # status values to user-visible pairing failures.
            status = "expired" if error == "expired" else "invalid"
            log.warning("pairing rejected reason=%s from=%s", error, self.client_ip())
            self.respond_json(404 if error == "invalid" else 410,
                              {"error": "pairing code %s" % error,
                               "status": status})
            return

        device = STORE.get_device(device_id)
        if device is None or not device["enabled"]:
            self.respond_json(403, {"error": "device disabled",
                                    "status": "invalid"})
            return

        secret = new_device_secret()
        STORE.set_device_secret(device_id, secret)
        STORE.touch_device(device_id, "last_seen_at")
        log.info("device paired device=%s from=%s",
                 mask_device_id(device_id), self.client_ip())

        # Response contract: exactly the flat strings-only object parsed by
        # ApplicationUI::pairPrivatePushWithMockResponse().
        self.respond_json(200, {
            "device_id": device_id,
            "device_secret": secret,
            "simple_push_endpoint": simple_push_endpoint_for(device_id),
            "wake_websocket_url": wake_websocket_url_for(device_id),
        })

    # -- device wake channel (HTTPS long-poll fallback) ---------------------------

    def poll_hold_deadline(self):
        hold = CONFIG.poll_hold_seconds
        heartbeat_header = self.headers.get("X-TGXBB10-Heartbeat-Seconds")
        if heartbeat_header:
            try:
                heartbeat = int(heartbeat_header)
                if 30 <= heartbeat <= 86400:
                    # Stay a bit below the client heartbeat so the client sees
                    # the poll finish rather than racing its own timer.
                    hold = min(hold, max(1, heartbeat - 5))
            except ValueError:
                pass
        return time.time() + hold

    def coalesce_and_send(self, device_id, events):
        """Send one telegram_wake for all pending events (docs coalescing rule)."""
        newest = events[-1]
        event_ids = [row["id"] for row in events]
        payload = {
            "type": "telegram_wake",
            "id": newest["id"],
            "source": newest["source"] or "simple_push",
            "version": newest["version"] or "",
            "received_at": newest["received_at"],
        }
        if len(events) > 1:
            # Client parser accepts strings only, so the count is a string.
            payload["pending_count"] = str(len(events))
        STORE.mark_delivered(device_id, event_ids)
        STORE.touch_device(device_id, "last_wake_sent_at")
        for event_id in event_ids:
            STORE.log_delivery(device_id, event_id, "sent")
        log.info("wake sent device=%s wake_id=%s coalesced=%d",
                 mask_device_id(device_id), newest["id"], len(events))
        self.respond_json(200, payload)

    def handle_device_poll(self, device_id):
        if not is_safe_device_id(device_id):
            self.respond_error(404, "unknown device")
            return
        device = self.check_device_hmac("GET", device_id)
        if device is None:
            return

        STORE.touch_device(device_id, "last_seen_at")
        deadline = self.poll_hold_deadline()
        cond, generation = HUB.begin_poll(device_id)
        log.debug("poll begin device=%s hold=%.0fs",
                  mask_device_id(device_id), deadline - time.time())
        try:
            while True:
                events = STORE.pending_events(device_id,
                                              CONFIG.redelivery_seconds)
                if events:
                    self.coalesce_and_send(device_id, events)
                    return

                remaining = deadline - time.time()
                if remaining <= 0:
                    break

                with cond:
                    if HUB.is_superseded(device_id, generation):
                        break  # replaced by a newer poll from the same device
                    seq_before = HUB.event_seq(device_id)
                    cond.wait(timeout=min(remaining, 5.0))
                    if HUB.is_superseded(device_id, generation):
                        break
                    if HUB.event_seq(device_id) == seq_before:
                        continue  # spurious wakeup or timeout slice
        finally:
            HUB.end_poll(device_id)

        # No wake pending: HTTP 200 with EMPTY body. The client treats this as
        # a healthy heartbeat (onWakePollFinished "poll ok empty heartbeat").
        STORE.touch_device(device_id, "last_seen_at")
        log.debug("poll heartbeat device=%s", mask_device_id(device_id))
        self.respond(200, None)

    def handle_device_post(self, device_id):
        if not is_safe_device_id(device_id):
            self.respond_error(404, "unknown device")
            return
        device = self.check_device_hmac("POST", device_id)
        if device is None:
            return

        body = self.read_body()
        if body is None:
            self.respond_error(413, "body too large")
            return
        try:
            payload = json.loads(body.decode("utf-8", "replace") or "{}")
        except ValueError:
            self.respond_error(400, "invalid json")
            return
        if not isinstance(payload, dict):
            self.respond_error(400, "invalid payload")
            return

        payload_type = payload.get("type")
        STORE.touch_device(device_id, "last_seen_at")

        if payload_type == "wake_ack":
            # Client contract (wakeAckPayload): {"type","id","status"} with
            # status "wake_received" today; docs mention "sync_started".
            # Accept any short status string.
            wake_id = str(payload.get("id", ""))[:128]
            status = str(payload.get("status", ""))[:64] or "acked"
            known = STORE.mark_acked(device_id, wake_id, status)
            STORE.touch_device(device_id, "last_ack_at")
            STORE.log_delivery(device_id, wake_id if known else None,
                               "acked" if known else "ack_unknown_event",
                               None if known else "unknown wake id")
            log.info("wake_ack device=%s wake_id=%s status=%s known=%s",
                     mask_device_id(device_id), wake_id or "<empty>",
                     status, known)
            self.respond_json(200, {"status": "ok"})
            return

        if payload_type in ("ping", "heartbeat"):
            # Heartbeat endpoint: client handleWakePayload() understands
            # "pong"/"wake_pong" payloads.
            self.respond_json(200, {"type": "wake_pong",
                                    "time": utc_now_iso()})
            return

        self.respond_error(400, "unsupported type")

    # -- admin ---------------------------------------------------------------------

    def handle_admin_create_device(self):
        body = self.read_body()
        requested_id = None
        if body:
            try:
                parsed = json.loads(body.decode("utf-8", "replace"))
                if isinstance(parsed, dict) and isinstance(
                        parsed.get("device_id"), str):
                    requested_id = parsed["device_id"].strip()
            except ValueError:
                pass

        device_id = requested_id or new_device_id()
        if not is_safe_device_id(device_id):
            self.respond_error(400, "invalid device_id")
            return
        if STORE.get_device(device_id) is not None:
            self.respond_error(409, "device already exists")
            return

        STORE.create_device(device_id)
        code = new_pairing_code()
        STORE.create_pairing_code(device_id, code, CONFIG.pairing_ttl_seconds)
        log.info("admin created device=%s", mask_device_id(device_id))
        self.respond_admin_json(200, {
            "device_id": device_id,
            "pairing_code": code,
            "pairing_code_expires_at": iso_from_epoch(
                time.time() + CONFIG.pairing_ttl_seconds),
            "simple_push_endpoint": simple_push_endpoint_for(device_id),
            "wake_websocket_url": wake_websocket_url_for(device_id),
        })

    def device_diag(self, device):
        device_id = device["device_id"]
        return {
            "device_id": device_id,
            "enabled": bool(device["enabled"]),
            "paired": bool(device["secret"]),
            "connected": HUB.is_connected(device_id),
            "mode": device["mode"],
            "created_at": device["created_at"],
            "last_seen_at": device["last_seen_at"],
            "last_simple_push_received_at": device["last_simple_push_received_at"],
            "last_wake_sent_at": device["last_wake_sent_at"],
            "last_ack_at": device["last_ack_at"],
            "pending_wake_count": STORE.pending_count(device_id),
        }

    def handle_admin_list_devices(self):
        devices = [self.device_diag(row) for row in STORE.list_devices()]
        self.respond_admin_json(200, {"devices": devices,
                                      "server_version": SERVER_VERSION})

    def handle_admin_device_show(self, device_id):
        device = STORE.get_device(device_id)
        if device is None:
            self.respond_error(404, "unknown device")
            return
        diag = self.device_diag(device)
        diag["recent_delivery_errors"] = [
            {"created_at": row["created_at"], "status": row["status"],
             "event_id": row["event_id"], "error": row["error"]}
            for row in STORE.recent_delivery_errors(device_id, 10)]
        diag["server_version"] = SERVER_VERSION
        self.respond_admin_json(200, diag)

    def handle_admin_device_events(self, device_id):
        if STORE.get_device(device_id) is None:
            self.respond_error(404, "unknown device")
            return
        query = parse_qs(urlparse(self.path).query)
        try:
            limit = min(200, max(1, int(query.get("limit", ["20"])[0])))
        except ValueError:
            limit = 20
        events = [
            {"id": row["id"], "source": row["source"],
             "version": row["version"], "received_at": row["received_at"],
             "delivered_at": row["delivered_at"], "acked_at": row["acked_at"],
             "ack_status": row["ack_status"]}
            for row in STORE.recent_events(device_id, limit)]
        self.respond_admin_json(200, {"device_id": device_id, "events": events})

    def handle_admin_device_action(self, device_id, action):
        device = STORE.get_device(device_id)
        if device is None:
            self.respond_error(404, "unknown device")
            return

        if action == "disable":
            STORE.set_device_enabled(device_id, False)
            log.info("admin disabled device=%s", mask_device_id(device_id))
            self.respond_admin_json(200, {"device_id": device_id,
                                          "enabled": False})
            return

        if action == "enable":
            STORE.set_device_enabled(device_id, True)
            log.info("admin enabled device=%s", mask_device_id(device_id))
            self.respond_admin_json(200, {"device_id": device_id,
                                          "enabled": True})
            return

        if action == "pairing-code":
            # Re-pairing / secret rotation: issue a fresh one-time code.
            # The old secret stays valid until the new pairing completes.
            code = new_pairing_code()
            STORE.create_pairing_code(device_id, code,
                                      CONFIG.pairing_ttl_seconds)
            log.info("admin issued pairing code device=%s",
                     mask_device_id(device_id))
            self.respond_admin_json(200, {
                "device_id": device_id,
                "pairing_code": code,
                "pairing_code_expires_at": iso_from_epoch(
                    time.time() + CONFIG.pairing_ttl_seconds),
            })
            return

        if action == "test-wake":
            event_id = STORE.enqueue_event(device_id, "test_wake", "test")
            STORE.log_delivery(device_id, event_id, "queued")
            HUB.notify_event(device_id)
            log.info("admin test-wake device=%s event=%s",
                     mask_device_id(device_id), event_id)
            self.respond_admin_json(200, {"device_id": device_id,
                                          "event_id": event_id,
                                          "status": "queued"})
            return

        self.respond_error(404, "unknown action")


# ---------------------------------------------------------------------------
# Retention cleanup thread
# ---------------------------------------------------------------------------

def cleanup_loop(stop_event):
    while not stop_event.wait(3600):
        try:
            STORE.cleanup(CONFIG.retention_days)
            log.debug("retention cleanup done")
        except Exception:
            log.exception("retention cleanup failed")


# ---------------------------------------------------------------------------
# Entry point
# ---------------------------------------------------------------------------

def main():
    global STORE, RL_SIMPLE_PUSH, RL_PAIRING

    level = {"debug": logging.DEBUG, "info": logging.INFO,
             "warn": logging.WARNING, "warning": logging.WARNING,
             "error": logging.ERROR}.get(CONFIG.log_level.lower(), logging.INFO)
    logging.basicConfig(
        level=level,
        format="%(asctime)s %(levelname)s %(name)s %(message)s")

    if not CONFIG.admin_token:
        log.warning("TGXBB10_PUSH_ADMIN_TOKEN is not set;"
                    " admin endpoints will refuse all requests")
    if urlparse(CONFIG.base_url).scheme != "https":
        log.warning("TGXBB10_PUSH_BASE_URL is not https (%s);"
                    " the BB10 client only accepts https/wss pairing URLs",
                    CONFIG.base_url)

    STORE = Store(CONFIG.db_path)
    RL_SIMPLE_PUSH = RateLimiter(*CONFIG.rl_simple_push)
    RL_PAIRING = RateLimiter(*CONFIG.rl_pairing)

    server = ThreadingHTTPServer((CONFIG.listen_host, CONFIG.listen_port),
                                 Handler)
    server.daemon_threads = True

    stop_event = threading.Event()
    cleaner = threading.Thread(target=cleanup_loop, args=(stop_event,),
                               name="cleanup", daemon=True)
    cleaner.start()

    def shutdown(signum, _frame):
        log.info("signal %s received, shutting down", signum)
        stop_event.set()
        threading.Thread(target=server.shutdown, daemon=True).start()

    signal.signal(signal.SIGTERM, shutdown)
    signal.signal(signal.SIGINT, shutdown)

    log.info("%s %s listening on %s:%d db=%s base_url=%s",
             SERVER_NAME, SERVER_VERSION,
             CONFIG.listen_host, CONFIG.listen_port,
             CONFIG.db_path, CONFIG.base_url)
    try:
        server.serve_forever(poll_interval=0.5)
    finally:
        server.server_close()
        log.info("stopped")


if __name__ == "__main__":
    main()
