/*
 * helpdesk: a help queue for support channels.
 *
 *   <bob> !helpme my bouncer does not connect   (in Spanish: !ayuda)
 *   <y2k> bob, you are number 2 in the help queue. Someone will be with
 *         you soon. !cancel to leave it.
 *   -y2k:@#xbnc- Help queue: bob is waiting (number 2): my bouncer ...
 *   <y2k> !next                                  (a helper)
 *   <y2k> bob, y2k is helping you now.
 *
 * Helpers (you, and the masks in the "helpers" setting) use !next, !take
 * nick and !done nick; anyone sees the queue with !queue and leaves it with
 * !cancel. Whoever leaves the channel, is kicked or quits is taken out of
 * the queue, nick changes are followed, and a reminder goes to the channel
 * operators while people wait. Each channel's queue is kept in the
 * plugin's store, so it survives restarts.
 */
#include "../../sdk/xbnc_plugin.h"
#include "../../sdk/xbnc_util.h"

#define MAX_QUEUE 30
#define REASON_MAX 150
/* Repeated !helpme from someone already waiting: answered once a minute. */
#define REPEAT_MS 60000

typedef struct {
    char nick[64];
    char mask[160];
    char reason[REASON_MAX + 1];
    xbnc_i64 since; /* ms */
} entry_t;

static entry_t Q[MAX_QUEUE];
static int qn;
static char QCHAN[64]; /* the channel's name as first seen */
static char QKEY[80];  /* "q:<folded channel>" */
/* When someone already waiting was last answered (channel and nick). */
#define REPEATS 32
static char rep_who[REPEATS][130];
static xbnc_i64 rep_at[REPEATS];
static int rep_next;

/* 1 if this person may be answered again now (and notes it). */
static int may_repeat(const char *chan, const char *nick, xbnc_i64 now) {
    char who[130], f[64];
    u_fold(chan, who, 64);
    xbnc_cat(who, sizeof who, " ");
    u_fold(nick, f, sizeof f);
    xbnc_cat(who, sizeof who, f);
    for (int i = 0; i < REPEATS; i++) {
        if (u_eq(rep_who[i], who)) {
            if (now - rep_at[i] < REPEAT_MS) return 0;
            rep_at[i] = now;
            return 1;
        }
    }
    u_copy(rep_who[rep_next], sizeof rep_who[rep_next], who);
    rep_at[rep_next] = now;
    rep_next = (rep_next + 1) % REPEATS;
    return 1;
}

/* ---------------------------------------------------------------- text */

static xbnc_i64 num(const char *s) {
    xbnc_i64 v = 0;
    int any = 0;
    while (*s >= '0' && *s <= '9' && v < 100000000000000LL) { v = v * 10 + (*s++ - '0'); any = 1; }
    return any ? v : -1;
}

/* Copies text without control characters (colours, tabs, new lines),
 * without cutting a UTF-8 character in half. */
static void clean(const char *s, char *out, xbnc_u32 max) {
    xbnc_u32 n = 0;
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c < 32 || c == 127) continue;
        if (n + 1 >= max) break;
        out[n++] = (char)c;
    }
    if (*s) { /* cut: drop a last character that did not fit whole */
        xbnc_u32 lead = n;
        while (lead > 0 && ((unsigned char)out[lead - 1] & 0xC0) == 0x80) lead--;
        if (lead > 0 && ((unsigned char)out[lead - 1] & 0x80)) {
            unsigned char c = (unsigned char)out[lead - 1];
            xbnc_u32 need = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : 2;
            if (n - (lead - 1) < need) n = lead - 1;
        }
    }
    out[n] = 0;
}

static void minutes(xbnc_i64 ms) {
    xbnc_i64 m = ms / 60000;
    if (m < 1) { u_say2("<1 min", "<1 min"); return; }
    u_sayn(m);
    u_say(" min");
}

/* ---------------------------------------------------------------- masks */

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

/* You, or someone whose nick!user@host matches a full mask in "helpers"
 * (a bare nick is not enough: anyone can take a nick). */
