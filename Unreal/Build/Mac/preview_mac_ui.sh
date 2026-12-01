#!/usr/bin/env bash
# Preview the Mac interface and save a screenshot (the Mac counterpart of
# Build/iOS/preview_mac.sh). Logs in to a local ACE server with a separate preview
# account (its character is created on first use), opens a page, saves the shot, quits.
#
#   Unreal/Build/Mac/preview_mac_ui.sh [PAGE] [OUTPUT.png]
#
# PAGE: a window (Inventory, Character, Spellbook, Buffs, Options, Interface, Shortcuts, ...;
# use _ for spaces), Menu (game menu), Target (select the nearest creature), Context (its
# right-click menu), Combat (war mode), Tooltip (a toolbar help tag), Characters, or "" for the HUD.
# Environment: UE_ROOT, ACE_HOST (127.0.0.1), PREVIEW_ACCOUNT (acepreview), PREVIEW_DELAY (8),
#              DAT_DIR, PREVIEW_SIZE (1440x900), PREVIEW_TIMEOUT (600).
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
UNREAL_DIR="$(cd "$HERE/../.." && pwd)"
PROJECT="$UNREAL_DIR/ACUnreal.uproject"
UE_ROOT="${UE_ROOT:-/Users/Shared/Epic Games/UE_5.8}"
EDITOR="$UE_ROOT/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor"
PAGE="${1:-}"
OUT="${2:-$UNREAL_DIR/Saved/Preview/mac-${PAGE:-hud}.png}"
ACCOUNT="${PREVIEW_ACCOUNT:-acepreview}"
DAT_DIR="${DAT_DIR:-$(cd "$UNREAL_DIR/../.." && pwd)/client_assets}"
SIZE="${PREVIEW_SIZE:-1440x900}"
mkdir -p "$(dirname "$OUT")" "$UNREAL_DIR/Saved/Logs/Mac"
rm -f "$OUT"
LOG="$UNREAL_DIR/Saved/Logs/Mac/Preview-$(date +%Y%m%d-%H%M%S).log"

ARGS=(
  "$PROJECT" -game -windowed -ForceRes -ResX="${SIZE%x*}" -ResY="${SIZE#*x}" -nosound -NoVerifyGC -ACEMacUI
  "-ini:Engine:[/Script/ACEClient.ACEDatSubsystem]:DatDirectory=$DAT_DIR"
  "-ACEAutoLogin=${ACE_HOST:-127.0.0.1}:9000:$ACCOUNT:$ACCOUNT"
  "-ACEPreviewDelay=${PREVIEW_DELAY:-8}" "-ACEPreviewShot=$OUT" -ACEPreviewQuit
)
[[ -n "$PAGE" ]] && ARGS+=("-ACEPreviewPanel=$PAGE")

echo "Previewing '${PAGE:-HUD}' -> $OUT (log: $LOG)"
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
