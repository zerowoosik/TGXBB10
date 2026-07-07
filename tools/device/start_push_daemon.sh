# TGXBB10 headless push daemon starter (run ON the rooted BB10 device as root).
#
# Usage (from the Windows node):
#   PLINK.EXE -batch -ssh root@169.254.0.1 -i C:\bb10dev\bb10ssh\private.ppk \
#     "sh /accounts/1000/shared/misc/TGXBB10/start_push_daemon.sh"
#
# Prerequisites:
#   1. The app must have run once in "개인 VPS 푸시" mode with paired
#      credentials so /accounts/1000/shared/misc/TGXBB10/push_daemon.conf exists.
#   2. Find the installed app dir:  ls /apps | grep tgxbb10
#
# The device shell is ksh; no printf, plain echo interprets \n.

APP_DIR=$(ls -d /apps/com.tgxbb10.tdlibtest* 2>/dev/null | tail -1)
if [ -z "$APP_DIR" ]; then
    echo "TGXBB10 app not installed"
    exit 1
fi
WRAPPER="$APP_DIR/native/gcc9-runtime/tdlib_wrapper"
if [ ! -x "$WRAPPER" ]; then
    echo "wrapper not found: $WRAPPER"
    exit 1
fi
CONF=/accounts/1000/shared/misc/TGXBB10/push_daemon.conf
if [ ! -f "$CONF" ]; then
    echo "config missing: $CONF (run the app once in private VPS push mode)"
    exit 1
fi

# Stop a previous instance if any.
OLD=$(pidin -F "%a %A" | grep push-daemon | grep -v grep | sed 's/^ *//' | cut -d' ' -f1)
if [ -n "$OLD" ]; then
    echo "stopping old daemon pid=$OLD"
    kill "$OLD" 2>/dev/null
    sleep 1
fi

cd "$APP_DIR/native" || exit 1
LD_LIBRARY_PATH="$APP_DIR/native/gcc9-runtime/tdlib-gcc9/lib:$LD_LIBRARY_PATH" \
    nohup "$WRAPPER" --push-daemon >/accounts/1000/shared/misc/TGXBB10/push_daemon_stdout.log 2>&1 &
echo "push daemon started pid=$!"
echo "log: /accounts/1000/shared/misc/TGXBB10/push_daemon.log"
