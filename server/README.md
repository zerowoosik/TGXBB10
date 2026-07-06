# tgxbb10-pushd — TGXBB10 Private VPS Push Relay

Single-process wake relay for TGXBB10 (BB10). It receives Telegram Simple
Push `PUT` requests and wakes the paired BB10 device over an authenticated
HTTPS long-poll channel. It never touches Telegram content — the phone syncs
real messages through its own local TDLib session.

- Design doc: `docs/TGXBB10_VPS_PUSH_SERVER_HANDOFF.md`
- Client doc: `docs/TGXBB10_CLIENT_PUSH_HANDOFF.md`
- Client contract source of truth: `src/applicationui.cpp`
  (`beginWakePoll`, `sendWakeAck`, `addWakeAuthHeaders`,
  `pairPrivatePushWithMockResponse`, `parseStrictFlatJsonObject`)

Python 3 standard library only (3.7+; sqlite3, http.server, hmac). No pip
dependencies.

## Files

| File | Purpose |
|---|---|
| `tgxbb10_pushd.py` | The whole service (HTTP endpoints, SQLite storage, wake queue, rate limits) |
| `tgxbb10-pushd.service` | systemd unit with sandboxing |
| `config.env.example` | Environment template for `/etc/tgxbb10-pushd/config.env` |
| `selftest.sh` | curl-based end-to-end test (pairing → wake → ack) |

## Protocol summary (matches the current TGXBB10 client exactly)

| # | Endpoint | Auth | Notes |
|---|---|---|---|
| 1 | `PUT /tgxbb10/simple-push/<device-id>` | none (rate-limited) | Body `version=<opaque>`. 200 accepted / 404 unknown / 403 disabled / 429 limited |
| 2 | `POST /tgxbb10/pair` | pairing code (one-time, TTL) | Body `{"pairing_code":"..."}`. Returns flat JSON: `device_id`, `device_secret`, `simple_push_endpoint`, `wake_websocket_url` |
| 3 | `GET /tgxbb10/device/<device-id>` | `TGXBB10-HMAC` | **Long-poll** wake channel (the client converts its stored `wss://` URL to `https://` and GETs it). 200 + empty body = heartbeat; 200 + `{"type":"telegram_wake",...}` = wake |
| 4 | `POST /tgxbb10/device/<device-id>` | `TGXBB10-HMAC` | `{"type":"wake_ack","id":"<evt>","status":"wake_received"}`; also `{"type":"ping"}` → `{"type":"wake_pong"}` |
| 5 | `/tgxbb10/admin/*`, `/healthz` | `Authorization: Bearer <admin token>` | Diagnostics / device management (below) |

Device HMAC (client `addWakeAuthHeaders`):

```text
Authorization: TGXBB10-HMAC <unix-ts>:<base64 HMAC-SHA256>
key     = raw device_secret (UTF-8)
message = "<METHOD>\n<path[?query]>\n<unix-ts>\n<device-id>"
```

Hard client-compat rules (do not "improve" these):

- Every JSON body sent to the device must be a **flat object with string
  values only** (`pending_count` is sent as `"4"`, not `4`). The BB10 parser
  rejects anything else.
- The wake poll must answer **HTTP 200**; any 4xx/5xx sends the client into
  reconnect backoff (5/30/120/300 s).
- After each finished poll the client waits one heartbeat interval
  (default 300 s) before polling again — so the server holds the poll open
  (`TGXBB10_PUSH_POLL_HOLD_SECONDS`, default 240 s) to keep wake latency low.
- The client acks with `status:"wake_received"` (docs said `sync_started`);
  the server accepts any short status string.

### Admin endpoints

```text
GET  /healthz                                        liveness (no auth)
POST /tgxbb10/admin/devices                          create device + one-time pairing code
GET  /tgxbb10/admin/devices                          list devices with diagnostics
GET  /tgxbb10/admin/devices/<id>                     device diagnostics (connected, last_seen_at,
                                                     last_wake_sent_at, last_ack_at, pending count,
                                                     recent delivery errors, server version)
POST /tgxbb10/admin/devices/<id>/disable             disable (Simple Push → 403, wake auth → 403)
POST /tgxbb10/admin/devices/<id>/enable              re-enable
POST /tgxbb10/admin/devices/<id>/pairing-code        issue new pairing code (re-pair / secret rotation)
POST /tgxbb10/admin/devices/<id>/test-wake           queue a synthetic wake (source=test_wake)
GET  /tgxbb10/admin/devices/<id>/events?limit=20     recent wake events tail
```

## Installation on a VPS

```bash
# 1. user + directories
sudo useradd --system --home /var/lib/tgxbb10-pushd --shell /usr/sbin/nologin tgxbb10
sudo mkdir -p /opt/tgxbb10-pushd /etc/tgxbb10-pushd

# 2. deploy files (from this repo's server/ directory)
sudo cp tgxbb10_pushd.py README.md /opt/tgxbb10-pushd/
sudo cp tgxbb10-pushd.service /etc/systemd/system/
sudo cp config.env.example /etc/tgxbb10-pushd/config.env
sudo chmod 600 /etc/tgxbb10-pushd/config.env

# 3. edit config: base URL, admin token (openssl rand -hex 32)
sudo vi /etc/tgxbb10-pushd/config.env

# 4. start
sudo systemctl daemon-reload
sudo systemctl enable --now tgxbb10-pushd
sudo systemctl status tgxbb10-pushd
journalctl -u tgxbb10-pushd -f
```

The SQLite DB is created at `/var/lib/tgxbb10-pushd/push.sqlite3`
(`StateDirectory=` in the unit creates the directory with mode 0700).

## TLS / reverse proxy (summary of the handoff doc section)

