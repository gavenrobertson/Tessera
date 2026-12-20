#!/bin/sh
# Regression tests for the tessera command line: option checking and
# prompt exit on Ctrl+C / SIGTERM. Usage: cli_test.sh TESSERA EXAMPLES_DIR
set -u
tessera=$1
examples=$2
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
failed=0

fail() {
    echo "FAIL: $*"
    failed=1
}

# expect_exit CODE PATTERN -- ARGS...: run tessera, check exit code and stderr.
expect_exit() {
    want=$1
    pattern=$2
    shift 3
    # timeout(1) stops a run that ignores the option and listens forever.
    timeout -s KILL 10 "$tessera" "$@" </dev/null >/dev/null 2>"$work/err"
    got=$?
    [ "$got" = "$want" ] || fail "tessera $*: exit $got, wanted $want"
    [ -z "$pattern" ] || grep -q -- "$pattern" "$work/err" || fail "tessera $*: stderr lacks '$pattern': $(head -1 "$work/err")"
}

# Unknown or misplaced options are usage errors that name the option.
expect_exit 2 "unknown option --callsgn" -- send --lat 1 --lon 2 --callsgn FOO
expect_exit 2 "unknown option --cuont" -- listen --cuont 1
expect_exit 2 "unknown option --prety" -- validate --prety "$examples/atak_position.xml"
expect_exit 2 "listen doesn't take --pretty" -- listen --pretty
expect_exit 2 "send doesn't take --raw" -- send --raw --lat 1 --lon 2
expect_exit 2 "validate doesn't take --to" -- validate --to mcast "$examples/atak_position.xml"
expect_exit 2 "not both" -- send --lat 1 --lon 2 --key-password a --key-password-file b
expect_exit 1 "can't open $work/missing" -- send --lat 1 --lon 2 --key-password-file "$work/missing"
expect_exit 0 "" -- validate "$examples/atak_position.xml"

# stopped_within PID SECONDS: true if PID exits within SECONDS after a signal.
stopped_within() {
    i=0
    while [ "$i" -lt "$(($2 * 10))" ]; do
        kill -0 "$1" 2>/dev/null || return 0
        sleep 0.1
        i=$((i + 1))
    done
    kill -KILL "$1" 2>/dev/null
    return 1
}

# Ctrl+C during a long --interval stops the program promptly.
for sig in INT TERM; do
    "$tessera" send --lat 1 --lon 2 --count 3 --interval 60 --to mcast://239.2.3.1:16969 >/dev/null 2>"$work/send" &
    pid=$!
    sleep 1
    if grep -q "^sent" "$work/send"; then
        kill -"$sig" "$pid"
        stopped_within "$pid" 2 || fail "send --interval 60 ignored SIG$sig"
    else
        kill -KILL "$pid" 2>/dev/null
        echo "skipping send SIG$sig check: no multicast route ($(head -1 "$work/send"))"
    fi
    wait "$pid" 2>/dev/null
done

# SIGTERM while validate waits on stdin stops it. (A background job of a
# non-interactive shell starts with SIGINT ignored, so test with SIGTERM.)
mkfifo "$work/fifo"
sleep 30 >"$work/fifo" &
writer=$!
"$tessera" validate <"$work/fifo" >/dev/null 2>&1 &
pid=$!
sleep 0.5
kill -TERM "$pid"
stopped_within "$pid" 2 || fail "validate reading stdin ignored SIGTERM"
wait "$pid" 2>/dev/null
kill "$writer" 2>/dev/null

[ "$failed" = 0 ] && echo "all cli tests passed"
exit "$failed"
