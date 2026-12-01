#!/usr/bin/env bash
# Start the newest AC:Unreal app built by ./build-mac.sh. Extra arguments go to the game:
#
#   ./run-mac.sh                  # Mac interface (default)
#   ./run-mac.sh -ACEClassicUI    # retail interface
#   ./run-mac.sh -ACEMobile -ACEPreviewIOS   # the iPhone touch interface, for comparison
#
# Logs: ~/Library/Logs/ACUnreal/ACUnreal.log
set -euo pipefail
ARCHIVE="$(cd "$(dirname "$0")" && pwd)/Unreal/Saved/MacArchive"
APP="$(find "$ARCHIVE" -maxdepth 3 -name '*.app' -type d -print0 2>/dev/null | xargs -0 ls -dt 2>/dev/null | head -1 || true)"
[[ -n "$APP" ]] || { echo "No app in $ARCHIVE. Build it first: ./build-mac.sh" >&2; exit 1; }
echo "Starting $APP $*"
open -n "$APP" --args "$@"
