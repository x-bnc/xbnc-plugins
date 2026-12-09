/*
 * agenda: a calendar for each channel, with reminders before each event.
 *
 *   !event add 12/24 8:00pm Christmas dinner   (also "!evento añadir …")
 *   !events                                     the next ones in the channel
 *   !event 2                                    details of the second one
 *   !event del 2                                remove it (whoever added it,
 *                                               or you)
 *
 * Dates: 12/24, 12/24/2026, 2026-12-24, today, tomorrow or a weekday
 * ("friday", "viernes"); times: 20:00, 8pm, 8:30 pm. Month/day by default
 * (setting "day_first" for day/month); a first number above 12 is always
 * the day. Before each event the channel gets a reminder at each of the
 * minutes in "remind_before" (60 and 10 by default) and one when it
 * starts; then the event goes away.
 *
 * Stored per channel as  e/<channel>/<start ms, 13 digits>/<number>  ->
 * title \t added by \t channel as written \t smallest reminder sent.
 * /msg *agenda lists every channel; /msg *agenda del #channel 2.
 */
#include "../../sdk/xbnc_plugin.h"
#include "../../sdk/xbnc_util.h"
#include "../../common/xp.h"

#define MAX_LIST 400 /* events read at once (all channels) */

static char TZ[48];
static int DAY_FIRST;

/* ---------------------------------------------------------------- parsing */

static int isd(char c) { return c >= '0' && c <= '9'; }

/* 0..6 (Sunday = 0) for a weekday name in English or Spanish, or -1. */
static int weekday(const char *w) {
    static const char *N[7][4] = {
        {"sunday", "sun", "domingo", "dom"}, {"monday", "mon", "lunes", "lun"},
        {"tuesday", "tue", "martes", "mar"}, {"wednesday", "wed", "miercoles", "mie"},
        {"thursday", "thu", "jueves", "jue"}, {"friday", "fri", "viernes", "vie"},
        {"saturday", "sat", "sabado", "sab"},
    };
    char n[24];
    u_norm(w, n, sizeof n);
    for (int d = 0; d < 7; d++)
        for (int k = 0; k < 4; k++)
            if (u_eq(n, N[d][k])) return d;
    return -1;
}

/* "20:00", "8:30", "8pm", "8:30pm" (+ an optional separate "am"/"pm" in
 * `next`). Minutes after midnight, or -1. *used_next says whether `next`
 * was the am/pm word. */
static int parse_time(const char *s, const char *next, int *used_next) {
    *used_next = 0;
    int h = 0, m = 0, n = 0;
    while (isd(*s) && n < 2) { h = h * 10 + (*s++ - '0'); n++; }
    if (!n) return -1;
    if (*s == ':' || *s == '.') {
        s++;
        n = 0;
        while (isd(*s) && n < 2) { m = m * 10 + (*s++ - '0'); n++; }
        if (n != 2) return -1;
    } else if (*s == 'h' && !s[1]) {
        s++;
    }
    char suf[8];
    u_norm(s, suf, sizeof suf);
    if (!suf[0] && next) {
        char nx[8];
        u_norm(next, nx, sizeof nx);
        if (u_eq(nx, "am") || u_eq(nx, "pm") || u_eq(nx, "a.m.") || u_eq(nx, "p.m.")) { u_copy(suf, sizeof suf, nx); *used_next = 1; }
    }
    if (suf[0]) {
        int pm = suf[0] == 'p';
        if (!(u_eq(suf, "am") || u_eq(suf, "pm") || u_eq(suf, "a.m.") || u_eq(suf, "p.m."))) return -1;
        if (h < 1 || h > 12) return -1;
        if (h == 12) h = 0;
        if (pm) h += 12;
    }
    if (h > 23 || m > 59) return -1;
    return h * 60 + m;
}

/* "12/24", "12/24/2026", "24/12" (day first), "2026-12-24": fills y m d.
 * *year_given says whether the year was written. 0 when it is not a date. */
