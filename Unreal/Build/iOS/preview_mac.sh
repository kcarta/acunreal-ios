#!/usr/bin/env bash
# Preview the iPhone touch HUD on the Mac and save a screenshot.
#
#   Unreal/Build/iOS/preview_mac.sh [PANEL] [OUTPUT.png]
#
# PANEL: a touch-menu page (Menu, Inventory, Character, Buffs, Quick, Cheats, Search,
# ...; use _ for spaces), Log (text log), Combat (war mode) or "" for the plain HUD.
# Runs the Mac editor build in game mode with -ACEMobile at iPhone 16 proportions
# (window 1278x590, half of 2556x1180) with a simulated Dynamic Island inset, logs
# in to the local ACE server with a separate preview account (auto-created; its
# character is created on first use), waits, saves the screenshot and quits.
# Needs: the ACE server running; the Mac editor built (build_ios.sh does that).
# Environment: UE_ROOT, ACE_HOST (127.0.0.1), PREVIEW_ACCOUNT (acepreview),
#              PREVIEW_DELAY (seconds in world before the panel opens, default 8),
#              DAT_DIR (default ../client_assets next to the ACE checkout),
#              PREVIEW_TIMEOUT (seconds, default 600; the first run compiles shaders).
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
UNREAL_DIR="$(cd "$HERE/../.." && pwd)"
PROJECT="$UNREAL_DIR/ACUnreal.uproject"
UE_ROOT="${UE_ROOT:-/Users/Shared/Epic Games/UE_5.8}"
EDITOR="$UE_ROOT/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor"
PANEL="${1:-}"
OUT="${2:-$UNREAL_DIR/Saved/Preview/preview-${PANEL:-hud}.png}"
ACCOUNT="${PREVIEW_ACCOUNT:-acepreview}"
DAT_DIR="${DAT_DIR:-$(cd "$UNREAL_DIR/../.." && pwd)/client_assets}"
mkdir -p "$(dirname "$OUT")" "$UNREAL_DIR/Saved/Logs/iOS"
rm -f "$OUT"
LOG="$UNREAL_DIR/Saved/Logs/iOS/Preview-$(date +%Y%m%d-%H%M%S).log"

ARGS=(
  "$PROJECT" -game -windowed -ResX=1278 -ResY=590 -nosound -NoVerifyGC
  -ACEMobile -ACEPreviewIOS -ACEMockSafeArea=88,0,88,31
  "-ini:Engine:[/Script/ACEClient.ACEDatSubsystem]:DatDirectory=$DAT_DIR"
  "-ACEAutoLogin=${ACE_HOST:-127.0.0.1}:9000:$ACCOUNT:$ACCOUNT"
  "-ACEPreviewDelay=${PREVIEW_DELAY:-8}" "-ACEPreviewShot=$OUT" -ACEPreviewQuit
)
[[ -n "$PANEL" ]] && ARGS+=("-ACEPreviewPanel=$PANEL")

echo "Previewing '${PANEL:-HUD}' -> $OUT (log: $LOG)"
"$EDITOR" "${ARGS[@]}" >"$LOG" 2>&1 &
PID=$!
for _ in $(seq 1 "${PREVIEW_TIMEOUT:-600}"); do
  sleep 1
  kill -0 "$PID" 2>/dev/null || break
done
if kill -0 "$PID" 2>/dev/null; then echo "Timed out; stopping the preview." >&2; kill "$PID" || true; fi
wait "$PID" 2>/dev/null || true
grep -h "ACEPreview" "$LOG" "$UNREAL_DIR/Saved/Logs/ACUnreal.log" 2>/dev/null | tail -5 || true
[[ -f "$OUT" ]] && echo "Saved $OUT" || { echo "No screenshot was saved." >&2; exit 1; }
