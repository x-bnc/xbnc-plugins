/*
 * topic: a channel topic made of parts, easy to change without retyping it.
 *
 *   !topic set Welcome to #xbnc         ->  TOPIC #xbnc :Welcome to #xbnc
 *   !topic add Meeting on Friday 20:00  ->  Welcome to #xbnc | Meeting on Friday 20:00
 *   !topic add v1.1.7 is out            ->  … | Meeting on Friday 20:00 | v1.1.7 is out
 *   !topic del 1                        ->  Welcome to #xbnc | v1.1.7 is out
 *   !topic undo                         ->  the topic before the last change
 *   !topic                              ->  shows the parts, numbered
 * In Spanish: !tema, and set/add/del/undo or poner/añadir/quitar/deshacer.
 *
 * The base and the parts of each channel, and its last 10 topics, are kept
 * in the plugin's store. The topic is set with TOPIC, so you need to be
 * able to change it (usually channel operator). You can always use it;
 * other people only if their nick!user@host matches the "allowed" setting.
 */
#include "../../sdk/xbnc_plugin.h"
#include "../../sdk/xbnc_util.h"
#include "../../common/xp.h"

#define MAX_PARTS 6
#define PART_MAX 200
#define HISTORY 10
/* Longest topic it sets (most servers allow 300 to 390 bytes). */
static xbnc_i64 topic_max = 300;

static char BASE[PART_MAX + 1];
static char PARTS[MAX_PARTS][PART_MAX + 1];
static int n_parts;
static char SEP[16];

/* ---------------------------------------------------------------- masks */

/* nick!user@host against a pattern with * and ?, ignoring case. */
static int glob(const char *p, const char *s) {
    const char *star = 0, *back = 0;
    int steps = 0;
    while (*s) {
        if (++steps > 20000) return 0;
        if (*p == '*') { star = p++; back = s; continue; }
        if (*p == '?' || (*p && u_fold_c((unsigned char)*p) == u_fold_c((unsigned char)*s))) { p++; s++; continue; }
        if (star) { p = star + 1; s = ++back; continue; }
        return 0;
    }
    while (*p == '*') p++;
    return !*p;
}

static int allowed(const xbnc_event *ev) {
    if (xbnc_is(ev, "outgoing")) return 1;
    static char list[2048], mask[200];
    xbnc_config(ev, "allowed", list, sizeof list);
    xbnc_get(ev, "from_mask", mask, sizeof mask);
    if (!mask[0]) return 0;
    char *p = list;
    while (*p) {
        while (*p == ' ' || *p == ',' || *p == '\n' || *p == '\r') p++;
        char *start = p;
        while (*p && *p != ' ' && *p != ',' && *p != '\n' && *p != '\r') p++;
        char c = *p;
        *p = 0;
        /* A bare nick is not enough: it must be a full mask. */
        int full = 0;
        for (char *q = start; *q; q++) if (*q == '!') full = 1;
        int hit = start[0] && full && glob(start, mask);
        *p = c;
        if (hit) return 1;
    }
    return 0;
}

/* ---------------------------------------------------------------- storage */

static void key_for(const char *what, const char *chan, char *key, xbnc_u32 max) {
    char c[64];
    u_fold(chan, c, sizeof c);
    key[0] = 0;
    xbnc_cat(key, max, what);
    xbnc_cat(key, max, c);
}

/* Loads the base and the parts of a channel ("base\npart\npart…"). */
static void load(const char *chan) {
    static char v[(PART_MAX + 2) * (MAX_PARTS + 1)];
    char key[96];
    key_for("t:", chan, key, sizeof key);
    BASE[0] = 0;
    n_parts = 0;
    if (xbnc_kv_get_str(key, v, sizeof v) <= 0) return;
    char *p = v;
    int i = 0;
    while (*p && i <= MAX_PARTS) {
        char *line = p;
        while (*p && *p != '\n') p++;
        if (*p) *p++ = 0;
        if (i == 0) u_copy(BASE, sizeof BASE, line);
        else if (line[0]) u_copy(PARTS[n_parts++], PART_MAX + 1, line);
        i++;
    }
}

static void save(const char *chan) {
    static char v[(PART_MAX + 2) * (MAX_PARTS + 1)];
    char key[96];
    key_for("t:", chan, key, sizeof key);
    v[0] = 0;
    xbnc_cat(v, sizeof v, BASE);
    for (int i = 0; i < n_parts; i++) { xbnc_cat(v, sizeof v, "\n"); xbnc_cat(v, sizeof v, PARTS[i]); }
    xbnc_kv_set_str(key, v);
}

/* The topic from the base and the parts. */
static void compose(char *out, xbnc_u32 max) {
    out[0] = 0;
    int any = 0;
    if (BASE[0]) { xbnc_cat(out, max, BASE); any = 1; }
    for (int i = 0; i < n_parts; i++) {
        if (any) xbnc_cat(out, max, SEP);
        xbnc_cat(out, max, PARTS[i]);
        any = 1;
    }
}

