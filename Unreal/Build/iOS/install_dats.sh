#!/usr/bin/env bash
# Copy the retail DAT files from this Mac into the iPhone app's DAT folder
# (Documents/ACUnreal/Saved/DAT, which is FPaths::ProjectSavedDir()/DAT on iOS).
#
#   Unreal/Build/iOS/install_dats.sh [DAT_FOLDER]
#
# DAT_FOLDER defaults to ../client_assets next to the ACE checkout. The phone
# must be connected and trusted, and the app installed.
# devicectl skips files that have not changed, so re-running is cheap.
# Environment: IOS_DEVICE (devicectl id/name; default: the only connected iPhone),
#              IOS_BUNDLE_ID (default: BundleIdentifier from Config/IOS/GeneratedIOSEngine.ini).
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="${1:-$(cd "$HERE/../../../.." && pwd)/client_assets}"
BUNDLE_ID="${IOS_BUNDLE_ID:-}"
if [[ -z "$BUNDLE_ID" ]]; then
  BUNDLE_ID="$(grep -m1 '^BundleIdentifier=' "$HERE/../../Config/IOS/GeneratedIOSEngine.ini" 2>/dev/null | cut -d= -f2 | tr -d '[:space:]')"
fi
[[ -n "$BUNDLE_ID" ]] || { echo "Set IOS_BUNDLE_ID or create Config/IOS/GeneratedIOSEngine.ini (see Build/iOS/signing-template.ini)." >&2; exit 1; }
DEST="Documents/ACUnreal/Saved/DAT"
REQUIRED=(client_portal.dat client_cell_1.dat client_local_English.dat)
OPTIONAL=(client_highres.dat)

[[ -d "$SRC" ]] || { echo "DAT folder not found: $SRC" >&2; exit 1; }
for f in "${REQUIRED[@]}"; do
  [[ -s "$SRC/$f" ]] || { echo "Missing $SRC/$f" >&2; exit 1; }
done

DEVICE="${IOS_DEVICE:-}"
if [[ -z "$DEVICE" ]]; then
  DEVICE="$(xcrun devicectl list devices 2>/dev/null | awk '/physical/ && /iPhone/' \
    | grep -oE '[0-9A-F]{8}-[0-9A-F]{16}|[0-9A-F]{8}-([0-9A-F]{4}-){3}[0-9A-F]{12}' | head -1)"
fi
[[ -n "$DEVICE" ]] || { echo "No connected iPhone found. Set IOS_DEVICE or connect the phone." >&2; exit 1; }

FILES=("${REQUIRED[@]}")
for f in "${OPTIONAL[@]}"; do [[ -s "$SRC/$f" ]] && FILES+=("$f"); done

for f in "${FILES[@]}"; do
  size=$(stat -f %z "$SRC/$f")
  echo "Copying $f ($((size / 1048576)) MB)"
  xcrun devicectl device copy to --device "$DEVICE" \
    --domain-type appDataContainer --domain-identifier "$BUNDLE_ID" \
    --source "$SRC/$f" --destination "$DEST/$f" >/dev/null
done

# Verify sizes on the device.
LISTING="$(xcrun devicectl device info files --device "$DEVICE" \
  --domain-type appDataContainer --domain-identifier "$BUNDLE_ID" --subdirectory "$DEST" 2>/dev/null || true)"
FAILED=0
for f in "${FILES[@]}"; do
  if ! grep -q "$f" <<<"$LISTING"; then echo "NOT FOUND on device: $f" >&2; FAILED=1; fi
done
[[ "$FAILED" == 0 ]] || { echo "$LISTING" >&2; exit 1; }
echo "$LISTING" | grep -i "\.dat" || true
echo "DAT files installed in $DEST on $DEVICE. Restart the app if it is running."
