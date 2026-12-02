#!/usr/bin/env bash
# Build, cook and package AC:Unreal for iPhone (Development, arm64).
#
#   Unreal/Build/iOS/build_ios.sh            # build + cook + package (.ipa)
#   Unreal/Build/iOS/build_ios.sh --install  # also install on the connected iPhone
#
# Signing: copy Build/iOS/signing-template.ini to Config/IOS/GeneratedIOSEngine.ini
# (git-ignored) and fill in your Apple team id and bundle prefix.
#
# Environment overrides:
#   UE_ROOT        Unreal Engine 5.8 folder   (default /Users/Shared/Epic Games/UE_5.8)
#   IOS_XCODE      Xcode for the iOS build, cook and signing (default /Applications/Xcode.app)
#   MAC_XCODE      Xcode for the Mac editor (default /Applications/Xcode-26.1.1.app if present,
#                  else IOS_XCODE). Changing it recompiles the whole editor.
#   IOS_DEVICE     devicectl device id/name   (default: the only connected iPhone)
#   IOS_JOBS       parallel compiles/shader workers (default 3; 16 GB Macs run
#                  out of memory at full width, each clang uses up to ~1 GB)
#
# Xcode 26.1.1 (Epic's recommendation) cannot sign iOS apps on this Mac: it
# needs its iOS 26.1 platform, and that Xcode does not open on macOS 27. UE 5.8.4
# accepts Xcode up to 27.9, so iOS uses the default Xcode. Each Xcode needs its
# own Metal Toolchain. Notes: Unreal/Docs/IOS_PORT_REVIEW.md, section "Toolchain and build".
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
UNREAL_DIR="$(cd "$HERE/../.." && pwd)"
PROJECT="$UNREAL_DIR/ACUnreal.uproject"
UE_ROOT="${UE_ROOT:-/Users/Shared/Epic Games/UE_5.8}"
IOS_XCODE="${IOS_XCODE:-/Applications/Xcode.app}"
if [[ -z "${MAC_XCODE:-}" ]]; then
  if [[ -d /Applications/Xcode-26.1.1.app ]]; then MAC_XCODE=/Applications/Xcode-26.1.1.app; else MAC_XCODE="$IOS_XCODE"; fi
fi
ARCHIVE_DIR="$UNREAL_DIR/Saved/iOSArchive"
# Signing (Apple team id, bundle prefix) lives in a git-ignored local file.
SIGNING="$UNREAL_DIR/Config/IOS/GeneratedIOSEngine.ini"
TEAM="$(sed -n 's/^CodeSigningTeam=\([A-Z0-9]\{10\}\)[[:space:]]*$/\1/p' "$SIGNING" 2>/dev/null | tail -1)"
if [[ -z "$TEAM" ]]; then
  echo "No signing team set. Copy Build/iOS/signing-template.ini to Config/IOS/GeneratedIOSEngine.ini" >&2
  echo "and fill in your Apple team id and bundle prefix." >&2
  exit 1
fi
if [[ "$TEAM" == ABCDE12345 ]]; then
  echo "Config/IOS/GeneratedIOSEngine.ini still has the template team id ABCDE12345." >&2
  echo "Put your own there (CodeSigningTeam and IOSTeamID): developer.apple.com > Account >" >&2
  echo "Membership details, or Xcode > Settings > Accounts > your team." >&2
  exit 1
fi
# UE 5.8 decides whether xcodebuild may create iOS provisioning profiles from the *Mac*
# setting bUseAutomaticCodeSigning, so turning it off for Mac anywhere breaks iOS signing.
for INI in "$UNREAL_DIR/Config/UserEngine.ini" "$UNREAL_DIR/Config/Mac/MacEngine.ini" "$UNREAL_DIR/Config/Mac/GeneratedMacEngine.ini"; do
  if grep -qiE '^bUseAutomaticCodeSigning=(False|0)' "$INI" 2>/dev/null; then
    echo "$INI sets bUseAutomaticCodeSigning=False. UE applies that Mac value to iOS builds too," >&2
    echo "so Xcode can't make the iOS provisioning profile. Remove it (Build/Mac/Make-Signing-Identity.sh" >&2
    echo "does that if it wrote it), then run this again." >&2
    exit 1
  fi
done
LOG_DIR="$UNREAL_DIR/Saved/Logs/iOS"
STAMP="$(date +%Y%m%d-%H%M%S)"
JOBS="${IOS_JOBS:-3}"
CPUS="$(sysctl -n hw.ncpu)"
SPARE_SHADER_THREADS=$(( CPUS > JOBS ? CPUS - JOBS : 0 ))

