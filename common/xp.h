/*
 * Extra helpers shared by the plugins of this repository (on top of the
 * SDK's xbnc_plugin.h and xbnc_util.h). Include after both.
 *
 *   - xp_arr_next(): walk a JSON array.
 *   - xp_fmt_num(): print a double without libc.
 *   - xp_tz_offset(): time zones of Europe, the Americas and Asia, with
 *     the European and North American summer time rules.
 *   - xp_say_date(): a date and time as month/day/year or day/month/year.
 */
#ifndef XP_H
#define XP_H

/* ---------------------------------------------------------------- JSON */

/* The next element of the JSON array `a`, starting at *pos (0 the first
 * time). Returns an empty span at the end. */
static xbnc_span xp_arr_next(xbnc_span a, xbnc_u32 *pos) {
    xbnc_span none = {0, 0};
    if (!a.p || a.n < 2 || a.p[0] != '[') return none;
    xbnc_u32 i = *pos ? *pos : 1;
    i = xbnc_ws_(a.p, i, a.n);
    if (i < a.n && a.p[i] == ',') i = xbnc_ws_(a.p, i + 1, a.n);
    if (i >= a.n || a.p[i] == ']') return none;
    xbnc_u32 e = xbnc_skip_(a.p, i, a.n);
    if (e > a.n || e <= i) return none;
    *pos = e;
    xbnc_span r = {a.p + i, e - i};
    return r;
}

/* A nested field: xp_path(obj, "issue", "title") and so on (up to 3). */
static xbnc_span xp_path(xbnc_span obj, const char *a, const char *b, const char *c) {
    xbnc_span v = xbnc_field(obj, a);
    if (b && v.p) v = xbnc_field(v, b);
    if (c && v.p) v = xbnc_field(v, c);
    return v;
}

/* Whether a JSON value is null or absent. */
static int xp_is_null(xbnc_span v) { return !v.p || v.n == 0 || (v.n >= 4 && v.p[0] == 'n'); }

/* ---------------------------------------------------------------- numbers */

static double xp_pow10(int e) {
    double r = 1;
    if (e >= 0) while (e--) r *= 10;
    else while (e++) r /= 10;
    return r;
}

/* Prints v with up to `sig` significant digits (no trailing zeros), with
 * `dec` as the decimal mark. Very large or very small values use the
 * "1.5e+20" form. */
static void xp_fmt_num(double v, char *out, xbnc_u32 max, int sig, char dec) {
    char b[64];
    xbnc_u32 o = 0;
    if (v != v) { u_copy(out, max, "NaN"); return; }
    if (v > 1e300 || v < -1e300) { u_copy(out, max, v < 0 ? "-inf" : "inf"); return; }
    if (v < 0) { b[o++] = '-'; v = -v; }
    if (v != 0 && (v >= 1e15 || v < 1e-9)) {
        int e = 0;
        while (v >= 10) { v /= 10; e++; }
        while (v < 1) { v *= 10; e--; }
        double scale = xp_pow10(sig - 1);
        double m = __builtin_floor(v * scale + 0.5) / scale;
        if (m >= 10) { m /= 10; e++; }
        char mb[40];
        xp_fmt_num(m, mb, sizeof mb, sig, dec);
        for (xbnc_u32 i = 0; mb[i] && o + 1 < sizeof b; i++) b[o++] = mb[i];
        b[o++] = 'e';
        b[o++] = e < 0 ? '-' : '+';
        char eb[8];
        xbnc_itoa(e < 0 ? -e : e, eb);
        for (xbnc_u32 i = 0; eb[i] && o + 1 < sizeof b; i++) b[o++] = eb[i];
        b[o] = 0;
        u_copy(out, max, b);
        return;
    }
    /* Digits before the decimal mark decide how many go after it. */
    double ip = __builtin_floor(v);
    int idigits = 1;
    for (double t = ip; t >= 10; t /= 10) idigits++;
    if (ip == 0) {
        /* 0.000123: the zeros after the mark are not significant. */
        idigits = 0;
        for (double t = v; t > 0 && t < 0.1; t *= 10) idigits--;
    }
    int decimals = sig - idigits;
    if (decimals < 0) decimals = 0;
    if (decimals > 15) decimals = 15;
    double scale = xp_pow10(decimals);
    double r = __builtin_floor(v * scale + 0.5);
    double whole = __builtin_floor(r / scale);
    double frac = r - whole * scale;
    /* The whole part. */
    char wb[24];
    int wn = 0;
    if (whole < 1) wb[wn++] = '0';
    while (whole >= 1 && wn < 20) {
        double q = __builtin_floor(whole / 10);
        int d = (int)(whole - q * 10);
        if (d < 0) d = 0;
        if (d > 9) d = 9;
        wb[wn++] = (char)('0' + d);
        whole = q;
    }
    while (wn) b[o++] = wb[--wn];
    if (decimals > 0 && frac > 0) {
        char fb[20];
        for (int i = decimals - 1; i >= 0; i--) {
            double q = __builtin_floor(frac / 10);
            int d = (int)(frac - q * 10);
            if (d < 0) d = 0;
            if (d > 9) d = 9;
            fb[i] = (char)('0' + d);
            frac = q;
        }
        int last = decimals - 1;
        while (last >= 0 && fb[last] == '0') last--;
        if (last >= 0) {
            b[o++] = dec;
            for (int i = 0; i <= last; i++) b[o++] = fb[i];
        }
    }
    b[o] = 0;
    u_copy(out, max, b);
}

