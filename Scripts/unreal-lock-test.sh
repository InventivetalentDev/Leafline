#!/usr/bin/env bash
# Tests for Scripts/unreal-lock.sh (docs/tools.md). Run from Git Bash (or WSL): Scripts/unreal-lock-test.sh
# Uses a lock under this tree's Saved/locktest (git-ignored; LOCKTEST_DIR picks another directory), never the real
# one, and only harmless commands (sleep, true, false; cmd.exe running ping for the Windows part). Takes about a
# minute and a half. It removes nothing: leftovers are moved into Saved/locktest/trash.
cd "$(dirname "$0")/.." || exit 1
T=${LOCKTEST_DIR:-$PWD/Saved/locktest}; mkdir -p "$T/trash" "$T/fakebin" && T=$(cd "$T" && pwd) || exit 1   # POSIX: it goes into PATH
printf '#!/bin/sh\nsleep 3; echo slowhost\n' > "$T/fakebin/hostname"; chmod +x "$T/fakebin/hostname"
export UNREAL_LOCK_SLOTS=1 FOREST_LOCK_DIR=$T/unreal FOREST_LOCK_POLL=1 FOREST_LOCK_REPORT=3 FOREST_LOCK_WATCH=
L=$PWD/Scripts/unreal-lock.sh; D=$FOREST_LOCK_DIR
pass=0; fail=0; n=0
ok() { if [[ $1 == "$2" ]]; then pass=$((pass+1)); echo "  ok   $3 ($1)"; else fail=$((fail+1)); echo "  FAIL $3: got '$1', want '$2'"; fi; }
free() { [[ ! -e $D ]] && echo free || echo held; }
trash() { n=$((n+1)); [[ -e $D/owner ]] && mv "$D/owner" "$T/trash/owner.$n"; for f in "$D"/.owner.*; do [[ -e $f ]] && mv "$f" "$T/trash/"; done; rmdir "$D" 2>/dev/null; true; }
mkowner() { mkdir "$D" && printf '%s\n' "$1" > "$D/owner"; }
if [[ -r /proc/sys/kernel/random/boot_id ]]; then
    WSL=1; BOOT=$(cat /proc/sys/kernel/random/boot_id); NS=$(readlink /proc/self/ns/pid)
    HERE_ID="pidns: $NS
boot: $BOOT"
else
    WSL=0; NS="msys:$(cygpath -m /)"; MYWIN=$(cat /proc/$$/winpid)
    HERE_ID="pidns: $NS"
fi
# kids <pid> <name>: the PIDs of that process's children running <name> (Git Bash has no pgrep; its ps prints PID and
# PPID first, after an optional status letter, and the program's path last).
if command -v pgrep >/dev/null; then kids() { pgrep -P "$1" "$2"; }
else kids() { ps -a | awk -v p="$1" -v n="$2" '{ o = ($1 ~ /^[0-9]+$/) ? 0 : 1 } $(2 + o) == p && $NF ~ ("(^|/)" n "(\\.exe)?$") { print $(1 + o) }'; }; fi
sleeps_under() { local b; for b in $(kids "$1" bash); do kids "$b" sleep; done; kids "$1" sleep; }
# waitfor <command...>: run it every 0.1 s until it prints something, and print that (at most 150 tries). The checks
# wait for events, not fixed times: on a busy machine (Unreal running) the wrapper takes seconds to start its command.
waitfor() { local i out; for (( i = 0; i < 150; i++ )); do out=$("$@" 2>/dev/null); [[ -n $out ]] && { printf '%s\n' "$out"; return 0; }; sleep 0.1; done; return 1; }

echo "== exit codes"
$L t -- true 2>/dev/null; ok $? 0 "true"; ok $(free) free "released after true"
$L t -- false 2>/dev/null; ok $? 1 "false"
$L t -- bash -c 'exit 42' 2>/dev/null; ok $? 42 "exit 42"
$L t -- /nonexistent/cmd 2>/dev/null; ok $? 127 "missing command"; ok $(free) free "released after missing command"
$L t sleep 1 2>/dev/null; ok $? 64 "no --"
out=$(cd /tmp && echo piped | $L "a b" -- bash -c 'printf "%s|" "$@"; cat; pwd' _ "x y" z 2>/dev/null); ok "$out" "x y|z|piped
/tmp" "args, stdin and cwd pass through"

