#!/usr/bin/env bash
# Build, cook and package AC:Unreal for the Mac (Apple silicon, Development), with the
# Mac interface (Docs/macOS/DESIGN.md). Untested as a whole: written alongside the
# Linux-verified source changes on branch mac-ui; see Unreal/Docs/MAC_UI_REVIEW.md.
#
#   Unreal/Build/Mac/build_mac.sh            # build + cook + package ACUnreal.app
#   Unreal/Build/Mac/build_mac.sh --open     # also start it
#
# Environment overrides:
#   UE_ROOT     Unreal Engine 5.8 folder (default /Users/Shared/Epic Games/UE_5.8)
#   MAC_XCODE   Xcode for the build (default /Applications/Xcode-26.1.1.app if present,
#               else /Applications/Xcode.app; see IOS_PORT_REVIEW.md "Toolchain and build")
#   MAC_JOBS    parallel compiles and shader workers (default 4; 16 GB Macs run out of
#               memory at full width)
#   CONFIG      Development (default) or Shipping
#
# Build/Mac/Finalize-App.py signs the app (no notarization): with your local certificate if
# Build/Mac/Make-Signing-Identity.sh made one (keychain access survives rebuilds), else ad hoc. DAT files are
# not packaged: point the login screen's DAT folder setting at your retail files, as with v157.3.
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
UNREAL_DIR="$(cd "$HERE/../.." && pwd)"
PROJECT="$UNREAL_DIR/ACUnreal.uproject"
UE_ROOT="${UE_ROOT:-/Users/Shared/Epic Games/UE_5.8}"
if [[ -z "${MAC_XCODE:-}" ]]; then
  if [[ -d /Applications/Xcode-26.1.1.app ]]; then MAC_XCODE=/Applications/Xcode-26.1.1.app; else MAC_XCODE=/Applications/Xcode.app; fi
fi
CONFIG="${CONFIG:-Development}"
JOBS="${MAC_JOBS:-4}"
CPUS="$(sysctl -n hw.ncpu)"
SPARE_SHADER_THREADS=$(( CPUS > JOBS ? CPUS - JOBS : 0 ))
ARCHIVE_DIR="$UNREAL_DIR/Saved/MacArchive"
LOG_DIR="$UNREAL_DIR/Saved/Logs/Mac"
STAMP="$(date +%Y%m%d-%H%M%S)"

OPEN=0
for arg in "$@"; do
  case "$arg" in
    --open) OPEN=1 ;;
    -h|--help) sed -n 2,19p "$0"; exit 0 ;;
    *) echo "Unknown option: $arg" >&2; exit 2 ;;
  esac
done

[[ -f "$PROJECT" ]] || { echo "Missing project: $PROJECT" >&2; exit 1; }
[[ -x "$UE_ROOT/Engine/Build/BatchFiles/RunUAT.sh" ]] || { echo "Unreal Engine not found at $UE_ROOT" >&2; exit 1; }
[[ -d "$MAC_XCODE/Contents/Developer" ]] || { echo "Xcode not found at $MAC_XCODE" >&2; exit 1; }
export DEVELOPER_DIR="$MAC_XCODE/Contents/Developer"
if ! xcrun metal --version >/dev/null 2>&1; then
  echo "Metal Toolchain missing for $MAC_XCODE. Run:" >&2
  echo "  DEVELOPER_DIR=$DEVELOPER_DIR xcodebuild -downloadComponent MetalToolchain" >&2
  exit 1
fi
mkdir -p "$LOG_DIR" "$ARCHIVE_DIR"

# 1. Mac editor (the cooker runs the project's editor modules).
EDITOR_LOG="$LOG_DIR/Editor-$STAMP.log"
echo "Mac editor with $(xcodebuild -version | head -1) -> $EDITOR_LOG"
"$UE_ROOT/Engine/Build/BatchFiles/Mac/Build.sh" ACUnrealEditor Mac Development \
  -project="$PROJECT" -WaitMutex -MaxParallelActions="$JOBS" >"$EDITOR_LOG" 2>&1 \
  || { echo "Editor build failed. Last lines:" >&2; tail -40 "$EDITOR_LOG" >&2; exit 1; }

# 2. Build, cook, stage, package and archive the game.
UAT_LOG="$LOG_DIR/BuildCookRun-$STAMP.log"
echo "BuildCookRun Mac $CONFIG -> $UAT_LOG"
"$UE_ROOT/Engine/Build/BatchFiles/RunUAT.sh" BuildCookRun \
  -project="$PROJECT" -noP4 -platform=Mac -clientconfig="$CONFIG" \
  -build -cook -stage -pak -package -archive -archivedirectory="$ARCHIVE_DIR" \
  -unattended -utf8output -nocompileeditor \
  -ubtargs="-MaxParallelActions=$JOBS" \
  -additionalcookeroptions="-ini:Engine:[DevOptions.Shaders]:NumUnusedShaderCompilingThreads=$SPARE_SHADER_THREADS" \
  >"$UAT_LOG" 2>&1 \
  || { echo "Mac packaging failed. Last lines:" >&2; tail -60 "$UAT_LOG" >&2; exit 1; }
# The cook re-saves generated materials; keep the working tree clean (IOS_PORT_REVIEW.md, Pitfalls).
git -C "$UNREAL_DIR" checkout -- Content/ACE/RuntimeMaterials 2>/dev/null || true

APP="$(find "$ARCHIVE_DIR" -maxdepth 3 -name '*.app' -type d -newer "$EDITOR_LOG" | head -1)"
[[ -n "$APP" ]] || { echo "No .app found in $ARCHIVE_DIR" >&2; exit 1; }
# 3. Branding, version and signature.
python3 "$HERE/Finalize-App.py" "$APP"
echo "App: $APP"
[[ "$OPEN" == 1 ]] && open "$APP"
exit 0
