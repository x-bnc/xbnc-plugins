#!/usr/bin/env bash
# Publishes the catalogue: builds and checks every plugin, copies the new
# versions to docs/plugins/, writes docs/index.json, signs it with your key
# (docs/index.json.sig) and writes docs/index.html. Then you commit and push:
# GitHub Pages serves docs/ at https://x-bnc.github.io/xbnc-plugins/.
#
#   scripts/publish.sh [--key ~/.config/xbnc-plugins/catalog.key]
#
# A version already published is never replaced: if a plugin changed, raise
# its "version" in plugins/<id>/<id>.json first.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
KEY="$HOME/.config/xbnc-plugins/catalog.key"
while [[ $# -gt 0 ]]; do
    case "$1" in
        --key) KEY="$2"; shift 2 ;;
        -h|--help) sed -n '2,11p' "$0"; exit 0 ;;
        *) echo "Unknown option: $1" >&2; exit 1 ;;
    esac
done
BASE="${CATALOG_BASE:-https://x-bnc.github.io/xbnc-plugins}"
XBNCD="${XBNCD:-$(command -v xbncd || echo .tools/xbncd)}"
export XBNCD
[[ -x "$XBNCD" ]] || { echo "xbncd not found: run scripts/get-xbncd.sh first." >&2; exit 1; }
[[ -f catalog.pub ]] || { echo "catalog.pub is missing: run scripts/keygen.sh first." >&2; exit 1; }
[[ -f "$KEY" ]] || { echo "The signing key $KEY is missing." >&2; exit 1; }
command -v python3 >/dev/null || { echo "python3 is needed." >&2; exit 1; }

make -s check >/dev/null
mkdir -p docs/plugins
ENTRIES="$(mktemp)"
trap 'rm -f "$ENTRIES"' EXIT
for dir in plugins/*/; do
    id="$(basename "$dir")"
    wasm="dist/$id.wasm"
    version="$(python3 -c 'import json,sys;print(json.load(open(sys.argv[1]))["version"])' "plugins/$id/$id.json")"
    file="docs/plugins/$id-$version.wasm"
    if [[ -f "$file" ]]; then
        if ! cmp -s "$wasm" "$file"; then
            echo "$id $version is already published with other contents: raise \"version\" in plugins/$id/$id.json." >&2
            exit 1
        fi
    else
        cp "$wasm" "$file"
        echo "New: $id $version"
    fi
    "$XBNCD" plugin catalog-entry "$file" "$BASE/plugins/$id-$version.wasm" >> "$ENTRIES"
    echo "---" >> "$ENTRIES"
done

python3 - "$ENTRIES" <<'PY'
import json, sys
entries = [json.loads(chunk) for chunk in open(sys.argv[1]).read().split("---\n") if chunk.strip()]
entries.sort(key=lambda e: e["id"])
with open("docs/index.json", "w") as f:
    json.dump({"plugins": entries}, f, ensure_ascii=False, indent=2)
    f.write("\n")
PY
"$XBNCD" plugin catalog-sign --key "$KEY" docs/index.json >/dev/null
python3 scripts/catalog_page.py
echo
echo "Catalogue ready in docs/: $(python3 -c 'import json;print(len(json.load(open("docs/index.json"))["plugins"]))') plugins, signed."
echo "Now: git add docs && git commit -m \"Publish the catalogue\" && git push"
