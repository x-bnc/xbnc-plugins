/*
 * xbnchelp: answers questions about xBNC with a short text of the xBNC wiki
 * and the link to the place where it is explained.
 *
 *   !xbnc how do I update?
 *     ->  Updating: From the folder of the new version… — https://xbnc.org/wiki/#install-12
 *   !xbnc olvidé mi contraseña
 *     ->  Has olvidado tu contraseña: … — https://xbnc.org/wiki/es/use/#guides-9
 *   /msg *xbnchelp backups   ->  the same, only to you
 *
 * The index of the wiki (wiki/help-en.txt and wiki/help-es.txt, written by
 * the wiki's generator) comes inside the plugin, so it answers from the first
 * moment. Once a day the plugin downloads the current index from xbnc.org:
 * when the wiki changes, the answers change without a new version. Nothing is
 * invented: when no part of the wiki matches well enough, it says so and
 * gives the link to the wiki.
 *
 * Search: the words of the question (folded, without the most common words)
 * are compared with the words of each title, the title it is under and its
 * text (words that start the same count too: "actualizo" finds "actualizar").
 * Rare words weigh more (idf); developer pages weigh less; troubleshooting
 * answers weigh more when the question is about something that fails.
 *
 * The index is split into words once, when it is loaded, so a question costs
 * little: each word of the question is only compared with the words that
 * start with the same four letters.
 */
#include "../../sdk/xbnc_plugin.h"
#include "../../sdk/xbnc_util.h"
#include "../../common/xp.h"

/* xBNC sends plugin lines of up to 400 bytes. */
#define LINE_MAX 400
#define SITE "https://xbnc.org/"
/* Limits of an index (the same in scripts/xbnchelp-data.py). */
#define MAX_ENTRIES 900
#define MAX_WORDS 20000
#define PARENTS_MAX 40000
#define INDEX_MAX (200 * 1024)
#define TITLE_WORDS 60
#define PARENT_WORDS 20
#define TEXT_WORDS 80
/* Lines of a downloaded index split per event: xBNC gives each event a
 * limited amount of work (the whole file takes a few minutes). */
#define LINES_PER_STEP 25
#define MAX_QWORDS 8
#define DAY_MS (24LL * 3600 * 1000)

/* ------------------------------------------------------------ the index */

/* Offsets into the index text (or, for parent words, into the folded
 * parent titles), so an index works wherever it is. */
typedef struct {
    xbnc_u32 id, path, title, parent, text;
    xbnc_u32 tw, tn, pw, pn, bw, bn; /* first word and count: title, parent, text */
    float weight;
    unsigned char troubleshooting;
} entry;

#include "help_data.h"

/* The index in use for a language: the built-in one (help_data.h, already
 * split by scripts/xbnchelp-data.py) or a downloaded one. */
typedef struct {
    const entry *e;
    int n;
    const xbnc_u32 *woff, *wkey; /* word: offset (bit 31: in pf), its first four letters */
    const unsigned char *wlen;
    const char *buf, *pf;
    char ver[24];
    int loaded;       /* 1: built-in copy, 2: downloaded */
    int used;         /* someone asked in this language */
    xbnc_i64 fetched; /* last download attempt */
} index_t;

/* Room for a downloaded index. Three: one for each language in use and
 * one for a download being split (it only replaces the index in use once
 * it is complete and correct). */
typedef struct {
    entry e[MAX_ENTRIES];
    xbnc_u32 woff[MAX_WORDS], wkey[MAX_WORDS];
    unsigned char wlen[MAX_WORDS];
    char pf[PARENTS_MAX];
    char text[INDEX_MAX + 1024];
} store_t;

static index_t IDX[2]; /* 0 en, 1 es */
static store_t STORES[3];
static store_t *IN_USE[2]; /* the store of a downloaded index in use, or 0 */

/* The download being split. */
static struct {
    int lang;        /* -1: none */
    store_t *s;
    char *p;         /* where the next line starts */
    int n;
    xbnc_u32 wn, pf_used;
    char ver[24];
} P = {-1, 0, 0, 0, 0, 0, {0}};

