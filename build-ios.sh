#!/usr/bin/env bash
# Build AC:Unreal for iPhone, optionally installing it on the connected phone.
#
#   ./build-ios.sh             # build the .ipa
#   ./build-ios.sh --install   # build, then install with devicectl
#
# Needs signing set up first: see Unreal/Build/iOS/build_ios.sh and signing-template.ini.
exec "$(cd "$(dirname "$0")" && pwd)/Unreal/Build/iOS/build_ios.sh" "$@"
