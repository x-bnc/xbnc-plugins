#!/usr/bin/env python3
"""Writes plugins/xbnchelp/help_data.h (and plugins/xbnchelp/wiki/): the copy of the xBNC wiki index that
the xBNC help plugin carries inside, already split into entries and words,
so it answers from the first moment without spending time on it (it then
downloads the current index from xbnc.org once a day and splits that one
little by little).

    scripts/xbnchelp-data.py                 # downloads https://xbnc.org/wiki/help-{en,es}.txt
    scripts/xbnchelp-data.py SITE_FOLDER     # or takes them from a built copy of the website

Run it when the wiki changes and raise the plugin's version. The splitting
here is the same, byte by byte, as parse_step() in xbnchelp.c (a test
compares both).
"""
import os
import sys
import urllib.request

LANGS = ("en", "es")
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "plugins", "xbnchelp", "help_data.h")
# The same limits as xbnchelp.c.
MAX_ENTRIES, MAX_WORDS, PARENTS_MAX, INDEX_MAX = 900, 20000, 40000, 200 * 1024
TITLE_WORDS, PARENT_WORDS, TEXT_WORDS = 60, 20, 80


def get(lang):
    if len(sys.argv) > 1:
        with open(os.path.join(sys.argv[1], "wiki", f"help-{lang}.txt"), "rb") as f:
            return f.read()
    with urllib.request.urlopen(f"https://xbnc.org/wiki/help-{lang}.txt", timeout=30) as r:
        return r.read()


def is_wc(c):
    return 97 <= c <= 122 or 48 <= c <= 57


def fold_text(s):
    """fold_text() of xbnchelp.c, on bytes."""
    out = bytearray()
    i = 0
    while i < len(s):
        c = s[i]
        r = 32
        if 65 <= c <= 90:
            r = c + 32
        elif is_wc(c) or c in b"._-":
            r = c
        elif c == 0xC3 and i + 1 < len(s):
            i += 1
            d = s[i]
            if d >= 0xA0:
                d -= 0x20
            if 0x80 <= d <= 0x85: r = ord("a")
            elif d == 0x87: r = ord("c")
            elif 0x88 <= d <= 0x8B: r = ord("e")
            elif 0x8C <= d <= 0x8F: r = ord("i")
            elif d == 0x91: r = ord("n")
            elif 0x92 <= d <= 0x96: r = ord("o")
            elif 0x99 <= d <= 0x9C: r = ord("u")
            elif d == 0x9D: r = ord("y")
        elif c >= 0x80:
            while i + 1 < len(s) and (s[i + 1] & 0xC0) == 0x80:
                i += 1
        out.append(r)
        i += 1
    return bytes(out)


def words(s):
    """next_word() of xbnchelp.c: (start, length) of each word."""
    i, out = 0, []
    while i < len(s):
        while i < len(s) and not is_wc(s[i]):
            i += 1
        if i >= len(s):
            break
        b = i
        while i < len(s) and (is_wc(s[i]) or s[i] in b"._-"):
            i += 1
        e = i
        while e > b and s[e - 1] in b"._-":
            e -= 1
        out.append((b, e - b))
    return out


def key4(w):
    k = 0
    for i in range(4):
        k = (k << 8) | (w[i] if i < len(w) else 0)
    return k


def page_weight(path):
    p = path.lower()
    for part, w in ((b"/develop/", "0.8f"), (b"/reference/", "0.5f"), (b"/project/", "0.35f"), (b"/help/", "1.1f")):
        if part in p:
            return w
    return "1.0f"