static int helper(const xbnc_event *ev) {
    if (xbnc_is(ev, "outgoing")) return 1;
    static char list[2048], mask[200];
    xbnc_config(ev, "helpers", list, sizeof list);
    xbnc_get(ev, "from_mask", mask, sizeof mask);
    if (!mask[0]) return 0;
    char *p = list;
    while (*p) {
        while (*p == ' ' || *p == ',' || *p == '\n' || *p == '\r') p++;
        char *start = p;
        while (*p && *p != ' ' && *p != ',' && *p != '\n' && *p != '\r') p++;
        char c = *p;
        *p = 0;
        int full = 0;
        for (char *q = start; *q; q++) if (*q == '!') full = 1;
        int hit = start[0] && full && glob(start, mask);
        *p = c;
        if (hit) return 1;
    }
    return 0;
}

/* ---------------------------------------------------------------- storage */

/* Stored as: the channel's name, then one line per person:
 * since<TAB>nick<TAB>mask<TAB>reason */
static char BUF[MAX_QUEUE * 400 + 128];

static void load(const char *chan) {
    char f[64];
    u_fold(chan, f, sizeof f);
    QKEY[0] = 0;
    xbnc_cat(QKEY, sizeof QKEY, "q:");
    xbnc_cat(QKEY, sizeof QKEY, f);
    qn = 0;
    u_copy(QCHAN, sizeof QCHAN, chan);
    if (xbnc_kv_get_str(QKEY, BUF, sizeof BUF) < 0) return;
    char *p = BUF;
    char *line = p;
    while (*p && *p != '\n') p++;
    if (*p) *p++ = 0;
    if (line[0]) u_copy(QCHAN, sizeof QCHAN, line);
    while (*p && qn < MAX_QUEUE) {
        char *fld[4];
        int k = 0;
        fld[k++] = p;
        while (*p && *p != '\n') {
            if (*p == '\t' && k < 4) { *p = 0; fld[k++] = p + 1; }
            p++;
        }
        if (*p) *p++ = 0;
        if (k < 3) continue;
        entry_t *e = &Q[qn];
        e->since = num(fld[0]);
        u_copy(e->nick, sizeof e->nick, fld[1]);
        u_copy(e->mask, sizeof e->mask, fld[2]);
        u_copy(e->reason, sizeof e->reason, k > 3 ? fld[3] : "");
        if (e->since >= 0 && e->nick[0]) qn++;
    }
}

static void save(void) {
    if (!qn) {
        xbnc_kv_del(QKEY);
        QKEY[0] = 'r'; /* and its reminder time */
        xbnc_kv_del(QKEY);
        QKEY[0] = 'q';
        return;
    }
    BUF[0] = 0;
    xbnc_cat(BUF, sizeof BUF, QCHAN);
    for (int i = 0; i < qn; i++) {
        char t[24];
        xbnc_itoa(Q[i].since, t);
        xbnc_cat(BUF, sizeof BUF, "\n");
        xbnc_cat(BUF, sizeof BUF, t);
        xbnc_cat(BUF, sizeof BUF, "\t");
        xbnc_cat(BUF, sizeof BUF, Q[i].nick);
        xbnc_cat(BUF, sizeof BUF, "\t");
        xbnc_cat(BUF, sizeof BUF, Q[i].mask);
        xbnc_cat(BUF, sizeof BUF, "\t");
        xbnc_cat(BUF, sizeof BUF, Q[i].reason);
    }
    xbnc_kv_set_str(QKEY, BUF);
}

static int find(const char *nick) {
    for (int i = 0; i < qn; i++) if (u_eq_fold(Q[i].nick, nick)) return i;
    return -1;
}

static void drop(int i) {
    for (; i + 1 < qn; i++) Q[i] = Q[i + 1];
    qn--;
}

/* ---------------------------------------------------------------- output */

static void say_channel(const char *chan) { xbnc_privmsg(chan, u_out); }

/* Tells the helpers: a notice to the channel operators (@#chan), a message
 * in the channel, or nothing, as "notify" says. */
static void tell_helpers(const xbnc_event *ev, const char *chan) {
    static char how[16], target[80];
    xbnc_config(ev, "notify", how, sizeof how);
    if (u_eq(how, "none")) return;
    if (u_eq(how, "channel")) { xbnc_privmsg(chan, u_out); return; }
    target[0] = 0;
    xbnc_cat(target, sizeof target, "@");
    xbnc_cat(target, sizeof target, chan);
    xbnc_notice(target, u_out);
}

static void voice(const xbnc_event *ev, const char *chan, const char *nick, int on) {
    if (!xbnc_config_bool(ev, "voice")) return;
    static char line[200];
    line[0] = 0;
    xbnc_cat(line, sizeof line, "MODE ");
    xbnc_cat(line, sizeof line, chan);
    xbnc_cat(line, sizeof line, on ? " +v " : " -v ");
    xbnc_cat(line, sizeof line, nick);
    xbnc_raw(line);
}

