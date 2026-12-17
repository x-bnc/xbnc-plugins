/*
 * currency: currency converter for channels and private messages.
 *
 *   !fx 100 usd eur          ->  100 USD = 87.39 EUR (1 USD = 0.8739 EUR, 17/12/2026)
 *   !fx 100 usd to eur       ->  the same ("to", "in", "en", "a" and "->" are fine)
 *   !fx 50 $ €   /  !fx 50€ £  ->  the common symbols: $ € £ ¥
 *   !fx usd                  ->  1 USD in the currency of the "to" setting
 *   !fx 1.000,50 ars usd     ->  Spanish number style works too
 *
 * Rates come from Frankfurter (api.frankfurter.dev), which blends the
 * reference rates published by central banks: over 200 currencies, updated
 * once a day, no key needed. Each pair is kept for an hour, so a busy
 * channel asks for it once. /msg *currency 100 usd eur answers only to you.
 */
#include "../../sdk/xbnc_plugin.h"
#include "../../sdk/xbnc_util.h"
#include "../../common/xp.h"

/* Questions waiting for their answer. */
#define SLOTS 4
static char C_TARGET[SLOTS][128];
static int C_USER[SLOTS], C_USED[SLOTS];
static xbnc_i64 C_AT[SLOTS];
static double C_AMOUNT[SLOTS];
static char C_FROM[SLOTS][4], C_TO[SLOTS][4];

/* Rates already asked for: an hour each. */
#define CACHE 16
static char K_FROM[CACHE][4], K_TO[CACHE][4], K_DATE[CACHE][12];
static double K_RATE[CACHE];
static xbnc_i64 K_AT[CACHE];
static int k_next;
#define KEEP_MS (60 * 60000)

static xbnc_i64 LAST_CMD;
/* Why the last request failed before reaching the service (from xBNC). */
static char ERR[200];

/* ---------------------------------------------------------------- numbers */