Production shape: `Internet → nginx/caddy TLS :443 → tgxbb10-pushd on
127.0.0.1:8480`. TLS is mandatory — Telegram requires an HTTPS Simple Push
endpoint and the BB10 client refuses non-`https`/`wss` pairing URLs.
The proxy must forward `PUT` bodies, keep a small body-size limit, and its
read timeout must exceed `TGXBB10_PUSH_POLL_HOLD_SECONDS`.

nginx example (certbot for the certificate):

```nginx
server {
    listen 443 ssl;
    server_name push.example.com;

    ssl_certificate     /etc/letsencrypt/live/push.example.com/fullchain.pem;
    ssl_certificate_key /etc/letsencrypt/live/push.example.com/privkey.pem;

    client_max_body_size 8k;

    location /tgxbb10/ {
        proxy_pass http://127.0.0.1:8480;
        proxy_http_version 1.1;
        proxy_set_header X-Forwarded-For $proxy_add_x_forwarded_for;
        # long-poll: must exceed TGXBB10_PUSH_POLL_HOLD_SECONDS (240 s)
        proxy_read_timeout 300s;
        proxy_send_timeout 60s;
        proxy_buffering off;
        # future WebSocket upgrade support (harmless for plain HTTP):
        proxy_set_header Upgrade $http_upgrade;
        proxy_set_header Connection $http_connection;
        proxy_set_header Authorization $http_authorization;
    }

    # keep the admin surface off the public internet if possible:
    location /tgxbb10/admin/ {
        allow 127.0.0.1;      # or your management IP allowlist
        deny all;
        proxy_pass http://127.0.0.1:8480;
        proxy_set_header X-Forwarded-For $proxy_add_x_forwarded_for;
    }
}
```

Caddy equivalent (automatic TLS):

```caddyfile
push.example.com {
    reverse_proxy 127.0.0.1:8480 {
        transport http {
            read_timeout 300s
        }
    }
}
```

Set `TGXBB10_PUSH_TRUST_PROXY=1` when behind the proxy so rate limits key on
the real client IP (`X-Forwarded-For`). Access logs must not capture
`Authorization` headers.

## Telegram-side push registration

Nothing is registered on the server side. The **BB10 client** registers the
endpoint with Telegram through its own TDLib session:

```text
registerDevice(deviceTokenSimplePush(endpoint), other_user_ids=[])
endpoint = https://push.example.com/tgxbb10/simple-push/<device-id>
```

In TGXBB10 this happens via the td_backend command
`register_simple_push <endpoint>` (see `ApplicationUI::registerSimplePushEndpoint`).
The endpoint value comes from this server's pairing response
(`simple_push_endpoint`). After registration, Telegram calls
`PUT <endpoint>` with body `version=<opaque>` whenever there is something new;
this server then queues/delivers a `telegram_wake` to the device.

## Operating procedure (pairing a phone)

```bash
TOKEN=<admin token>
BASE=https://push.example.com

# 1. create a device record; note device_id + pairing_code (TTL 600 s, one-time)
curl -X POST -H "Authorization: Bearer $TOKEN" $BASE/tgxbb10/admin/devices

# 2. on the phone: enter VPS URL + pairing code in TGXBB10 settings.
#    The app POSTs /tgxbb10/pair and stores device_id/device_secret/
#    simple_push_endpoint/wake_websocket_url.

# 3. verify
curl -H "Authorization: Bearer $TOKEN" $BASE/tgxbb10/admin/devices/<device-id>
curl -X POST -H "Authorization: Bearer $TOKEN" \
     $BASE/tgxbb10/admin/devices/<device-id>/test-wake

# lost/compromised secret → rotate:
curl -X POST -H "Authorization: Bearer $TOKEN" \
     $BASE/tgxbb10/admin/devices/<device-id>/pairing-code   # then re-pair on phone
# or disable outright:
curl -X POST -H "Authorization: Bearer $TOKEN" \
     $BASE/tgxbb10/admin/devices/<device-id>/disable
```

## Self-test

```bash
cd server
./selftest.sh                       # spins up a scratch instance and tests it
# or against a running server:
SELFTEST_BASE=http://127.0.0.1:8480 SELFTEST_ADMIN_TOKEN=<token> ./selftest.sh
```

Covers: health, admin create, pairing (incl. one-time reuse rejection),
Simple Push accept, long-poll `telegram_wake` delivery (flat strings-only
JSON check), `wake_ack`, diagnostics update, empty-queue heartbeat poll,
admin test-wake, unknown-device 404, bad/stale/missing HMAC 401,
disabled-device 403.

## Security notes

Implemented per the handoff doc: per-device secrets, constant-time
comparisons (`hmac.compare_digest`), HMAC timestamp freshness window
(±300 s default), rate limits on Simple Push and pairing, admin bearer
token, one-time expiring pairing codes (only their SHA-256 hash is stored),
request body size caps, and logs that never contain secrets or
Authorization headers (device ids are masked).

**Documented deviation from the doc:** the doc asks to store only a secret
hash, but the client authenticates with `HMAC-SHA256(raw_secret, ...)`
(see `addWakeAuthHeaders` in `applicationui.cpp`), so the server must keep
the raw secret to verify signatures. Mitigations: DB file mode 0600 inside
a 0700 `StateDirectory`, sandboxed systemd unit, `secret_hash` kept alongside
for diagnostics, secrets never logged, and rotation via
`/pairing-code` + re-pair.

Retention: delivery logs and acked events are purged after
`TGXBB10_PUSH_RETENTION_DAYS` (default 14). Back up
`/var/lib/tgxbb10-pushd/push.sqlite3` if you care about the pairing state
(re-pairing is cheap, so backups are optional). Logs go to journald;
use `journalctl` retention or `logrotate` policy as usual.