echo "== competing"
# A holds until A.go appears, not for a fixed time: on a busy machine each call of the wrapper takes a second or two.
rm -f "$T/A.go"
( $L A -- bash -c 'echo A-start; for i in $(seq 300); do [ -e "$1" ] && break; sleep 0.1; done; echo A-end' _ "$T/A.go" 2>/dev/null ) > "$T/order" &
for i in $(seq 150); do grep -q '^holder: A$' "$D/owner" 2>/dev/null && break; sleep 0.1; done
$L --no-wait C -- true 2>/dev/null; ok $? 75 "--no-wait while held"
$L --status >/dev/null; ok $? 1 "--status while held"
$L --timeout 0.02 C -- true 2>/dev/null; ok $? 75 "--timeout runs out"
( sleep 3; : > "$T/A.go" ) &      # A ends while B waits
$L B -- echo B-ran 2>/dev/null >> "$T/order"; ok $? 0 "B waited and ran"
wait; ok "$(tr '\n' ' ' < "$T/order")" "A-start A-end B-ran " "B ran only after A ended"
ok $(free) free "free after both"

echo "== signals"
$L s -- sleep 30 2>/dev/null & W=$!; C=$(waitfor kids $W sleep); kill -TERM $W; wait $W; ok $? 143 "TERM to wrapper"
kill -0 "$C" 2>/dev/null; ok $? 1 "child stopped"; ok $(free) free "released after TERM"
set -m   # a script's background jobs ignore SIGINT (and bash can't trap a signal ignored at entry); job control avoids that
$L s -- sleep 30 2>/dev/null & W=$!; waitfor kids $W sleep >/dev/null; kill -INT $W; wait $W; ok $? 130 "INT to wrapper"; ok $(free) free "released after INT"
set +m
$L s -- sleep 30 2>/dev/null & W=$!; kill -KILL $(waitfor kids $W sleep); wait $W; ok $? 137 "child killed"; ok $(free) free "released after child killed"
$L s -- bash -c 'trap "" TERM; sleep 30' 2>/dev/null & W=$!
LEFT=$(waitfor sleeps_under $W)   # the sleep outlives its bash: stopped below
kill -TERM $W; sleep 1; ok $(free) held "child ignoring TERM: still held"
kill -TERM $W; wait $W; ok $? 143 "second TERM kills it"; ok $(free) free "released"
[[ -n $LEFT ]] && kill $LEFT 2>/dev/null

echo "== signal between mkdir and owner (slow hostname)"
PATH=$T/fakebin:$PATH $L slow -- true 2>/dev/null & W=$!
waitfor ls -d "$D" >/dev/null; ok $(free) held "taken, owner not written yet"; kill -TERM $W; wait $W; ok $? 143 "TERM during owner write"; ok $(free) free "dir and temp owner removed"

echo "== stale"
$L k -- sleep 4 2>/dev/null & W=$!; waitfor grep '^holder: k$' "$D/owner" >/dev/null; kill -KILL $W; wait $W 2>/dev/null; sleep 3
$L --status >/dev/null; ok $? 2 "--status: stale"
$L --timeout 1 k2 -- true 2>/dev/null; ok $? 76 "waiting on a stale lock fails"
$L --break-stale k3 -- true 2>/dev/null; ok $? 0 "--break-stale takes it"; ok $(free) free "free after"
mkowner "holder: x
pid: $$
pidstart: 1
$HERE_ID"; $L --status >/dev/null; ok $? 2 "reused PID number: stale"; trash
mkowner "holder: x
pid: $$
pidstart: $(awk '{print $22}' /proc/$$/stat)
$HERE_ID"; $L --status >/dev/null; ok $? 1 "live PID: held"; $L --break-stale --no-wait y -- true 2>/dev/null; ok $? 75 "live holder isn't broken"; trash
mkowner "rv-world 21:30 headless"; $L --break-stale --no-wait y -- true 2>/dev/null; ok $? 75 "hand-written owner: not broken"; trash
mkdir "$D"; $L --status >/dev/null; ok $? 1 "no owner file: held"; trash
if (( WSL )); then
    mkowner "holder: x
