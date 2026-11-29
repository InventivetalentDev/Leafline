#!/usr/bin/env bash
# Screenshot plan against a packaged build (floorfar_shots.sh's plan format, the packaged exe instead of the editor binaries).
# Usage: EXE=<path to the package's AntTreeGame.exe> Tools/pkg_shots.sh <label> <plan file>
# Plan file: one step per line, "<seconds>|<console command>" or "<seconds>|SHOT <name>" (HighResShot 1920x1080: the packaged run ignores -ResX), lines
# starting with # skipped; end with "<seconds>|Leaf.QuitAfter 1". Runs offscreen through the Unreal lock (LOCKSLOT=<n>
# takes that one slot), in the save slot SLOT (default cstest), so the package's own save is never touched.
# Output: OUT/<label>-<name>.png (OUT default: this checkout's Saved/RefShots/pkg) and OUT/<label>.log (the game's log).
set -u
HERE=$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")
EXE=${EXE:?EXE=<package>/AntTreeGame.exe}
LABEL=${1:?usage: pkg_shots.sh <label> <plan>}
PLAN=${2:?usage: pkg_shots.sh <label> <plan>}
SLOT=${SLOT:-cstest}
OUT=${OUT:-$HERE/Saved/RefShots/pkg}
PKG=$(cygpath -m "$(dirname "$EXE")")
SAVED=$PKG/AntTreeGame/Saved
SHOTDIR=$SAVED/Screenshots/Windows
mkdir -p "$OUT" "$SHOTDIR"
CMDS=""
VIEWS=()
LAST=0
while IFS= read -r line || [ -n "$line" ]; do
	line=${line%$'\r'}
	case "$line" in ''|'#'*) continue;; esac
	t=${line%%|*}; c=${line#*|}
	if [ "${c%% *}" = SHOT ]; then VIEWS+=("${c#SHOT }"); c="HighResShot 1920x1080"; fi
	if [ "$t" = 0 ]; then step="$c"; else step="Leaf.Delay $t $c"; fi
	if [ -z "$CMDS" ]; then CMDS="$step"; else CMDS="$CMDS,$step"; fi
	LAST=${t%.*}
done < "$PLAN"
LOCKENV=()
[ -n "${LOCKSLOT:-}" ] && LOCKENV=(env FOREST_LOCK_DIR="D:/UnrealProjects/wt/locks/unreal$([ "$LOCKSLOT" = 1 ] || echo "-$LOCKSLOT")" UNREAL_LOCK_SLOTS=1)
MARK=$(mktemp -p "${TMPDIR:-/tmp}" pkgshots.XXXX)
sleep 1
# MSYS_NO_PATHCONV: the game arguments reach the exe as written. The exe is started directly (no .bat, so "=" is safe).
(MSYS_NO_PATHCONV=1 timeout $((LAST + 400)) "${LOCKENV[@]}" "$HERE/Scripts/unreal-lock.sh" "pkg-shots-$LABEL" -- "$EXE" \
	-windowed -ResX=1920 -ResY=1080 -RenderOffscreen -nosplash -unattended "-LeafSlot=$SLOT" "-ExecCmds=$CMDS" >/dev/null 2>&1)
i=0
for f in $(find "$SHOTDIR" -name '*.png' -newer "$MARK" | sort); do
	[ $i -ge ${#VIEWS[@]} ] && break
	cp "$f" "$OUT/$LABEL-${VIEWS[$i]}.png"; i=$((i+1))
done
rm -f "$MARK"
cp "$SAVED/Logs/AntTreeGame.log" "$OUT/$LABEL.log" 2>/dev/null
echo "$i of ${#VIEWS[@]} screenshots in $OUT (label $LABEL)"
grep -a "AntShadow\|not recognized\|Unknown command\|Failed to load\|M_ContactShadow\|Fatal\|Error" "$OUT/$LABEL.log" | sed 's/^\[[^]]*\]\[[^]]*\]//' | head -40
