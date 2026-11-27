#!/usr/bin/env bash
# The idle ant (P7) in one standalone run: the scout standing at the nest with two unpossessed ants waiting beside the
# entrance (Leaf.AntIdle spawn), one HighResShot a second for 26 s (the idle fades in at 2 s standing; a groom or head
# turn comes 8 to 14 s later), the idle switched off and on (A/B), then the scout on the trunk with a piece (head still,
# antennae working). Calm wind, no bird. Needs a checkout whose binaries have the P7 code and whose content has M_Ant3
# (and SM_Ant3): after main's merge and asset build, ROOT=D:/UnrealProjects/AntTreeGame.
# MODE close (second argument): boom 30, a groom and a head turn forced at known times (Leaf.Tune idle), then a grip
# (no idle while gripping) and the laden ant standing on the trunk during an orbit (head level, antennae moving).
# Usage: ROOT=<tree> Tools/idle_shots.sh <label> [nest|close]. Files Saved/RefShots/<label>/NN-<what>.png; the idle
# values are in the log (AntIdle trace lines), summarised at the end.
set -u
HERE=$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")   # this checkout, as C:/... or D:/... (read by Git Bash and Windows)
ROOT=$(cygpath -m "${ROOT:-$HERE}")
LABEL=${1:?usage: idle_shots.sh <label> [nest|close]}
MODE=${2:-nest}
SEED=${SEED:-517192}
WINROOT=$(cygpath -w "$ROOT")
SHOTDIR=$ROOT/Saved/Screenshots/WindowsEditor
OUT=$ROOT/Saved/RefShots/$LABEL
LOG=$ROOT/Saved/Logs/IdleShots.log
mkdir -p "$SHOTDIR" "$OUT"
STEPS=(
 "0|Leaf.ResetSave" "0.1|Leaf.StartDay 1 $SEED" "0.2|Leaf.Bird 0" "0.3|Leaf.Tune wind CalmMin 400"
 "0.4|Leaf.Tune wind CalmMax 400" "0.5|Leaf.Tune wind StreakCount 0" "0.6|Leaf.Cues 0"
)
VIEWS=()
if [ "$MODE" = close ]; then
	# The ant stands from about 2 s (after the day card), the idle fades in at about 4 s; the first event 3 s later (a
	# groom, about 7 to 10.2 s), the next as soon as it ends (events are 3 s apart start to start here; a head turn,
	# about 10.2 to 12.8 s), then no more events (times measured on 27 Nov; they shift with the day start by up to a
	# second). Then a grip (no idle) and the laden ant on
	# the trunk during an orbit (head level, antennae moving). The cut (no idle) shows in the trace.
	STEPS+=("0.7|Leaf.Tune cam BoomLength 30" "0.8|Leaf.Tune idle EventMinSeconds 3" "0.9|Leaf.Tune idle EventMaxSeconds 3.01"
	 "1|Leaf.Tune idle GroomShare 1" "1.1|Leaf.AntIdle spawn 2" "1.2|Leaf.AntIdle log 45" "1.5|Leaf.AntIdle"
	 "3|Leaf.Aim trunk -35" "5.5|HighResShot 1" "7.6|HighResShot 1" "8.2|HighResShot 1" "8.8|HighResShot 1" "9.4|HighResShot 1"
	 "8.5|Leaf.Tune idle GroomShare 0" "8.6|Leaf.Tune idle EventMinSeconds 100" "8.7|Leaf.Tune idle EventMaxSeconds 101"
	 "11|HighResShot 1" "11.6|HighResShot 1" "12.2|HighResShot 1"
	 "17|Leaf.Hold grip 5" "19|HighResShot 1" "21|HighResShot 1" "24.5|HighResShot 1"
	 "26|Leaf.Teleport 0 0.05" "26.5|Leaf.Carry 0.5" "27|Leaf.Shot orbit 12" "31|HighResShot 1" "33.5|HighResShot 1" "36|HighResShot 1"
	 "40|Leaf.AntIdle" "41|Leaf.QuitAfter 1")
	VIEWS=(idle-5.5s groom-7.6s groom-8.2s groom-8.8s groom-9.4s turn-11s turn-11.6s turn-12.2s grip-19s grip-21s after-grip-24.5s
	 laden-orbit-31s laden-orbit-33.5s laden-orbit-36s)
else
	STEPS+=("0.7|Leaf.Tune cam BoomLength 60" "1|Leaf.AntIdle spawn 2" "1.2|Leaf.AntIdle log 60" "1.5|Leaf.AntIdle")
	for k in $(seq 0 25); do
		STEPS+=("$((3 + k))|HighResShot 1"); VIEWS+=("nest-$(printf %02d $((3 + k)))s")
	done
	STEPS+=("29.5|Leaf.AntIdle 0" "31|HighResShot 1" "32|Leaf.AntIdle 1" "36|HighResShot 1"
	 "37|Leaf.Teleport 0 0.12" "37.5|Leaf.Carry 0.5" "43|HighResShot 1" "45|HighResShot 1" "47|HighResShot 1"
	 "48|Leaf.AntIdle" "49|Leaf.QuitAfter 1")
	VIEWS+=(nest-idle-off nest-idle-on trunk-carry-1 trunk-carry-2 trunk-carry-3)
fi
CMDS=""
for s in "${STEPS[@]}"; do
	t=${s%%|*}; c=${s#*|}
	if [ "$t" = 0 ]; then CMDS="$c"; else CMDS="$CMDS,Leaf.Delay $t $c"; fi
done
MARK=$(mktemp -p "${TMPDIR:-/tmp}" idleshots.XXXX)
sleep 1
# MSYS_NO_PATHCONV: Git Bash passes /c and the game arguments to cmd.exe as written. The lock is machine-wide.
(MSYS_NO_PATHCONV=1 "$HERE/Scripts/unreal-lock.sh" "${HOLDER:-idle-shots}" -- timeout 300 cmd.exe /c "$WINROOT\\Scripts\\RunGame.bat" IdleShots.log "$CMDS" "-LeafSlot=IdleShots -unattended" >/dev/null 2>&1)
i=0
for f in $(find "$SHOTDIR" -name '*.png' -newer "$MARK" | sort); do
	[ $i -ge ${#VIEWS[@]} ] && break
	cp "$f" "$OUT/$(printf %02d $i)-${VIEWS[$i]}.png"; i=$((i+1))
done
rm -f "$MARK"
echo "$i screenshots in $OUT"
grep -a "Leaf.AntIdle\|Ant idle:\|AntIdle:" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]LogLeafline: //' | head -30
echo "trace lines: $(grep -a -c 'AntIdle trace' "$LOG")"
grep -a -E "Fatal|Assertion failed|Unhandled Exception" "$LOG" | head -5
