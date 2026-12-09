#!/usr/bin/env bash
# Creates the catalogue's signing key, once. The private half stays on this
# computer (~/.config/xbnc-plugins/catalog.key, readable only by you); the
# public half is written to catalog.pub, which goes in the repository and in
# the [catalog] section of xBNC.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
KEY="${1:-$HOME/.config/xbnc-plugins/catalog.key}"
XBNCD="${XBNCD:-$(command -v xbncd || echo .tools/xbncd)}"
[[ -x "$XBNCD" ]] || { echo "xbncd not found: run scripts/get-xbncd.sh first." >&2; exit 1; }
if [[ -e "$KEY" ]]; then
    echo "$KEY already exists. A new key would make every xBNC that trusts the old one refuse the catalogue." >&2
    exit 1
fi
mkdir -p "$(dirname "$KEY")"
chmod 700 "$(dirname "$KEY")"
OUT="$("$XBNCD" plugin catalog-keygen -o "$KEY")"
chmod 600 "$KEY"
PUB="$(printf '%s\n' "$OUT" | sed -n 's/^Public key for \[catalog\] public_key: //p')"
[[ -n "$PUB" ]] || { echo "Could not read the public key from xbncd." >&2; exit 1; }
printf '%s\n' "$PUB" > catalog.pub
echo "Private key: $KEY (keep a copy somewhere safe and offline; never upload it)."
echo "Public key written to catalog.pub: $PUB"
