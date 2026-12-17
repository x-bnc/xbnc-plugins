/*
 * wiki: the start of a Wikipedia article, in channels and private messages.
 *
 *   !wiki rust programming language
 *     ->  Rust (programming language): Rust is a general-purpose programming
 *         language… — https://en.wikipedia.org/wiki/Rust_(programming_language)
 *   !wiki es:Madrid            ->  the Spanish Wikipedia, whatever the setting
 *   !wp …                      ->  the same
 *
 * One request per question to the Wikipedia of the chosen language: it
 * searches the words and returns the first sentences of the best match
 * (action=query with generator=search and the TextExtracts introduction).
 * /msg *wiki Madrid answers only to you.
 */
#include "../../sdk/xbnc_plugin.h"
#include "../../sdk/xbnc_util.h"
#include "../../common/xp.h"

#define SLOTS 4
static char C_TARGET[SLOTS][128];
static char C_WHAT[SLOTS][120];
static int C_USER[SLOTS], C_USED[SLOTS];
static xbnc_i64 C_AT[SLOTS];
static xbnc_i64 LAST_CMD;
/* Why the last request failed before reaching Wikipedia (from xBNC). */
static char ERR[200];

/* xBNC sends plugin lines of up to 400 bytes: the title, the extract and
 * the link share them. */
#define LINE_MAX 400

static void say_to(int to_user, const char *target) {
    if (to_user) xbnc_tell(u_out); else xbnc_privmsg(target, u_out);
}

/* A Wikipedia language code: "en", "es", "pt", "simple", "zh-yue"… */
static int valid_lang(const char *s) {
    xbnc_u32 n = 0;
    for (; s[n]; n++) {
        char c = s[n];
        if (!((c >= 'a' && c <= 'z') || (c == '-' && n > 0))) return 0;
        if (n >= 12) return 0;
    }
    return n >= 2;
}

/* Languages accepted as a prefix in a question ("es:Madrid"): the larger
 * Wikipedias. Other words before a colon ("Re:Zero") are part of it. */
static int known_lang(const char *s) {
    static const char *L[] = {"en", "es", "pt", "fr", "de", "it", "ca", "eu", "gl", "ast", "nl", "pl", "ru",
                              "uk", "ja", "zh", "ko", "ar", "he", "tr", "sv", "no", "da", "fi", "cs", "ro",
                              "hu", "el", "id", "vi", "fa", "hi", "simple"};
    for (unsigned i = 0; i < sizeof L / sizeof L[0]; i++) if (u_eq(s, L[i])) return 1;
    return 0;
}

/* The text of a JSON string on one line, cut to about `max` bytes at a word
 * with "…". */
static void say_clipped(xbnc_span v, xbnc_u32 max) {
    static char b[1600];
    if (xbnc_string(v, b, sizeof b) <= 0) return;
    xbnc_u32 o = 0;
    int space = 0;
    for (xbnc_u32 i = 0; b[i]; i++) {
        unsigned char c = (unsigned char)b[i];
        if (c < 32 || c == ' ') { space = o > 0; continue; }
        if (space) { b[o++] = ' '; space = 0; }
        b[o++] = (char)c;
    }
    b[o] = 0;
    if (o > max) {
        xbnc_u32 n = max;
        while (n > 0 && ((unsigned char)b[n] & 0xC0) == 0x80) n--;
        xbnc_u32 cut = n;
        while (cut > max / 2 && b[cut] != ' ') cut--;
        if (b[cut] == ' ') n = cut;
        while (n > 0 && (b[n - 1] == ',' || b[n - 1] == ';' || b[n - 1] == ':' || b[n - 1] == ' ')) n--;
        b[n] = 0;
        u_say(b);
        u_say("\xe2\x80\xa6");
        return;
    }
    u_say(b);
}

