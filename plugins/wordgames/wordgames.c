/*
 * wordgames: anagrams in your channels, with points.
 *
 *   !anagram            ->  Anagram: E-T-K-O-C-R-I (7 letters), 60 seconds. First one wins!
 *   <bob> rocket? no… <carol> cricket? <dave> trickle… <eve> tricko
 *   (whoever writes the word first)  ->  eve got it: TRICKLE? …
 *   !anagram top        ->  the 5 best players of the channel
 *   !anagram hint       ->  the first letter (once per round)
 *   !anagram stop       ->  ends the round (only you)
 * In Spanish: !anagrama, !anagrama top, !anagrama pista, !anagrama parar.
 *
 * Words come from a built-in list in the language of the answers. One
 * round at a time per channel; at the end of the time the word is told.
 * Points are kept per channel in the plugin's store.
 */
#include "../../sdk/xbnc_plugin.h"
#include "../../sdk/xbnc_util.h"
#include "../../common/xp.h"

static const char *WORDS_EN[] = {
    "planet", "garden", "silver", "orange", "window", "bridge", "rocket", "market", "dragon", "castle",
    "forest", "island", "pirate", "candle", "rabbit", "guitar", "jungle", "winter", "summer", "spring",
    "autumn", "button", "pencil", "coffee", "butter", "cookie", "kitten", "monkey", "parrot", "turtle",
    "dolphin", "penguin", "giraffe", "elephant", "chicken", "blanket", "cabinet", "diamond", "edition",
    "freedom", "gallery", "harvest", "jealous", "kitchen", "library", "machine", "network", "outside",
    "picture", "quarter", "rainbow", "station", "theater", "uniform", "village", "weather", "example",
    "balance", "captain", "chamber", "climate", "concert", "country", "crystal", "dancing", "fortune",
    "history", "journey", "lantern", "message", "morning", "mystery", "notebook", "painting", "pleasure",
    "question", "sandwich", "shoulder", "strength", "sunshine", "treasure", "umbrella", "vacation",
    "volcano", "whisper", "airport", "battery", "biscuit", "compass", "cupcake", "desktop",
    "feather", "grammar", "highway", "keyboard", "language", "magnet", "meadow", "mirror", "number",
    "office", "puzzle", "secret", "shadow", "signal", "spider", "stream", "symbol", "ticket", "travel",
    "valley", "wonder", "yellow", "server", "channel", "bouncer", "private", "connect",
};

static const char *WORDS_ES[] = {
    "planeta", "jardin", "naranja", "ventana", "puente", "cohete", "mercado", "dragon", "castillo",
    "bosque", "pirata", "conejo", "guitarra", "selva", "invierno", "verano", "primavera", "boton",
    "lapiz", "galleta", "gatito", "mono", "loro", "tortuga", "delfin", "pinguino", "jirafa", "elefante",
    "pollo", "manta", "diamante", "libertad", "galeria", "cosecha", "cocina", "biblioteca", "maquina",
    "afuera", "pintura", "arcoiris", "estacion", "teatro", "uniforme", "pueblo", "ejemplo", "balanza",
    "capitan", "clima", "concierto", "cristal", "fortuna", "historia", "viaje", "linterna", "mensaje",
    "misterio", "cuaderno", "placer", "pregunta", "hombro", "fuerza", "tesoro", "paraguas", "volcan",
    "susurro", "aeropuerto", "bateria", "brujula", "teclado", "lenguaje", "iman", "pradera", "espejo",
    "numero", "oficina", "secreto", "sombra", "estrella", "camino", "palabra",
    "ventilador", "zapato", "cuchara", "tenedor", "cuchillo", "ladrillo", "ciudad", "sendero", "mariposa",
    "abeja", "hormiga", "caracol", "ballena", "tiburon", "pescado", "manzana", "platano", "fresa",
    "cereza", "limon", "tomate", "patata", "cebolla", "zanahoria", "lechuga", "pimienta", "chocolate",
    "helado", "pastel", "domingo", "viernes", "canal", "servidor", "conexion", "privado",
};

#define N_EN ((int)(sizeof WORDS_EN / sizeof WORDS_EN[0]))
#define N_ES ((int)(sizeof WORDS_ES / sizeof WORDS_ES[0]))