static int parse_date(const char *s, xbnc_i64 *y, xbnc_i64 *m, xbnc_i64 *d, int *year_given) {
    xbnc_i64 a[3] = {0, 0, 0};
    int n = 0, digits = 0;
    char sep = 0;
    for (const char *p = s; ; p++) {
        if (isd(*p)) { if (digits < 4) a[n] = a[n] * 10 + (*p - '0'); digits++; continue; }
        if (!digits || n > 2) return 0;
        if (*p == 0) { n++; break; }
        if (*p != '/' && *p != '-' && *p != '.') return 0;
        if (sep && *p != sep) return 0;
        sep = *p;
        n++;
        digits = 0;
        if (n > 2) return 0;
    }
    if (n < 2) return 0;
    *year_given = n == 3;
    if (n == 3 && a[0] > 31) { *y = a[0]; *m = a[1]; *d = a[2]; }  /* 2026-12-24 */
    else {
        xbnc_i64 first = a[0], second = a[1];
        int day_first = DAY_FIRST;
        if (first > 12 && second <= 12) day_first = 1;
        else if (second > 12 && first <= 12) day_first = 0;
        *m = day_first ? second : first;
        *d = day_first ? first : second;
        *y = n == 3 ? (a[2] < 100 ? 2000 + a[2] : a[2]) : 0;
    }
    if (*m < 1 || *m > 12 || *d < 1 || *d > 31) return 0;
    return 1;
}

/* "<date> <time> [am|pm] title…": the start (UTC ms) and the title, or -1. */
static xbnc_i64 parse_when(const char *s, xbnc_i64 now, const char **title) {
    char w1[32], w2[16], w3[8];
    const char *r1 = u_word(s, w1, sizeof w1);
    const char *r2 = u_word(r1, w2, sizeof w2);
    const char *r3 = u_word(r2, w3, sizeof w3);
    int used_next;
    int mins = parse_time(w2, w3, &used_next);
    if (mins < 0) return -1;
    *title = used_next ? r3 : r2;
    xbnc_i64 local_now = now + xp_tz_offset(TZ, now);
    xbnc_i64 today = local_now / 86400000;
    xbnc_i64 y, m, d;
    char n1[32];
    u_norm(w1, n1, sizeof n1);
    int wd = weekday(w1);
    if (u_eq(n1, "today") || u_eq(n1, "hoy")) {
        u_civil_from_days(today, &y, &m, &d);
    } else if (u_eq(n1, "tomorrow") || u_eq(n1, "manana")) {
        u_civil_from_days(today + 1, &y, &m, &d);
    } else if (wd >= 0) {
        xbnc_i64 cur = (today + 4) % 7;
        xbnc_i64 ahead = (wd - cur + 7) % 7;
        xbnc_i64 at = xp_local_to_utc(TZ, 1970, 1, 1 + today + ahead, mins / 60, mins % 60);
        if (ahead == 0 && at <= now) ahead = 7;
        u_civil_from_days(today + ahead, &y, &m, &d);
    } else {
        int year_given;
        if (!parse_date(w1, &y, &m, &d, &year_given)) return -1;
        if (!year_given) {
            xbnc_i64 cy, cm, cd;
            u_civil_from_days(today, &cy, &cm, &cd);
            y = cy;
            if (xp_local_to_utc(TZ, y, m, d, mins / 60, mins % 60) <= now) y++;
        }
    }
    /* 31/02 and the like: the date must exist. */
    xbnc_i64 cy, cm, cd;
    u_civil_from_days(u_days_from_civil(y, m, d), &cy, &cm, &cd);
    if (cm != m || cd != d) return -1;
    return xp_local_to_utc(TZ, y, m, d, mins / 60, mins % 60);
}

/* ---------------------------------------------------------------- storage */

typedef struct {
    char key[128];
    xbnc_i64 start;
    char title[200], by[64], chan[64];
    xbnc_i64 done; /* smallest reminder already sent, in minutes */
} event;

static event EV[MAX_LIST];
static int n_ev;

/* Reads the events of one channel (folded) or of all (chan_f = 0), by time. */
static void load(const char *chan_f) {
    static char keys[MAX_LIST * 96], rec[400];
    char prefix[96];
    prefix[0] = 0;
    xbnc_cat(prefix, sizeof prefix, "e/");
    if (chan_f) { xbnc_cat(prefix, sizeof prefix, chan_f); xbnc_cat(prefix, sizeof prefix, "/"); }
    n_ev = 0;
    xbnc_kv_list(prefix, "", keys, sizeof keys);
    char *cur = keys, *k;
    while ((k = u_next_key(&cur)) && n_ev < MAX_LIST) {
        if (xbnc_kv_get_str(k, rec, sizeof rec) < 0) continue;
        event *e = &EV[n_ev];
        u_copy(e->key, sizeof e->key, k);
        /* e/<chan>/<start>/<n> */
        const char *p = k + 2;
        while (*p && *p != '/') p++;
        if (*p) p++;
        e->start = u_atoi(p);
        char *f[4] = {0, 0, 0, 0};
        int nf = u_split(rec, '\t', f, 4);
        if (nf < 4) continue;
        u_copy(e->title, sizeof e->title, f[0]);
        u_copy(e->by, sizeof e->by, f[1]);
        u_copy(e->chan, sizeof e->chan, f[2]);
        e->done = u_atoi(f[3]);
        n_ev++;
    }
    /* Keys sort by channel and then by time; across channels sort by time. */
    if (!chan_f) {
        for (int i = 1; i < n_ev; i++) {
            event t = EV[i];
            int j = i - 1;
            while (j >= 0 && EV[j].start > t.start) { EV[j + 1] = EV[j]; j--; }
            EV[j + 1] = t;
        }
    }
}

