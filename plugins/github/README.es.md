# GitHub

La actividad de GitHub en tus canales, y consultas rápidas de repositorios, issues y pull requests.

```
<y2k> [x-bnc/xbnc] y2k publicó la versión v1.1.4: xBNC 1.1.4 — https://github.com/x-bnc/xbnc/releases/tag/v1.1.4
<y2k> [x-bnc/xbnc] bob abrió la issue #12: Crash on /list — https://github.com/x-bnc/xbnc/issues/12
<y2k> [x-bnc/xbnc] carol fusionó el pull request #13: Fix /list — https://github.com/x-bnc/xbnc/pull/13
<y2k> [x-bnc/xbnc] y2k subió 3 commits a main: "Fix the panel chat" — https://github.com/x-bnc/xbnc/commits/main
<bob> !gh x-bnc/xbnc
<y2k> [x-bnc/xbnc] xBNC: modern IRC bouncer written in Rust, with a web panel. — ★ 2, 0 forks, 3 issues abiertas, Rust — https://github.com/x-bnc/xbnc
```

## Uso

1. En el panel, en los ajustes del plugin, escribe los repositorios en **Repositorios**: uno por línea, canal y repositorio, por ejemplo `#xbnc-dev x-bnc/xbnc`.
2. La actividad nueva de cada repositorio se publica en su canal: versiones, issues, pull requests y commits (estrellas y forks si los activas). La primera comprobación solo recuerda dónde está cada repositorio, así que no se publica nada antiguo. Como mucho 4 líneas por comprobación, y un enlace al resto.

| Comando | Qué hace |
| --- | --- |
| `!gh dueño/repo` | El repositorio: descripción, estrellas, forks, issues abiertas, lenguaje. También `!github`. |
| `!gh dueño/repo#12` | Una issue o pull request: estado, título, autor, comentarios. |
| `!gh #12` | Lo mismo, en el primer repositorio configurado para el canal. |
| `/msg *github list` | Los repositorios y su último error, si lo hay. |
| `/msg *github check` | Los comprueba ahora. |
| `/msg *github dueño/repo#12` | Te responde solo a ti. |

## Ajustes

| Ajuste | Por defecto | Qué hace |
| --- | --- | --- |
| Repositorios | vacío | Uno por línea: `#canal dueño/repo`. Hasta 10. |
| Minutos entre comprobaciones | 10 | De 5 a 1440. |
| Versiones nuevas / Issues / Pull requests / Commits | activado | Lo que se publica. |
| Estrellas y forks | desactivado | Los repositorios con mucha actividad reciben muchos. |
| Responder a !gh en privados | activado | Desactivado: solo en canales. |
| Comando adicional | vacío | Además de `!gh` y `!github`. |
| Idioma de las respuestas | vacío | Vacío: tu idioma en xBNC. O `es` / `en`. |

## Límites

- Solo se conecta a `api.github.com`. Un superadministrador aprueba ese sitio la primera vez (*Plugins → Sitios a los que puede conectarse*).
- GitHub permite **60 consultas por hora y dirección del servidor** sin iniciar sesión, para todos los plugins y programas de ese servidor juntos. Cada comprobación de un repositorio es una consulta: 5 repositorios cada 5 minutos, o 10 cada 10. Cuando GitHub dice que se ha llegado al límite, el plugin espera 10 minutos.
- Solo repositorios públicos. En los canales, `!gh` responde como mucho una vez cada 5 segundos.