static int isd(char c) { return c >= '0' && c <= '9'; }
static int isalpha_(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

/* A JSON number. */
static double json_num(xbnc_span v, int *ok) {
    *ok = 0;
    if (!v.p || !v.n) return 0;
    xbnc_u32 i = 0;
    int neg = 0;
    if (v.p[i] == '-') { neg = 1; i++; }
    double r = 0, scale = 1;
    int any = 0, frac = 0;
    for (; i < v.n; i++) {
        char c = v.p[i];
        if (isd(c)) {
            any = 1;
            if (frac) { scale /= 10; r += (c - '0') * scale; }
            else r = r * 10 + (c - '0');
        } else if (c == '.' && !frac) frac = 1;
        else break;
    }
    if (i < v.n && (v.p[i] == 'e' || v.p[i] == 'E')) {
        i++;
        int eneg = 0, e = 0;
        if (i < v.n && (v.p[i] == '-' || v.p[i] == '+')) { eneg = v.p[i] == '-'; i++; }
        while (i < v.n && isd(v.p[i]) && e < 400) { e = e * 10 + (v.p[i] - '0'); i++; }
        r *= xp_pow10(eneg ? -e : e);
    }
    if (!any) return 0;
    *ok = 1;
    return neg ? -r : r;
}

/* An amount as people write it: "100", "2.5", "2,5", "1.000", "1,000.50",
 * "1.000,50". Two different marks: the last one is the decimal mark. One
 * mark used several times separates thousands. A single mark followed by
 * exactly three digits separates thousands when it is the language's
 * thousands mark ("1.000" in Spanish, "1,000" in English). Returns -1 when
 * it is not a number. */
static double parse_amount(const char *s, xbnc_u32 n) {
    int dots = 0, commas = 0;
    xbnc_u32 last_dot = 0, last_comma = 0;
    for (xbnc_u32 i = 0; i < n; i++) {
        if (s[i] == '.') { dots++; last_dot = i; }
        else if (s[i] == ',') { commas++; last_comma = i; }
        else if (!isd(s[i])) return -1;
    }
    char dec = 0;
    if (dots && commas) dec = last_dot > last_comma ? '.' : ',';
    else if (dots == 1 || commas == 1) {
        char mark = dots ? '.' : ',';
        xbnc_u32 at = dots ? last_dot : last_comma;
        int after = (int)(n - at - 1);
        char thousands = u_es ? '.' : ',';
        dec = (after == 3 && mark == thousands) ? 0 : mark;
    }
    double r = 0, scale = 1;
    int any = 0, frac = 0;
    for (xbnc_u32 i = 0; i < n; i++) {
        char c = s[i];
        if (isd(c)) {
            any = 1;
            if (frac) { scale /= 10; r += (c - '0') * scale; }
            else { r = r * 10 + (c - '0'); if (r > 1e15) return -1; }
        } else if (c == dec) frac = 1;
    }
    return any ? r : -1;
}

/* 1234.5 -> "1,234.50" (English) or "1.234,50" (Spanish). Small amounts
 * keep their significant digits instead: 0.000123. */
static void fmt_amount(double v, char *out, xbnc_u32 max) {
    char dec = u_es ? ',' : '.', sep = u_es ? '.' : ',';
    if (v < 0) v = -v;
    if (v != 0 && v < 0.01) { xp_fmt_num(v, out, max, 4, dec); return; }
    if (v >= 1e15) { xp_fmt_num(v, out, max, 6, dec); return; }
    double cents = __builtin_floor(v * 100 + 0.5);
    double whole = __builtin_floor(cents / 100);
    int c = (int)(cents - whole * 100);
    char digits[24];
    int nd = 0;
    if (whole < 1) digits[nd++] = '0';
    while (whole >= 1 && nd < 20) {
        double q = __builtin_floor(whole / 10);
        int d = (int)(whole - q * 10);
        digits[nd++] = (char)('0' + (d < 0 ? 0 : d > 9 ? 9 : d));
        whole = q;
    }
    char b[48];
    xbnc_u32 o = 0;
    for (int i = nd - 1; i >= 0; i--) {
        b[o++] = digits[i];
        if (i > 0 && i % 3 == 0) b[o++] = sep;
    }
    b[o++] = dec;
    b[o++] = (char)('0' + c / 10);
    b[o++] = (char)('0' + c % 10);
    b[o] = 0;
    u_copy(out, max, b);
}

/* ---------------------------------------------------------------- currencies */

/* The currency a word names: a 3-letter code, a symbol or a common name. */
static int currency_of(const char *w, char out[4]) {
    static const struct { const char *name; const char *code; } N[] = {
        {"$", "USD"}, {"us$", "USD"}, {"\xe2\x82\xac", "EUR"}, {"\xc2\xa3", "GBP"}, {"\xc2\xa5", "JPY"},
        {"euro", "EUR"}, {"euros", "EUR"}, {"dollar", "USD"}, {"dollars", "USD"}, {"dolar", "USD"},
        {"dolares", "USD"}, {"d\xc3\xb3lar", "USD"}, {"d\xc3\xb3lares", "USD"}, {"pound", "GBP"},
        {"pounds", "GBP"}, {"libra", "GBP"}, {"libras", "GBP"}, {"yen", "JPY"}, {"yenes", "JPY"},
        {"bitcoin", "BTC"},
    };
    char f[24];
    xbnc_u32 n = 0;
    for (; w[n] && n + 1 < sizeof f; n++) f[n] = (char)((w[n] >= 'A' && w[n] <= 'Z') ? w[n] + 32 : w[n]);
    f[n] = 0;
    for (unsigned i = 0; i < sizeof N / sizeof N[0]; i++)
        if (u_eq(f, N[i].name)) { u_copy(out, 4, N[i].code); return 1; }
    if (n == 3 && isalpha_(f[0]) && isalpha_(f[1]) && isalpha_(f[2])) {
        for (int i = 0; i < 3; i++) out[i] = (char)(f[i] - 32);
        out[3] = 0;
        return 1;
    }
    return 0;
}

/* Words that join the two currencies: "100 usd to eur". */
static int is_joiner(const char *w) {
    char f[8];
    u_fold(w, f, sizeof f);
    return u_eq(f, "to") || u_eq(f, "in") || u_eq(f, "into") || u_eq(f, "en") || u_eq(f, "a") ||
           u_eq(f, "->") || u_eq(f, "=") || u_eq(f, "=>");
}

/* Splits "100usd", "$100", "50\xe2\x82\xac" into the number and the currency
 * part. Returns 1 if there was a number. */
static int split_token(const char *w, double *amount, char *rest, xbnc_u32 max) {
    xbnc_u32 n = xbnc_strlen(w), a = 0, b;
    /* A symbol or code before the number ("$100", "usd100"). */
    while (a < n && !isd(w[a])) a++;
    if (a == n) return 0;
    b = a;
    while (b < n && (isd(w[b]) || w[b] == '.' || w[b] == ',')) b++;
    /* Only a prefix or only a suffix, not both. */
    if (a > 0 && b < n) return 0;
    double v = parse_amount(w + a, b - a);
    if (v < 0) return 0;
    *amount = v;
    rest[0] = 0;
    if (a > 0) {
        xbnc_u32 k = 0;
        for (; k < a && k + 1 < max; k++) rest[k] = w[k];
        rest[k] = 0;
    } else u_copy(rest, max, w + b);
    return 1;
}

/* ---------------------------------------------------------------- answers */

static void say_date(const char *iso) {
    /* "2026-12-17" -> "17/12/2026" in Spanish; kept as it is in English. */
    if (u_es && xbnc_strlen(iso) == 10) {
        char b[12] = {iso[8], iso[9], '/', iso[5], iso[6], '/', iso[0], iso[1], iso[2], iso[3], 0};
        u_say(b);
    } else u_say(iso);
}

static void answer(int to_user, const char *target, double amount, const char *from, const char *to,
                   double rate, const char *date) {
    char a[48], r[48], rr[48];
    fmt_amount(amount, a, sizeof a);
    fmt_amount(amount * rate, r, sizeof r);
    xp_fmt_num(rate, rr, sizeof rr, 5, u_es ? ',' : '.');
    u_reset();
    u_say(a); u_say(" "); u_say(from); u_say(" = ");
    u_say(r); u_say(" "); u_say(to);
    u_say(" (1 "); u_say(from); u_say(" = "); u_say(rr); u_say(" "); u_say(to);
    if (date[0]) { u_say(", "); say_date(date); }
    u_say(")");
    if (to_user) xbnc_tell(u_out); else xbnc_privmsg(target, u_out);
}

static void say_to(int to_user, const char *target) {
    if (to_user) xbnc_tell(u_out); else xbnc_privmsg(target, u_out);
}

static void usage(int to_user, const char *target) {
    u_reset();
    u_say2("Uso: !fx 100 usd eur, !fx 50 \xe2\x82\xac a $, !fx usd (c\xc3\xb3" "digos de 3 letras: EUR, USD, GBP, MXN, ARS, COP\xe2\x80\xa6)",
           "Usage: !fx 100 usd eur, !fx 50 \xe2\x82\xac to $, !fx usd (3-letter codes: EUR, USD, GBP, JPY, CAD, AUD\xe2\x80\xa6)");
    say_to(to_user, target);
}

static int cached(const char *from, const char *to, xbnc_i64 now) {
    for (int i = 0; i < CACHE; i++)
        if (K_AT[i] && now - K_AT[i] < KEEP_MS && u_eq(K_FROM[i], from) && u_eq(K_TO[i], to)) return i;
    return -1;
}

/* "100 usd eur" and the other forms. */
static void convert(const xbnc_event *ev, const char *arg, const char *target, int to_user, xbnc_i64 now) {
    char words[6][32];
    int nw = 0;
    const char *p = arg;
    while (*p && nw < 6) {
        char w[32];
        p = u_word(p, w, sizeof w);
        if (!w[0]) break;
        if (is_joiner(w)) continue;
        u_copy(words[nw++], 32, w);
    }
    if (*p) { usage(to_user, target); return; } /* too many words */
    double amount = 1;
    int have_amount = 0, ncodes = 0;
    char codes[2][4];
    for (int i = 0; i < nw; i++) {
        double v;
        char rest[32];
        if (!have_amount && split_token(words[i], &v, rest, sizeof rest)) {
            have_amount = 1;
            amount = v;
            if (rest[0]) {
                if (ncodes >= 2 || !currency_of(rest, codes[ncodes])) { usage(to_user, target); return; }
                ncodes++;
            }
            continue;
        }
        if (ncodes >= 2 || !currency_of(words[i], codes[ncodes])) { usage(to_user, target); return; }
        ncodes++;
    }
    if (ncodes == 0) { usage(to_user, target); return; }
    if (amount <= 0 || amount > 1e12) {
        u_reset();
        u_say2("Escribe una cantidad entre 0 y un bill\xc3\xb3n.", "Write an amount between 0 and a trillion.");
        say_to(to_user, target);
        return;
    }
    char from[4], to[4];
    u_copy(from, 4, codes[0]);
    if (ncodes == 2) u_copy(to, 4, codes[1]);
    else {
        char def[16];
        xbnc_config(ev, "to", def, sizeof def);
        if (!currency_of(def[0] ? def : "EUR", to)) u_copy(to, 4, "EUR");
        if (u_eq(to, from)) u_copy(to, 4, u_eq(from, "USD") ? "EUR" : "USD");
    }
    if (u_eq(from, to)) {
        answer(to_user, target, amount, from, to, 1, "");
        return;
    }
    int k = cached(from, to, now);
    if (k >= 0) { answer(to_user, target, amount, from, to, K_RATE[k], K_DATE[k]); return; }
    if (!to_user && now - LAST_CMD < 3000) return; /* one every 3 seconds in channels */
    int slot = -1;
    for (int s = 0; s < SLOTS; s++) if (!C_USED[s] || now - C_AT[s] > 60000) { slot = s; break; }
    if (slot < 0) return;
    LAST_CMD = now;
    C_USED[slot] = 1;
    C_AT[slot] = now;
    C_USER[slot] = to_user;
    C_AMOUNT[slot] = amount;
    u_copy(C_FROM[slot], 4, from);
    u_copy(C_TO[slot], 4, to);
    u_copy(C_TARGET[slot], sizeof C_TARGET[0], target);
    char url[120], id[4] = {'q', (char)('0' + slot), 0, 0};
    url[0] = 0;
    xbnc_cat(url, sizeof url, "https://api.frankfurter.dev/v2/rate/");
    xbnc_cat(url, sizeof url, from);
    xbnc_cat(url, sizeof url, "/");
    xbnc_cat(url, sizeof url, to);
    xbnc_http_get(id, url);
}

static void on_rate(int slot, int status, xbnc_span body, xbnc_i64 now) {
    int to_user = C_USER[slot];
    const char *target = C_TARGET[slot];
    u_reset();
    if (status == 422 || status == 404 || status == 400) {
        u_say2("No conozco esa moneda: ", "Unknown currency: ");
        u_say(C_FROM[slot]); u_say2(" o ", " or "); u_say(C_TO[slot]);
        u_say2(". Usa c\xc3\xb3" "digos de 3 letras, como EUR, USD o MXN.", ". Use 3-letter codes, such as EUR, USD or GBP.");
        say_to(to_user, target);
        return;
    }
    if (status == 0 && xbnc_find_ci(ERR, "not an approved domain")) {
        /* The first use: a superadministrator has not approved the site. */
        u_say2("Falta aprobar el sitio api.frankfurter.dev: un superadministrador lo hace en el panel, en Plugins \xe2\x86\x92 Conversor de monedas \xe2\x86\x92 Sitios a los que puede conectarse.",
               "The site api.frankfurter.dev is not approved yet: a superadministrator does it in the panel, in Plugins \xe2\x86\x92 Currency converter \xe2\x86\x92 Sites it may connect to.");
        xbnc_tell(u_out);
        if (!to_user) {
            u_reset();
            u_say2("El conversor de monedas todav\xc3\xad" "a no est\xc3\xa1 activado en este bouncer.", "The currency converter is not turned on in this bouncer yet.");
            xbnc_privmsg(target, u_out);
        }
        return;
    }
    int ok = 0;
    double rate = status == 200 ? json_num(xbnc_field(body, "rate"), &ok) : 0;
    if (!ok || rate <= 0) {
        u_say2("El servicio de cambio no responde ahora mismo", "The exchange rate service is not answering right now");
        if (status) { u_say(" ("); u_sayn(status); u_say(")"); }
        u_say(".");
        say_to(to_user, target);
        /* The reason, only for you. */
        if (!status && ERR[0] && !to_user) {
            u_reset();
            u_say("Frankfurter: "); u_say(ERR);
            xbnc_tell(u_out);
        }
        return;
    }
    char date[16];
    xbnc_string(xbnc_field(body, "date"), date, sizeof date);
    for (xbnc_u32 i = 0; date[i]; i++) if (!(isd(date[i]) || date[i] == '-')) { date[0] = 0; break; }
    int k = k_next;
    k_next = (k_next + 1) % CACHE;
    u_copy(K_FROM[k], 4, C_FROM[slot]);
    u_copy(K_TO[k], 4, C_TO[slot]);
    u_copy(K_DATE[k], sizeof K_DATE[0], date);
    K_RATE[k] = rate;
    K_AT[k] = now;
    answer(to_user, target, C_AMOUNT[slot], C_FROM[slot], C_TO[slot], rate, date);
}

void on_event(const xbnc_event *ev) {
    static char kind[16], text[400], conv[128], trigger[32], id[8];
    static char body[4096];
    xbnc_get(ev, "event", kind, sizeof kind);
    u_lang(ev);
    xbnc_i64 now = xbnc_now_ms();

    if (u_eq(kind, "http")) {
        xbnc_get(ev, "id", id, sizeof id);
        int slot = id[0] == 'q' ? id[1] - '0' : -1;
        if (slot < 0 || slot >= SLOTS || !C_USED[slot]) return;
        C_USED[slot] = 0;
        int status = (int)xbnc_int(xbnc_field(ev->json, "status"), 0);
        int got = xbnc_get(ev, "body", body, sizeof body);
        ERR[0] = 0;
        xbnc_get(ev, "error", ERR, sizeof ERR);
        xbnc_span json = {body, got > 0 ? (xbnc_u32)got : 0};
        on_rate(slot, status, json, now);
        return;
    }

    if (u_eq(kind, "command")) {
        xbnc_get(ev, "text", text, sizeof text);
        if (!text[0] || u_eq(text, "help") || u_eq(text, "ayuda")) {
            xbnc_tell(u_es ? "Conversor de monedas: /msg *currency 100 usd eur, o !fx 100 usd eur en un canal. Tipos de cambio de Frankfurter (bancos centrales), una vez al d\xc3\xad" "a."
                           : "Currency converter: /msg *currency 100 usd eur, or !fx 100 usd eur in a channel. Rates from Frankfurter (central banks), once a day.");
            return;
        }
        convert(ev, text, "", 1, now);
        return;
    }

    if (!u_eq(kind, "message")) return;
    xbnc_get(ev, "text", text, sizeof text);
    xbnc_config(ev, "trigger", trigger, sizeof trigger);
    const char *q = u_command(text, "!fx");
    if (!q) q = u_command(text, "!currency");
    if (!q) q = u_command(text, "!cambio");
    if (!q && trigger[0]) q = u_command(text, trigger);
    if (!q) return;
    int channel = xbnc_is(ev, "channel");
    if (!channel && !xbnc_config_bool(ev, "in_queries")) return;
    xbnc_get(ev, "conversation", conv, sizeof conv);
    if (!q[0]) { usage(0, conv); return; }
    convert(ev, q, conv, 0, now);
}