static void save(const event *e) {
    static char rec[400];
    rec[0] = 0;
    u_field(rec, sizeof rec, e->title, 0);
    u_field(rec, sizeof rec, e->by, 0);
    u_field(rec, sizeof rec, e->chan, 0);
    u_fieldn(rec, sizeof rec, e->done, 1);
    xbnc_kv_set_str(e->key, rec);
}

/* ---------------------------------------------------------------- answers */

static void say_when(xbnc_i64 at, xbnc_i64 now) {
    xp_say_date(at, TZ, DAY_FIRST, 0);
    u_say2(" (en ", " (in ");
    u_say_span(at - now);
    u_say(")");
}

/* The reminder minutes, largest first (up to 6). */
static int offsets(const xbnc_event *ev, xbnc_i64 *out) {
    char s[128];
    xbnc_config(ev, "remind_before", s, sizeof s);
    int n = 0;
    const char *p = s;
    while (*p && n < 6) {
        while (*p && !isd(*p)) p++;
        if (!*p) break;
        xbnc_i64 v = 0;
        while (isd(*p)) { if (v < 100000) v = v * 10 + (*p - '0'); p++; }
        if (v > 0 && v <= 10080) out[n++] = v;
    }
    for (int i = 1; i < n; i++) {
        xbnc_i64 t = out[i];
        int j = i - 1;
        while (j >= 0 && out[j] < t) { out[j + 1] = out[j]; j--; }
        out[j + 1] = t;
    }
    return n;
}

static void list_channel(const char *chan, int to_user, xbnc_i64 now) {
    char cf[64];
    u_fold(chan, cf, sizeof cf);
    load(cf);
    if (!n_ev) {
        u_reset();
        u_say2("No hay eventos en ", "No events in ");
        u_say(chan);
        u_say2(". Añade uno: !evento añadir 12/24 20:00 Cena", ". Add one: !event add 12/24 8pm Dinner");
        u_answer(to_user);
        return;
    }
    int shown = 0;
    for (int i = 0; i < n_ev && shown < 4; i++) {
        u_reset();
        if (to_user) { u_say(EV[i].chan); u_say(" "); }
        u_sayn(i + 1); u_say(") ");
        say_when(EV[i].start, now);
        u_say(" "); u_say(EV[i].title);
        u_answer(to_user);
        shown++;
    }
    if (n_ev > shown) {
        u_reset();
        u_say2("… y ", "… and ");
        u_sayn(n_ev - shown);
        u_say2(" más.", " more.");
        u_answer(to_user);
    }
}

/* Removes event number `num` (1-based) of a channel. */
static void del(const char *chan, int num, const char *who, int owner, int to_user) {
    char cf[64];
    u_fold(chan, cf, sizeof cf);
    load(cf);
    u_reset();
    if (num < 1 || num > n_ev) {
        u_say2("No existe el evento ", "There is no event ");
        u_sayn(num);
        u_say2(". Míralos con !eventos.", ". See them with !events.");
        u_answer(to_user);
        return;
    }
    event *e = &EV[num - 1];
    if (!owner && !u_eq_fold(e->by, who)) {
        u_say2("Solo puede borrarlo quien lo añadió (", "Only who added it can remove it (");
        u_say(e->by);
        u_say(").");
        u_answer(to_user);
        return;
    }
    xbnc_kv_del(e->key);
    u_say2("Borrado: ", "Removed: ");
    u_say(e->title);
    u_answer(to_user);
}

