/*
 * github: GitHub activity in your channels, and quick looks at repositories,
 * issues and pull requests.
 *
 * Setting "repos", one per line:  #xbnc-dev x-bnc/xbnc
 *   [x-bnc/xbnc] y2k published release v1.1.4 — https://github.com/…
 *   [x-bnc/xbnc] bob opened issue #12: Crash on /list — https://github.com/…
 *   [x-bnc/xbnc] carol merged pull request #13: Fix /list — https://github.com/…
 *   [x-bnc/xbnc] y2k pushed 3 commits to main: "Fix the panel chat" — https://…
 *
 * Commands in a channel or private message:
 *   !gh x-bnc/xbnc       the repository: description, stars, forks, issues
 *   !gh x-bnc/xbnc#12    an issue or pull request
 *   !gh #12              the same, in the first repository set for the channel
 *
 * Each repository's public activity (api.github.com/repos/…/events) is read
 * every few minutes (setting "interval"); the first read only remembers
 * where it is, so nothing old is posted. GitHub allows 60 queries an hour
 * without signing in, per server address: 5 repositories every 5 minutes,
 * or 10 every 10. /msg *github list, /msg *github check.
 */
#define XBNC_ARENA_SIZE (2 * 1024 * 1024)
#include "../../sdk/xbnc_plugin.h"
#include "../../sdk/xbnc_util.h"
#include "../../common/xp.h"

#define MAX_REPOS 10
#define PER_PAGE "10"

static char R_CHAN[MAX_REPOS][64];
static char R_NAME[MAX_REPOS][120]; /* owner/repo */
static xbnc_i64 R_NEXT[MAX_REPOS];
static int R_BUSY[MAX_REPOS];
static char R_ERR[MAX_REPOS][120];
static int R_TOLD[MAX_REPOS];
static int n_repos;
static char repos_cfg[4096];

/* Commands waiting for their answer from GitHub. */
#define SLOTS 4
static char C_TARGET[SLOTS][128];
static int C_USER[SLOTS];   /* answer with tell (it came from /msg *github) */
static int C_KIND[SLOTS];   /* 1 repository, 2 issue or pull request */
static char C_WHAT[SLOTS][140];
static int C_USED[SLOTS];
static xbnc_i64 C_AT[SLOTS];
static xbnc_i64 LAST_CMD;   /* rate limit for commands */
static xbnc_i64 LIMITED_UNTIL; /* GitHub said "too many queries" */
/* Why the last request failed before reaching GitHub (from xBNC). */
static char ERR[200];

static int isd(char c) { return c >= '0' && c <= '9'; }

/* owner/repo: letters, digits, '-', '_' and '.', one slash. */
static int valid_repo(const char *s) {
    int slash = 0, n = 0;
    for (; *s; s++, n++) {
        char c = *s;
        if (c == '/') { if (slash || n == 0) return 0; slash = 1; continue; }
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || isd(c) || c == '-' || c == '_' || c == '.')) return 0;
    }
    return slash && n > 2 && s[-1] != '/';
}

/* Reads the "repos" setting when it changes: "#channel owner/repo" (or the
 * other way round). */
static void load(const xbnc_event *ev) {
    static char cfg[4096];
    xbnc_config(ev, "repos", cfg, sizeof cfg);
    if (u_eq(cfg, repos_cfg)) return;
    xbnc_u32 k = 0;
    while (cfg[k] && k + 1 < sizeof repos_cfg) { repos_cfg[k] = cfg[k]; k++; }
    repos_cfg[k] = 0;
    n_repos = 0;
    char *p = cfg;
    while (*p && n_repos < MAX_REPOS) {
        char *line = p;
        while (*p && *p != '\n') p++;
        if (*p) *p++ = 0;
        char a[120], b[120];
        const char *r = u_word(line, a, sizeof a);
        u_word(r, b, sizeof b);
        const char *chan = u_is_channel(a) ? a : b, *repo = u_is_channel(a) ? b : a;
        /* "https://github.com/owner/repo" is fine too. */
        if (xbnc_starts_with(repo, "https://github.com/")) repo += 19;
        if (!u_is_channel(chan) || !valid_repo(repo)) continue;
        u_copy(R_CHAN[n_repos], 64, chan);
        u_copy(R_NAME[n_repos], 120, repo);
        R_NEXT[n_repos] = 0;
        R_BUSY[n_repos] = 0;
        R_ERR[n_repos][0] = 0;
        R_TOLD[n_repos] = 0;
        n_repos++;
    }
}

