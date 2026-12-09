# docs/: the published catalogue

GitHub Pages serves this folder at https://x-bnc.github.io/xbnc-plugins/. Everything here is written by `scripts/publish.sh` (do not edit it by hand):

- `index.json`: the catalogue (each plugin's version, address, SHA-256, size and manifest).
- `index.json.sig`: its Ed25519 signature, made with the maintainer's key.
- `plugins/<id>-<version>.wasm`: every published version.
- `index.html`: the catalogue as a page, in English and Spanish.

La carpeta que GitHub Pages publica en https://x-bnc.github.io/xbnc-plugins/. Todo lo escribe `scripts/publish.sh`: no la edites a mano.
