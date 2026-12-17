# Wikipedia

El comienzo de un artículo de Wikipedia en tus canales.

```
<bob> !wiki Madrid
<y2k> Madrid: Madrid es un municipio y una ciudad de España. La localidad, con categoría histórica de villa, es la capital del Estado y de la Comunidad de Madrid. — https://es.wikipedia.org/wiki/Madrid
<bob> !wiki en:Rust programming language
<y2k> Rust (programming language): Rust is a general-purpose programming language emphasizing performance, type safety, and concurrency… — https://en.wikipedia.org/wiki/Rust_(programming_language)
```

## Uso

| Comando | Qué hace |
| --- | --- |
| `!wiki palabras` | Busca en Wikipedia y responde con las primeras frases del mejor resultado y su enlace. También `!wp`. |
| `!wiki en:palabras` | Busca en la Wikipedia de otro idioma solo esta vez: `en`, `es`, `pt`, `fr`, `de`, `it`, `ca`, `eu`, `gl`… |
| `/msg *wiki palabras` | Te responde solo a ti. |

## Ajustes

| Ajuste | Por defecto | Qué hace |
| --- | --- | --- |
| Idioma de Wikipedia | vacío | El código de la Wikipedia en la que buscar (`es`, `en`, `ca`…). Vacío: el idioma de las respuestas. |
| Responder en privados | activado | Desactivado: solo en canales. |
| Comando adicional | vacío | Además de `!wiki` y `!wp`. |
| Idioma de las respuestas | vacío | Vacío: tu idioma en xBNC. O `es` / `en`. |

## Límites

- Solo se conecta a las Wikipedias (`*.wikipedia.org`). Un superadministrador aprueba esos sitios la primera vez (*Plugins → Sitios a los que puede conectarse*).
- Una consulta por pregunta. En los canales responde como mucho a una pregunta cada 5 segundos.
- Muestra el principio del artículo, cortado en una palabra, para que el título, el texto y el enlace quepan en una línea de IRC.
- El texto de Wikipedia se publica con licencia [CC BY-SA](https://creativecommons.org/licenses/by-sa/4.0/); el enlace al artículo acompaña siempre al texto.
