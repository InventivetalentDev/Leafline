#!/usr/bin/env bash
# F2 tests (the puff shot's slow time and cancel; docs/tech.md, "The puff shot", F2).
# Usage: Tools/f2_puffaim_test.sh <kb|pad|bird|cap|dive|off> [label]
#   kb    keyboard: hold E (Leaf.Key, real seconds), right mouse while aiming: the pod is kept; E let go fires nothing;
#         E again aims, let go fires. Leaf.TimeLog logs the dilation, the sim clock and the pitch every 0.05 s.
#   pad   the same on the pad: X to aim, B to keep it (B drops nothing while aiming), X again, let go fires.
#   bird  the camera turned onto the circling bird, a shot before the aim and two while slowed (E held).
#   cap   E held 6.5 s: the slow time eases back after 4 s while the aim goes on, then fires.
#   dive  a dive at a scout walking home (as N2b's dive test): the real button 1 s into the dive, held 1.5 sim s;
#         the dive clock runs at the slow time while aiming.
#   off   bPuffAimSlow and bPuffAimCancel off: N2b's instant x0.60, right mouse does nothing, B drops the pod.
# Standalone from this tree's binaries (ROOT), or a packaged build (EXE=<windows path to AntTreeGame.exe>), save slot
# F2Test-<mode>, through the lock (LOCKDIR/LOCKSLOTS). Output: the log's LogLeafline lines, shots in Saved/RefShots/f2/.
set -u
HERE=$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")
ROOT=$(cygpath -m "${ROOT:-$HERE}")
WINROOT=$(cygpath -w "$ROOT")
LOCK=${LOCK:-$HERE/Scripts/unreal-lock.sh}
MODE=${1:?usage: f2_puffaim_test.sh <kb|pad|bird|cap|dive|off> [label]}
LABEL=${2:-t}
SLOT=F2Test-$MODE
CMDS=""
NAMES=()
add() { CMDS="$CMDS${CMDS:+,}Leaf.Delay $1 $2"; }
shot() { add "$1" "HighResShot ${SHOTRES:-1920x1080}"; NAMES+=("$2"); }
FRESH="Leaf.ResetSave,Leaf.OneTree 1,Leaf.Recruits 1,Leaf.Tune bird bPuffball True,Leaf.Tune bird bPuffShot True,Leaf.Puffballs 1"
CALM="Leaf.Tune wind CalmMin 400,Leaf.Tune wind CalmMax 400"
PICK() { add "$1" "Leaf.PuffballGo ${2:-0} 40"; add "$(awk "BEGIN{print $1+1}")" "Leaf.PodPick"; add "$(awk "BEGIN{print $1+1.5}")" "Leaf.PodInfo"; }
SW="Leaf.Tune bird bPuffAimSlow ${SLOW:-True},Leaf.Tune bird bPuffAimCancel ${CANCEL:-True},"
DAY=2
case "$MODE" in
kb|pad|off)
	if [ "$MODE" = pad ]; then CUT=Gamepad_FaceButton_Left; CAN=Gamepad_FaceButton_Right; else CUT=E; CAN=RightMouseButton; fi
	[ "$MODE" = off ] && SW="Leaf.Tune bird bPuffAimSlow False,Leaf.Tune bird bPuffAimCancel False,"
	PICK 3 0
	add 5.5 "Leaf.BirdInfo"
	add 6 "Leaf.TimeLog 9 0.05"
	add 6.2 "Leaf.Key $CUT 2.5"
	shot 7.1 "aim-$MODE"
	add 7.6 "Leaf.Key $CAN 0.15"
	add 8.2 "Leaf.PodInfo"
	add 9.3 "Leaf.PodInfo"
	[ "$MODE" = off ] && add 9.5 "Leaf.Key $CAN 0.15"
	add 10 "Leaf.Key $CUT 1.5"
	shot 10.8 "reaim-$MODE"
	add 13 "Leaf.PodInfo"
	add 13.2 "Leaf.BirdInfo"
	T=17
	;;
bird)
	# The camera turned onto the circling bird (Leaf.BirdInfo aim), a shot before the aim and two while slowed.
	PRE2="Leaf.Tune cam SurfaceFollow 0,"
	PICK 3 0
	add 5.2 "Leaf.BirdInfo aim"
	shot 5.5 "before-aim-bird"
	add 5.8 "Leaf.TimeLog 6 0.1"
	add 6 "Leaf.Key E 2.2"
	shot 6.7 "aim-bird"
	shot 7.6 "aim-bird-b"
	add 11 "Leaf.PodInfo"
	add 11.2 "Leaf.BirdInfo"
	T=14
	;;