INSTALL=0
for arg in "$@"; do
  case "$arg" in
    --install) INSTALL=1 ;;
    -h|--help) sed -n 2,19p "$0"; exit 0 ;;
    *) echo "Unknown option: $arg" >&2; exit 2 ;;
  esac
done

[[ -f "$PROJECT" ]] || { echo "Missing project: $PROJECT" >&2; exit 1; }
[[ -x "$UE_ROOT/Engine/Build/BatchFiles/RunUAT.sh" ]] || { echo "Unreal Engine not found at $UE_ROOT" >&2; exit 1; }
for X in "$IOS_XCODE" "$MAC_XCODE"; do
  [[ -d "$X/Contents/Developer" ]] || { echo "Xcode not found at $X" >&2; exit 1; }
  if ! DEVELOPER_DIR="$X/Contents/Developer" xcrun metal --version >/dev/null 2>&1; then
    echo "Metal Toolchain missing for $X. Run:" >&2
    echo "  DEVELOPER_DIR=$X/Contents/Developer xcodebuild -downloadComponent MetalToolchain" >&2
    exit 1
  fi
done

mkdir -p "$LOG_DIR" "$ARCHIVE_DIR"

# 1. Mac editor (the cooker runs the project's editor modules).
EDITOR_LOG="$LOG_DIR/Editor-$STAMP.log"
echo "Mac editor with $(DEVELOPER_DIR="$MAC_XCODE/Contents/Developer" xcodebuild -version | head -1) -> $EDITOR_LOG"
DEVELOPER_DIR="$MAC_XCODE/Contents/Developer" \
"$UE_ROOT/Engine/Build/BatchFiles/Mac/Build.sh" ACUnrealEditor Mac Development \
  -project="$PROJECT" -WaitMutex -MaxParallelActions="$JOBS" >"$EDITOR_LOG" 2>&1 \
  || { echo "Editor build failed. Last lines:" >&2; tail -40 "$EDITOR_LOG" >&2; exit 1; }

export DEVELOPER_DIR="$IOS_XCODE/Contents/Developer"
echo "iOS with $(xcodebuild -version | head -1)"

# 2. Build, cook, stage, package and archive for iOS.
UAT_LOG="$LOG_DIR/BuildCookRun-$STAMP.log"
echo "BuildCookRun IOS Development -> $UAT_LOG"
"$UE_ROOT/Engine/Build/BatchFiles/RunUAT.sh" BuildCookRun \
  -project="$PROJECT" -noP4 -platform=IOS -clientconfig=Development \
  -build -cook -stage -pak -package -archive -archivedirectory="$ARCHIVE_DIR" \
  -unattended -utf8output -nocompileeditor \
  -ubtargs="-MaxParallelActions=$JOBS" \
  -additionalcookeroptions="-ini:Engine:[DevOptions.Shaders]:NumUnusedShaderCompilingThreads=$SPARE_SHADER_THREADS" \
  '-cmdline=-nohmd' >"$UAT_LOG" 2>&1 \
  || { echo "iOS packaging failed. Last lines:" >&2; tail -60 "$UAT_LOG" >&2; exit 1; }

IPA="$(find "$ARCHIVE_DIR" -name '*.ipa' -newer "$EDITOR_LOG" | head -1)"
APP="$(find "$UNREAL_DIR/Binaries/IOS" -maxdepth 2 -name '*.app' -type d -newer "$EDITOR_LOG" 2>/dev/null | head -1)"
echo "Package: ${IPA:-<no .ipa found>}"
echo "App:     ${APP:-<no .app found>}"

if [[ "$INSTALL" == 1 ]]; then
  unset DEVELOPER_DIR   # devicectl from the default (newest) Xcode supports the newest iOS
  TARGET="${IPA:-$APP}"
  [[ -n "$TARGET" ]] || { echo "Nothing to install." >&2; exit 1; }
  DEVICE="${IOS_DEVICE:-}"
  if [[ -z "$DEVICE" ]]; then
    DEVICE="$(xcrun devicectl list devices 2>/dev/null | awk '/physical/ && /iPhone/' \
      | grep -oE '[0-9A-F]{8}-[0-9A-F]{16}|[0-9A-F]{8}-([0-9A-F]{4}-){3}[0-9A-F]{12}' | head -1)"
  fi
  [[ -n "$DEVICE" ]] || { echo "No connected iPhone found. Set IOS_DEVICE or connect the phone." >&2; exit 1; }
  echo "Installing on $DEVICE"
  xcrun devicectl device install app --device "$DEVICE" "$TARGET"
fi
