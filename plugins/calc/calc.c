/*
 * calc: calculator and unit converter for channels and private messages.
 *
 *   !calc 2*(3+4)^2          ->  2*(3+4)^2 = 98
 *   !calc 15% of 230         ->  15% of 230 = 34.5      (also "15% de 230")
 *   !calc 200 + 10%          ->  200 + 10% = 220
 *   !calc sqrt(2)            ->  sqrt(2) = 1.41421356237
 *   !calc 5 km in mi         ->  5 km = 3.10685596119 mi (also "en", "to", "a")
 *   !calc 100 f to c         ->  100 °F = 37.7777777778 °C
 *
 * Operators + - * / ^ (power), "mod", postfix % and parentheses. Functions
 * sqrt abs round floor ceil min max pow ln log exp sin cos tan; constants
 * pi and e. Spanish answers use a decimal comma, and a comma between two
 * digits is read as a decimal mark (except between function arguments).
 * /msg *calc 2+2 answers only to you.
 */
#include "../../sdk/xbnc_plugin.h"
#include "../../sdk/xbnc_util.h"
#include "../../common/xp.h"

/* ---------------------------------------------------------------- math */

#define PI 3.14159265358979323846
#define E_ 2.71828182845904523536
#define LN2 0.69314718055994530942

static double fabs_(double x) { return x < 0 ? -x : x; }

static double exp_(double x) {
    if (x > 709) return 1e308 * 10; /* inf */
    if (x < -745) return 0;
    /* x = k*ln2 + r, |r| <= ln2/2 */
    double kf = __builtin_floor(x / LN2 + 0.5);
    int k = (int)kf;
    double r = x - kf * LN2, term = 1, sum = 1;
    for (int i = 1; i < 30; i++) { term *= r / i; sum += term; if (fabs_(term) < 1e-17 * fabs_(sum)) break; }
    while (k > 0) { sum *= 2; k--; }
    while (k < 0) { sum /= 2; k++; }
    return sum;
}

static double ln_(double x) {
    if (x <= 0) return 0.0 / 0.0;
    int k = 0;
    while (x > 2) { x /= 2; k++; }
    while (x < 0.5) { x *= 2; k--; }
    /* ln x = 2 atanh((x-1)/(x+1)) */
    double y = (x - 1) / (x + 1), y2 = y * y, term = y, sum = 0;
    for (int i = 1; i < 200; i += 2) { sum += term / i; term *= y2; if (fabs_(term) < 1e-18) break; }
    return 2 * sum + k * LN2;
}

static double sin_(double x) {
    double t = x / (2 * PI);
    x -= __builtin_floor(t + 0.5) * 2 * PI; /* [-pi, pi] */
    double term = x, sum = x, x2 = x * x;
    for (int i = 1; i < 25; i++) { term *= -x2 / ((2 * i) * (2 * i + 1)); sum += term; if (fabs_(term) < 1e-18) break; }
    return sum;
}
static double cos_(double x) { return sin_(x + PI / 2); }

static double pow_(double a, double b) {
    double bi = __builtin_floor(b);
    if (bi == b && fabs_(b) <= 1e6) {
        /* Whole exponents: exact repeated squaring. */
        long long n = (long long)(b < 0 ? -b : b);
        double r = 1, base = a;
        while (n) { if (n & 1) r *= base; base *= base; n >>= 1; }
        return b < 0 ? 1 / r : r;
    }
    if (a < 0) return 0.0 / 0.0;
    if (a == 0) return 0;
    return exp_(b * ln_(a));
}

/* ---------------------------------------------------------------- parser */

static const char *P;      /* where the parser is */
static int ERR;            /* 1 syntax, 2 division by zero, 3 too deep, 4 domain */
static int DEPTH;

/* Keeps the first error: an inner one explains more than the outer ones. */
static void set_err(int e) { if (!ERR) ERR = e; }

static void ws(void) { while (*P == ' ') P++; }
static int isd(char c) { return c >= '0' && c <= '9'; }
static int isa(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }

static double expr(int in_args);