/* Rounds in progress, one per channel. */
#define ROUNDS 8
static char R_CHAN[ROUNDS][64];
static char R_WORD[ROUNDS][24];
static xbnc_i64 R_END[ROUNDS], R_START[ROUNDS];
static int R_ES[ROUNDS], R_HINT[ROUNDS];

static unsigned long long rng;
static unsigned rnd(void) {
    if (!rng) rng = (unsigned long long)xbnc_now_ms() * 6364136223846793005ULL + 1442695040888963407ULL;
    rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17;
    return (unsigned)(rng >> 16);
}

static int round_of(const char *chan) {
    for (int i = 0; i < ROUNDS; i++) if (R_WORD[i][0] && u_eq_fold(R_CHAN[i], chan)) return i;
    return -1;
}

static void upper(const char *s, char *out, xbnc_u32 max) {
    xbnc_u32 i = 0;
    for (; s[i] && i + 1 < max; i++) out[i] = (char)((s[i] >= 'a' && s[i] <= 'z') ? s[i] - 32 : s[i]);
    out[i] = 0;
}

/* The letters of w in a different order, with dashes: "E-T-K-O". */
static void scramble(const char *w, char *out) {
    char b[24];
    xbnc_u32 n = 0;
    for (; w[n] && n < 23; n++) b[n] = w[n];
    b[n] = 0;
    for (int tries = 0; tries < 10; tries++) {
        for (xbnc_u32 i = n - 1; i > 0; i--) {
            xbnc_u32 j = rnd() % (i + 1);
            char t = b[i]; b[i] = b[j]; b[j] = t;
        }
        if (!u_eq(b, w)) break;
    }
    xbnc_u32 o = 0;
    for (xbnc_u32 i = 0; i < n; i++) {
        if (i) out[o++] = '-';
        out[o++] = (char)((b[i] >= 'a' && b[i] <= 'z') ? b[i] - 32 : b[i]);
    }
    out[o] = 0;
}

/* ---------------------------------------------------------------- points */

static void score_key(const char *chan, const char *nick, char *key, xbnc_u32 max) {
    char c[64], n[64];
    u_fold(chan, c, sizeof c);
    u_fold(nick, n, sizeof n);
    key[0] = 0;
    xbnc_cat(key, max, "s:");
    xbnc_cat(key, max, c);
    xbnc_cat(key, max, " ");
    xbnc_cat(key, max, n);
}

/* Adds a point; the value is "points nick" (the nick as last written). */
static xbnc_i64 add_point(const char *chan, const char *nick) {
    char key[160], val[96];
    score_key(chan, nick, key, sizeof key);
    xbnc_i64 pts = 0;
    if (xbnc_kv_get_str(key, val, sizeof val) > 0) pts = u_atoi(val);
    pts++;
    char nb[24];
    xbnc_itoa(pts, nb);
    val[0] = 0;
    xbnc_cat(val, sizeof val, nb);
    xbnc_cat(val, sizeof val, " ");
    xbnc_cat(val, sizeof val, nick);
    xbnc_kv_set_str(key, val);
    return pts;
}

/* The 5 best of a channel. */
static void top(const char *chan, int to_user, const char *target) {
    static char keys[16384];
    char prefix[80], c[64];
    u_fold(chan, c, sizeof c);
    prefix[0] = 0;
    xbnc_cat(prefix, sizeof prefix, "s:");
    xbnc_cat(prefix, sizeof prefix, c);
    xbnc_cat(prefix, sizeof prefix, " ");
    char best_nick[5][64];
    xbnc_i64 best[5] = {0, 0, 0, 0, 0};
    int nb = 0;
    char after[200];
    after[0] = 0;
    /* Read in pages, each after the last key of the one before. */
    for (int page = 0; page < 10; page++) {
        int got = xbnc_kv_list(prefix, after, keys, sizeof keys);
        if (got <= 0) break;
        char *cur = keys, *k, *last = 0;
        int count = 0;
        while ((k = u_next_key(&cur)) != 0) {
            char val[96];
            last = k;
            count++;
            if (xbnc_kv_get_str(k, val, sizeof val) <= 0) continue;
            xbnc_i64 pts = u_atoi(val);
            const char *nick = val;
            while (*nick && *nick != ' ') nick++;
            if (*nick) nick++;
            /* Insert in order. */
            int pos = nb < 5 ? nb : 5;
            while (pos > 0 && best[pos - 1] < pts) pos--;
            if (pos >= 5) continue;
            for (int j = (nb < 5 ? nb : 4); j > pos; j--) { best[j] = best[j - 1]; u_copy(best_nick[j], 64, best_nick[j - 1]); }
            best[pos] = pts;
            u_copy(best_nick[pos], 64, nick);
            if (nb < 5) nb++;
        }
        if (!count || !last) break;
        u_copy(after, sizeof after, last);
    }
    u_reset();
    if (!nb) {
        u_say2("Todav\xc3\xad" "a no hay puntos en este canal. Empieza con !anagrama.", "No points in this channel yet. Start with !anagram.");
    } else {
        u_say2("Mejores en ", "Best in ");
        u_say(chan);
        u_say(": ");
        for (int i = 0; i < nb; i++) {
            if (i) u_say(", ");
            u_sayn(i + 1); u_say(". "); u_say(best_nick[i]); u_say(" ("); u_sayn(best[i]); u_say(")");
        }
    }
    if (to_user) xbnc_tell(u_out); else xbnc_privmsg(target, u_out);
}

