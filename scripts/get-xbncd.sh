#!/usr/bin/env bash
# Downloads xbncd (the version in sdk/VERSION) for this machine into .tools/
# and checks it against the release's SHA256SUMS. Only needed when xbncd is
# not installed: the Makefile and the publishing script use it to pack and
# check plugins and to sign the catalogue.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
VERSION="$(cat sdk/VERSION)"
case "$(uname -m)" in
    x86_64|amd64) ARCH=x86_64 ;;
    aarch64|arm64) ARCH=aarch64 ;;
    *) echo "No ready-made xbncd for $(uname -m); install xBNC and set XBNCD=/path/to/xbncd." >&2; exit 1 ;;
esac
[[ "$(uname -s)" == Linux ]] || { echo "xbncd runs on Linux; set XBNCD=/path/to/xbncd." >&2; exit 1; }
BASE="https://github.com/x-bnc/xbnc/releases/download/v$VERSION"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
echo "Downloading xBNC $VERSION..."
curl -fsSL -o "$TMP/xbnc.zip" "$BASE/xbnc-$VERSION.zip"
curl -fsSL -o "$TMP/SHA256SUMS" "$BASE/SHA256SUMS"
(cd "$TMP" && grep " xbnc-$VERSION.zip\$" SHA256SUMS | sed "s/xbnc-$VERSION.zip/xbnc.zip/" | sha256sum -c --quiet -)
unzip -q -o "$TMP/xbnc.zip" "xbnc/bin/*" -d "$TMP"
(cd "$TMP/xbnc/bin" && grep " xbncd-linux-$ARCH\$" SHA256SUMS | sha256sum -c --quiet -)
mkdir -p .tools
install -m 0755 "$TMP/xbnc/bin/xbncd-linux-$ARCH" .tools/xbncd
.tools/xbncd --version