def build(lang, data):
    lines = data.split(b"\n")
    head = lines[0].split(b"\t")
    if head[:3] != [b"xbnc-help", b"1", lang.encode()] or len(data) >= INDEX_MAX:
        sys.exit(f"help-{lang}.txt is not a valid xBNC help index")
    text, pf = bytearray(), bytearray()
    entries, woff, wkey, wlen = [], [], [], []

    def add(field_off, field, base_flag, limit):
        count = 0
        for b, n in words(field):
            if count >= limit:
                break
            if len(woff) >= MAX_WORDS or n > 255:
                continue
            woff.append((field_off + b) | base_flag)
            wkey.append(key4(field[b:b + n]))
            wlen.append(n)
            count += 1
        return count

    for line in lines[1:]:
        if len(entries) >= MAX_ENTRIES:
            break
        f = line.split(b"\t")
        if len(f) != 6 or not f[0] or not f[2] or not f[4]:
            continue
        tw, _, bw = f[5].partition(b"|")
        off = []
        for x in f[:5] + [tw, bw]:
            off.append(len(text))
            text.extend(x + b"\0")
        e = {"o": off[:5], "weight": page_weight(f[1]), "ts": int(f[0].startswith(b"troubleshooting"))}
        e["tw"] = len(woff); e["tn"] = add(off[5], tw, 0, TITLE_WORDS)
        e["pw"] = len(woff); e["pn"] = 0
        if len(pf) + len(f[3]) + 2 < PARENTS_MAX:
            pfold = fold_text(f[3])
            e["pn"] = add(len(pf), pfold, 0x80000000, PARENT_WORDS)
            pf.extend(pfold + b"\0")
        e["bw"] = len(woff); e["bn"] = add(off[6], bw, 0, TEXT_WORDS)
        entries.append(e)
    return head[3].decode(), bytes(text), bytes(pf), entries, woff, wkey, wlen


def c_bytes(b, width=100):
    out, line = [], ""
    for c in b:
        if c == 0: s = "\\0"
        elif c == 0x5C: s = "\\\\"
        elif c == 0x22: s = '\\"'
        elif c == 0x3F: s = "\\?"
        elif 32 <= c < 127: s = chr(c)
        else: s = "\\%03o" % c
        line += s
        if len(line) >= width or c == 0:
            out.append(f'    "{line}"')
            line = ""
    if line:
        out.append(f'    "{line}"')
    return "\n".join(out) or '    ""'


def c_array(values, per=16):
    return "\n".join("    " + ", ".join(str(v) for v in values[i:i + per]) + "," for i in range(0, len(values), per))


parts = ["/* Generated by scripts/xbnchelp-data.py from the xBNC wiki: do not edit. */",
         "#ifndef XBNCHELP_DATA_H", "#define XBNCHELP_DATA_H"]
WIKI = os.path.join(os.path.dirname(OUT), "wiki")
os.makedirs(WIKI, exist_ok=True)
for lang in LANGS:
    data = get(lang)
    # The files it comes from stay next to it (the tests use them).
    with open(os.path.join(WIKI, f"help-{lang}.txt"), "wb") as f:
        f.write(data)
    ver, text, pf, entries, woff, wkey, wlen = build(lang, data)
    L = lang.upper()
    parts.append(f'#define HELP_VERSION_{L} "{ver}"')
    parts.append(f"static const char HELP_TEXT_{L}[] =\n{c_bytes(text)};")
    parts.append(f"static const char HELP_PF_{L}[] =\n{c_bytes(pf)};")
    rows = [f"    {{{', '.join(map(str, e['o']))}, {e['tw']}, {e['tn']}, {e['pw']}, {e['pn']}, {e['bw']}, {e['bn']}, {e['weight']}, {e['ts']}}},"
            for e in entries]
    parts.append(f"static const entry HELP_ENTRIES_{L}[] = {{\n" + "\n".join(rows) + "\n};")
    parts.append(f"#define HELP_N_{L} {len(entries)}")
    parts.append(f"static const xbnc_u32 HELP_WOFF_{L}[] = {{\n{c_array([str(w) + 'u' for w in woff])}\n}};")
    parts.append(f"static const xbnc_u32 HELP_WKEY_{L}[] = {{\n{c_array([str(w) + 'u' for w in wkey])}\n}};")
    parts.append(f"static const unsigned char HELP_WLEN_{L}[] = {{\n{c_array(wlen, 32)}\n}};")
    print(f"{lang}: {ver}, {len(entries)} entries, {len(woff)} words", file=sys.stderr)
parts.append("#endif\n")
with open(OUT, "w", encoding="ascii") as f:
    f.write("\n".join(parts))
print(OUT, os.path.getsize(OUT), "bytes")
