#!/usr/bin/env bash
# Build, cook and package AC:Unreal for the Mac (Apple silicon), then optionally start it.
#
#   ./build-mac.sh           # build Unreal/Saved/MacArchive/.../ACUnreal.app
#   ./build-mac.sh --open    # build, then start it
#
# Settings (UE_ROOT, MAC_XCODE, MAC_JOBS, CONFIG): see Unreal/Build/Mac/build_mac.sh.
exec "$(cd "$(dirname "$0")" && pwd)/Unreal/Build/Mac/build_mac.sh" "$@"