static float page_weight(const char *path) {
    /* wiki/, wiki/use/, wiki/es/admin/… */
    if (xbnc_find_ci(path, "/develop/")) return 0.8f;
    if (xbnc_find_ci(path, "/reference/")) return 0.5f;
    if (xbnc_find_ci(path, "/project/")) return 0.35f;
    if (xbnc_find_ci(path, "/help/")) return 1.1f;
    return 1.0f;
}

/* ------------------------------------------------------------ words */

/* Lower case without accents (á→a, ñ→n…), as fold() of the wiki. Other
 * characters that are not a-z, 0-9, '.', '_' or '-' become spaces. */
static void fold_text(const char *s, char *out, xbnc_u32 max) {
    xbnc_u32 o = 0;
    for (xbnc_u32 i = 0; s[i] && o + 1 < max; i++) {
        unsigned char c = (unsigned char)s[i];
        char r = ' ';
        if (c >= 'A' && c <= 'Z') r = (char)(c + 32);
        else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-') r = (char)c;
        else if (c == 0xC3 && s[i + 1]) {
            unsigned char d = (unsigned char)s[++i];
            if (d >= 0xA0) d = (unsigned char)(d - 0x20); /* lower → upper row */
            if (d >= 0x80 && d <= 0x85) r = 'a';
            else if (d == 0x87) r = 'c';
            else if (d >= 0x88 && d <= 0x8B) r = 'e';
            else if (d >= 0x8C && d <= 0x8F) r = 'i';
            else if (d == 0x91) r = 'n';
            else if (d >= 0x92 && d <= 0x96) r = 'o';
            else if (d >= 0x99 && d <= 0x9C) r = 'u';
            else if (d == 0x9D) r = 'y';
        } else if (c >= 0x80) {
            /* Another character: skip its continuation bytes. */
            while (((unsigned char)s[i + 1] & 0xC0) == 0x80) i++;
        }
        out[o++] = r;
    }
    out[o] = 0;
}

/* The next word of a folded text: [a-z0-9] at both ends, '.', '_', '-'
 * inside (like the wiki's index). Returns its length, 0 at the end. */