/* A number: 12, 3.5, .5, 1e3; "2,5" is 2.5 outside function arguments. */
static double number(int in_args) {
    double v = 0;
    int any = 0;
    while (isd(*P)) { v = v * 10 + (*P - '0'); P++; any = 1; }
    if ((*P == '.' || (*P == ',' && !in_args)) && (isd(P[1]) || (*P == '.' && any))) {
        P++;
        double scale = 0.1;
        while (isd(*P)) { v += (*P - '0') * scale; scale /= 10; P++; any = 1; }
    }
    if (!any) { set_err(1); return 0; }
    if ((*P == 'e' || *P == 'E') && (isd(P[1]) || ((P[1] == '-' || P[1] == '+') && isd(P[2])))) {
        P++;
        int neg = 0;
        if (*P == '-' || *P == '+') { neg = *P == '-'; P++; }
        int e = 0;
        while (isd(*P)) { if (e < 400) e = e * 10 + (*P - '0'); P++; }
        v *= xp_pow10(neg ? -e : e);
    }
    return v;
}

static int name_is(const char *n, const char *w) { return u_eq(n, w); }

/* A function call's arguments: up to 8, separated by commas. */
static int args(double *out, int max) {
    int n = 0;
    ws();
    if (*P != '(') { set_err(1); return 0; }
    P++;
    ws();
    if (*P == ')') { P++; return 0; }
    while (1) {
        double v = expr(1);
        if (ERR) return 0;
        if (n < max) out[n++] = v;
        ws();
        if (*P == ',') { P++; continue; }
        if (*P == ')') { P++; return n; }
        set_err(1);
        return 0;
    }
}

static double call(const char *name) {
    double a[8];
    int n = args(a, 8);
    if (ERR) return 0;
    if (n == 0) { set_err(1); return 0; }
    if (name_is(name, "sqrt") || name_is(name, "raiz")) {
        if (a[0] < 0) { set_err(4); return 0; }
        return __builtin_sqrt(a[0]);
    }
    if (name_is(name, "abs")) return fabs_(a[0]);
    if (name_is(name, "round") || name_is(name, "redondear")) {
        if (n >= 2) { double s = xp_pow10((int)a[1]); return __builtin_floor(a[0] * s + 0.5) / s; }
        return __builtin_floor(a[0] + 0.5);
    }
    if (name_is(name, "floor")) return __builtin_floor(a[0]);
    if (name_is(name, "ceil")) return __builtin_ceil(a[0]);
    if (name_is(name, "min") || name_is(name, "max")) {
        double r = a[0];
        for (int i = 1; i < n; i++) if (name_is(name, "min") ? a[i] < r : a[i] > r) r = a[i];
        return r;
    }
    if (name_is(name, "pow")) { if (n < 2) { set_err(1); return 0; } return pow_(a[0], a[1]); }
    if (name_is(name, "ln")) { if (a[0] <= 0) { set_err(4); return 0; } return ln_(a[0]); }
    if (name_is(name, "log")) { if (a[0] <= 0) { set_err(4); return 0; } return ln_(a[0]) / ln_(10); }
    if (name_is(name, "exp")) return exp_(a[0]);
    if (name_is(name, "sin")) return sin_(a[0]);
    if (name_is(name, "cos")) return cos_(a[0]);
    if (name_is(name, "tan")) { double c = cos_(a[0]); if (fabs_(c) < 1e-15) { set_err(4); return 0; } return sin_(a[0]) / c; }
    set_err(1);
    return 0;
}

/* A primary value with an optional postfix %: *pct is set when it had one. */
static double primary(int in_args, int *pct) {
    *pct = 0;
    ws();
    if (++DEPTH > 40) { set_err(3); return 0; }
    double v;
    if (*P == '(') {
        P++;
        v = expr(0);
        ws();
        if (*P != ')') { set_err(1); DEPTH--; return 0; }
        P++;
    } else if (*P == '-' || *P == '+') {
        int neg = *P == '-';
        P++;
        int p2;
        v = primary(in_args, &p2);
        *pct = p2;
        if (neg) v = -v;
        DEPTH--;
        return v;
    } else if (isa(*P)) {
        char name[16];
        int n = 0;
        while (isa(*P) || isd(*P)) { if (n < 15) name[n++] = (char)(*P >= 'A' && *P <= 'Z' ? *P + 32 : *P); P++; }
        name[n] = 0;
        if (name_is(name, "pi")) v = PI;
        else if (name_is(name, "e")) v = E_;
        else v = call(name);
    } else {
        v = number(in_args);
    }
    ws();
    if (*P == '%') { P++; v /= 100; *pct = 1; }
    DEPTH--;
    return v;
}