pid: 12
pidns: $NS
boot: 0000-old"; $L --status >/dev/null; ok $? 2 "other boot: stale"; trash
    mkowner "holder: x
pid: 999999
pidns: pid:[1]
boot: $BOOT"; $L --break-stale --no-wait y -- true 2>/dev/null; ok $? 75 "other PID namespace: unknown, not broken"; trash
else
    # Windows PIDs are multiples of 4, so 3 never runs.
    mkowner "holder: x
pid: $$
pidstart: 1
pidns: $NS
winpid: 3"; $L --status >/dev/null; ok $? 2 "reused PID number, Windows process gone: stale"; trash
    mkowner "holder: x
pid: 999999
pidns: $NS
winpid: $MYWIN"; $L --status >/dev/null; ok $? 1 "PID not in our table but its bash.exe runs (another session): held"
    $L --break-stale --no-wait y -- true 2>/dev/null; ok $? 75 "  and not broken"; trash
    mkowner "holder: x
pid: 12
pidns: $NS
epoch: 1000"; $L --status >/dev/null; ok $? 2 "taken before Windows started: stale"; trash
    mkowner "holder: x
pid: 12
pidns: msys:X:/elsewhere/"; $L --break-stale --no-wait y -- true 2>/dev/null; ok $? 75 "other MSYS, no Windows PID: unknown, not broken"; trash
    mkowner "holder: x
pid: 12
pidns: msys:X:/elsewhere/
winpid: $MYWIN"; $L --status >/dev/null; ok $? 1 "other MSYS, its bash.exe runs: held"; trash
    mkowner "holder: x
pid: 12
pidns: msys:X:/elsewhere/
winpid: 3"; $L --status >/dev/null; ok $? 2 "other MSYS, Windows process gone: stale"; trash
    mkowner "holder: x
pid: 12
pidns: msys:X:/elsewhere/
winpid: 4"; $L --status >/dev/null; ok $? 2 "other MSYS, Windows PID now another program (System): stale"; trash
    mkowner "holder: x
pid: 999999
pidns: pid:[4026531836]
boot: 1b4e28ba-2fa1-11d2-883f-0016d3cca427
epoch: $(date +%s)"; $L --break-stale --no-wait y -- true 2>/dev/null; ok $? 75 "taken in WSL: unknown, not broken"; trash
    mkowner "holder: x
pid: 999999
pidns: pid:[4026531836]
boot: 1b4e28ba-2fa1-11d2-883f-0016d3cca427
epoch: 1000"; $L --status >/dev/null; ok $? 2 "taken in WSL before Windows started: stale"; trash
    $L o -- bash -c 'cat "$FOREST_LOCK_DIR/owner"' > "$T/owner.seen" 2>/dev/null
    grep -q "^winpid: [0-9]" "$T/owner.seen"; ok $? 0 "owner records the Windows PID"
    grep -q "^boot:" "$T/owner.seen"; ok $? 1 "and no boot line (older WSL copies then wait instead of breaking)"
fi

echo "== a holder that releases while it is being checked is not stale (27 Nov)"
# A holder removes its owner file and then exits. Read before that and checked after it, it used to look gone without
# releasing: waiters exited 76 and --status said STALE while the slot was free or already someone else's.
end=$(( $(date +%s) + 15 )); rounds=0; bad=0
( while (( $(date +%s) < end )); do $L h -- sleep 0.3 2>/dev/null; done ) & H=$!
while (( $(date +%s) < end )); do
    rounds=$((rounds+1))
    $L --status >/dev/null 2>&1; [[ $? == 2 ]] && bad=$((bad+1))
    FOREST_LOCK_POLL=0.3 $L --timeout 0.03 w -- true 2>/dev/null; [[ $? == 76 ]] && bad=$((bad+1))