/* ---------------------------------------------------------------- time */

/* Day of the month of the n-th Sunday (1, 2…) of a month. */
static xbnc_i64 xp_nth_sunday(xbnc_i64 y, xbnc_i64 m, int n) {
    xbnc_i64 first = u_days_from_civil(y, m, 1);
    xbnc_i64 wd = (first + 4) % 7; /* 0 = Sunday */
    xbnc_i64 d = 1 + (wd ? 7 - wd : 0);
    return d + 7 * (n - 1);
}

/* Offset from UTC (ms) of a time zone at a moment. Knows the European
 * capitals (with EU summer time), the United States and Canada (with
 * their summer time), the main zones without summer time of Latin
 * America and Asia, "UTC" and differences such as "+2" or "-3". An
 * unknown name answers 0 (UTC); xp_tz_known() tells them apart. */
static int xp_tz_lookup_(const char *f, int *hours, int *rule) {
    static const struct { const char *name; int hours; int rule; } Z[] = {
        /* rule 0: no summer time; 1: EU; 2: United States and Canada */
        {"utc", 0, 0}, {"gmt", 0, 0}, {"etc/utc", 0, 0},
        {"europe/london", 0, 1}, {"europe/lisbon", 0, 1}, {"europe/dublin", 0, 1}, {"atlantic/canary", 0, 1}, {"wet", 0, 1},
        {"europe/madrid", 1, 1}, {"europe/paris", 1, 1}, {"europe/berlin", 1, 1}, {"europe/rome", 1, 1},
        {"europe/amsterdam", 1, 1}, {"europe/brussels", 1, 1}, {"europe/vienna", 1, 1}, {"europe/zurich", 1, 1},
        {"europe/stockholm", 1, 1}, {"europe/oslo", 1, 1}, {"europe/copenhagen", 1, 1}, {"europe/warsaw", 1, 1},
        {"europe/prague", 1, 1}, {"europe/budapest", 1, 1}, {"cet", 1, 1},
        {"europe/athens", 2, 1}, {"europe/helsinki", 2, 1}, {"europe/bucharest", 2, 1}, {"europe/sofia", 2, 1}, {"eet", 2, 1},
        {"europe/moscow", 3, 0}, {"europe/istanbul", 3, 0},
        {"america/new_york", -5, 2}, {"america/toronto", -5, 2}, {"america/detroit", -5, 2}, {"est5edt", -5, 2},
        {"america/chicago", -6, 2}, {"america/winnipeg", -6, 2}, {"cst6cdt", -6, 2},
        {"america/denver", -7, 2}, {"america/edmonton", -7, 2}, {"mst7mdt", -7, 2}, {"america/phoenix", -7, 0},
        {"america/los_angeles", -8, 2}, {"america/vancouver", -8, 2}, {"pst8pdt", -8, 2},
        {"america/anchorage", -9, 2}, {"pacific/honolulu", -10, 0},
        {"america/halifax", -4, 2},
        {"america/mexico_city", -6, 0}, {"america/bogota", -5, 0}, {"america/lima", -5, 0}, {"america/caracas", -4, 0},
        {"america/la_paz", -4, 0}, {"america/argentina/buenos_aires", -3, 0}, {"america/buenos_aires", -3, 0},
        {"america/montevideo", -3, 0}, {"america/sao_paulo", -3, 0}, {"america/guatemala", -6, 0},
        {"america/costa_rica", -6, 0}, {"america/panama", -5, 0}, {"america/guayaquil", -5, 0},
        {"america/santo_domingo", -4, 0}, {"america/puerto_rico", -4, 0},
        {"asia/tokyo", 9, 0}, {"asia/seoul", 9, 0}, {"asia/shanghai", 8, 0}, {"asia/hong_kong", 8, 0},
        {"asia/singapore", 8, 0}, {"asia/manila", 8, 0}, {"asia/kolkata", 0, 0} /* +5:30, below */, {"asia/dubai", 4, 0},
        {"australia/perth", 8, 0}, {"africa/johannesburg", 2, 0}, {"africa/cairo", 2, 0}, {"africa/lagos", 1, 0},
    };
    for (unsigned i = 0; i < sizeof Z / sizeof Z[0]; i++) {
        if (u_eq(f, Z[i].name)) { *hours = Z[i].hours; *rule = Z[i].rule; return 1; }
    }
    return 0;
}

