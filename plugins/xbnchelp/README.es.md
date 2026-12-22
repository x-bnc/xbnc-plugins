# Ayuda de xBNC

Responde en tus canales preguntas sobre xBNC con un texto breve de la [wiki de xBNC](https://xbnc.org/wiki/es/) y el enlace al sitio donde se explica. *[English](README.md)*

```
<bob> !xbnc olvidé mi contraseña
<y2k> Has olvidado tu contraseña: El administrador pone un servidor de correo (Ajustes → Correo (SMTP)) y la dirección pública del panel (public_url). — https://xbnc.org/wiki/es/use/#guides-9
<bob> !xbnc how do I make a backup?
<y2k> Backups, databases and migration: In Settings → Backups (superadministrators): make a backup now, download it, delete it, restore it and schedule automatic backups (every N hours, keeping the last M). — https://xbnc.org/wiki/admin/#data
```

El título de la respuesta va en negrita.

Nunca se inventa nada: si ninguna parte de la wiki encaja bien con la pregunta, lo dice y da el enlace a la wiki.

## Uso

| Comando | Qué hace |
| --- | --- |
| `!xbnc pregunta` | Responde en el canal, en el idioma de la pregunta (español o inglés). |
| `/msg *xbnchelp pregunta` | Te responde solo a ti. |
| `/msg *xbnchelp version` | La versión de la wiki que usa, y si es la copia que trae o una descargada. |

## Ajustes

| Ajuste | Por defecto | Qué hace |
| --- | --- | --- |
| Canales | vacío | Dónde funciona `!xbnc`, uno por línea. Vacío: en todos. |
| Responder en privados | activado | Desactivado: solo en canales. |
| Responder preguntas sobre xBNC sin !xbnc | desactivado | Un mensaje en un canal que nombra xBNC y termina con interrogación se responde cuando la wiki tiene una respuesta clara, como mucho una vez por minuto. |
| Mantenerse al día con la wiki | activado | Una vez al día descarga de xbnc.org el índice actual de la wiki. Desactivado: solo usa la copia que trae. |
| Comando adicional | vacío | Además de `!xbnc`. |
| Idioma de las respuestas | vacío | Vacío: el idioma de la pregunta. O `es` / `en`. |

## Cómo funciona

- El generador de la wiki escribe un índice de cada sección, subsección, problema frecuente y pregunta de la página de inicio (`wiki/help-en.txt` y `wiki/help-es.txt` en xbnc.org). El plugin trae una copia, así que responde desde el primer momento, sin internet.
- Con *Mantenerse al día con la wiki*, la primera pregunta después de arrancar y luego una vez al día descarga de xbnc.org el índice actual. Se comprueba antes de usarlo: un archivo dañado se ignora y sigue la copia en uso. Cuando cambia la wiki, cambian las respuestas sin una versión nueva del plugin.
- La búsqueda compara las palabras de la pregunta con los títulos y textos de la wiki, sin tildes ni mayúsculas, y encuentra también otras formas de una palabra (*actualizo* encuentra *actualizar*, *redes* encuentra *red*). Las palabras poco frecuentes pesan más; los problemas frecuentes van primero cuando la pregunta dice que algo falla.

## Límites

- Solo se conecta a `xbnc.org`, y solo con *Mantenerse al día con la wiki* activado. Un superadministrador aprueba el sitio la primera vez (*Plugins → Sitios a los que puede conectarse*); hasta entonces usa la copia que trae.
- Español e inglés, los idiomas de la wiki.
- En los canales responde como mucho una pregunta cada 5 segundos.
- El texto, el título y el enlace caben en una línea de IRC: los textos largos se cortan en una palabra, y el enlace va siempre con el texto.

## Actualizar la copia que trae

```sh
scripts/xbnchelp-data.py            # descarga https://xbnc.org/wiki/help-{en,es}.txt
scripts/xbnchelp-data.py SITIO      # o los toma de una copia generada de la web
```

Escribe `plugins/xbnchelp/help_data.h` (el índice ya dividido, para que el plugin no gaste tiempo en ello) y guarda los archivos en `plugins/xbnchelp/wiki/`. Después sube la versión del plugin.