/* "Help queue (3): 1. bob (5 min): reason | 2. carol (2 min)" */
static void say_queue(xbnc_i64 now) {
    u_reset();
    if (!qn) { u_say2("La cola de ayuda está vacía.", "The help queue is empty."); return; }
    u_say2("Cola de ayuda (", "Help queue (");
    u_sayn(qn);
    u_say("): ");
    for (int i = 0; i < qn; i++) {
        char part[260];
        xbnc_u32 before = xbnc_strlen(u_out);
        if (i) u_say(" | ");
        u_sayn(i + 1);
        u_say(". ");
        u_say(Q[i].nick);
        u_say(" (");
        minutes(now - Q[i].since);
        u_say(")");
        if (Q[i].reason[0]) {
            clean(Q[i].reason, part, 60);
            u_say(": ");
            u_say(part);
        }
        if (xbnc_strlen(u_out) > 380) {
            u_out[before] = 0;
            u_say2(" | y ", " | and ");
            u_sayn(qn - i);
            u_say2(" más", " more");
            break;
        }
    }
}

/* ---------------------------------------------------------------- commands */

static int is_cmd(const char *w, const char *a, const char *b) { return u_eq(w, a) || u_eq(w, b); }

static int join_word(const xbnc_event *ev, const char *w) {
    static char extra[32];
    if (is_cmd(w, "!helpme", "!ayuda")) return 1;
    xbnc_config(ev, "trigger", extra, sizeof extra);
    char f[32];
    u_fold(extra, f, sizeof f);
    return f[0] && u_eq(w, f);
}

static void take(const xbnc_event *ev, const char *chan, int i, const char *by) {
    static char nick[64];
    u_copy(nick, sizeof nick, Q[i].nick);
    drop(i);
    save();
    u_reset();
    u_say(nick);
    u_say2(", te atiende ahora ", ", ");
    u_say(by);
    u_say2(".", " is helping you now.");
    say_channel(chan);
    voice(ev, chan, nick, 1);
}

static void on_message(const xbnc_event *ev, xbnc_i64 now) {
    static char text[512], chan[64], nick[64], mask[160], word[32], arg[64];
    if (!xbnc_is(ev, "channel")) return;
    xbnc_get(ev, "text", text, sizeof text);
    if (text[0] != '!') return;
    xbnc_get(ev, "conversation", chan, sizeof chan);
    if (!u_in_list(ev, "channels", chan, 0)) return;
    xbnc_get(ev, "from", nick, sizeof nick);
    xbnc_get(ev, "from_mask", mask, sizeof mask);
    const char *rest = u_word(text, word, sizeof word);
    char w[32];
    u_fold(word, w, sizeof w);
    int staff = helper(ev);
    load(chan);

    if (join_word(ev, w)) {
        if (xbnc_is(ev, "outgoing")) return;
        int i = find(nick);
        u_reset();
        if (i >= 0) {
            if (!may_repeat(chan, nick, now)) return;
            u_say(nick);
            u_say2(", ya estás en la cola: eres el número ", ", you are already in the queue: number ");
            u_sayn(i + 1);
            u_say(".");
            say_channel(chan);
            return;
        }
        if (qn >= MAX_QUEUE || qn >= xbnc_config_int(ev, "max_queue", 20)) {
            u_say(nick);
            u_say2(", la cola de ayuda está llena. Prueba dentro de un rato.", ", the help queue is full. Please try again later.");
            say_channel(chan);
            return;
        }
        entry_t *e = &Q[qn];
        u_copy(e->nick, sizeof e->nick, nick);
        u_copy(e->mask, sizeof e->mask, mask);
        clean(rest, e->reason, sizeof e->reason);
        e->since = now;
        qn++;
        save();
        u_say(nick);
        u_say2(", eres el número ", ", you are number ");
        u_sayn(qn);
        u_say2(" en la cola de ayuda. Enseguida te atiende alguien. !cancelar para salir de ella.",
               " in the help queue. Someone will be with you soon. !cancel to leave it.");
        say_channel(chan);
        u_reset();
        u_say2("Cola de ayuda: ", "Help queue: ");
        u_say(nick);
        u_say2(" está esperando (número ", " is waiting (number ");
        u_sayn(qn);
        u_say(")");
        if (e->reason[0]) { u_say(": "); u_say(e->reason); }
        tell_helpers(ev, chan);
        return;
    }
    if (is_cmd(w, "!queue", "!cola")) {
        say_queue(now);
        say_channel(chan);
        return;
    }
    if (is_cmd(w, "!cancel", "!cancelar")) {
        int i = find(nick);
        if (i < 0) return;
        drop(i);
        save();
        u_reset();
        u_say(nick);
        u_say2(", has salido de la cola.", ", you have left the queue.");
        say_channel(chan);
        return;
    }
    if (!staff) return;
    if (is_cmd(w, "!next", "!siguiente")) {
        if (!qn) {
            u_reset();
            u_say2("No hay nadie esperando.", "Nobody is waiting.");
            say_channel(chan);
            return;
        }
        take(ev, chan, 0, nick);
        return;
    }
    if (is_cmd(w, "!take", "!atender") || is_cmd(w, "!done", "!hecho")) {
        u_word(rest, arg, sizeof arg);
        int done = is_cmd(w, "!done", "!hecho");
        u_reset();
        if (!arg[0]) {
            u_say2(done ? "Uso: !hecho nick" : "Uso: !atender nick", done ? "Usage: !done nick" : "Usage: !take nick");
            say_channel(chan);
            return;
        }
        int i = find(arg);
        if (!done) {
            if (i < 0) {
                u_say(arg);
                u_say2(" no está en la cola.", " is not in the queue.");
                say_channel(chan);
                return;
            }
            take(ev, chan, i, nick);
            return;
        }
        /* !done: the person was helped (still waiting, or already taken). */
        if (i >= 0) { drop(i); save(); }
        voice(ev, chan, arg, 0);
        u_say2("Atendido: ", "Done: ");
        u_say(arg);
        u_say(".");
        say_channel(chan);
        return;
    }
}