static void add(const xbnc_event *ev, const char *chan, const char *args, const char *who, int to_user, xbnc_i64 now) {
    const char *title = 0;
    xbnc_i64 at = parse_when(args, now, &title);
    u_reset();
    if (at < 0 || !title) {
        u_say2("No entiendo la fecha. Ejemplos: !evento añadir 12/24 20:00 Cena, !evento añadir mañana 8pm Reunión, !evento añadir viernes 18:30 Partido",
               "I can't read the date. Examples: !event add 12/24 8pm Dinner, !event add tomorrow 20:00 Meeting, !event add friday 6:30pm Match");
        u_answer(to_user);
        return;
    }
    title = u_skip_spaces(title);
    if (!title[0]) {
        u_say2("Falta el título del evento.", "The event needs a title.");
        u_answer(to_user);
        return;
    }
    if (at <= now) {
        u_say2("Esa fecha ya ha pasado.", "That date has already passed.");
        u_answer(to_user);
        return;
    }
    if (at - now > 366LL * 86400000) {
        u_say2("Solo se pueden añadir eventos del próximo año.", "Events can only be added up to a year ahead.");
        u_answer(to_user);
        return;
    }
    char cf[64];
    u_fold(chan, cf, sizeof cf);
    load(cf);
    xbnc_i64 max = xbnc_config_int(ev, "max_events", 30);
    if (n_ev >= max) {
        u_say2("Este canal ya tiene ", "This channel already has ");
        u_sayn(n_ev);
        u_say2(" eventos, el máximo.", " events, the most allowed.");
        u_answer(to_user);
        return;
    }
    event e;
    char pad[16], num[16];
    u_pad(at, pad, 13);
    xbnc_itoa(now % 1000000, num);
    e.key[0] = 0;
    xbnc_cat(e.key, sizeof e.key, "e/");
    xbnc_cat(e.key, sizeof e.key, cf);
    xbnc_cat(e.key, sizeof e.key, "/");
    xbnc_cat(e.key, sizeof e.key, pad);
    xbnc_cat(e.key, sizeof e.key, "/");
    xbnc_cat(e.key, sizeof e.key, num);
    e.start = at;
    u_copy(e.title, 151, title);
    u_copy(e.by, sizeof e.by, who);
    u_copy(e.chan, sizeof e.chan, chan);
    e.done = 1000000;
    save(&e);
    u_say2("Guardado: «", "Saved: \"");
    u_say(e.title);
    u_say2("» el ", "\" on ");
    xp_say_date(at, TZ, DAY_FIRST, 1);
    u_say(" ("); u_say(TZ[0] ? TZ : "UTC"); u_say2("), en ", "), in ");
    u_say_span(at - now);
    u_say(".");
    u_answer(to_user);
}

static void detail(const char *chan, int num, int to_user, xbnc_i64 now) {
    char cf[64];
    u_fold(chan, cf, sizeof cf);
    load(cf);
    u_reset();
    if (num < 1 || num > n_ev) {
        u_say2("No existe el evento ", "There is no event ");
        u_sayn(num);
        u_say(".");
        u_answer(to_user);
        return;
    }
    event *e = &EV[num - 1];
    u_say(e->title); u_say(" \xe2\x80\x94 ");
    xp_say_date(e->start, TZ, DAY_FIRST, 1);
    u_say2(", en ", ", in ");
    u_say_span(e->start - now);
    u_say2(". Añadido por ", ". Added by ");
    u_say(e->by);
    u_say(".");
    u_answer(to_user);
}

/* Sends the reminders due and removes events that have started. */
static void tick(const xbnc_event *ev, xbnc_i64 now) {
    xbnc_i64 off[6];
    int n_off = offsets(ev, off);
    load(0);
    int sent = 0;
    for (int i = 0; i < n_ev && sent < 5; i++) {
        event *e = &EV[i];
        if (now >= e->start) {
            /* Started: announce it unless xBNC was off for a long while. */
            if (now - e->start < 15 * 60000 && e->done > 0) {
                u_reset();
                u_say2("[Evento] ", "[Event] ");
                u_say(e->title);
                u_say2(" empieza ahora.", " is starting now.");
                xbnc_privmsg(e->chan, u_out);
                sent++;
            }
            xbnc_kv_del(e->key);
            continue;
        }
        /* The closest reminder whose moment has come and was not sent. */
        xbnc_i64 due = -1;
        for (int k = 0; k < n_off; k++)
            if (now >= e->start - off[k] * 60000 && off[k] < e->done) due = off[k];
        if (due < 0) continue;
        e->done = due;
        save(e);
        u_reset();
        u_say2("[Evento] ", "[Event] ");
        u_say(e->title);
        u_say2(" empieza en ", " starts in ");
        u_say_span(e->start - now + 30000);
        u_say(" (");
        xp_say_date(e->start, TZ, DAY_FIRST, 0);
        u_say(").");
        xbnc_privmsg(e->chan, u_out);
        sent++;
    }
}

/* ---------------------------------------------------------------- events */