static xbnc_u32 composed_len(void) {
    static char b[2048];
    compose(b, sizeof b);
    return xbnc_strlen(b);
}

/* Keeps the topic being replaced, for undo: newest first. */
static void push_history(const char *chan, const char *old) {
    static char v[(PART_MAX + 2) * (MAX_PARTS + 1) * 2], nv[sizeof v];
    char key[96];
    key_for("h:", chan, key, sizeof key);
    if (xbnc_kv_get_str(key, v, sizeof v) <= 0) v[0] = 0;
    /* Records are separated by \x1e; each record is base\npart… */
    nv[0] = 0;
    xbnc_cat(nv, sizeof nv, old);
    int kept = 1;
    char *p = v;
    while (*p && kept < HISTORY) {
        char *rec = p;
        while (*p && *p != '\x1e') p++;
        if (*p) *p++ = 0;
        xbnc_cat(nv, sizeof nv, "\x1e");
        xbnc_cat(nv, sizeof nv, rec);
        kept++;
    }
    xbnc_kv_set_str(key, nv);
}

/* The stored record of the current base and parts. */
static void record(char *out, xbnc_u32 max) {
    out[0] = 0;
    xbnc_cat(out, max, BASE);
    for (int i = 0; i < n_parts; i++) { xbnc_cat(out, max, "\n"); xbnc_cat(out, max, PARTS[i]); }
}

/* Takes the newest record from the history into BASE and PARTS. */
static int pop_history(const char *chan) {
    static char v[(PART_MAX + 2) * (MAX_PARTS + 1) * 2];
    char key[96];
    key_for("h:", chan, key, sizeof key);
    if (xbnc_kv_get_str(key, v, sizeof v) <= 0 || !v[0]) return 0;
    char *p = v;
    while (*p && *p != '\x1e') p++;
    char *rest = *p ? p + 1 : p;
    *p = 0;
    /* Load the record. */
    BASE[0] = 0;
    n_parts = 0;
    char *q = v;
    int i = 0;
    while (*q && i <= MAX_PARTS) {
        char *line = q;
        while (*q && *q != '\n') q++;
        if (*q) *q++ = 0;
        if (i == 0) u_copy(BASE, sizeof BASE, line);
        else if (line[0]) u_copy(PARTS[n_parts++], PART_MAX + 1, line);
        i++;
    }
    if (*rest) xbnc_kv_set_str(key, rest);
    else xbnc_kv_del(key);
    return 1;
}

/* ---------------------------------------------------------------- commands */

static void say_to(int to_user, const char *chan) {
    if (to_user) xbnc_tell(u_out); else xbnc_privmsg(chan, u_out);
}

static void apply(const char *chan) {
    static char t[2048], line[2200];
    compose(t, sizeof t);
    line[0] = 0;
    xbnc_cat(line, sizeof line, "TOPIC ");
    xbnc_cat(line, sizeof line, chan);
    xbnc_cat(line, sizeof line, " :");
    xbnc_cat(line, sizeof line, t);
    xbnc_raw(line);
}

static void show(int to_user, const char *chan) {
    u_reset();
    if (!BASE[0] && !n_parts) {
        u_say2("Sin tema guardado en ", "No topic kept for ");
        u_say(chan);
        u_say2(". Empieza con !topic set texto.", ". Start with !topic set text.");
        say_to(to_user, chan);
        return;
    }
    u_say2("Base: ", "Base: ");
    u_say(BASE[0] ? BASE : "-");
    for (int i = 0; i < n_parts; i++) { u_say(" | "); u_sayn(i + 1); u_say(": "); u_say(PARTS[i]); }
    say_to(to_user, chan);
}

/* Clean text for a part: one line, spaces squeezed, at most PART_MAX. */
static void clean(const char *in, char *out) {
    static char b[480];
    xbnc_u32 o = 0;
    int space = 0;
    for (; *in && o + 2 < sizeof b; in++) {
        unsigned char c = (unsigned char)*in;
        /* Colours and bold stay; other control characters are dropped. */
        if (c < 32 && c != 2 && c != 3 && c != 15 && c != 29 && c != 31) { space = o > 0; continue; }
        if (c == ' ') { space = o > 0; continue; }
        if (space) { b[o++] = ' '; space = 0; }
        b[o++] = (char)c;
    }
    b[o] = 0;
    u_copy(out, PART_MAX + 1, b); /* cut without splitting a character */
}