static void url_for(char *out, xbnc_u32 max, const char *repo, const char *tail) {
    out[0] = 0;
    xbnc_cat(out, max, "https://api.github.com/repos/");
    xbnc_cat(out, max, repo);
    xbnc_cat(out, max, tail);
}

/* ---------------------------------------------------------------- texts */

static void say_str(xbnc_span v, xbnc_u32 max) {
    static char b[600];
    if (max > sizeof b) max = sizeof b;
    if (xbnc_string(v, b, max) < 0) return;
    /* One line, no control characters. */
    for (xbnc_u32 i = 0; b[i]; i++) if ((unsigned char)b[i] < 32) b[i] = ' ';
    u_say(b);
}

/* The first line of a text, cut to about `max` bytes with "…". */
static void say_first_line(xbnc_span v, xbnc_u32 max) {
    static char b[600];
    if (xbnc_string(v, b, sizeof b) < 0) return;
    xbnc_u32 n = 0;
    while (b[n] && b[n] != '\n' && b[n] != '\r') n++;
    b[n] = 0;
    if (n > max) {
        n = max;
        while (n > 0 && ((unsigned char)b[n] & 0xC0) == 0x80) n--;
        b[n] = 0;
        u_say(b);
        u_say("\xe2\x80\xa6");
        return;
    }
    u_say(b);
}

static void say_link(xbnc_span v) {
    char b[300];
    if (xbnc_string(v, b, sizeof b) <= 0 || !xbnc_starts_with(b, "https://")) return;
    u_say(" \xe2\x80\x94 ");
    u_say(b);
}

