# Plugins de xBNC

Plugins para [xBNC](https://xbnc.org), el bouncer de IRC, que se instalan por separado: sacan versiones nuevas a su ritmo, sin esperar a una versión nueva de xBNC. *[English](README.md)*

| Plugin | Qué hace | Internet |
| --- | --- | --- |
| [agenda](plugins/agenda) | Una agenda para cada canal, con avisos antes de cada evento: `!evento añadir 12/24 20:00 Cena`. | No |
| [calc](plugins/calc) | Calculadora y conversor de unidades: `!calc 15% de 230`, `!calc 5 km en mi`. | No |
| [currency](plugins/currency) | Conversor de monedas con los tipos de cambio diarios de los bancos centrales: `!fx 100 usd eur`. | api.frankfurter.dev |
| [github](plugins/github) | La actividad de GitHub en tus canales y `!gh dueño/repo#12`. | api.github.com |
| [helpdesk](plugins/helpdesk) | Una cola de ayuda para canales de soporte: `!ayuda`, y los ayudantes atienden en orden con `!siguiente`. | No |
| [topic](plugins/topic) | Un tema de canal por partes, con deshacer: `!tema añadir Reunión el viernes`. | No |
| [wiki](plugins/wiki) | El comienzo de un artículo de Wikipedia: `!wiki Madrid`. | *.wikipedia.org |
| [wordgames](plugins/wordgames) | Un juego de anagramas con puntos: `!anagrama`. | No |
| [xbnchelp](plugins/xbnchelp) | Responde preguntas sobre xBNC con un texto de la wiki de xBNC y su enlace: `!xbnc ¿cómo actualizo?`. | xbnc.org (opcional) |

Los 18 plugins oficiales (trivial, encuestas, recordatorios, tiempo…) vienen con el propio xBNC, en [x-bnc/xbnc](https://github.com/x-bnc/xbnc).

## Instalar un plugin

Los plugins los instala un **superadministrador**, y después cada usuario los activa en sus redes, en *Redes → la red → Módulos*. Hay dos formas:

**Desde el catálogo (un clic, con actualizaciones).** Desde xBNC **1.1.5**, este catálogo viene ya activado: abre *Plugins → Catálogo* e instala. Un número junto a *Plugins* en el menú avisa cuando hay plugins nuevos o versiones nuevas.

Con xBNC **1.1.4**, actívalo una vez: añade esto a `/etc/xbnc/xbnc.toml` y reinicia xBNC (`sudo systemctl restart xbnc`). La clave pública está en [catalog.pub](catalog.pub) y en la [página del catálogo](https://x-bnc.github.io/xbnc-plugins/).

```toml
[catalog]
url = "https://x-bnc.github.io/xbnc-plugins/index.json"
public_key = "LA CLAVE DE catalog.pub"
```

Desde entonces, el **Catálogo** de la página *Plugins* del panel muestra estos plugins y los instala con un clic. xBNC comprueba la firma del catálogo y el SHA-256 de cada archivo antes de instalarlo, y actualiza los plugins instalados cuando hay una versión nueva.

**A mano.** Descarga el `.wasm` de la [página del catálogo](https://x-bnc.github.io/xbnc-plugins/) e instálalo en *Plugins → Instalar plugin*.

Los plugins que salen a internet solo llegan a los sitios que indican; un superadministrador los aprueba la primera vez (*Plugins → Sitios a los que puede conectarse*).

## Requisitos

xBNC **1.1.4** o posterior. Cada plugin funciona dentro del entorno aislado de xBNC: sin acceso a archivos, al sistema ni a otras redes, y con límites de memoria, tiempo y mensajes.

## Compilar y probar

Necesitas `clang` y `lld` (LLVM 15 o posterior) y `xbncd` (instalado, o descargado con `make tools`).

```sh
make tools        # descarga xbncd 1.1.4 para Linux en .tools/ y comprueba su SHA-256
make check        # compila cada plugin en dist/ y lo comprueba con xbncd
cd tests && cargo test   # prueba cada plugin dentro del entorno aislado real de xBNC 1.1.4
```

Para probar un plugin en tu propio xBNC mientras lo escribes, activa *Plugins → Desarrollo de plugins* y copia `dist/<id>.wasm` a `/var/lib/xbnc/plugins/dev/`: se recarga cada vez que cambia.

Escribir un plugin: [CONTRIBUTING.es.md](CONTRIBUTING.es.md) y la [guía de plugins](https://xbnc.org/es/wiki/develop/#plugin-development).

## Publicar el catálogo (mantenedores)

El catálogo se firma en el ordenador del mantenedor; la clave nunca va a GitHub.

```sh
scripts/keygen.sh     # una vez: la clave en ~/.config/xbnc-plugins/catalog.key, la parte pública en catalog.pub
scripts/publish.sh    # compila, comprueba, copia las versiones nuevas a docs/, escribe y firma docs/index.json
git add docs catalog.pub && git commit -m "Publish the catalogue" && git push
```

GitHub Pages sirve `docs/` (*Settings → Pages → Deploy from a branch → main, /docs*). Una versión publicada no se sustituye nunca: para publicar un cambio, sube `version` en el `.json` del plugin.

## Apoya el proyecto

xBNC y estos plugins son software libre. Si te resultan útiles, una [donación con PayPal](https://www.paypal.com/donate/?hosted_button_id=F5QRSQMDFXL28) ayuda a mantenerlos.

## Licencia

[Apache-2.0](LICENSE). xBNC - https://xbnc.org