static void run(const char *chan, const char *args, int to_user) {
    char w[16], text[PART_MAX + 1];
    const char *rest = u_word(args, w, sizeof w);
    char f[16];
    u_norm(w, f, sizeof f);
    load(chan);
    static char before[(PART_MAX + 2) * (MAX_PARTS + 1)];
    record(before, sizeof before);

    if (!f[0] || u_eq(f, "show") || u_eq(f, "ver")) { show(to_user, chan); return; }

    if (u_eq(f, "undo") || u_eq(f, "deshacer")) {
        if (!pop_history(chan)) {
            u_reset();
            u_say2("No hay un tema anterior.", "There is no earlier topic.");
            say_to(to_user, chan);
            return;
        }
        save(chan);
        apply(chan);
        return;
    }

    if (u_eq(f, "set") || u_eq(f, "poner")) {
        clean(rest, text);
        if (!text[0]) { u_reset(); u_say2("Uso: !topic set texto", "Usage: !topic set text"); say_to(to_user, chan); return; }
        /* The parts stay: only the base changes (!topic clear removes them). */
        u_copy(BASE, sizeof BASE, text);
    } else if (u_eq(f, "add") || u_eq(f, "anadir") || u_eq(f, "+")) {
        clean(rest, text);
        if (!text[0]) { u_reset(); u_say2("Uso: !topic add texto", "Usage: !topic add text"); say_to(to_user, chan); return; }
        if (n_parts >= MAX_PARTS) {
            u_reset();
            u_say2("Ya hay 6 partes: quita una con !topic del n\xc3\xbamero.", "There are 6 parts already: remove one with !topic del number.");
            say_to(to_user, chan);
            return;
        }
        u_copy(PARTS[n_parts++], PART_MAX + 1, text);
    } else if (u_eq(f, "del") || u_eq(f, "quitar") || u_eq(f, "-")) {
        xbnc_i64 n = u_atoi(rest);
        if (!n_parts) {
            u_reset();
            u_say2("El tema no tiene partes que quitar.", "The topic has no parts to remove.");
            say_to(to_user, chan);
            return;
        }
        if (n < 1 || n > n_parts) {
            u_reset();
            u_say2("Indica el n\xc3\xbamero de la parte (1 a ", "Give the number of the part (1 to ");
            u_sayn(n_parts); u_say(").");
            say_to(to_user, chan);
            return;
        }
        for (int i = (int)n - 1; i + 1 < n_parts; i++) u_copy(PARTS[i], PART_MAX + 1, PARTS[i + 1]);
        n_parts--;
    } else if (u_eq(f, "clear") || u_eq(f, "limpiar")) {
        n_parts = 0;
    } else {
        u_reset();
        u_say2("Uso: !topic, !topic set texto, !topic add texto, !topic del n\xc3\xbamero, !topic clear, !topic undo.",
               "Usage: !topic, !topic set text, !topic add text, !topic del number, !topic clear, !topic undo.");
        say_to(to_user, chan);
        return;
    }
    if (composed_len() > (xbnc_u32)topic_max) {
        u_reset();
        u_say2("El tema quedar\xc3\xad" "a demasiado largo (m\xc3\xa1ximo ", "The topic would be too long (at most ");
        u_sayn(topic_max);
        u_say2(" letras): quita alguna parte.", " characters): remove a part.");
        say_to(to_user, chan);
        return;
    }
    /* Nothing kept before the first change: the topic the channel had then
     * is not known, so undo stops there instead of clearing it. */
    if (before[0]) push_history(chan, before);
    save(chan);
    apply(chan);
}

void on_event(const xbnc_event *ev) {
    static char kind[16], text[400], conv[128], trigger[32];
    xbnc_get(ev, "event", kind, sizeof kind);
    u_lang(ev);
    xbnc_config(ev, "separator", SEP, sizeof SEP);
    if (!SEP[0]) u_copy(SEP, sizeof SEP, " | ");
    else {
        /* " | " is written as "|" in the panel: add the spaces. */
        char s[16];
        u_copy(s, sizeof s, SEP);
        SEP[0] = 0;
        xbnc_cat(SEP, sizeof SEP, " ");
        xbnc_cat(SEP, sizeof SEP, s);
        xbnc_cat(SEP, sizeof SEP, " ");
    }
    topic_max = xbnc_config_int(ev, "max_length", 300);
    if (topic_max < 80) topic_max = 80;
    if (topic_max > 390) topic_max = 390;

    if (u_eq(kind, "command")) {
        xbnc_get(ev, "text", text, sizeof text);
        char chan[64];
        const char *rest = u_word(text, chan, sizeof chan);
        if (!u_is_channel(chan)) {
            xbnc_tell(u_es ? "Tema por partes: /msg *topic #canal set texto (o add, del, clear, undo, show). En el canal: !topic o !tema."
                           : "Topic in parts: /msg *topic #channel set text (or add, del, clear, undo, show). In the channel: !topic.");
            return;
        }
        run(chan, rest, 1);
        return;
    }

    if (!u_eq(kind, "message") || !xbnc_is(ev, "channel")) return;
    xbnc_get(ev, "text", text, sizeof text);
    xbnc_config(ev, "trigger", trigger, sizeof trigger);
    const char *q = u_command(text, "!topic");
    if (!q) q = u_command(text, "!tema");
    if (!q && trigger[0]) q = u_command(text, trigger);
    if (!q) return;
    xbnc_get(ev, "conversation", conv, sizeof conv);
    if (!u_in_list(ev, "channels", conv, 1)) return;
    if (!allowed(ev)) return;
    run(conv, q, 0);
}