/* ---------------------------------------------------------------- rounds */

static void start(const xbnc_event *ev, const char *chan, xbnc_i64 now) {
    int r = round_of(chan);
    if (r >= 0) {
        char s[64];
        scramble(R_WORD[r], s);
        u_reset();
        u_say2("Ya hay una ronda: ", "A round is on: ");
        u_say(s);
        xbnc_privmsg(chan, u_out);
        return;
    }
    for (int i = 0; i < ROUNDS; i++) if (!R_WORD[i][0]) { r = i; break; }
    if (r < 0) return; /* too many rounds at once */
    xbnc_i64 secs = xbnc_config_int(ev, "seconds", 60);
    if (secs < 20) secs = 20;
    if (secs > 300) secs = 300;
    const char *w = u_es ? WORDS_ES[rnd() % N_ES] : WORDS_EN[rnd() % N_EN];
    u_copy(R_CHAN[r], 64, chan);
    u_copy(R_WORD[r], 24, w);
    R_START[r] = now;
    R_END[r] = now + secs * 1000;
    R_ES[r] = u_es;
    R_HINT[r] = 0;
    char s[64];
    scramble(w, s);
    u_reset();
    u_say2("Anagrama: ", "Anagram: ");
    u_say("\x02"); u_say(s); u_say("\x02 (");
    u_sayn((xbnc_i64)xbnc_strlen(w));
    u_say2(" letras, ", " letters, ");
    u_sayn(secs);
    u_say2(" segundos). \xc2\xa1" "El primero en escribir la palabra gana!", " seconds). The first one to write the word wins!");
    xbnc_privmsg(chan, u_out);
}

static void finish(int r) {
    R_WORD[r][0] = 0;
    R_CHAN[r][0] = 0;
}

/* Ends the rounds whose time is up. */
static void expire(xbnc_i64 now) {
    for (int r = 0; r < ROUNDS; r++) {
        if (!R_WORD[r][0] || now < R_END[r]) continue;
        char w[24];
        upper(R_WORD[r], w, sizeof w);
        u_reset();
        u_say(R_ES[r] ? "Se acab\xc3\xb3 el tiempo: era " : "Time is up: it was ");
        u_say("\x02"); u_say(w); u_say("\x02.");
        xbnc_privmsg(R_CHAN[r], u_out);
        finish(r);
    }
}

/* A message in a channel with a round: is it the word? */
static int guess(int r, const char *from, const char *text, xbnc_i64 now) {
    char a[64], b[64];
    u_norm(text, a, sizeof a);
    u_norm(R_WORD[r], b, sizeof b);
    if (!u_eq(a, b)) return 0;
    xbnc_i64 pts = add_point(R_CHAN[r], from);
    char w[24];
    upper(R_WORD[r], w, sizeof w);
    xbnc_i64 secs = (now - R_START[r] + 500) / 1000;
    u_reset();
    u_say(from);
    u_say(R_ES[r] ? " acierta: " : " got it: ");
    u_say("\x02"); u_say(w); u_say("\x02 (");
    u_sayn(secs);
    u_say(R_ES[r] ? " s). Puntos: " : " s). Points: ");
    u_sayn(pts);
    u_say(".");
    xbnc_privmsg(R_CHAN[r], u_out);
    finish(r);
    return 1;
}