done
wait $H; ok $bad 0 "a holder taking and releasing over and over: stale verdicts in $rounds rounds of --status and waiting"; trash
if (( ! WSL )) && command -v tasklist.exe >/dev/null; then
    # Step by step. The holder stands in for one in another Git Bash session: its Git Bash PID isn't in our table, so
    # it is judged by its Windows PID, a running bash.exe. The waiter's tasklist.exe (gatebin) holds its answer until
    # the holder has released and exited and the slot has been taken again.
    mkdir -p "$T/gatebin"; rm -f "$T/gate".*
    printf '#!/bin/sh\n: > "%s"\ni=0; while [ ! -e "%s" ] && [ $i -lt 150 ]; do sleep 0.1; i=$((i+1)); done\nexec "%s" "$@"\n' \
        "$T/gate.called" "$T/gate.go" "$(command -v tasklist.exe)" > "$T/gatebin/tasklist.exe"
    chmod +x "$T/gatebin/tasklist.exe"
    bash -c 'sleep 60; :' & H=$!; sleep 1
    mkowner "holder: other-session
pid: 999999
pidns: $NS
winpid: $(cat /proc/$H/winpid)
epoch: $(date +%s)
token: race-1"
    $L --status >/dev/null; ok $? 1 "other session's holder, its bash.exe runs: held"
    PATH=$T/gatebin:$PATH $L B -- echo B-ran > "$T/race.out" 2> "$T/race.err" & B=$!
    for i in $(seq 150); do [[ -e $T/gate.called ]] && break; sleep 0.1; done
    ok "$([[ -e $T/gate.called ]] && echo yes)" yes "the waiter checks the holder's Windows process"
    trash; kill $(kids $H sleep) $H 2>/dev/null; wait $H 2>/dev/null    # the holder releases and exits
    mkowner "holder: next
pid: $$
pidstart: $(awk '{print $22}' /proc/$$/stat)
$HERE_ID
token: race-2"                                                          # and someone else takes the slot
    : > "$T/gate.go"; sleep 3
    kill -0 $B 2>/dev/null; ok $? 0 "  the holder is gone, but the slot was taken again: the waiter keeps waiting"
    trash; wait $B; ok $? 0 "  and takes the slot once it is free"; ok "$(cat "$T/race.out")" B-ran "  and runs"
    grep -q STALE "$T/race.err"; ok $? 1 "  never calling it stale"
    mv "$T/race.err" "$T/trash/race.err.$n"
fi

echo "== a holder in a Git Bash that another program started (as T3, Claude Code and PowerShell start them)"
if (( ! WSL )) && command -v cmd.exe >/dev/null; then
    printf '@set "FOREST_LOCK_DIR=%s"\r\n@set UNREAL_LOCK_SLOTS=1\r\n@"%s" "%s" other -- sleep 8\r\n' \
        "$(cygpath -m "$D")" "$(cygpath -w /usr/bin/bash.exe)" "$(cygpath -m "$L")" > "$T/other.bat"
    MSYS_NO_PATHCONV=1 cmd.exe /c "$(cygpath -w "$T/other.bat")" >/dev/null 2>&1 & O=$!
    for i in $(seq 150); do grep -q '^holder: other$' "$D/owner" 2>/dev/null && break; sleep 0.1; done
    ok "$(sed -n 's/^holder: //p' "$D/owner" 2>/dev/null)" other "taken by a Git Bash started from cmd.exe"
    $L --status >/dev/null; ok $? 1 "  held, not stale"
    $L --no-wait y -- true 2>/dev/null; ok $? 75 "  --no-wait: held (75), not stale (76)"
    $L B -- echo B-ran 2>/dev/null > "$T/other.out"; ok $? 0 "  a waiter waits for it"; ok "$(cat "$T/other.out")" B-ran "  and then runs"
    wait $O; ok $(free) free "free after"