static xbnc_u32 next_word(const char **s, const char **w) {
    const char *p = *s;
    while (*p && !((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9'))) p++;
    if (!*p) { *s = p; return 0; }
    const char *b = p;
    while ((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '.' || *p == '_' || *p == '-') p++;
    const char *e = p;
    while (e > b && (e[-1] == '.' || e[-1] == '_' || e[-1] == '-')) e--;
    *s = p;
    *w = b;
    return (xbnc_u32)(e - b);
}

static xbnc_u32 key4(const char *w, xbnc_u32 n) {
    xbnc_u32 k = 0;
    for (xbnc_u32 i = 0; i < 4; i++) k = (k << 8) | (i < n ? (unsigned char)w[i] : 0);
    return k;
}

/* Adds the words of `s` to the store being filled (offsets count from
 * `base`; `flag` marks the parent titles) and returns how many. */
static xbnc_u32 add_words(const char *s, const char *base, xbnc_u32 flag, xbnc_u32 limit) {
    const char *w;
    xbnc_u32 n, count = 0;
    while (count < limit && (n = next_word(&s, &w)) > 0) {
        if (P.wn >= MAX_WORDS || n > 255) continue;
        P.s->woff[P.wn] = (xbnc_u32)(w - base) | flag;
        P.s->wkey[P.wn] = key4(w, n);
        P.s->wlen[P.wn] = (unsigned char)n;
        P.wn++;
        count++;
    }
    return count;
}

/* Starts splitting a downloaded index (in P.s->text, `len` bytes) of
 * language l. Returns 0 if it is not an index of that language. */
static int parse_begin(int l, xbnc_u32 len) {
    char *p = P.s->text;
    p[len] = 0;
    if (!xbnc_starts_with(p, "xbnc-help\t1\t")) return 0;
    p += 12;
    if (!(p[0] == (l ? 'e' : 'e') && p[1] == (l ? 's' : 'n') && p[2] == '\t')) return 0;
    p += 3;
    xbnc_u32 v = 0;
    while (*p && *p != '\n' && v + 1 < sizeof P.ver) P.ver[v++] = *p++;
    P.ver[v] = 0;
    while (*p && *p != '\n') p++;
    if (*p != '\n') return 0;
    P.p = p + 1;
    P.n = 0;
    P.wn = 0;
    P.pf_used = 0;
    P.lang = l;
    return 1;
}

/* Splits up to LINES_PER_STEP more lines. When the file is complete and
 * correct, it becomes the index in use. */
static void parse_step(void) {
    if (P.lang < 0) return;
    char *buf = P.s->text, *p = P.p;
    for (int lines = 0; lines < LINES_PER_STEP && *p && P.n < MAX_ENTRIES; lines++) {
        char *f[6];
        int k = 0;
        f[k++] = p;
        while (*p && *p != '\n') {
            if (*p == '\t') {
                *p = 0;
                if (k < 6) f[k] = p + 1;
                k++;
            }
            p++;
        }
        if (*p == '\n') *p++ = 0;
        if (k != 6 || !f[0][0] || !f[2][0] || !f[4][0]) continue; /* a damaged line is skipped */
        char *bar = f[5];
        while (*bar && *bar != '|') bar++;
        if (*bar == '|') *bar++ = 0;
        entry *e = &P.s->e[P.n];
        e->id = (xbnc_u32)(f[0] - buf); e->path = (xbnc_u32)(f[1] - buf); e->title = (xbnc_u32)(f[2] - buf);
        e->parent = (xbnc_u32)(f[3] - buf); e->text = (xbnc_u32)(f[4] - buf);
        e->weight = page_weight(f[1]);
        e->troubleshooting = xbnc_starts_with(f[0], "troubleshooting");
        e->tw = P.wn; e->tn = add_words(f[5], buf, 0, TITLE_WORDS);
        /* The parent title, folded once here. */
        xbnc_u32 plen = xbnc_strlen(f[3]);
        e->pw = P.wn; e->pn = 0;
        if (P.pf_used + plen + 2 < PARENTS_MAX) {
            char *pf = P.s->pf + P.pf_used;
            fold_text(f[3], pf, plen + 1);
            e->pn = add_words(pf, P.s->pf, 0x80000000u, PARENT_WORDS);
            P.pf_used += xbnc_strlen(pf) + 1;
        }
        e->bw = P.wn; e->bn = add_words(bar, buf, 0, TEXT_WORDS);
        P.n++;
    }
    P.p = p;
    if (*p && P.n < MAX_ENTRIES) return; /* more next time */
    int l = P.lang;
    P.lang = -1;
    if (P.n < 10) return; /* not a real index: the one in use stays */
    index_t *x = &IDX[l];
    store_t *old = IN_USE[l];
    IN_USE[l] = P.s;
    P.s = old; /* the store that was in use is free again (or 0) */
    x->e = IN_USE[l]->e; x->n = P.n;
    x->woff = IN_USE[l]->woff; x->wkey = IN_USE[l]->wkey; x->wlen = IN_USE[l]->wlen;
    x->buf = IN_USE[l]->text; x->pf = IN_USE[l]->pf;
    u_copy(x->ver, sizeof x->ver, P.ver);
    x->loaded = 2;
}

/* A store that no language uses and no split is using. */
static store_t *free_store(void) {
    for (int i = 0; i < 3; i++)
        if (&STORES[i] != IN_USE[0] && &STORES[i] != IN_USE[1]) return &STORES[i];
    return 0;
}

static void load_builtin(int l) {
    index_t *x = &IDX[l];
    if (x->loaded) return;
    if (l) {
        x->e = HELP_ENTRIES_ES; x->n = HELP_N_ES; x->woff = HELP_WOFF_ES; x->wkey = HELP_WKEY_ES;
        x->wlen = HELP_WLEN_ES; x->buf = HELP_TEXT_ES; x->pf = HELP_PF_ES;
        u_copy(x->ver, sizeof x->ver, HELP_VERSION_ES);
    } else {
        x->e = HELP_ENTRIES_EN; x->n = HELP_N_EN; x->woff = HELP_WOFF_EN; x->wkey = HELP_WKEY_EN;
        x->wlen = HELP_WLEN_EN; x->buf = HELP_TEXT_EN; x->pf = HELP_PF_EN;
        u_copy(x->ver, sizeof x->ver, HELP_VERSION_EN);
    }
    x->loaded = 1;
}

static const char *word_at(const index_t *x, xbnc_u32 i) {
    xbnc_u32 o = x->woff[i];
    return (o & 0x80000000u) ? x->pf + (o & 0x7FFFFFFFu) : x->buf + o;
}

static const char *STOP[] = {
    "algo", "como", "con", "cual", "cuales", "cuando", "del", "desde", "donde", "ella", "entre", "esa", "ese",
    "eso", "esta", "este", "esto", "hay", "las", "los", "mas", "mis", "muy", "nos", "para", "pero", "por", "que",
    "sin", "sobre", "sus", "una", "uno", "puedo", "puede", "hago", "hacer", "quiero", "necesito", "tengo", "hace",
    "xbnc", "the", "and", "for", "are", "but", "you", "your", "with", "this", "that", "from", "have", "has",
    "can", "will", "its", "was", "what", "when", "where", "which", "who", "how", "why", "into", "does", "did",
    "any", "all", "also", "only", "each", "other", "about", "just", "more", "some", "use", "using", "want",
    "need", "get", "make", "please", "veo", "ver", "see", 0};

static int in_list(const char *w, const char **list) {
    for (int i = 0; list[i]; i++) if (u_eq(w, list[i])) return 1;
    return 0;
}

/* Words that say something fails: troubleshooting answers come first. */
static const char *PROBLEM_WORDS[] = {"no", "not", "error", "errores", "falla", "fallo", "fail", "fails", "failed",
                                      "problema", "problem", "doesn", "don", "cannot", "can't", "nunca", "never",
                                      "broken", "roto", 0};

/* 1 the same word, 0.8 two forms of one word (a long common start:
 * "actualizo" / "actualizar"), 0 otherwise. Both start with the same 4
 * letters (or are the same short word): their keys are checked before. */
static float word_match(const char *a, xbnc_u32 an, const char *b, xbnc_u32 bn) {
    xbnc_u32 n = 0;
    while (n < an && n < bn && a[n] == b[n]) n++;
    if (n == an && n == bn) return 1.0f;
    xbnc_u32 m = an < bn ? an : bn;
    /* Plurals: "log" / "logs", "red" / "redes". */
    if (n == m && m >= 3) {
        const char *l = an > bn ? a : b;
        xbnc_u32 ln = an > bn ? an : bn;
        if ((ln == m + 1 && l[m] == 's') || (ln == m + 2 && l[m] == 'e' && l[m + 1] == 's')) return 0.9f;
    }
    if (m <= 4) return 0.0f; /* "back" is not "backups" */
    xbnc_u32 need = m >= 7 ? m - 2 : m >= 6 ? 5 : 4;
    return n >= need ? 0.8f : 0.0f;
}

/* The words of the question. */
static char QW[MAX_QWORDS][32];
static xbnc_u32 QN[MAX_QWORDS], QK[MAX_QWORDS];
static int NQ;
static int PROBLEM;

/* The best match of question word q among words [first, first+count); its
 * position in *pos. */
static float best_in(const index_t *x, int q, xbnc_u32 first, xbnc_u32 count, xbnc_u32 *pos) {
    float best = 0;
    for (xbnc_u32 i = 0; i < count; i++) {
        xbnc_u32 w = first + i;
        /* Words that can match start with the same 4 letters, or the same 3
         * when one is short (a plural: "log" / "logs", "red" / "redes"). */
        if (QN[q] <= 4 || x->wlen[w] <= 4) {
            if ((x->wkey[w] ^ QK[q]) & 0xFFFFFF00u) continue;
        } else if (x->wkey[w] != QK[q]) continue;
        float m = word_match(QW[q], QN[q], word_at(x, w), x->wlen[w]);
        if (m > best) {
            best = m;
            if (pos) *pos = i;
            if (m >= 1.0f) break;
        }
    }
    return best;
}

/* ln(x) for x > 0, without a maths library. */
static float ln_(float x) {
    int k = 0;
    while (x > 2.0f) { x *= 0.5f; k++; }
    while (x < 1.0f) { x *= 2.0f; k--; }
    /* ln(x) = 2 atanh((x-1)/(x+1)) */
    float y = (x - 1.0f) / (x + 1.0f), y2 = y * y, t = y, sum = 0;
    for (int i = 1; i < 16; i += 2) { sum += t / (float)i; t *= y2; }
    return 2.0f * sum + (float)k * 0.6931472f;
}

/* ------------------------------------------------------------ search */

static float MATCH[MAX_ENTRIES][MAX_QWORDS]; /* 0 none; 3 title, 1.5 parent, 1 text (× quality) */

/* The words of a question. Returns the number of words to search. */
static int question_words(const char *q, int *es_votes, int *en_votes) {
    static char f[512];
    static const char *ES[] = {"que", "como", "cual", "donde", "cuando", "por", "para", "con", "una", "los",
                               "las", "del", "mi", "mis", "tu", "puedo", "hago", "tengo", "esta", "hay", "se",
                               "el", "la", "de", "es", "no", "al", "lo", 0};
    static const char *EN[] = {"how", "what", "which", "where", "when", "why", "the", "do", "does", "is", "are",
                               "my", "can", "to", "with", "for", "in", "on", "of", "not", "it", "an", "and", 0};
    fold_text(q, f, sizeof f);
    NQ = 0;
    PROBLEM = 0;
    const char *s = f, *w;
    xbnc_u32 n;
    while ((n = next_word(&s, &w)) > 0) {
        char word[32];
        if (n >= sizeof word) continue;
        for (xbnc_u32 i = 0; i < n; i++) word[i] = w[i];
        word[n] = 0;
        if (in_list(word, ES)) (*es_votes)++;
        if (in_list(word, EN)) (*en_votes)++;
        if (in_list(word, PROBLEM_WORDS)) PROBLEM = 1;
        if (n < 3 || in_list(word, STOP)) continue;
        int dup = 0;
        for (int i = 0; i < NQ; i++) if (u_eq(QW[i], word)) dup = 1;
        if (dup || NQ >= MAX_QWORDS) continue;
        u_copy(QW[NQ], sizeof QW[0], word);
        QN[NQ] = n;
        QK[NQ] = key4(word, n);
        NQ++;
    }
    /* Accents and ñ, ¿ and ¡ are Spanish. */
    for (const unsigned char *p = (const unsigned char *)q; *p; p++)
        if (*p == 0xC3 || (*p == 0xC2 && (p[1] == 0xBF || p[1] == 0xA1))) { (*es_votes)++; break; }
    return NQ;
}

/* The best entry for the question words, or -1; its score in *score. */
static int search(const index_t *x, float *score) {
    int best = -1;
    float best_s = 0;
    *score = 0;
    if (!NQ) return -1;
    /* How many entries have each word (in their title or text). */
    int df[MAX_QWORDS] = {0};
    for (int i = 0; i < x->n; i++) {
        const entry *e = &x->e[i];
        for (int q = 0; q < NQ; q++) {
            xbnc_u32 pos = 0;
            float mt = best_in(x, q, e->tw, e->tn, 0);
            float mb = mt > 0 ? 0 : best_in(x, q, e->bw, e->bn, &pos);
            float mp = mt > 0 ? 0 : best_in(x, q, e->pw, e->pn, 0);
            if (mt > 0 || mb > 0) df[q]++;
            if (mt > 0) MATCH[i][q] = 3.0f * mt;
            else if (mp > 0) MATCH[i][q] = 1.5f * mp;
            else if (mb > 0) MATCH[i][q] = mb * (1.0f - 0.5f * (float)pos / (float)(e->bn ? e->bn : 1));
            else MATCH[i][q] = 0;
        }
    }
    float idf[MAX_QWORDS];
    for (int q = 0; q < NQ; q++) idf[q] = ln_(1.0f + (float)x->n / (float)(df[q] ? df[q] : 1));
    for (int i = 0; i < x->n; i++) {
        const entry *e = &x->e[i];
        float s = 0;
        int in_title = 0;
        for (int q = 0; q < NQ; q++) {
            s += MATCH[i][q] * idf[q];
            if (MATCH[i][q] >= 2.4f) in_title++;
        }
        if (s <= 0) continue;
        if (e->tn) s *= 1.0f + 0.3f * (float)in_title / (float)e->tn;
        s *= e->weight;
        /* A whole section first, before a part of another one. */
        if (!x->buf[e->parent]) s *= 1.2f;
        if (e->troubleshooting) s *= PROBLEM ? 1.4f : 0.75f;
        else if (PROBLEM && e->weight > 1.05f) s *= 1.3f;
        if (s > best_s) { best_s = s; best = i; }
    }
    *score = best_s;
    return best;
}

/* ------------------------------------------------------------ answers */

/* `s` on the line, cut at a word with "…" so the line keeps `room` bytes. */
static void say_cut(const char *s, xbnc_u32 room) {
    xbnc_u32 used = xbnc_strlen(u_out), n = xbnc_strlen(s);
    if (used + n + room <= LINE_MAX) { u_say(s); return; }
    if (used + room + 20 > LINE_MAX) return;
    xbnc_u32 max = LINE_MAX - used - room - 3;
    xbnc_u32 cut = max;
    while (cut > 0 && ((unsigned char)s[cut] & 0xC0) == 0x80) cut--;
    xbnc_u32 sp = cut;
    while (sp > max / 2 && s[sp] != ' ') sp--;
    if (s[sp] == ' ') cut = sp;
    while (cut > 0 && (s[cut - 1] == ',' || s[cut - 1] == ';' || s[cut - 1] == ':' || s[cut - 1] == ' ')) cut--;
    char b[LINE_MAX];
    if (cut >= sizeof b) cut = sizeof b - 1;
    for (xbnc_u32 i = 0; i < cut; i++) b[i] = s[i];
    b[cut] = 0;
    u_say(b);
    u_say("\xe2\x80\xa6");
}

static void say_entry(const index_t *x, const entry *e) {
    char link[300];
    link[0] = 0;
    xbnc_cat(link, sizeof link, SITE);
    xbnc_cat(link, sizeof link, x->buf + e->path);
    xbnc_cat(link, sizeof link, "#");
    xbnc_cat(link, sizeof link, x->buf + e->id);
    u_reset();
    u_say("\x02");
    say_cut(x->buf + e->title, 140);
    u_say("\x02: ");
    /* What is left: " — " (5 bytes) and the link. */
    say_cut(x->buf + e->text, 5 + xbnc_strlen(link));
    u_say(" \xe2\x80\x94 ");
    u_say(link);
}

static void say_not_found(int es) {
    u_reset();
    if (es)
        u_say("No encuentro eso en la wiki de xBNC. Prueba con otras palabras o b\xc3\xbascalo aqu\xc3\xad: " SITE "wiki/es/");
    else
        u_say("I cannot find that in the xBNC wiki. Try other words or search it here: " SITE "wiki/");
}

static void usage(int es) {
    u_reset();
    if (es)
        u_say("Ayuda de xBNC: !xbnc y tu pregunta, por ejemplo !xbnc \xc2\xbf" "c\xc3\xb3mo actualizo?, o /msg *xbnchelp copias de seguridad. Responde con un texto de la wiki y su enlace.");
    else
        u_say("xBNC help: !xbnc and your question, for example !xbnc how do I update?, or /msg *xbnchelp backups. It answers with a text of the wiki and its link.");
}

static void fetch(int l, xbnc_i64 now) {
    IDX[l].fetched = now;
    xbnc_http_get(l ? "h-es" : "h-en", l ? SITE "wiki/help-es.txt" : SITE "wiki/help-en.txt");
}

/* Answers a question; `strict` (automatic answers) asks for a better match
 * and stays quiet when there is none. Returns 1 if it answered. */
static int answer(const xbnc_event *ev, const char *question, const char *target, int to_user, int strict) {
    int es_v = 0, en_v = 0;
    question_words(question, &es_v, &en_v);
    char lang[8];
    xbnc_config(ev, "lang", lang, sizeof lang);
    int es;
    if (u_eq(lang, "es")) es = 1;
    else if (u_eq(lang, "en")) es = 0;
    else es = es_v > en_v ? 1 : en_v > es_v ? 0 : u_es;
    if (!NQ) {
        if (strict) return 0;
        usage(es);
        if (to_user) xbnc_tell(u_out); else xbnc_privmsg(target, u_out);
        return 1;
    }
    load_builtin(es);
    index_t *x = &IDX[es];
    x->used = 1;
    /* The first question in a language after starting also asks xbnc.org for
     * the current index (the answer does not wait for it). */
    if (!x->fetched && xbnc_config_bool(ev, "update")) fetch(es, xbnc_now_ms());
    float score = 0;
    int i = x->n ? search(x, &score) : -1;
    if (i < 0 || score < (strict ? 9.0f : 4.5f)) {
        if (strict) return 0;
        say_not_found(es);
    } else {
        say_entry(x, &x->e[i]);
    }
    if (to_user) xbnc_tell(u_out); else xbnc_privmsg(target, u_out);
    return 1;
}

/* ------------------------------------------------------------ updates */

/* ------------------------------------------------------------ events */

/* The text of a JSON string (a downloaded index: plain text with \t and
 * \n), into out. Returns its length, or -1. */
static int json_text(xbnc_span v, char *out, xbnc_u32 max) {
    const char *p = v.p;
    xbnc_u32 n = v.n, o = 0;
    if (!p || n < 2 || p[0] != '"') return -1;
    for (xbnc_u32 i = 1; i + 1 < n; i++) {
        char c = p[i];
        if (c == '\\') {
            char e = p[++i];
            c = e == 'n' ? '\n' : e == 't' ? '\t' : e == 'r' ? '\r' : e == 'u' ? '?' : e;
            if (e == 'u') i += 4; /* not in an index of the wiki */
        }
        if (o >= max) return -1;
        out[o++] = c;
    }
    if (o >= max) return -1;
    out[o] = 0;
    return (int)o;
}

/* The fields of an "http" event read in one pass: its body is up to 200 KB
 * and every separate look-up would go through it again. Returns 1 for an
 * http event. */
static int http_event(const xbnc_event *ev, char *id, xbnc_u32 idmax, int *status, xbnc_span *body) {
    const char *p = ev->json.p;
    xbnc_u32 n = ev->json.n, i = xbnc_ws_(p, 0, n);
    int is_http = 0;
    *status = 0;
    id[0] = 0;
    body->p = 0; body->n = 0;
    if (i >= n || p[i] != '{') return 0;
    i++;
    while (1) {
        i = xbnc_ws_(p, i, n);
        if (i >= n || p[i] != '"') break;
        xbnc_u32 ks = i + 1, ke = xbnc_skip_(p, i, n) - 1;
        i = xbnc_ws_(p, ke + 1, n);
        if (i >= n || p[i] != ':') break;
        xbnc_u32 vs = xbnc_ws_(p, i + 1, n), ve = xbnc_skip_(p, vs, n);
        xbnc_span v = {p + vs, ve - vs};
        if (xbnc_streq(p + ks, ke - ks, "event")) {
            char k[8];
            xbnc_string(v, k, sizeof k);
            if (!u_eq(k, "http")) return 0;
            is_http = 1;
        } else if (xbnc_streq(p + ks, ke - ks, "id")) xbnc_string(v, id, idmax);
        else if (xbnc_streq(p + ks, ke - ks, "status")) *status = (int)xbnc_int(v, 0);
        else if (xbnc_streq(p + ks, ke - ks, "body")) *body = v;
        i = xbnc_ws_(p, ve, n);
        if (i >= n || p[i] != ',') break;
        i++;
    }
    return is_http;
}

static xbnc_i64 LAST_ANSWER, LAST_AUTO;

void on_event(const xbnc_event *ev) {
    static char kind[16], text[512], conv[128], trigger[32], id[8];
    int status;
    xbnc_span body;
    if (http_event(ev, id, sizeof id, &status, &body)) {
        int l = u_eq(id, "h-es") ? 1 : u_eq(id, "h-en") ? 0 : -1;
        /* Only one download is split at a time; it arrives straight in a
         * free store (never in the one in use). */
        if (l < 0 || status != 200 || P.lang >= 0 || body.n > INDEX_MAX * 2) return;
        if (!P.s) P.s = free_store();
        if (!P.s) return;
        int got = json_text(body, P.s->text, INDEX_MAX + 1);
        if (got < 100 || got > INDEX_MAX || !parse_begin(l, (xbnc_u32)got)) P.lang = -1;
        return;
    }
    xbnc_get(ev, "event", kind, sizeof kind);
    u_lang(ev);
    xbnc_i64 now = xbnc_now_ms();
    /* A download being split goes on a little with every other event. */
    parse_step();

    if (u_eq(kind, "timer")) {
        /* Once a day, the index of each language someone has asked in. */
        if (!xbnc_config_bool(ev, "update")) return;
        for (int l = 0; l < 2; l++)
            if (IDX[l].used && now - IDX[l].fetched > DAY_MS) { fetch(l, now); break; }
        return;
    }

    if (u_eq(kind, "command")) {
        xbnc_get(ev, "text", text, sizeof text);
        if (!text[0] || u_eq(text, "help") || u_eq(text, "ayuda")) {
            usage(u_es);
            xbnc_tell(u_out);
            return;
        }
        if (u_eq(text, "version")) {
            u_reset();
            for (int l = 0; l < 2; l++) {
                load_builtin(l);
                u_say(l ? " | es: " : "en: ");
                u_say(IDX[l].ver);
                u_say(IDX[l].loaded == 2 ? (u_es ? " (descargado)" : " (downloaded)") : (u_es ? " (incluido)" : " (built in)"));
            }
            xbnc_tell(u_out);
            return;
        }
        answer(ev, text, "", 1, 0);
        return;
    }

    if (!u_eq(kind, "message")) return;
    xbnc_get(ev, "text", text, sizeof text);
    int channel = xbnc_is(ev, "channel");
    xbnc_get(ev, "conversation", conv, sizeof conv);
    if (channel && !u_in_list(ev, "channels", conv, 1)) return;
    xbnc_config(ev, "trigger", trigger, sizeof trigger);
    const char *q = u_command(text, "!xbnc");
    if (!q && trigger[0]) q = u_command(text, trigger);
    if (q) {
        if (!channel && !xbnc_config_bool(ev, "in_queries")) return;
        if (channel && now - LAST_ANSWER < 5000) return; /* one every 5 seconds in channels */
        LAST_ANSWER = now;
        answer(ev, q, conv, 0, 0);
        return;
    }
    /* Optional: questions about xBNC without the command, only when the
     * wiki has a clear answer, at most one a minute. */
    if (!channel || !xbnc_config_bool(ev, "auto") || xbnc_is(ev, "outgoing")) return;
    if (now - LAST_AUTO < 60000) return;
    xbnc_u32 n = xbnc_strlen(text);
    int asks = n > 0 && (text[n - 1] == '?' || xbnc_starts_with(text, "\xc2\xbf"));
    if (!asks || !xbnc_find_ci(text, "xbnc") || text[0] == '!') return;
    if (answer(ev, text, conv, 0, 1)) { LAST_AUTO = now; LAST_ANSWER = now; }
}
