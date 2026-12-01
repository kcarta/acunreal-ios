# ACEmulator Core Server

> **iPhone port (experimental, unmaintained).** This fork adds an iPhone build of
> AC:Unreal with a native iOS-style touch interface (branch `ios-port`). It was a
> personal experiment and is shared as is: no support, no releases, no planned updates,
> and issues are turned off. To build it you need a Mac, Unreal Engine 5.8, your own
> Apple developer account and your own Asheron's Call DAT files (none are included).
> Start with [`Unreal/Docs/IOS_PORT_REVIEW.md`](Unreal/Docs/IOS_PORT_REVIEW.md) and
> [`Unreal/Build/iOS/signing-template.ini`](Unreal/Build/iOS/signing-template.ini).
> Feel free to fork it and carry it on. Licence: AGPL-3.0, like the rest of ACE.

> **Mac interface (branch `mac-ui`, experimental).** The iPhone UI kit rebuilt for keyboard, mouse
> and windows, so the same character can be played on the iPhone and the Mac. Design:
> [`Docs/macOS/DESIGN.md`](Docs/macOS/DESIGN.md); status and how to build:
> [`Unreal/Docs/MAC_UI_REVIEW.md`](Unreal/Docs/MAC_UI_REVIEW.md).
>
> On a Mac: `./build-mac.sh --open` builds and starts the app; `./run-mac.sh` starts the last
> build again (`./run-mac.sh -ACEClassicUI` for the retail interface). iPhone: `./build-ios.sh --install`.

This repository also contains **[AC:Unreal](Unreal/README.md)** (desktop) and
**[AC:VR](Quest/README.md)** (PC VR / native Quest), with shared Asheron's Call client code.

[![Discord](https://img.shields.io/discord/261242462972936192.svg?label=play+now!&style=for-the-badge&logo=discord)](https://discord.gg/C2WzhP9)

Build status: [![GitHub last commit (master)](https://img.shields.io/github/last-commit/acemulator/ace/master)](https://github.com/ACEmulator/ACE/commits/master) [![Windows CI](https://ci.appveyor.com/api/projects/status/rqebda31cgu8u59w/branch/master?svg=true)](https://ci.appveyor.com/project/LtRipley36706/ace/branch/master) [![docker build](https://github.com/ACEmulator/ACE/actions/workflows/docker-image.yml/badge.svg)](https://hub.docker.com/r/acemulator/ace)

[![Download Latest Server Release](https://img.shields.io/github/v/release/ACEmulator/ACE?label=latest%20server%20release) ![GitHub Release Date](https://img.shields.io/github/release-date/acemulator/ace)](https://github.com/ACEmulator/ACE/releases/latest)
[![Download Latest World Database Release](https://img.shields.io/github/v/release/ACEmulator/ACE-World-16PY-Patches?label=latest%20world%20database%20release) ![GitHub Release Date](https://img.shields.io/github/release-date/acemulator/ACE-World-16PY-Patches)](https://github.com/ACEmulator/ACE-World-16PY-Patches/releases/latest)

[![GitHub All Releases](https://img.shields.io/github/downloads/acemulator/ace/total?label=server%20downloads)](https://github.com/ACEmulator/ACE/releases) [![GitHub All Releases](https://img.shields.io/github/downloads/acemulator/ACE-World-16PY-Patches/total?label=database%20downloads)](https://github.com/ACEmulator/ACE-World-16PY-Patches/releases) [![Docker Pulls](https://img.shields.io/docker/pulls/acemulator/ace)](https://hub.docker.com/r/acemulator/ace)

**ACEmulator is a custom, completely from-scratch open source server implementation for Asheron's Call built on C#**
 * MySQL and MariaDB are used as the database engine.
 * Latest client supported.
 * [![License](https://img.shields.io/github/license/acemulator/ace)](https://github.com/ACEmulator/ACE/blob/master/LICENSE)

***
## Disclaimer
**This project is for educational and non-commercial purposes only, use of the game client is for interoperability with the emulated server.**
- Asheron's Call was a registered trademark of Turbine, Inc. and WB Games Inc which has since expired.
- ACEmulator is not associated or affiliated in any way with Turbine, Inc. or WB Games Inc.
***
## Getting Started
Extended documentation can be found on the project [Wiki](https://github.com/ACEmulator/ACE/wiki).
* [Developing ACE](https://github.com/ACEmulator/ACE/wiki/ACE-Development)
* [Hosting ACE](https://github.com/ACEmulator/ACE/wiki/ACE-Hosting)
* [Content Creation](https://github.com/ACEmulator/ACE/wiki/Content-Creation)

## Contributions
* Contributions in the form of issues and pull requests are welcomed and encouraged.
* The preferred way to contribute is to fork the repo and submit a pull request on GitHub.
* Code style information can be found on the [Wiki](https://github.com/ACEmulator/ACE/wiki/Code-Style).

Please note that this project is released with a [Contributor Code of Conduct](https://github.com/ACEmulator/ACE/blob/master/CODE_OF_CONDUCT.md). By participating in this project you agree to abide by its terms.

## Bug Reports
* Please use the [issue tracker](https://github.com/ACEmulator/ACE/issues) provided by GitHub to send us bug reports.
* You may also discuss issues and bug reports on our discord listed below.

## Contact
* [Discord Channel](https://discord.gg/C2WzhP9)