/* a ^ b (right-associative). */
static double power(int in_args, int *pct) {
    double v = primary(in_args, pct);
    ws();
    if (*P == '^' || (*P == '*' && P[1] == '*')) {
        P += *P == '^' ? 1 : 2;
        int p2;
        double b = power(in_args, &p2);
        if (ERR) return 0;
        v = pow_(v, b);
        *pct = 0;
    }
    return v;
}

static double term(int in_args, int *pct) {
    double v = power(in_args, pct);
    while (!ERR) {
        ws();
        int p2;
        if (*P == '*' && P[1] != '*') { P++; v *= power(in_args, &p2); *pct = 0; }
        else if (*P == '/') {
            P++;
            double d = power(in_args, &p2);
            if (d == 0) { set_err(2); return 0; }
            v /= d;
            *pct = 0;
        } else if ((P[0] == 'm' || P[0] == 'M') && (P[1] == 'o' || P[1] == 'O') && (P[2] == 'd' || P[2] == 'D') && !isa(P[3])) {
            P += 3;
            double d = power(in_args, &p2);
            if (d == 0) { set_err(2); return 0; }
            v = v - __builtin_trunc(v / d) * d;
            *pct = 0;
        } else break;
    }
    return v;
}

/* Sums. "a + b%" adds b percent of a, as calculators do. */
static double expr(int in_args) {
    int pct;
    double v = term(in_args, &pct);
    while (!ERR) {
        ws();
        if (*P != '+' && *P != '-') break;
        int neg = *P == '-';
        P++;
        int p2;
        double t = term(in_args, &p2);
        if (p2) t = v * t;
        v = neg ? v - t : v + t;
    }
    return v;
}

/* Whole text as an expression; 0 on success. */
static int evaluate(const char *s, double *out) {
    P = s;
    ERR = 0;
    DEPTH = 0;
    double v = expr(0);
    ws();
    if (!ERR && *P) set_err(1);
    if (!ERR && v != v) set_err(4);
    *out = v;
    return ERR;
}

/* ---------------------------------------------------------------- units */

typedef struct { const char *names; const char *sym; int kind; double factor; } unit;
/* kind: 1 length (m), 2 mass (kg), 3 volume (l), 4 temperature, 5 speed
 * (m/s), 6 data (bytes), 7 time (s), 8 area (m2). Names are separated by
 * '|', lower case and without accents. */
static const unit UNITS[] = {
    {"mm|millimeter|millimeters|milimetro|milimetros", "mm", 1, 0.001},
    {"cm|centimeter|centimeters|centimetro|centimetros", "cm", 1, 0.01},
    {"m|meter|meters|metre|metres|metro|metros", "m", 1, 1},
    {"km|kilometer|kilometers|kilometre|kilometres|kilometro|kilometros", "km", 1, 1000},
    {"in|inch|inches|pulgada|pulgadas", "in", 1, 0.0254},
    {"ft|foot|feet|pie|pies", "ft", 1, 0.3048},
    {"yd|yard|yards|yarda|yardas", "yd", 1, 0.9144},
    {"mi|mile|miles|milla|millas", "mi", 1, 1609.344},
    {"nmi|nautical|nauticas", "nmi", 1, 1852},
    {"mg|milligram|milligrams|miligramo|miligramos", "mg", 2, 0.000001},
    {"g|gram|grams|gramo|gramos", "g", 2, 0.001},
    {"kg|kilo|kilos|kilogram|kilograms|kilogramo|kilogramos", "kg", 2, 1},
    {"t|tonne|tonnes|tonelada|toneladas", "t", 2, 1000},
    {"lb|lbs|pound|pounds|libra|libras", "lb", 2, 0.45359237},
    {"oz|ounce|ounces|onza|onzas", "oz", 2, 0.028349523125},
    {"ml|milliliter|milliliters|millilitre|mililitro|mililitros", "ml", 3, 0.001},
    {"cl|centilitro|centilitros", "cl", 3, 0.01},
    {"l|liter|liters|litre|litres|litro|litros", "l", 3, 1},
    {"gal|gallon|gallons|galon|galones", "gal", 3, 3.785411784},
    {"floz|fl_oz", "fl oz", 3, 0.0295735295625},
    {"m3", "m³", 3, 1000},
    {"c|celsius|centigrados|centigrado|degc", "°C", 4, 0},
    {"f|fahrenheit|degf", "°F", 4, 1},
    {"k|kelvin", "K", 4, 2},
    {"kmh|km/h|kph", "km/h", 5, 0.27777777777777777},
    {"mph", "mph", 5, 0.44704},
    {"m/s|mps", "m/s", 5, 1},
    {"kn|knot|knots|nudo|nudos", "kn", 5, 0.51444444444444444},
    {"b|byte|bytes", "B", 6, 1},
    {"kb|kilobyte|kilobytes", "kB", 6, 1e3},
    {"mb|megabyte|megabytes", "MB", 6, 1e6},
    {"gb|gigabyte|gigabytes", "GB", 6, 1e9},
    {"tb|terabyte|terabytes", "TB", 6, 1e12},
    {"kib", "KiB", 6, 1024},
    {"mib", "MiB", 6, 1048576},
    {"gib", "GiB", 6, 1073741824.0},
    {"tib", "TiB", 6, 1099511627776.0},
    {"ms|millisecond|milliseconds|milisegundo|milisegundos", "ms", 7, 0.001},
    {"s|sec|second|seconds|segundo|segundos", "s", 7, 1},
    {"min|minute|minutes|minuto|minutos", "min", 7, 60},
    {"h|hour|hours|hora|horas", "h", 7, 3600},
    {"d|day|days|dia|dias", "d", 7, 86400},
    {"week|weeks|semana|semanas", "wk", 7, 604800},
    {"year|years|ano|anos", "yr", 7, 31536000},
    {"m2", "m²", 8, 1},
    {"km2", "km²", 8, 1e6},
    {"ha|hectare|hectares|hectarea|hectareas", "ha", 8, 1e4},
    {"acre|acres", "acre", 8, 4046.8564224},
    {"ft2", "ft²", 8, 0.09290304},
};