void on_event(const xbnc_event *ev) {
    static char kind[16], text[400], conv[128], from[64], trigger[32];
    xbnc_get(ev, "event", kind, sizeof kind);
    u_lang(ev);
    xbnc_i64 now = xbnc_now_ms();

    if (u_eq(kind, "timer")) { expire(now); return; }

    if (u_eq(kind, "command")) {
        xbnc_get(ev, "text", text, sizeof text);
        char w[16], chan[64];
        const char *rest = u_word(text, w, sizeof w);
        u_word(rest, chan, sizeof chan);
        if ((u_eq(w, "top") || u_eq(w, "puntos")) && u_is_channel(chan)) { top(chan, 1, ""); return; }
        if ((u_eq(w, "reset") || u_eq(w, "borrar")) && u_is_channel(chan)) {
            static char keys[16384];
            char prefix[80], c[64];
            u_fold(chan, c, sizeof c);
            prefix[0] = 0;
            xbnc_cat(prefix, sizeof prefix, "s:");
            xbnc_cat(prefix, sizeof prefix, c);
            xbnc_cat(prefix, sizeof prefix, " ");
            /* Deletions are saved when the event ends, so the pages go on
             * after the last key seen. */
            int n = 0;
            char after[200];
            after[0] = 0;
            for (int page = 0; page < 10; page++) {
                if (xbnc_kv_list(prefix, after, keys, sizeof keys) <= 0) break;
                char *cur = keys, *k, *last = 0;
                while ((k = u_next_key(&cur)) != 0) { xbnc_kv_del(k); n++; last = k; }
                if (!last) break;
                u_copy(after, sizeof after, last);
            }
            u_reset();
            u_say2("Puntos borrados en ", "Points cleared in "); u_say(chan); u_say(" ("); u_sayn(n); u_say(").");
            xbnc_tell(u_out);
            return;
        }
        xbnc_tell(u_es ? "Anagramas: !anagrama en un canal empieza una ronda; gana quien escriba antes la palabra. !anagrama top, !anagrama pista, !anagrama parar. Aqu\xc3\xad: top #canal, borrar #canal."
                       : "Anagrams: !anagram in a channel starts a round; whoever writes the word first wins. !anagram top, !anagram hint, !anagram stop. Here: top #channel, reset #channel.");
        return;
    }

    if (!u_eq(kind, "message")) return;
    if (!xbnc_is(ev, "channel")) return;
    xbnc_get(ev, "conversation", conv, sizeof conv);
    xbnc_get(ev, "text", text, sizeof text);
    xbnc_get(ev, "from", from, sizeof from);
    expire(now);

    xbnc_config(ev, "trigger", trigger, sizeof trigger);
    const char *q = u_command(text, "!anagram");
    if (!q) q = u_command(text, "!anagrama");
    if (!q && trigger[0]) q = u_command(text, trigger);
    if (q) {
        if (!u_in_list(ev, "channels", conv, 1)) return;
        char w[16];
        u_word(q, w, sizeof w);
        int r = round_of(conv);
        if (u_eq(w, "top") || u_eq(w, "puntos")) { top(conv, 0, conv); return; }
        if (u_eq(w, "hint") || u_eq(w, "pista")) {
            if (r < 0 || R_HINT[r]) return;
            R_HINT[r] = 1;
            char first[4] = {R_WORD[r][0], 0, 0, 0};
            upper(first, first, sizeof first);
            u_reset();
            u_say(R_ES[r] ? "Pista: empieza por " : "Hint: it starts with ");
            u_say("\x02"); u_say(first); u_say("\x02.");
            xbnc_privmsg(conv, u_out);
            return;
        }
        if (u_eq(w, "stop") || u_eq(w, "parar")) {
            if (r < 0 || !xbnc_is(ev, "outgoing")) return;
            char word[24];
            upper(R_WORD[r], word, sizeof word);
            u_reset();
            u_say(R_ES[r] ? "Ronda terminada: era " : "Round ended: it was ");
            u_say("\x02"); u_say(word); u_say("\x02.");
            xbnc_privmsg(conv, u_out);
            finish(r);
            return;
        }
        if (w[0]) return;
        start(ev, conv, now);
        return;
    }
    int r = round_of(conv);
    if (r >= 0) guess(r, from, text, now);
}
