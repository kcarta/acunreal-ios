#!/usr/bin/env bash
# One-time setup on your Mac: a local code-signing certificate, so every build of the app
# has the same signature identity. The keychain then keeps trusting new builds; with the
# default ad hoc signature each build is a stranger and macOS asks again for saved logins.
#
#   Unreal/Build/Mac/Make-Signing-Identity.sh
#
# It:
#   1. creates a self-signed "ACUnreal Local Signing" code-signing certificate (10 years) in
#      your login keychain, unless one is already there;
#   2. trusts it for code signing (macOS asks for your password once).
# Finalize-App.py (build_mac.sh / build-mac.sh) picks the certificate up by itself.
#
# Xcode's own Product > Run keeps Xcode's default signing. Switching the Xcode project to
# this certificate needs bUseAutomaticCodeSigning=False, and UE 5.8 reads that Mac value
# for iOS builds too: iOS then loses automatic provisioning ("No profiles for ... were
# found"). An earlier version of this script wrote that into Config/UserEngine.ini; it now
# removes it.
#
# The first build signed with it may ask "codesign wants to use the key": click Always Allow.
# The first launch may ask once for the saved logins: click Always Allow. Later builds don't ask.
# Nothing here leaves your Mac; the certificate only identifies your own builds to your keychain.
set -euo pipefail

NAME="${ACE_MAC_SIGN_IDENTITY:-ACUnreal Local Signing}"
HERE="$(cd "$(dirname "$0")" && pwd)"
UNREAL_DIR="$(cd "$HERE/../.." && pwd)"
KEYCHAIN="$HOME/Library/Keychains/login.keychain-db"
OPENSSL=/usr/bin/openssl   # macOS LibreSSL: its .p12 files import with `security` everywhere

if security find-certificate -c "$NAME" "$KEYCHAIN" >/dev/null 2>&1; then
  echo "Certificate \"$NAME\" is already in your login keychain."
else
  WORK="$(mktemp -d)"; trap 'rm -rf "$WORK"' EXIT
  cat >"$WORK/cert.cnf" <<EOF
[req]
distinguished_name = dn
x509_extensions = ext
prompt = no
[dn]
CN = $NAME
[ext]
basicConstraints = critical, CA:false
keyUsage = critical, digitalSignature
extendedKeyUsage = critical, codeSigning
EOF
  "$OPENSSL" req -x509 -newkey rsa:2048 -nodes -days 3650 -config "$WORK/cert.cnf" \
    -keyout "$WORK/key.pem" -out "$WORK/cert.pem" 2>/dev/null
  # Recent macOS refuses .p12 files with an empty password.
  PASS="$(LC_ALL=C tr -dc 'A-Za-z0-9' </dev/urandom | head -c 24)"
  "$OPENSSL" pkcs12 -export -inkey "$WORK/key.pem" -in "$WORK/cert.pem" -name "$NAME" \
    -passout "pass:$PASS" -out "$WORK/identity.p12"
  security import "$WORK/identity.p12" -k "$KEYCHAIN" -P "$PASS" -T /usr/bin/codesign -T /usr/bin/security
  echo "Trusting \"$NAME\" for code signing (macOS asks for your password)..."
  security add-trusted-cert -r trustRoot -p codeSign -k "$KEYCHAIN" "$WORK/cert.pem"
  echo "Created \"$NAME\"."
fi

if ! security find-identity -v -p codesigning | grep -q "\"$NAME\""; then
  echo "Warning: \"$NAME\" is in the keychain but not listed as a valid signing identity." >&2
  echo "Open Keychain Access, find the certificate, and under Trust set Code Signing to Always Trust." >&2
fi

# Undo what an earlier version wrote to Config/UserEngine.ini (it broke iOS signing).
USER_INI="$UNREAL_DIR/Config/UserEngine.ini"
if [[ -f "$USER_INI" ]] && grep -qF "Written by Build/Mac/Make-Signing-Identity.sh" "$USER_INI"; then
  /usr/bin/python3 - "$USER_INI" <<'PY'
import re, sys
p = sys.argv[1]
s = open(p).read()
s = re.sub(r"\n?; Written by Build/Mac/Make-Signing-Identity\.sh[^\n]*\n"
           r"\[/Script/MacTargetPlatform\.XcodeProjectSettings\]\n"
           r"(?:(?:bUseAutomaticCodeSigning|bMacSignToRunLocally|MacSigningIdentity)=[^\n]*\n?)*", "\n", s)
open(p, "w").write(s.strip() + "\n" if s.strip() else "")
PY
  echo "Removed the old Xcode signing override from $USER_INI. Regenerate the Xcode project."
fi