static int find_unit(const char *w) {
    char n[24];
    u_norm(w, n, sizeof n);
    /* "°c" / "ºf" -> "c" / "f" (u_norm leaves the degree sign as bytes). */
    const char *k = n;
    if ((unsigned char)k[0] == 0xC2 && ((unsigned char)k[1] == 0xB0 || (unsigned char)k[1] == 0xBA)) k += 2;
    for (unsigned i = 0; i < sizeof UNITS / sizeof UNITS[0]; i++) {
        const char *p = UNITS[i].names;
        while (*p) {
            xbnc_u32 len = 0;
            while (p[len] && p[len] != '|') len++;
            if (xbnc_strlen(k) == len) {
                xbnc_u32 j = 0;
                while (j < len && p[j] == k[j]) j++;
                if (j == len) return (int)i;
            }
            p += len;
            if (*p == '|') p++;
        }
    }
    return -1;
}

static double to_base(int u, double v) {
    if (UNITS[u].kind != 4) return v * UNITS[u].factor;
    if (UNITS[u].factor == 0) return v;                  /* °C */
    if (UNITS[u].factor == 1) return (v - 32) * 5 / 9;    /* °F */
    return v - 273.15;                                    /* K */
}
static double from_base(int u, double v) {
    if (UNITS[u].kind != 4) return v / UNITS[u].factor;
    if (UNITS[u].factor == 0) return v;
    if (UNITS[u].factor == 1) return v * 9 / 5 + 32;
    return v + 273.15;
}

/* "5 km in mi": splits at the last " in ", " en ", " to " or " a ". Returns
 * 1 and fills the parts when the text has that shape. */
static int split_conversion(char *s, char **left, char **to) {
    static const char *SEP[] = {" in ", " en ", " to ", " a ", " -> ", " => "};
    char *best = 0;
    xbnc_u32 bestlen = 0;
    for (unsigned i = 0; i < sizeof SEP / sizeof SEP[0]; i++) {
        char *p = s;
        const char *f;
        while ((f = xbnc_find_ci(p, SEP[i]))) { if (!best || f > best) { best = (char *)f; bestlen = xbnc_strlen(SEP[i]); } p = (char *)f + 1; }
    }
    if (!best) return 0;
    *best = 0;
    *left = s;
    *to = (char *)u_skip_spaces(best + bestlen);
    return 1;
}

/* ---------------------------------------------------------------- answers */

static char DEC = '.';

static void say_num(double v) {
    char b[48];
    xp_fmt_num(v, b, sizeof b, 12, DEC);
    u_say(b);
}

static void say_error(int err) {
    if (err == 2) u_say2("no se puede dividir entre cero", "division by zero");
    else if (err == 3) u_say2("la expresión es demasiado compleja", "the expression is too complex");
    else if (err == 4) u_say2("el resultado no es un número real", "the result is not a real number");
    else u_say2("no entiendo la expresión. Ejemplos: !calc 2*(3+4), !calc 15% de 230, !calc 5 km en mi",
                "I can't read that expression. Examples: !calc 2*(3+4), !calc 15% of 230, !calc 5 km in mi");
}