static void ask(const xbnc_event *ev, const char *arg, const char *target, int to_user, xbnc_i64 now) {
    char lang[16], q[200];
    xbnc_config(ev, "wiki_lang", lang, sizeof lang);
    u_fold(lang, lang, sizeof lang);
    if (!valid_lang(lang)) u_copy(lang, sizeof lang, u_es ? "es" : "en");
    arg = u_skip_spaces(arg);
    /* "es:Madrid" or "es: Madrid": another language for this question. */
    for (xbnc_u32 i = 0; i < 13 && arg[i]; i++) {
        if (arg[i] == ':') {
            char l[16];
            xbnc_u32 k = 0;
            for (; k < i && k + 1 < sizeof l; k++) l[k] = (char)u_fold_c((unsigned char)arg[k]);
            l[k] = 0;
            if (known_lang(l)) { u_copy(lang, sizeof lang, l); arg = u_skip_spaces(arg + i + 1); }
            break;
        }
        if (arg[i] == ' ') break;
    }
    u_copy(q, sizeof q, arg);
    if (!q[0]) {
        u_reset();
        u_say2("Uso: !wiki Madrid, !wiki es:Rust (en otro idioma). Tambi\xc3\xa9n !wp.",
               "Usage: !wiki Madrid, !wiki es:Rust (in another language). Also !wp.");
        say_to(to_user, target);
        return;
    }
    if (!to_user && now - LAST_CMD < 5000) return; /* one every 5 seconds in channels */
    int slot = -1;
    for (int s = 0; s < SLOTS; s++) if (!C_USED[s] || now - C_AT[s] > 60000) { slot = s; break; }
    if (slot < 0) return;
    LAST_CMD = now;
    C_USED[slot] = 1;
    C_AT[slot] = now;
    C_USER[slot] = to_user;
    u_copy(C_TARGET[slot], sizeof C_TARGET[0], target);
    u_copy(C_WHAT[slot], sizeof C_WHAT[0], q);
    static char url[900], enc[620];
    u_urlenc(q, enc, sizeof enc);
    url[0] = 0;
    xbnc_cat(url, sizeof url, "https://");
    xbnc_cat(url, sizeof url, lang);
    xbnc_cat(url, sizeof url, ".wikipedia.org/w/api.php?action=query&format=json&formatversion=2"
                              "&generator=search&gsrlimit=1&gsrsearch=");
    xbnc_cat(url, sizeof url, enc);
    xbnc_cat(url, sizeof url, "&prop=extracts%7Cinfo&exintro=1&explaintext=1&exsentences=2&inprop=url&redirects=1");
    char id[4] = {'w', (char)('0' + slot), 0, 0};
    xbnc_http_get(id, url);
}

