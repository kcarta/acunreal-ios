#!/bin/sh
# Pre-build step (ACUnreal.uproject PreBuildSteps, Mac host): mark the app Retina-capable.
# UE copies its game Info.Template.plist into Build/Mac/Resources on first use, and that copy
# says NSHighResolutionCapable = false. macOS then draws the game at point resolution and
# stretches it (fuzzy text), and UE ignores the Mac interface's high DPI request.
# Idempotent; does nothing until UE has created the file.
PLIST="$(cd "$(dirname "$0")" && pwd)/Resources/Info.Template.plist"
[ -f "$PLIST" ] || exit 0
B=/usr/libexec/PlistBuddy
if [ "$("$B" -c "Print :NSHighResolutionCapable" "$PLIST" 2>/dev/null)" != "true" ]; then
  "$B" -c "Set :NSHighResolutionCapable true" "$PLIST" 2>/dev/null \
    || "$B" -c "Add :NSHighResolutionCapable bool true" "$PLIST"
  echo "ACUnreal: set NSHighResolutionCapable in $PLIST"
fi
exit 0
