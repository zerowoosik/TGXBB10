# TGXBB10 TDLib backend smoke test

TGXBB10 is a BB10 Cascades smoke project for the TBBX TDLib stack.

## Current conclusion

The stable TBBX-like route is:

```text
Cascades UI -> QProcess td_backend -> dlopen libtdjson.so.1.8.61 -> TDLib
```

The earlier direct route:

```text
Cascades/probe -> dlopen libtdjson.so.1.8.61
```

is kept only as a diagnostic path. It is fragile on BB10 because `libtdjson` has GCC 9-era versioned C++ symbol needs, while the Cascades app lives in a different runtime/linker environment. TBBX avoids mixing that directly into the UI process by running `td_backend` as a separate process.

## What the app now tests

- Packages TBBX `td_backend`, `libtdjson.so.1.8.61`, and `libz.so.2`.
- Starts `app/native/td_backend` with `QProcess`.
- Sets TDLib smoke env vars:
  - `TG_API_ID=1`
  - `TG_API_HASH=0123456789abcdef0123456789abcdef`
  - `TD_AUTO_SET_PARAMS=1`
  - `TDLIB_DB_DIR=<appdata>/tdlib-db`
  - `TDLIB_FILES_DIR=<appdata>/cache/tdlib-files`
  - `TDLIB_LOG_FILE=/accounts/1000/shared/misc/TGXBB10/tdlib.log`
  - `BACKEND_EVENTS_FILE=/accounts/1000/shared/misc/TGXBB10/backend_events.jsonl`
- Sends `ping`, `state`, `params`, `state` to the backend stdin.
- Captures backend stdout/stderr and event-file output.
- Writes fresh logs to both:
  - `/accounts/1000/shared/misc/TGXBB10/tdlib_smoke.log`
  - `/accounts/1000/shared/documents/tdlib_smoke.log`

The QML also runs the smoke test once on app creation, so opening the app should generate a fresh log even before pressing the button.

## Expected result

The best smoke result is:

```text
BACKEND_READY
RESULT: PASS_BACKEND_READY
```

This proves that the TBBX backend process can start inside TGXBB10, load `libtdjson.so.1.8.61`, create a TDLib client, and reach the backend command loop.

Important failure results:

```text
RESULT: FAIL_TDLIB_DLOPEN
```

`td_backend` itself started, but TDLib did not load.

```text
RESULT: FAIL_MISSING_API_ENV
```

The backend ran but did not see API env vars.

```text
RESULT: FAIL_BACKEND_START
```

`QProcess` could not launch `td_backend`; check packaging and executable permissions.

```text
RESULT: FAIL_TDLIB_DB_LOCKED
```

The TDLib DB directory is locked by another backend process.

## Build

```powershell
C:\bbndk_api\host_10_3_1_12\win32\x86\usr\bin\make.exe package-dev
```

The output BAR is:

```text
TGXBB10-Device-Debug.bar
```

## Notes

- `td_backend` comes from the TBBX BAR and is intentionally treated as a black-box compatibility backend for this smoke.
- `tdprobe` is still built, but it is no longer the main proof path.
- Real login still needs a real Telegram API ID/hash and user auth flow. The smoke uses dummy values only to prove the native TDLib/backend path.