/* One activity line in u_out, or nothing for the kinds not shown. */
static int describe(const xbnc_event *ev, const char *repo, xbnc_span e) {
    char type[40], action[24];
    xbnc_string(xbnc_field(e, "type"), type, sizeof type);
    xbnc_span pl = xbnc_field(e, "payload");
    xbnc_string(xbnc_field(pl, "action"), action, sizeof action);
    u_reset();
    u_say("["); u_say(repo); u_say("] ");
    say_str(xp_path(e, "actor", "login", 0), 60);
    u_say(" ");
    if (u_eq(type, "PushEvent")) {
        if (!xbnc_config_bool(ev, "show_push")) return 0;
        char ref[120], branch[100];
        xbnc_string(xbnc_field(pl, "ref"), ref, sizeof ref);
        u_copy(branch, sizeof branch, xbnc_starts_with(ref, "refs/heads/") ? ref + 11 : ref);
        if (xbnc_starts_with(ref, "refs/tags/")) return 0; /* the release says it */
        xbnc_i64 size = xbnc_int(xbnc_field(pl, "size"), -1);
        /* Newer GitHub answers leave out "size" and "commits": then it is
         * only "pushed to main". */
        xbnc_u32 pos = 0;
        xbnc_i64 ncommits = 0;
        xbnc_span commits = xbnc_field(pl, "commits"), last = {0, 0}, c;
        while ((c = xp_arr_next(commits, &pos)).p) { last = c; ncommits++; }
        if (size < 0 && ncommits > 0) size = ncommits;
        if (size > 1) { u_say2("subió ", "pushed "); u_sayn(size); u_say2(" commits a ", " commits to "); }
        else if (size == 1) u_say2("subió un commit a ", "pushed a commit to ");
        else u_say2("subió cambios a ", "pushed to ");
        u_say(branch[0] ? branch : "?");
        if (last.p) { u_say(": \""); say_first_line(xbnc_field(last, "message"), 90); u_say("\""); }
        u_say(" \xe2\x80\x94 https://github.com/"); u_say(repo); u_say("/commits/"); u_say(branch);
        return 1;
    }
    if (u_eq(type, "IssuesEvent")) {
        if (!xbnc_config_bool(ev, "show_issues")) return 0;
        xbnc_span is = xbnc_field(pl, "issue");
        if (u_eq(action, "opened")) u_say2("abrió la issue #", "opened issue #");
        else if (u_eq(action, "closed")) u_say2("cerró la issue #", "closed issue #");
        else if (u_eq(action, "reopened")) u_say2("reabrió la issue #", "reopened issue #");
        else return 0;
        u_sayn(xbnc_int(xbnc_field(is, "number"), 0));
        if (!xp_is_null(xbnc_field(is, "title"))) { u_say(": "); say_first_line(xbnc_field(is, "title"), 150); }
        say_link(xbnc_field(is, "html_url"));
        return 1;
    }
    if (u_eq(type, "PullRequestEvent")) {
        if (!xbnc_config_bool(ev, "show_prs")) return 0;
        xbnc_span pr = xbnc_field(pl, "pull_request");
        int merged = xbnc_bool(xbnc_field(pr, "merged")) || !xp_is_null(xbnc_field(pr, "merged_at"));
        if (u_eq(action, "opened")) u_say2("abrió el pull request #", "opened pull request #");
        else if (u_eq(action, "closed") && merged) u_say2("fusionó el pull request #", "merged pull request #");
        else if (u_eq(action, "closed")) u_say2("cerró el pull request #", "closed pull request #");
        else if (u_eq(action, "reopened")) u_say2("reabrió el pull request #", "reopened pull request #");
        else return 0;
        xbnc_i64 num = xbnc_int(xbnc_field(pl, "number"), 0);
        if (!num) num = xbnc_int(xbnc_field(pr, "number"), 0);
        u_sayn(num);
        if (!xp_is_null(xbnc_field(pr, "title"))) { u_say(": "); say_first_line(xbnc_field(pr, "title"), 150); }
        if (!xp_is_null(xbnc_field(pr, "html_url"))) say_link(xbnc_field(pr, "html_url"));
        else { u_say(" \xe2\x80\x94 https://github.com/"); u_say(repo); u_say("/pull/"); u_sayn(num); }
        return 1;
    }
    if (u_eq(type, "ReleaseEvent")) {
        if (!xbnc_config_bool(ev, "show_releases") || !u_eq(action, "published")) return 0;
        xbnc_span rel = xbnc_field(pl, "release");
        u_say2("publicó la versión ", "published release ");
        say_str(xbnc_field(rel, "tag_name"), 60);
        char name[120], tag[60];
        xbnc_string(xbnc_field(rel, "name"), name, sizeof name);
        xbnc_string(xbnc_field(rel, "tag_name"), tag, sizeof tag);
        if (name[0] && !u_eq(name, tag)) { u_say(": "); say_first_line(xbnc_field(rel, "name"), 120); }
        say_link(xbnc_field(rel, "html_url"));
        return 1;
    }
    if (u_eq(type, "WatchEvent")) {
        if (!xbnc_config_bool(ev, "show_stars")) return 0;
        u_say2("le dio una estrella \xe2\x98\x85", "starred it \xe2\x98\x85");
        return 1;
    }
    if (u_eq(type, "ForkEvent")) {
        if (!xbnc_config_bool(ev, "show_stars")) return 0;
        u_say2("hizo un fork: ", "forked it: ");
        say_str(xp_path(pl, "forkee", "full_name", 0), 120);
        return 1;
    }
    return 0;
}