static int is_word(const char *w, const char *a, const char *b, const char *c) {
    char n[24];
    u_norm(w, n, sizeof n);
    return u_eq(n, a) || (b && u_eq(n, b)) || (c && u_eq(n, c));
}

/* "add …", "del 2", "2", "list" after the command, for one channel. */
static void subcommand(const xbnc_event *ev, const char *chan, const char *rest, const char *who, int owner, int to_user, xbnc_i64 now) {
    char w[24];
    const char *args = u_word(rest, w, sizeof w);
    if (!w[0] || is_word(w, "list", "lista", "ver")) { list_channel(chan, to_user, now); return; }
    if (is_word(w, "add", "anadir", "nuevo")) { add(ev, chan, args, who, to_user, now); return; }
    if (is_word(w, "del", "borrar", "remove")) { del(chan, (int)u_atoi(args), who, owner, to_user); return; }
    if (isd(w[0])) { detail(chan, (int)u_atoi(w), to_user, now); return; }
    u_reset();
    u_say2("Uso: !evento añadir <fecha> <hora> <título>, !eventos, !evento <n>, !evento borrar <n>",
           "Usage: !event add <date> <time> <title>, !events, !event <n>, !event del <n>");
    u_answer(to_user);
}

void on_event(const xbnc_event *ev) {
    static char kind[16], text[600], from[64], conv[128], trigger[32], me[64];
    xbnc_get(ev, "event", kind, sizeof kind);
    u_lang(ev);
    xbnc_config(ev, "timezone", TZ, sizeof TZ);
    if (!xp_tz_known(TZ)) u_copy(TZ, sizeof TZ, "UTC");
    DAY_FIRST = xbnc_config_bool(ev, "day_first");
    xbnc_get(ev, "nick", me, sizeof me);
    xbnc_i64 now = xbnc_now_ms();

    if (u_eq(kind, "timer")) {
        if (xbnc_is(ev, "connected")) tick(ev, now);
        return;
    }
    if (u_eq(kind, "command")) {
        /* /msg *agenda [list] | [#chan] … */
        xbnc_get(ev, "text", text, sizeof text);
        char w[64];
        const char *rest = u_word(text, w, sizeof w);
        if (u_is_channel(w)) { subcommand(ev, w, rest, me, 1, 1, now); return; }
        if (!w[0] || is_word(w, "list", "lista", 0)) {
            load(0);
            if (!n_ev) { xbnc_tell(u_es ? "No hay eventos. En un canal: !evento añadir 12/24 20:00 Cena" : "No events. In a channel: !event add 12/24 8pm Dinner"); return; }
            for (int i = 0; i < n_ev && i < 5; i++) {
                u_reset();
                u_say(EV[i].chan); u_say(" ");
                say_when(EV[i].start, now);
                u_say(" "); u_say(EV[i].title);
                xbnc_tell(u_out);
            }
            return;
        }
        xbnc_tell(u_es ? "Agenda por canal. Aquí: list, «#canal add 12/24 20:00 Cena», «#canal del 2». En el canal: !evento añadir, !eventos, !evento borrar."
                       : "A calendar per channel. Here: list, \"#channel add 12/24 8pm Dinner\", \"#channel del 2\". In the channel: !event add, !events, !event del.");
        return;
    }
    if (!u_eq(kind, "message")) return;
    if (!xbnc_is(ev, "channel")) return;
    xbnc_get(ev, "text", text, sizeof text);
    xbnc_get(ev, "from", from, sizeof from);
    xbnc_get(ev, "conversation", conv, sizeof conv);
    int owner = xbnc_is(ev, "outgoing");
    if (!u_in_list(ev, "channels", conv, 1)) return;
    xbnc_config(ev, "trigger", trigger, sizeof trigger);
    const char *rest = 0;
    if ((rest = u_command(text, "!events")) || (rest = u_command(text, "!eventos")) || (rest = u_command(text, "!agenda"))) {
        if (!*rest) { list_channel(conv, 0, now); return; }
        subcommand(ev, conv, rest, from, owner, 0, now);
        return;
    }
    rest = u_command(text, "!event");
    if (!rest) rest = u_command(text, "!evento");
    if (!rest && trigger[0]) rest = u_command(text, trigger);
    if (!rest) return;
    /* Adding needs "public" unless it is you. */
    char w[24];
    u_word(rest, w, sizeof w);
    if (!owner && !xbnc_config_bool(ev, "public") && is_word(w, "add", "anadir", "nuevo")) return;
    subcommand(ev, conv, rest, owner ? me : from, owner, 0, now);
}
