# Cola de ayuda (helpdesk)

Una cola de ayuda para canales de soporte: la gente entra con `!ayuda`, se avisa a los operadores del canal y los ayudantes los atienden en orden. *[English](README.md)*

```
<bob> !ayuda mi bouncer no conecta
<y2k> bob, eres el número 1 en la cola de ayuda. Enseguida te atiende alguien. !cancelar para salir de ella.
-y2k:@#xbnc- Cola de ayuda: bob está esperando (número 1): mi bouncer no conecta
<ann> !siguiente
<y2k> bob, te atiende ahora ann.
<ann> !hecho bob
<y2k> Atendido: bob.
```

## Uso

| Comando | Quién | Qué hace |
| --- | --- | --- |
| `!ayuda [motivo]` | Cualquiera | Entra en la cola. También `!helpme` y el comando extra de los ajustes. |
| `!cola` | Cualquiera | Muestra quién espera y desde hace cuánto. También `!queue`. |
| `!cancelar` | Cualquiera | Sale de la cola. También `!cancel`. |
| `!siguiente` | Ayudantes | Atiende al primero de la cola. También `!next`. |
| `!atender nick` | Ayudantes | Atiende a alguien en concreto. También `!take`. |
| `!hecho nick` | Ayudantes | Terminado con esa persona. También `!done`. |
| `/msg *helpdesk` | Tú | Muestra todas las colas. `vaciar #canal` (o `clear`) vacía una. |

- **Ayudantes** eres tú y las máscaras completas de los ajustes, como `*!*@staff.example.org`. No basta un nick, porque cualquiera puede ponerse un nick.
- Quien sale del canal, es expulsado o se desconecta sale de la cola, y se siguen los cambios de nick.
- Si alguien que ya espera vuelve a pedir ayuda, se le contesta como mucho una vez por minuto, para no llenar el canal.
- Los motivos se guardan sin colores ni caracteres de control, hasta 150 bytes.
- Cada canal tiene su propia cola, guardada en el almacén del plugin: sigue ahí tras un reinicio.

## Ajustes

| Ajuste | Por defecto | Qué hace |
| --- | --- | --- |
| Canales de soporte | vacío | Donde funciona la cola, uno por línea. No hace nada hasta que pongas alguno. |
| Ayudantes | vacío | Máscaras completas, una por línea. Tú siempre eres ayudante. |
| Cómo avisar a los ayudantes | `ops` | `ops`: un aviso a los operadores del canal (`@#canal`). `channel`: un mensaje en el canal. `none`: nada. |
| Dar voz mientras se le atiende | no | `+v` con `!siguiente` y `!atender`, `-v` con `!hecho` (tienes que ser operador del canal). |
| Personas en la cola como máximo | 20 | Por canal (hasta 30). |
| Salir de la cola tras (minutos) | 60 | Quien espera más sale de la cola. 0: nunca. |
| Recordar a los ayudantes cada (minutos) | 10 | Mientras haya gente esperando, se vuelve a mostrar la cola a los ayudantes. 0: nunca. |
| Comando extra | vacío | Otro comando para entrar en la cola, como `!soporte`. |
| Idioma de las respuestas | vacío | Vacío: tu idioma en xBNC. O `es` / `en`. |

Permisos: enviar mensajes, comandos IRC (`MODE +v`/`-v`), temporizador y presencia (quién sale, se desconecta o cambia de nick). No se conecta a internet.