/* Event ids are big numbers in strings: compare by length, then by text. */
static int id_after(const char *a, const char *b) {
    xbnc_u32 la = xbnc_strlen(a), lb = xbnc_strlen(b);
    if (la != lb) return la > lb;
    for (xbnc_u32 i = 0; i < la; i++) if (a[i] != b[i]) return a[i] > b[i];
    return 0;
}

static void last_key(int i, char *key, xbnc_u32 max) {
    char cf[64];
    u_fold(R_CHAN[i], cf, sizeof cf);
    key[0] = 0;
    xbnc_cat(key, max, "last:");
    xbnc_cat(key, max, cf);
    xbnc_cat(key, max, " ");
    xbnc_cat(key, max, R_NAME[i]);
}

/* New activity of repository i: oldest first, at most 4 lines and a note. */
static void on_events(const xbnc_event *ev, int i, xbnc_span list) {
    static char key[200], last[32], newest[32], eid[32];
    static xbnc_span NEW[40];
    static char NEW_ID[40][32];
    last_key(i, key, sizeof key);
    int known = xbnc_kv_get_str(key, last, sizeof last) > 0;
    int n = 0;
    newest[0] = 0;
    xbnc_u32 pos = 0;
    xbnc_span e;
    while ((e = xp_arr_next(list, &pos)).p && n < 40) {
        xbnc_string(xbnc_field(e, "id"), eid, sizeof eid);
        if (!eid[0]) continue;
        if (!newest[0] || id_after(eid, newest)) u_copy(newest, sizeof newest, eid);
        if (known && !id_after(eid, last)) continue;
        /* Kept oldest first, whatever order GitHub answers in. */
        int j = n++;
        while (j > 0 && id_after(NEW_ID[j - 1], eid)) { NEW[j] = NEW[j - 1]; u_copy(NEW_ID[j], 32, NEW_ID[j - 1]); j--; }
        NEW[j] = e;
        u_copy(NEW_ID[j], 32, eid);
    }
    if (newest[0] && (!known || id_after(newest, last))) xbnc_kv_set_str(key, newest);
    if (!known) return; /* first look: remember only */
    int shown = 0, skipped = 0;
    for (int k = 0; k < n; k++) {
        if (!describe(ev, R_NAME[i], NEW[k])) continue;
        if (shown < 4) { xbnc_privmsg(R_CHAN[i], u_out); shown++; }
        else skipped++;
    }
    if (skipped) {
        u_reset();
        u_say("["); u_say(R_NAME[i]); u_say("] ");
        u_say2("… y ", "… and "); u_sayn(skipped); u_say2(" novedades más: https://github.com/", " more: https://github.com/");
        u_say(R_NAME[i]);
        xbnc_privmsg(R_CHAN[i], u_out);
    }
}

/* ---------------------------------------------------------------- commands */

static void cmd_answer(int slot, const char *text) {
    if (C_USER[slot]) xbnc_tell(text);
    else xbnc_privmsg(C_TARGET[slot], text);
}

