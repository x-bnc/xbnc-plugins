# Contribuir

Gracias por querer añadir o mejorar un plugin. *[English](CONTRIBUTING.md)*

## Un plugin nuevo

1. Abre primero una issue explicando qué hace, para acordar el nombre y los comandos antes de escribirlo.
2. Crea `plugins/<id>/` con:
   - `<id>.c`: el plugin, en C con el SDK de `sdk/` (el de la versión de xBNC de `sdk/VERSION`) y las ayudas de `common/xp.h`. Los 18 plugins oficiales de [x-bnc/xbnc](https://github.com/x-bnc/xbnc/tree/main/sdk/c/examples) son buenos ejemplos.
   - `<id>.json`: el manifiesto, en inglés con su traducción al español (`translations.es`: nombre, descripción, uso, y la etiqueta y la ayuda de cada ajuste).
   - `README.md` y `README.es.md`: qué hace, un ejemplo, sus comandos, sus ajustes y sus límites.
   - `tests/tests/<id>.rs`: pruebas que lo ejecutan en el entorno aislado de xBNC (mira las de los otros plugins).
3. `make check` y `cd tests && cargo test` tienen que pasar, sin avisos.

El id tiene de 1 a 32 caracteres `a-z 0-9 _ -` y empieza por una letra. No puede ser `status`, `notes`, `watch`, `events`, `xbnc`, `bnc`, `plugin` ni `plugins`, ni el id de un plugin oficial.

## Reglas que cumple cada plugin

- **Responde en inglés y en español**, según el idioma del usuario en xBNC (ajuste `lang`, con `u_lang()`).
- **Solo lo que necesita.** Pide solo los permisos que usa. Con `http`, indica los sitios exactos en `http_domains` y haz las mínimas consultas (repártelas en el temporizador y respeta `interval`).
- **Nunca inunda un canal:** pocas líneas por evento, y límites por persona o canal donde la gente pueda activarlo.
- **Nunca guarda secretos** ni envía nada del usuario a ningún sitio, salvo a los sitios que indica para su trabajo.
- **Seguro con cualquier texto:** longitudes comprobadas y sin bucles sin límite sobre lo que escribe la gente.
- Los ejemplos usan los canales `#xbnc` y `#xbnc-dev` y las redes `irc.example.org` / `irc.ejemplo.org`.

## Cambiar un plugin

Sube su `version` en `<id>.json` (x.y.z) y explica el cambio en el pull request. Una versión publicada no se sustituye nunca.

## Licencia

Las contribuciones se aceptan con la licencia [Apache-2.0](LICENSE).