cap)
	PICK 3 0
	add 5.8 "Leaf.TimeLog 9 0.1"
	add 6 "Leaf.Key E 6.5"
	add 13.5 "Leaf.PodInfo"
	T=16
	;;
dive)
	add 2 "Leaf.TestLines 1 0.4 exposed 7"
	PICK 4.5 0
	add 6.5 "Leaf.PodTarget 6"
	add 6.6 "Leaf.TimeLog 30 0.1"
	add 6.7 "Leaf.PodAim 1.5 bird indive"
	add 30 "Leaf.PodInfo"
	add 30.2 "Leaf.BirdInfo"
	T=36
	;;
*) echo "unknown mode $MODE"; exit 1 ;;
esac
CMDS="$FRESH,$SW${PRE2:-}$CALM,Leaf.StartDay $DAY,$CMDS"
[ -n "${EXTRA:-}" ] && CMDS="$CMDS,$EXTRA"
LOG=F2Test-$MODE.log
if [ -n "${EXE:-}" ]; then
	PKGROOT=$(cygpath -m "$(dirname "$(cygpath -u "$EXE")")/AntTreeGame")
	SHOTDIR=$PKGROOT/Saved/Screenshots/Windows
	F=$PKGROOT/Saved/Logs/$LOG
else
	SHOTDIR=$ROOT/Saved/Screenshots/WindowsEditor
	F=$ROOT/Saved/Logs/$LOG
fi
OUT=$ROOT/Saved/RefShots/f2
MARK=$OUT/.f2-marker
mkdir -p "$OUT" "$SHOTDIR" "$ROOT/Saved/Logs" && touch "$MARK"
for try in 1 2 3 4 5; do
	if [ -n "${EXE:-}" ]; then
		(MSYS_NO_PATHCONV=1 FOREST_LOCK_DIR=${LOCKDIR:-D:/UnrealProjects/wt/locks/unreal-4} UNREAL_LOCK_SLOTS=${LOCKSLOTS:-1} "$LOCK" "${HOLDER:-f2-$MODE}" -- timeout $((T + 150)) "$EXE" \
			-windowed -ResX=1920 -ResY=1080 -RenderOffscreen -nosplash -unattended "-LeafSlot=$SLOT" "-log=$LOG" "-ExecCmds=$CMDS,Leaf.QuitAfter $T" >"$ROOT/Saved/Logs/F2Test-$MODE.lock.log" 2>&1)
	else
		(MSYS_NO_PATHCONV=1 FOREST_LOCK_DIR=${LOCKDIR:-D:/UnrealProjects/wt/locks/unreal-4} UNREAL_LOCK_SLOTS=${LOCKSLOTS:-1} "$LOCK" "${HOLDER:-f2-$MODE}" -- timeout $((T + 150)) cmd.exe /c "$WINROOT\Scripts\RunGame.bat" "$LOG" \
			"$CMDS,Leaf.QuitAfter $T" "-LeafSlot=$SLOT -unattended -ResX=1920 -ResY=1080" >"$ROOT/Saved/Logs/F2Test-$MODE.lock.log" 2>&1)
	fi
	rc=$?
	[ $rc -ne 76 ] && break
	echo "lock read as stale; retrying in 30 s"; sleep 30
done
echo "log: $F"
grep -a -E "Fatal|Assertion failed|Unhandled Exception" "$F" | head -5
grep -a "LogLeafline" "$F" | grep -a -E "Puff shot|Puff aim|Leaf.Key|Leaf.PodAim|TimeLog|HUD on: prompt|Bird: scared|Bird: on|dives|Day [0-9]+ starts" | sed 's/^.*LogLeafline: //' | cut -c1-400
n=0
for f in $(find "$SHOTDIR" -maxdepth 1 \( -name 'HighresScreenshot*.png' -o -name 'ScreenShot*.png' \) -newer "$MARK" | sort); do
	name=${NAMES[$n]:-extra$n}
	cp "$f" "$OUT/f2-$LABEL-$name.png"; echo "$OUT/f2-$LABEL-$name.png"
	n=$((n + 1))
done
if [ ${#NAMES[@]} -gt 0 ]; then echo "$n shots (expected ${#NAMES[@]})"; fi