static void on_command_reply(int slot, int status, xbnc_span body_json) {
    const char *what = C_WHAT[slot];
    u_reset();
    if (status == 0 && xbnc_find_ci(ERR, "not an approved domain")) {
        /* The first use: a superadministrator has not approved the site. */
        u_say2("Falta aprobar el sitio api.github.com: un superadministrador lo hace en el panel, en Plugins \xe2\x86\x92 GitHub \xe2\x86\x92 Sitios a los que puede conectarse.",
               "The site api.github.com is not approved yet: a superadministrator does it in the panel, in Plugins \xe2\x86\x92 GitHub \xe2\x86\x92 Sites it may connect to.");
        xbnc_tell(u_out);
        if (!C_USER[slot]) {
            u_reset();
            u_say2("GitHub todav\xc3\xad" "a no est\xc3\xa1 activado en este bouncer.", "GitHub is not turned on in this bouncer yet.");
            xbnc_privmsg(C_TARGET[slot], u_out);
        }
        return;
    }
    if (status == 404) {
        u_say2("No encuentro ", "Can't find ");
        u_say(what);
        u_say2(" en GitHub.", " on GitHub.");
        cmd_answer(slot, u_out);
        return;
    }
    if (status == 403 || status == 429) {
        u_say2("GitHub limita las consultas sin iniciar sesión: prueba dentro de unos minutos.",
               "GitHub limits the queries made without signing in: try again in a few minutes.");
        cmd_answer(slot, u_out);
        return;
    }
    if (status != 200) {
        u_say2("GitHub no responde ahora mismo (", "GitHub is not answering right now (");
        u_sayn(status);
        u_say(").");
        cmd_answer(slot, u_out);
        return;
    }
    xbnc_span o = body_json;
    if (C_KIND[slot] == 1) {
        u_say("["); say_str(xbnc_field(o, "full_name"), 120); u_say("] ");
        if (!xp_is_null(xbnc_field(o, "description"))) { say_first_line(xbnc_field(o, "description"), 200); u_say(" \xe2\x80\x94 "); }
        u_say("\xe2\x98\x85 "); u_sayn(xbnc_int(xbnc_field(o, "stargazers_count"), 0));
        u_say(", "); u_sayn(xbnc_int(xbnc_field(o, "forks_count"), 0)); u_say(" forks, ");
        u_sayn(xbnc_int(xbnc_field(o, "open_issues_count"), 0));
        u_say2(" issues abiertas", " open issues");
        if (!xp_is_null(xbnc_field(o, "language"))) { u_say(", "); say_str(xbnc_field(o, "language"), 40); }
        if (xbnc_bool(xbnc_field(o, "archived"))) u_say2(", archivado", ", archived");
        say_link(xbnc_field(o, "html_url"));
    } else {
        int pr = !xp_is_null(xbnc_field(o, "pull_request"));
        char state[16];
        xbnc_string(xbnc_field(o, "state"), state, sizeof state);
        int merged = pr && !xp_is_null(xp_path(o, "pull_request", "merged_at", 0));
        u_say("["); u_say(what); u_say("] ");
        u_say(pr ? "Pull request" : "Issue");
        u_say(" (");
        if (merged) u_say2("fusionado", "merged");
        else if (u_eq(state, "open")) u_say2(pr ? "abierto" : "abierta", "open");
        else u_say2(pr ? "cerrado" : "cerrada", "closed");
        u_say("): ");
        say_first_line(xbnc_field(o, "title"), 180);
        u_say2(" \xe2\x80\x94 de ", " \xe2\x80\x94 by ");
        say_str(xp_path(o, "user", "login", 0), 60);
        xbnc_i64 comments = xbnc_int(xbnc_field(o, "comments"), 0);
        u_say(", "); u_sayn(comments); u_say2(comments == 1 ? " comentario" : " comentarios", comments == 1 ? " comment" : " comments");
        say_link(xbnc_field(o, "html_url"));
    }
    cmd_answer(slot, u_out);
}