static int xp_tz_known(const char *tz) {
    char f[48];
    int h, r;
    u_fold(tz, f, sizeof f);
    if (!f[0]) return 1;
    if (f[0] == '+' || f[0] == '-' || (f[0] >= '0' && f[0] <= '9')) {
        xbnc_i64 v = u_atoi(f[0] == '+' ? f + 1 : f);
        return v >= -12 && v <= 14;
    }
    return xp_tz_lookup_(f, &h, &r);
}

static xbnc_i64 xp_tz_offset(const char *tz, xbnc_i64 utc_ms) {
    char f[48];
    u_fold(tz, f, sizeof f);
    if (!f[0]) return 0;
    if (f[0] == '+' || f[0] == '-' || (f[0] >= '0' && f[0] <= '9')) {
        xbnc_i64 h = u_atoi(f[0] == '+' ? f + 1 : f);
        if (h < -12 || h > 14) h = 0;
        return h * 3600000;
    }
    if (u_eq(f, "asia/kolkata")) return 330 * 60000;
    int hours, rule;
    if (!xp_tz_lookup_(f, &hours, &rule)) return 0;
    xbnc_i64 base = (xbnc_i64)hours * 3600000;
    xbnc_i64 y, m, d;
    u_civil_from_days(utc_ms / 86400000, &y, &m, &d);
    if (rule == 1) {
        /* Last Sunday of March 01:00 UTC to last Sunday of October 01:00 UTC. */
        xbnc_i64 start = (u_days_from_civil(y, 3, u_last_sunday(y, 3)) * 24 + 1) * 3600000;
        xbnc_i64 end = (u_days_from_civil(y, 10, u_last_sunday(y, 10)) * 24 + 1) * 3600000;
        return base + (utc_ms >= start && utc_ms < end ? 3600000 : 0);
    }
    if (rule == 2) {
        /* Second Sunday of March 02:00 local to first Sunday of November 02:00 local. */
        xbnc_i64 start = u_days_from_civil(y, 3, xp_nth_sunday(y, 3, 2)) * 86400000 + 2 * 3600000 - base;
        xbnc_i64 end = u_days_from_civil(y, 11, xp_nth_sunday(y, 11, 1)) * 86400000 + 2 * 3600000 - (base + 3600000);
        return base + (utc_ms >= start && utc_ms < end ? 3600000 : 0);
    }
    return base;
}

/* UTC ms of a local date and time in a zone. */
static xbnc_i64 xp_local_to_utc(const char *tz, xbnc_i64 y, xbnc_i64 mo, xbnc_i64 d, xbnc_i64 h, xbnc_i64 mi) {
    xbnc_i64 local = (u_days_from_civil(y, mo, d) * 1440 + h * 60 + mi) * 60000;
    xbnc_i64 guess = local - xp_tz_offset(tz, local);
    return local - xp_tz_offset(tz, guess);
}

static void xp_two_(char *b, xbnc_i64 v) { b[0] = (char)('0' + (v / 10) % 10); b[1] = (char)('0' + v % 10); b[2] = 0; }

/* "12/03/2026 6:25 PM" (month first) or "03/12/2026 18:25" (day first), in
 * the zone. With `with_year` 0 the year is left out. */
static void xp_say_date(xbnc_i64 utc_ms, const char *tz, int day_first, int with_year) {
    xbnc_i64 local = utc_ms + xp_tz_offset(tz, utc_ms);
    xbnc_i64 days = local / 86400000, mins = (local % 86400000) / 60000;
    if (local < 0) { days--; mins += 1440; }
    xbnc_i64 y, m, d;
    u_civil_from_days(days, &y, &m, &d);
    char b[4];
    if (day_first) { xp_two_(b, d); u_say(b); u_say("/"); xp_two_(b, m); u_say(b); }
    else { xp_two_(b, m); u_say(b); u_say("/"); xp_two_(b, d); u_say(b); }
    if (with_year) { u_say("/"); u_sayn(y); }
    u_say(" ");
    xbnc_i64 h = mins / 60, mi = mins % 60;
    if (day_first) {
        xp_two_(b, h); u_say(b); u_say(":"); xp_two_(b, mi); u_say(b);
    } else {
        xbnc_i64 h12 = h % 12;
        if (h12 == 0) h12 = 12;
        u_sayn(h12); u_say(":"); xp_two_(b, mi); u_say(b);
        u_say(h < 12 ? " AM" : " PM");
    }
}

#endif