fi

echo "== release safety"
$L r -- bash -c 'printf "holder: intruder\ntoken: other\n" > "$FOREST_LOCK_DIR/owner"' 2>/dev/null; ok "$(cat "$D/owner" | head -1)" "holder: intruder" "someone else's owner isn't removed"; trash
$L r -- bash -c 'mv "$FOREST_LOCK_DIR/owner" "$FOREST_LOCK_DIR/../trash/moved"' 2>/dev/null; ok $(free) held "removed owner: directory left alone"; trash
$L r -- bash -c 'touch "$FOREST_LOCK_DIR/stray"; exit 5' 2>/dev/null; ok $? 5 "exit code kept when rmdir fails"; mv "$D/stray" "$T/trash/stray.$n"; trash

echo "== nested"
out=$($L outer -- bash -c "$L inner -- bash -c 'echo inner; exit 3'; echo rc=\$?" 2>/dev/null); ok "$out" "inner
rc=3" "nested call runs without waiting"
ok $(free) free "free after nested"

echo "== Windows: a Windows process left running by a stopped command holds the lock until it ends"
if command -v tasklist.exe >/dev/null && command -v cmd.exe >/dev/null; then
    # MSYS_NO_PATHCONV: Git Bash would turn /c and /FI into paths. WSL ignores it.
    winping() { MSYS_NO_PATHCONV=1 tasklist.exe /FI "IMAGENAME eq PING.EXE" /NH | tr -d '\r' | grep -ci '^ping'; }
    # Wait for events rather than fixed times: on a busy machine the wrapper and cmd.exe take seconds to start.
    pingup() { local i; for i in $(seq 40); do (( $(winping) > 0 )) && return 0; sleep 0.2; done; return 1; }
    noted() { local i; for i in $(seq 100); do grep -q '^note: .*PING.EXE' "$D/owner" 2>/dev/null && return 0; sleep 0.1; done; return 1; }
    if (( WSL )); then
        # From WSL, stopping cmd.exe leaves its Windows children running.
        RUNPING='cmd.exe /c ping -n $1 127.0.0.1'
    else
        # Git Bash's kill ends cmd.exe's whole Windows process tree (checked below); ping started detached survives.
        RUNPING='cmd.exe /c start "" /b ping -n $1 127.0.0.1; exec sleep 60'
        (FOREST_LOCK_WATCH=PING.EXE MSYS_NO_PATHCONV=1 exec $L w -- cmd.exe /c ping -n 8 127.0.0.1 >/dev/null 2>&1) & W=$!
        pingup; kill -TERM $W; wait $W; ok $? 143 "Git Bash: TERM stops cmd.exe"
        ok $(winping) 0 "  and the ping it started"; ok $(free) free "  so the lock is released at once"
    fi
    (FOREST_LOCK_WATCH=PING.EXE MSYS_NO_PATHCONV=1 exec $L w -- bash -c "$RUNPING" _ 8 >/dev/null 2>&1) & W=$!
    pingup; kill -TERM $W; noted
    ok $(free) held "after TERM, held while ping runs"
    grep -q '^note: .*PING.EXE' "$D/owner"; ok $? 0 "owner notes what it waits for"
    wait $W; ok $? 143 "wrapper exits 143 once ping is done"; ok $(winping) 0 "ping ended"; ok $(free) free "released"
    (FOREST_LOCK_WATCH=PING.EXE MSYS_NO_PATHCONV=1 exec $L w -- bash -c "$RUNPING" _ 10 >/dev/null 2>&1) & W=$!
    pingup; kill -TERM $W; noted; kill -TERM $W; wait $W
    ok $? 143 "a second TERM gives up waiting"; ok $(free) free "released"
    grep -q 'released after a second signal while still running on Windows' "$FOREST_LOCK_DIR.log"; ok $? 0 "logged"
    sleep 6
else
    echo "  (skipped: no tasklist.exe / cmd.exe)"
fi

echo "== $pass passed, $fail failed"
(( fail == 0 ))
