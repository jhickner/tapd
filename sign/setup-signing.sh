#!/bin/bash
# One-time setup: create a stable self-signed code-signing identity and install
# it in the login keychain. Because the identity is a fixed certificate, the
# code signature's designated requirement is stable across rebuilds, so a single
# Accessibility grant for the `tapd` binary survives every `make`.
#
# Run this once from a real terminal (it may show a keychain auth prompt):
#   ./sign/setup-signing.sh
set -euo pipefail

DIR="$(cd "$(dirname "$0")" && pwd)"
IDENTITY="tapd-dev"
KEYCHAIN="$HOME/Library/Keychains/login.keychain-db"
P12_PASS="tapd"   # transient — only protects the throwaway .p12 during import

# 1. Generate the key + self-signed cert (codeSigning EKU) once; reuse thereafter
#    so the identity — and therefore the TCC grant — stays constant.
if [ ! -f "$DIR/$IDENTITY.crt" ]; then
  openssl req -x509 -newkey rsa:2048 -nodes -days 3650 \
    -keyout "$DIR/$IDENTITY.key" -out "$DIR/$IDENTITY.crt" \
    -subj "/CN=$IDENTITY" \
    -addext "keyUsage=critical,digitalSignature" \
    -addext "extendedKeyUsage=critical,codeSigning" \
    -addext "basicConstraints=critical,CA:false"
fi

# 2. Bundle to PKCS#12. -legacy => SHA1 MAC + 3DES PBE, the only variant macOS's
#    Security framework reliably imports; empty passwords fail its MAC check.
openssl pkcs12 -export -legacy -name "$IDENTITY" \
  -inkey "$DIR/$IDENTITY.key" -in "$DIR/$IDENTITY.crt" \
  -out "$DIR/$IDENTITY.p12" -passout "pass:$P12_PASS"

# 3. Import into the login keychain (skip if already present). -A lets codesign
#    use the private key without a per-build prompt.
#    Unlock first: import against a locked keychain fails with "User interaction
#    is not allowed" (it can't pop the unlock dialog itself). Prompts for your
#    login password.
security unlock-keychain "$KEYCHAIN"
if security find-identity -p codesigning | grep -q "$IDENTITY"; then
  echo "identity '$IDENTITY' already installed"
else
  security import "$DIR/$IDENTITY.p12" -k "$KEYCHAIN" -P "$P12_PASS" -A
fi

# 4. Let codesign reach the private key without prompting. Without this, signing
#    fails with the opaque errSecInternalComponent. Needs your login-keychain
#    password (usually your login password).
read -rs -p "login keychain password (lets codesign use the key): " KCPW; echo
security set-key-partition-list -S apple-tool:,apple:,codesign: -s \
  -k "$KCPW" "$KEYCHAIN" >/dev/null 2>&1 \
  || echo "  (set-key-partition-list failed — codesign may prompt for access once)"

rm -f "$DIR/$IDENTITY.p12"

# 5. Trust the self-signed cert for code signing so it counts as a *valid*
#    identity (codesign refuses invalid ones). The trust-settings API needs a GUI
#    auth prompt the CLI can't raise, so this usually has to be done by hand.
if security find-identity -v -p codesigning | grep -q "$IDENTITY"; then
  echo "identity is trusted and valid."
else
  echo
  echo "MANUAL STEP — set trust (the CLI can't do this):"
  echo "  Open Keychain Access > login keychain > double-click '$IDENTITY' >"
  echo "  expand Trust > set 'Code Signing' to 'Always Trust' > close (enter password)."
  echo "  Then re-run this script (or just: security find-identity -v -p codesigning)."
fi

echo
echo "Next:"
echo "  1. make                       # should print 'signed with $IDENTITY'"
echo "  2. make install               # copies signed binary to /usr/local/bin (sudo)"
echo "  3. Grant /usr/local/bin/tapd in System Settings > Privacy & Security >"
echo "     Accessibility (one time — survives rebuilds; the signature is stable)."