/* "owner/repo", "owner/repo#12", "#12" (the channel's repository). */
static void lookup(const char *arg, const char *conv, int to_user, xbnc_i64 now) {
    char a[160], repo[120];
    u_word(arg, a, sizeof a);
    u_reset();
    if (!a[0]) {
        int any = 0;
        u_say2("Uso: !gh dueño/repo, !gh dueño/repo#12, !gh #12", "Usage: !gh owner/repo, !gh owner/repo#12, !gh #12");
        for (int i = 0; i < n_repos; i++)
            if (u_eq_fold(R_CHAN[i], conv)) { u_say(any ? ", " : u_es ? ". Aquí: " : ". Here: "); u_say(R_NAME[i]); any = 1; }
        if (to_user) xbnc_tell(u_out); else xbnc_privmsg(conv, u_out);
        return;
    }
    xbnc_i64 num = 0;
    char *hash = 0;
    for (char *p = a; *p; p++) if (*p == '#') { hash = p; break; }
    if (hash) {
        *hash = 0;
        num = u_atoi(hash + 1);
        if (num <= 0) { u_say2("Número no válido.", "Not a valid number."); if (to_user) xbnc_tell(u_out); else xbnc_privmsg(conv, u_out); return; }
    }
    if (a[0]) u_copy(repo, sizeof repo, xbnc_starts_with(a, "https://github.com/") ? a + 19 : a);
    else {
        repo[0] = 0;
        for (int i = 0; i < n_repos; i++) if (u_eq_fold(R_CHAN[i], conv)) { u_copy(repo, sizeof repo, R_NAME[i]); break; }
        if (!repo[0]) { u_say2("Este canal no tiene repositorio: usa !gh dueño/repo#12.", "This channel has no repository: use !gh owner/repo#12."); if (to_user) xbnc_tell(u_out); else xbnc_privmsg(conv, u_out); return; }
    }
    if (!valid_repo(repo)) { u_say2("Escribe el repositorio como dueño/repo, por ejemplo x-bnc/xbnc.", "Write the repository as owner/repo, for example x-bnc/xbnc."); if (to_user) xbnc_tell(u_out); else xbnc_privmsg(conv, u_out); return; }
    if (now < LIMITED_UNTIL) {
        u_say2("GitHub limita las consultas sin iniciar sesión: prueba dentro de unos minutos.", "GitHub limits the queries made without signing in: try again in a few minutes.");
        if (to_user) xbnc_tell(u_out); else xbnc_privmsg(conv, u_out);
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
    C_KIND[slot] = num ? 2 : 1;
    u_copy(C_TARGET[slot], sizeof C_TARGET[0], conv);
    C_WHAT[slot][0] = 0;
    xbnc_cat(C_WHAT[slot], sizeof C_WHAT[0], repo);
    char url[300], tail[40], id[8];
    if (num) {
        xbnc_cat(C_WHAT[slot], sizeof C_WHAT[0], "#");
        char nb[24];
        xbnc_itoa(num, nb);
        xbnc_cat(C_WHAT[slot], sizeof C_WHAT[0], nb);
        tail[0] = 0;
        xbnc_cat(tail, sizeof tail, "/issues/");
        xbnc_cat(tail, sizeof tail, nb);
    } else tail[0] = 0;
    url_for(url, sizeof url, repo, tail);
    id[0] = 'c';
    xbnc_itoa(slot, id + 1);
    xbnc_http_get(id, url);
}

/* ---------------------------------------------------------------- events */

static void fetch(int i) {
    char id[8], url[300];
    id[0] = 'p';
    xbnc_itoa(i, id + 1);
    url_for(url, sizeof url, R_NAME[i], "/events?per_page=" PER_PAGE);
    R_BUSY[i] = 1;
    xbnc_http_get(id, url);
}

void on_event(const xbnc_event *ev) {
    static char kind[16], text[400], id[8], conv[128], trigger[32];
    static char body[262144 + 16];
    xbnc_get(ev, "event", kind, sizeof kind);
    u_lang(ev);
    load(ev);
    xbnc_i64 now = xbnc_now_ms();

    if (u_eq(kind, "http")) {
        xbnc_get(ev, "id", id, sizeof id);
        int status = (int)xbnc_int(xbnc_field(ev->json, "status"), 0);
        if (status == 403 || status == 429) LIMITED_UNTIL = now + 10 * 60000;
        int k = (int)u_atoi(id + 1);
        int got = xbnc_get(ev, "body", body, sizeof body);
        ERR[0] = 0;
        xbnc_get(ev, "error", ERR, sizeof ERR);
        xbnc_span json = {body, got > 0 ? (xbnc_u32)got : 0};
        if (id[0] == 'c') {
            if (k < 0 || k >= SLOTS || !C_USED[k]) return;
            C_USED[k] = 0;
            on_command_reply(k, status, json);
            return;
        }
        if (id[0] != 'p' || k < 0 || k >= n_repos) return;
        R_BUSY[k] = 0;
        if (status != 200) {
            char err[120];
            xbnc_get(ev, "error", err, sizeof err);
            if (!err[0]) {
                u_copy(err, sizeof err, status == 404 ? (u_es ? "no existe o es privado" : "does not exist or is private")
                                       : (status == 403 || status == 429) ? (u_es ? "GitHub limita las consultas" : "GitHub limits the queries") : "HTTP");
                if (status != 404 && status != 403 && status != 429) { char st[8]; xbnc_itoa(status, st); xbnc_cat(err, sizeof err, " "); xbnc_cat(err, sizeof err, st); }
            }
            u_copy(R_ERR[k], sizeof R_ERR[0], err);
            if (!R_TOLD[k]) {
                R_TOLD[k] = 1;
                u_reset();
                u_say2("No puedo leer la actividad de ", "Cannot read the activity of ");
                u_say(R_NAME[k]); u_say(": "); u_say(err); u_say(".");
                xbnc_tell(u_out);
            }
            return;
        }
        R_ERR[k][0] = 0;
        R_TOLD[k] = 0;
        on_events(ev, k, json);
        return;
    }

    if (u_eq(kind, "timer")) {
        if (!xbnc_is(ev, "connected") || now < LIMITED_UNTIL) return;
        xbnc_i64 every = xbnc_config_int(ev, "interval", 10);
        if (every < 5) every = 5;
        /* One request per timer tick, spread over the repositories. */
        for (int i = 0; i < n_repos; i++) {
            if (R_BUSY[i] && now < R_NEXT[i]) continue;
            if (now < R_NEXT[i]) continue;
            R_NEXT[i] = now + every * 60000 + i * 7000;
            fetch(i);
            break;
        }
        return;
    }

    if (u_eq(kind, "command")) {
        xbnc_get(ev, "text", text, sizeof text);
        char w[16];
        const char *rest = u_word(text, w, sizeof w);
        if (u_eq(w, "list") || u_eq(w, "lista")) {
            if (!n_repos) { xbnc_tell(u_es ? "No hay repositorios. Añádelos en el panel: uno por línea, «#canal dueño/repo»." : "No repositories. Add them in the panel: one per line, \"#channel owner/repo\"."); return; }
            for (int i = 0; i < n_repos && i < 10; i++) {
                u_reset(); u_say(R_CHAN[i]); u_say(" "); u_say(R_NAME[i]);
                if (R_ERR[i][0]) { u_say(" (error: "); u_say(R_ERR[i]); u_say(")"); }
                xbnc_tell(u_out);
            }
            return;
        }
        if (u_eq(w, "check") || u_eq(w, "comprobar")) {
            for (int i = 0; i < n_repos; i++) R_NEXT[i] = 0;
            LIMITED_UNTIL = 0;
            xbnc_tell(u_es ? "Comprobando los repositorios en los próximos minutos." : "Checking the repositories within the next few minutes.");
            return;
        }
        if (w[0] && (xbnc_find_ci(w, "/") || w[0] == '#')) { (void)rest; lookup(text, "", 1, now); return; }
        xbnc_tell(u_es ? "Actividad de GitHub en tus canales (configura los repositorios en el panel). Aquí: list, check, o dueño/repo#12."
                       : "GitHub activity in your channels (set the repositories in the panel). Here: list, check, or owner/repo#12.");
        return;
    }

    if (!u_eq(kind, "message")) return;
    xbnc_get(ev, "text", text, sizeof text);
    xbnc_config(ev, "trigger", trigger, sizeof trigger);
    const char *q = u_command(text, "!gh");
    if (!q) q = u_command(text, "!github");
    if (!q && trigger[0]) q = u_command(text, trigger);
    if (!q) return;
    int channel = xbnc_is(ev, "channel");
    if (!channel && !xbnc_config_bool(ev, "in_queries")) return;
    xbnc_get(ev, "conversation", conv, sizeof conv);
    lookup(q, conv, 0, now);
}