/* Someone left: out of the queue of that channel (chan) or of every
 * queue (chan empty: a quit). */
static void forget(const char *chan, const char *nick) {
    static char keys[4096];
    if (chan[0]) {
        load(chan);
        int i = find(nick);
        if (i >= 0) { drop(i); save(); }
        return;
    }
    xbnc_kv_list("q:", "", keys, sizeof keys);
    for (char *k = keys; *k;) {
        char *end = k;
        while (*end && *end != '\n') end++;
        char c = *end;
        *end = 0;
        static char name[80];
        u_copy(name, sizeof name, k + 2);
        load(name);
        int i = find(nick);
        if (i >= 0) { drop(i); save(); }
        *end = c;
        k = c ? end + 1 : end;
    }
}

static void renamed(const char *old, const char *nw) {
    static char keys[4096];
    xbnc_kv_list("q:", "", keys, sizeof keys);
    for (char *k = keys; *k;) {
        char *end = k;
        while (*end && *end != '\n') end++;
        char c = *end;
        *end = 0;
        static char name[80];
        u_copy(name, sizeof name, k + 2);
        load(name);
        int i = find(old);
        if (i >= 0 && find(nw) < 0) { u_copy(Q[i].nick, sizeof Q[i].nick, nw); save(); }
        *end = c;
        k = c ? end + 1 : end;
    }
}

/* Each minute: people waiting longer than max_wait leave the queue, and
 * every remind_minutes the helpers are reminded who is waiting. */
static void on_timer(const xbnc_event *ev, xbnc_i64 now) {
    static char keys[4096], name[80], rk[100], last[24];
    if (!xbnc_is(ev, "connected")) return;
    xbnc_i64 max_wait = xbnc_config_int(ev, "max_wait", 60) * 60000;
    xbnc_i64 remind = xbnc_config_int(ev, "remind", 10) * 60000;
    xbnc_kv_list("q:", "", keys, sizeof keys);
    for (char *k = keys; *k;) {
        char *end = k;
        while (*end && *end != '\n') end++;
        char c = *end;
        *end = 0;
        u_copy(name, sizeof name, k + 2);
        load(name);
        int changed = 0;
        for (int i = 0; max_wait > 0 && i < qn;) {
            if (now - Q[i].since > max_wait) { drop(i); changed = 1; }
            else i++;
        }
        if (changed) save();
        rk[0] = 0;
        xbnc_cat(rk, sizeof rk, "r:");
        xbnc_cat(rk, sizeof rk, k + 2);
        xbnc_i64 at = xbnc_kv_get_str(rk, last, sizeof last) > 0 ? num(last) : -1;
        if (qn && remind > 0 && u_in_list(ev, "channels", QCHAN, 0)) {
            if (at < 0) {
                xbnc_itoa(now, last);
                xbnc_kv_set_str(rk, last);
            } else if (now - at >= remind) {
                say_queue(now);
                tell_helpers(ev, QCHAN);
                xbnc_itoa(now, last);
                xbnc_kv_set_str(rk, last);
            }
        } else if (at >= 0) {
            xbnc_kv_del(rk);
        }
        *end = c;
        k = c ? end + 1 : end;
    }
}