static void on_answer(int slot, int status, xbnc_span body) {
    int to_user = C_USER[slot];
    const char *target = C_TARGET[slot];
    u_reset();
    if (status == 0 && xbnc_find_ci(ERR, "not an approved domain")) {
        /* The first use: a superadministrator has not approved the site. */
        u_say2("Falta aprobar el sitio *.wikipedia.org: un superadministrador lo hace en el panel, en Plugins \xe2\x86\x92 Wikipedia \xe2\x86\x92 Sitios a los que puede conectarse.",
               "The site *.wikipedia.org is not approved yet: a superadministrator does it in the panel, in Plugins \xe2\x86\x92 Wikipedia \xe2\x86\x92 Sites it may connect to.");
        xbnc_tell(u_out);
        if (!to_user) {
            u_reset();
            u_say2("Wikipedia todav\xc3\xad" "a no est\xc3\xa1 activada en este bouncer.", "Wikipedia is not turned on in this bouncer yet.");
            xbnc_privmsg(target, u_out);
        }
        return;
    }
    if (status != 200) {
        u_say2("Wikipedia no responde ahora mismo", "Wikipedia is not answering right now");
        if (status) { u_say(" ("); u_sayn(status); u_say(")"); }
        u_say(".");
        say_to(to_user, target);
        /* The reason, only for you. */
        if (!status && ERR[0] && !to_user) {
            u_reset();
            u_say("Wikipedia: "); u_say(ERR);
            xbnc_tell(u_out);
        }
        return;
    }
    xbnc_u32 pos = 0;
    xbnc_span page = xp_arr_next(xp_path(body, "query", "pages", 0), &pos);
    if (!page.p || xp_is_null(xbnc_field(page, "title"))) {
        u_say2("No encuentro nada sobre \xc2\xab", "Nothing found on Wikipedia for \"");
        u_say(C_WHAT[slot]);
        u_say2("\xc2\xbb en Wikipedia.", "\".");
        say_to(to_user, target);
        return;
    }
    char link[300];
    if (xbnc_string(xbnc_field(page, "fullurl"), link, sizeof link) <= 0 || !xbnc_starts_with(link, "https://") ||
        xbnc_strlen(link) > 200)
        link[0] = 0;
    say_clipped(xbnc_field(page, "title"), 100);
    xbnc_span ex = xbnc_field(page, "extract");
    char probe[4];
    /* What is left for the extract: the line limit minus the title, ": ",
     * " — " (5 bytes), the link and the "…" (3). */
    xbnc_u32 used = xbnc_strlen(u_out) + 2 + (link[0] ? 5 + xbnc_strlen(link) : 0) + 3;
    if (!xp_is_null(ex) && xbnc_string(ex, probe, sizeof probe) > 0 && used + 20 < LINE_MAX) {
        u_say(": ");
        say_clipped(ex, LINE_MAX - used);
    }
    if (link[0]) { u_say(" \xe2\x80\x94 "); u_say(link); }
    say_to(to_user, target);
}

void on_event(const xbnc_event *ev) {
    static char kind[16], text[400], conv[128], trigger[32], id[8];
    static char body[65536];
    xbnc_get(ev, "event", kind, sizeof kind);
    u_lang(ev);
    xbnc_i64 now = xbnc_now_ms();

    if (u_eq(kind, "http")) {
        xbnc_get(ev, "id", id, sizeof id);
        int slot = id[0] == 'w' && id[1] && !id[2] ? id[1] - '0' : -1;
        if (slot < 0 || slot >= SLOTS || !C_USED[slot]) return;
        C_USED[slot] = 0;
        int status = (int)xbnc_int(xbnc_field(ev->json, "status"), 0);
        int got = xbnc_get(ev, "body", body, sizeof body);
        ERR[0] = 0;
        xbnc_get(ev, "error", ERR, sizeof ERR);
        xbnc_span json = {body, got > 0 ? (xbnc_u32)got : 0};
        on_answer(slot, status, json);
        return;
    }

    if (u_eq(kind, "command")) {
        xbnc_get(ev, "text", text, sizeof text);
        if (!text[0] || u_eq(text, "help") || u_eq(text, "ayuda")) {
            xbnc_tell(u_es ? "Wikipedia: /msg *wiki Madrid, o !wiki Madrid en un canal. !wiki en:Madrid busca en otro idioma."
                           : "Wikipedia: /msg *wiki Madrid, or !wiki Madrid in a channel. !wiki es:Madrid searches in another language.");
            return;
        }
        ask(ev, text, "", 1, now);
        return;
    }

    if (!u_eq(kind, "message")) return;
    xbnc_get(ev, "text", text, sizeof text);
    xbnc_config(ev, "trigger", trigger, sizeof trigger);
    const char *q = u_command(text, "!wiki");
    if (!q) q = u_command(text, "!wp");
    if (!q && trigger[0]) q = u_command(text, trigger);
    if (!q) return;
    int channel = xbnc_is(ev, "channel");
    if (!channel && !xbnc_config_bool(ev, "in_queries")) return;
    xbnc_get(ev, "conversation", conv, sizeof conv);
    ask(ev, q, conv, 0, now);
}
