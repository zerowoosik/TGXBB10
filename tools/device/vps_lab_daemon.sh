# TGXBB10 VPS push lab - device-side daemon control (run ON the BB10 as root).
# Deployed to /accounts/1000/shared/misc/TGXBB10/ by tools/vps_push_lab.sh
# deploy-conf. Device shell is ksh: no printf/head/nohup, plain echo
# interprets \n (that is how the launcher PPS two-line write works).
#
# Root shells cannot exec app binaries directly (pathtrust) - the verified
# way to run the headless daemon is launching the standalone pushd app
# (com.tgxbb10.pushd) through the navigator launcher PPS. The daemon itself
# guarantees single instance via its fcntl lock.
#
# Usage: sh vps_lab_daemon.sh start|stop|status|log|clean

BASE=/accounts/1000/shared/misc/TGXBB10
CMD=$1

DNAME=`ls /apps | grep tgxbb10.pushd | tail -1`

case "$CMD" in
start)
    if [ -z "$DNAME" ]; then
        echo "pushd helper app not installed (make package-pushd + sideload first)"
        exit 1
    fi
    if [ ! -f "$BASE/push_daemon.conf" ]; then
        echo "push_daemon.conf missing - deploy it first (daemon exits without it)"
        exit 1
    fi
    echo "msg::start\ndat::$DNAME" > /pps/services/launcher/control
    sleep 2
    RUNNING=`pidin -F "%a %A" | grep tgxbb10.pushd | grep -v grep`
    if [ -n "$RUNNING" ]; then
        echo "daemon running: $RUNNING"
    else
        echo "daemon NOT running after start - check $BASE/push_daemon.log"
        exit 1
    fi
    ;;
stop)
    if [ -n "$DNAME" ]; then
        echo "msg::stop\ndat::$DNAME" > /pps/services/launcher/control
        sleep 1
    fi
    RUNNING=`pidin -F "%a %A" | grep tgxbb10.pushd | grep -v grep`
    if [ -n "$RUNNING" ]; then
        echo "still running: $RUNNING"
    else
        echo "daemon stopped"
    fi
    ;;
status)
    RUNNING=`pidin -F "%a %A" | grep tgxbb10.pushd | grep -v grep`
    if [ -n "$RUNNING" ]; then
        echo "running: $RUNNING"
    else
        echo "not running"
    fi
    ;;
log)
    echo "--- push_daemon.log (tail) ---"
    tail -n 40 $BASE/push_daemon.log 2>/dev/null
    echo "--- push_daemon_events.jsonl (tail) ---"
    tail -n 10 $BASE/push_daemon_events.jsonl 2>/dev/null
    ;;
clean)
    : > $BASE/push_daemon.log 2>/dev/null
    : > $BASE/push_daemon_events.jsonl 2>/dev/null
    echo "daemon log + spool truncated"
    ;;
*)
    echo "usage: sh vps_lab_daemon.sh start|stop|status|log|clean"
    exit 1
    ;;
esac
