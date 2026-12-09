#!/usr/bin/env python3
"""Writes docs/index.html: the catalogue as a page people can read, in
English and Spanish, from docs/index.json and catalog.pub."""
import html
import json
import pathlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
index = json.loads((ROOT / "docs/index.json").read_text())
pub = (ROOT / "catalog.pub").read_text().strip()
base = "https://x-bnc.github.io/xbnc-plugins"


def esc(s):
    return html.escape(s or "", quote=True)


def card(e, lang):
    m = e["manifest"]
    t = m.get("translations", {}).get("es", {}) if lang == "es" else {}
    name = t.get("name") or m["name"]
    desc = t.get("description") or m.get("description", "")
    usage = esc(t.get("usage") or m.get("usage", "")).replace("\n", "<br>")
    dl = "Descargar" if lang == "es" else "Download"
    src = "Código" if lang == "es" else "Source"
    sites = ""
    if m.get("http_domains"):
        label = "Se conecta a" if lang == "es" else "Connects to"
        sites = f'<p class="sites">{label}: {esc(", ".join(m["http_domains"]))}</p>'
    return f"""<article>
<h3>{esc(name)} <span class="v">{esc(e["version"])}</span></h3>
<p>{esc(desc)}</p>
<p class="usage">{usage}</p>
{sites}<p class="links"><a href="{esc(e["url"])}">{dl} {esc(m["id"])}.wasm</a> · <a href="{esc(m.get("homepage", "https://github.com/x-bnc/xbnc-plugins"))}">{src}</a></p>
</article>"""


def section(lang):
    if lang == "es":
        title, intro = "Plugins de xBNC", (
            "Plugins que se instalan por separado en <a href=\"https://xbnc.org\">xBNC</a>: "
            "desde el panel con un clic (con el catálogo activado) o subiendo el archivo <code>.wasm</code> en <i>Plugins</i>. "
            "Cada plugin se comprueba con la firma del catálogo antes de instalarse.")
        how = "Activar el catálogo en xBNC 1.1.4"
        how_text = "Añade esto a <code>/etc/xbnc/xbnc.toml</code> y reinicia xBNC (<code>sudo systemctl restart xbnc</code>):"
    else:
        title, intro = "xBNC plugins", (
            "Plugins installed separately in <a href=\"https://xbnc.org\">xBNC</a>: "
            "from the panel with one click (with the catalogue turned on) or by uploading the <code>.wasm</code> file in <i>Plugins</i>. "
            "Each plugin is checked against the catalogue's signature before it is installed.")
        how = "Turning the catalogue on in xBNC 1.1.4"
        how_text = "Add this to <code>/etc/xbnc/xbnc.toml</code> and restart xBNC (<code>sudo systemctl restart xbnc</code>):"
    cards = "\n".join(card(e, lang) for e in index["plugins"])
    snippet = esc(f'[catalog]\nurl = "{base}/index.json"\npublic_key = "{pub}"')
    return f"""<section lang="{lang}" id="{lang}">
<h2>{title}</h2>
<p>{intro}</p>
<h2 class="small">{how}</h2>
<p>{how_text}</p>
<pre>{snippet}</pre>
{cards}
</section>"""


page = f"""<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>xBNC plugins</title>
<meta name="description" content="Plugins for xBNC, the IRC bouncer: signed catalogue.">
<style>
:root {{ color-scheme: light dark; --bg: #ffffff; --fg: #1d1d1f; --muted: #5b5b66; --line: #e2e2e8; --accent: #8a6d00; --code: #f4f4f7; }}
@media (prefers-color-scheme: dark) {{ :root {{ --bg: #111114; --fg: #ececf1; --muted: #a3a3ad; --line: #2a2a31; --accent: #f5c518; --code: #1b1b20; }} }}
body {{ margin: 0; background: var(--bg); color: var(--fg); font: 16px/1.6 system-ui, sans-serif; }}
main {{ max-width: 46rem; margin: 0 auto; padding: 2rem 1.25rem 4rem; }}
nav a {{ margin-right: 1rem; }}
a {{ color: var(--accent); }}
h2 {{ margin-top: 2.5rem; }} h2.small {{ font-size: 1.05rem; margin-top: 1.5rem; }}
article {{ border-top: 1px solid var(--line); padding: 1rem 0; }}
h3 {{ margin: 0 0 .25rem; }} .v {{ color: var(--muted); font-weight: normal; font-size: .9rem; }}
.usage, .sites {{ color: var(--muted); font-size: .92rem; }}
pre, code {{ background: var(--code); border-radius: 6px; }} pre {{ padding: .75rem 1rem; overflow-x: auto; }} code {{ padding: 0 .25rem; }}
footer {{ color: var(--muted); font-size: .85rem; margin-top: 3rem; }}
</style>
</head>
<body>
<main>
<nav><a href="#en">English</a><a href="#es">Español</a><a href="https://github.com/x-bnc/xbnc-plugins">GitHub</a></nav>
{section("en")}
{section("es")}
<footer>xBNC - <a href="https://xbnc.org">https://xbnc.org</a> · <a href="index.json">index.json</a> · <a href="index.json.sig">index.json.sig</a> · <a href="https://www.paypal.com/donate/?hosted_button_id=F5QRSQMDFXL28">PayPal</a> · <a href="https://buymeacoffee.com/unixfool">Buy me a coffee</a></footer>
</main>
</body>
</html>
"""
(ROOT / "docs/index.html").write_text(page)