static void on_command(const xbnc_event *ev, xbnc_i64 now) {
    static char text[200], word[32], arg[64], keys[4096], name[80];
    xbnc_get(ev, "text", text, sizeof text);
    const char *rest = u_word(text, word, sizeof word);
    char w[32];
    u_fold(word, w, sizeof w);
    if (is_cmd(w, "clear", "vaciar")) {
        u_word(rest, arg, sizeof arg);
        u_reset();
        if (arg[0] != '#') {
            u_say2("Uso: vaciar #canal", "Usage: clear #channel");
        } else {
            load(arg);
            qn = 0;
            save();
            u_say2("Cola de ", "Queue of ");
            u_say(arg);
            u_say2(" vaciada.", " cleared.");
        }
        xbnc_tell(u_out);
        return;
    }
    if (is_cmd(w, "help", "ayuda")) {
        u_reset();
        u_say2("En el canal: !ayuda [motivo] (entrar en la cola), !cola, !cancelar; ayudantes: !siguiente, !atender nick, !hecho nick. Aquí: /msg *helpdesk (colas), vaciar #canal.",
               "In the channel: !helpme [reason] (join the queue), !queue, !cancel; helpers: !next, !take nick, !done nick. Here: /msg *helpdesk (queues), clear #channel.");
        xbnc_tell(u_out);
        return;
    }
    xbnc_kv_list("q:", "", keys, sizeof keys);
    int any = 0;
    for (char *k = keys; *k;) {
        char *end = k;
        while (*end && *end != '\n') end++;
        char c = *end;
        *end = 0;
        u_copy(name, sizeof name, k + 2);
        load(name);
        if (qn) {
            say_queue(now);
            static char line[600];
            line[0] = 0;
            xbnc_cat(line, sizeof line, QCHAN);
            xbnc_cat(line, sizeof line, ": ");
            xbnc_cat(line, sizeof line, u_out);
            xbnc_tell(line);
            any = 1;
        }
        *end = c;
        k = c ? end + 1 : end;
    }
    if (!any) {
        u_reset();
        static char list[300];
        xbnc_config(ev, "channels", list, sizeof list);
        if (!list[0]) u_say2("No hay canales configurados: añádelos en el panel (Redes > tu red > Plugins > Cola de ayuda).",
                             "No channels set: add them in the panel (Networks > your network > Plugins > Help queue).");
        else u_say2("Nadie está esperando en las colas de ayuda.", "Nobody is waiting in the help queues.");
        xbnc_tell(u_out);
    }
}

void on_event(const xbnc_event *ev) {
    static char kind[16], chan[64], nick[64], nw[64];
    xbnc_get(ev, "event", kind, sizeof kind);
    u_lang(ev);
    xbnc_i64 now = xbnc_now_ms();
    if (u_eq(kind, "message")) on_message(ev, now);
    else if (u_eq(kind, "command")) on_command(ev, now);
    else if (u_eq(kind, "timer")) on_timer(ev, now);
    else if (u_eq(kind, "part") || u_eq(kind, "kick")) {
        xbnc_get(ev, "channel", chan, sizeof chan);
        xbnc_get(ev, u_eq(kind, "kick") ? "target" : "from", nick, sizeof nick);
        if (nick[0] && chan[0] && !xbnc_is(ev, "self")) forget(chan, nick);
    } else if (u_eq(kind, "quit")) {
        xbnc_get(ev, "from", nick, sizeof nick);
        if (nick[0]) forget("", nick);
    } else if (u_eq(kind, "nick")) {
        xbnc_get(ev, "from", nick, sizeof nick);
        xbnc_get(ev, "new", nw, sizeof nw);
        if (nick[0] && nw[0] && !xbnc_is(ev, "self")) renamed(nick, nw);
    }
}