/* Builds the answer for `q` in u_out. */
static void answer(const char *q) {
    static char buf[256], work[256];
    u_copy(buf, sizeof buf, q);
    u_reset();
    if (!buf[0]) {
        u_say2("Calculadora: !calc 2*(3+4), !calc 15% de 230, !calc sqrt(2), !calc 5 km en mi, !calc 100 f a c",
               "Calculator: !calc 2*(3+4), !calc 15% of 230, !calc sqrt(2), !calc 5 km in mi, !calc 100 f to c");
        return;
    }
    if (xbnc_strlen(buf) > 200) { u_say2("La expresión es demasiado larga.", "The expression is too long."); return; }

    /* Unit conversion: "<expr> <unit> in <unit>". */
    u_copy(work, sizeof work, buf);
    char *left, *to;
    if (split_conversion(work, &left, &to)) {
        /* The unit is the last word of the left part. */
        char *end = left + xbnc_strlen(left);
        while (end > left && end[-1] == ' ') *--end = 0;
        char *uw = end;
        while (uw > left && uw[-1] != ' ' && !isd(uw[-1])) uw--;
        int from = uw > left || !isd(*uw) ? find_unit(uw) : -1;
        int dest = find_unit(to);
        if (from >= 0 && dest >= 0) {
            char unit_text[24];
            u_copy(unit_text, sizeof unit_text, uw);
            *uw = 0;
            double v;
            int err = evaluate(left, &v);
            if (err) { say_error(err); return; }
            if (UNITS[from].kind != UNITS[dest].kind) {
                u_say2("No se puede convertir ", "Can't convert ");
                u_say(UNITS[from].sym); u_say2(" en ", " to "); u_say(UNITS[dest].sym); u_say(".");
                return;
            }
            double r = from_base(dest, to_base(from, v));
            say_num(v); u_say(" "); u_say(UNITS[from].sym); u_say(" = ");
            say_num(r); u_say(" "); u_say(UNITS[dest].sym);
            return;
        }
        if (dest >= 0 || from >= 0) {
            u_say2("No conozco la unidad «", "I don't know the unit \"");
            u_say(from < 0 ? uw : to);
            u_say2("». Por ejemplo: km, mi, kg, lb, c, f, l, gal, kmh, mph, gb, h.", "\". For example: km, mi, kg, lb, c, f, l, gal, kmh, mph, gb, h.");
            return;
        }
    }

    /* "15% of 230" / "15% de 230". */
    u_copy(work, sizeof work, buf);
    const char *of = xbnc_find_ci(work, "% of ");
    xbnc_u32 oflen = 5;
    if (!of) { of = xbnc_find_ci(work, "% de "); }
    if (!of) { of = xbnc_find_ci(work, "% del "); oflen = 6; }
    if (of) {
        char *pct = work;
        char *rest = (char *)of + oflen;
        ((char *)of)[0] = 0;
        double a, b;
        int err = evaluate(pct, &a);
        if (!err) err = evaluate(rest, &b);
        if (err) { say_error(err); return; }
        u_say(buf); u_say(" = "); say_num(a / 100 * b);
        return;
    }

    double v;
    int err = evaluate(buf, &v);
    if (err) { say_error(err); return; }
    u_say(buf); u_say(" = "); say_num(v);
}

void on_event(const xbnc_event *ev) {
    static char kind[16], text[400], trigger[32];
    xbnc_get(ev, "event", kind, sizeof kind);
    u_lang(ev);
    DEC = u_es ? ',' : '.';
    if (u_eq(kind, "command")) {
        xbnc_get(ev, "text", text, sizeof text);
        answer(text);
        u_answer(1);
        return;
    }
    if (!u_eq(kind, "message")) return;
    xbnc_get(ev, "text", text, sizeof text);
    xbnc_config(ev, "trigger", trigger, sizeof trigger);
    const char *q = u_command(text, "!calc");
    if (!q) q = u_command(text, "!calcula");
    if (!q && trigger[0]) q = u_command(text, trigger);
    if (!q) return;
    if (!xbnc_is(ev, "channel") && !xbnc_config_bool(ev, "in_queries")) return;
    answer(q);
    u_answer(0);
}
