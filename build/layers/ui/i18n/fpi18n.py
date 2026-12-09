#!/usr/bin/env python3
# FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
"""fpi18n -- the UI's translation, from one spreadsheet (docs/ui-roadmap.md, stage 8.3; 2026-12-07).

The build keeps every compiled resource's preprocessed source beside it (emitter/rsc/**/<stem>.rsc.rpp: tools/rsc.py,
all the .loc strings already in place). A translation is a table "English text -> Hebrew text" (i18n/hebrew.xlsx,
the user edits it in Excel): each .rpp gets its strings replaced and is compiled again with rcomp as <stem>.r57
beside the .rsc. BaflUtils::NearestLanguageFile picks the .r57 when User::Language() is 57 (Hebrew), the .rsc
otherwise. A string with no Hebrew stays English.

    python3 fpi18n.py extract <hebrew.xlsx>    (in the build volume, from /build) the table again: every UI-like
                                               string of every .rpp, keeping the Hebrew already in the file
    python3 fpi18n.py build <hebrew.xlsx>      (in the build volume, before the ROM) the .r57 files, and a line for
                                               each in its image's .romfiles (kernel/rom_args.py adds them)
    python3 fpi18n.py json <hebrew.xlsx> <out.json> | merge <hebrew.xlsx> <in.json>   (on any machine) the table
                                               as JSON, for translating it in bulk, and back

The spreadsheet is written and read here with the standard library only (no openpyxl in the build image): one
sheet, columns English | Hebrew | Files | Note. Excel may save it with shared strings: both forms are read.
"""
import glob
import json
import os
import re
import subprocess
import sys
import zipfile
from xml.sax.saxutils import escape

RSC_DIR = "emitter/rsc"
LITERAL = re.compile(r'"((?:[^"\\\n]|\\.)*)"')
HEADERS = ("English", "Hebrew", "Files", "Note")


# ---------- which strings are UI text ----------
# a resource field that holds text: a lower-case word there is text too (Calendar's editor labels "subject", "repeat",
# "priority", which its N8 data has in lower case, stayed English, 2026-12-08); elsewhere it is a key (mimeType = "audio")
TEXT_FIELD = re.compile(r"\b(prompt|txt|buf|text|title|nonetext|caption|short_caption)\s*=\s*$")


def is_ui_text(s, field=""):
    """Heuristic: words people read, not file names, ids, format-only or path strings. field: the line before the
    string (its resource field)"""
    if len(s) < 2 or not re.search(r"[A-Za-z]{2}", s):
        return False
    # a line break or a tab (rcomp's \n, \t: "Delete\n%U?") is text; any other backslash is a path ("Images\\")
    if "\\" in re.sub(r"\\[nt]", "", s) or "/" in s and " " not in s:
        return False
    if re.fullmatch(r"[\w.-]+\.(mif|mbm|rsc|dll|exe|txt|xml|ini|dat|png|svg|wav|amr|mp3|jpg|gif|ttf|gdr)", s, re.I):
        return False
    if " " not in s and re.search(r"\.(mif|mbm|rsc|dll|exe|txt|xml|ini|dat|png|svg|arc)$", s, re.I):
        return False     # a path whose backslash read as a \n ("\npdlib.mif")
    if " " not in s and "_" not in s and re.fullmatch(r"[a-z]+", s) and TEXT_FIELD.search(field) \
            and "RESOURCE" not in field:
        return True      # a lower-case word in a text field (not an application's default document name, the
                         # unnamed "RESOURCE TBUF { buf = "fpword"; }" after the signature)
    if " " not in s and ("_" in s or re.fullmatch(r"[a-z0-9.]+", s)):
        return False     # identifiers (qgn_..., lower-case keys)
    if re.fullmatch(r"(%[0-9A-Za-z]+|\W)+", s):
        return False
    return True


def unescape(s):
    return s.replace('\\"', '"').replace("\\\\", "\\")


def rcomp_escape(s):
    """for rcomp: a backslash doubled, but not that of a \\n or \\t (kept from the English, as is_ui_text allows them)"""
    return re.sub(r"\\(?![nt])", r"\\\\", s).replace('"', '\\"')


def strip_markers(text):
    """the preprocessor's line markers (# 12 "file.loc") out: their file names are not strings of the resource"""
    return "".join("\n" if l.startswith("#") else l for l in text.splitlines(True))


def read_rpp(path):
    data = open(path, "rb").read()
    try:
        return data.decode("utf-8"), True
    except UnicodeDecodeError:
        return data.decode("cp1252", errors="replace"), False


# ---------- the spreadsheet ----------
def col_name(i):
    return "ABCDEFGHIJ"[i]


def write_xlsx(path, rows):
    """rows: list of lists of str (the first is the header)."""
    def cell(r, c, v):
        ref = f"{col_name(c)}{r + 1}"
        style = ' s="1"' if r == 0 else (' s="2"' if c == 1 else "")
        return f'<c r="{ref}" t="inlineStr"{style}><is><t xml:space="preserve">{escape(v)}</t></is></c>'
    sheet = ['<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
             '<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main">'
             '<sheetViews><sheetView workbookViewId="0"><pane ySplit="1" topLeftCell="A2" activePane="bottomLeft" '
             'state="frozen"/></sheetView></sheetViews>'
             '<cols><col min="1" max="1" width="48" customWidth="1"/><col min="2" max="2" width="48" customWidth="1"/>'
             '<col min="3" max="3" width="40" customWidth="1"/><col min="4" max="4" width="30" customWidth="1"/></cols>'
             '<sheetData>']
    for r, row in enumerate(rows):
        sheet.append(f'<row r="{r + 1}">' + "".join(cell(r, c, v) for c, v in enumerate(row) if v) + "</row>")
    sheet.append(f'</sheetData><autoFilter ref="A1:D{len(rows)}"/></worksheet>')
    styles = ('<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
              '<styleSheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main">'
              '<fonts count="2"><font><sz val="11"/><name val="Arial"/></font>'
              '<font><b/><sz val="11"/><name val="Arial"/></font></fonts>'
              '<fills count="2"><fill><patternFill patternType="none"/></fill><fill><patternFill patternType="gray125"/>'
              '</fill></fills><borders count="1"><border/></borders>'
              '<cellStyleXfs count="1"><xf/></cellStyleXfs>'
              '<cellXfs count="3"><xf/><xf fontId="1" applyFont="1"/>'
              '<xf applyAlignment="1"><alignment horizontal="right" readingOrder="2"/></xf></cellXfs></styleSheet>')
    files = {
        "[Content_Types].xml": '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">'
        '<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>'
        '<Default Extension="xml" ContentType="application/xml"/>'
        '<Override PartName="/xl/workbook.xml" '
        'ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml"/>'
        '<Override PartName="/xl/worksheets/sheet1.xml" '
        'ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml"/>'
        '<Override PartName="/xl/styles.xml" '
        'ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml"/></Types>',
        "_rels/.rels": '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
        '<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/'
        'officeDocument" Target="xl/workbook.xml"/></Relationships>',
        "xl/workbook.xml": '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<workbook xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main" '
        'xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships">'
        '<sheets><sheet name="Hebrew" sheetId="1" r:id="rId1"/></sheets>'
        '<definedNames><definedName name="_xlnm._FilterDatabase" localSheetId="0" hidden="1">'
        f"Hebrew!$A$1:$D${len(rows)}</definedName></definedNames></workbook>",
        "xl/_rels/workbook.xml.rels": '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
        '<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/'
        'worksheet" Target="worksheets/sheet1.xml"/>'
        '<Relationship Id="rId2" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/'
        'styles" Target="styles.xml"/></Relationships>',
        "xl/styles.xml": styles,
        "xl/worksheets/sheet1.xml": "".join(sheet),
    }
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        for name, data in files.items():
            z.writestr(name, data)


def read_xlsx(path):
    """-> list of rows (lists of str), the header first; Excel's own saving (shared strings, rich text) too."""
    import xml.etree.ElementTree as ET
    ns = {"m": "http://schemas.openxmlformats.org/spreadsheetml/2006/main"}
    z = zipfile.ZipFile(path)
    shared = []
    if "xl/sharedStrings.xml" in z.namelist():
        for si in ET.fromstring(z.read("xl/sharedStrings.xml")).findall("m:si", ns):
            shared.append("".join(t.text or "" for t in si.iter("{%s}t" % ns["m"])))
    sheet_name = sorted(n for n in z.namelist() if re.fullmatch(r"xl/worksheets/sheet\d+\.xml", n))[0]
    rows = []
    for row in ET.fromstring(z.read(sheet_name)).find("m:sheetData", ns).findall("m:row", ns):
        values = {}
        for c in row.findall("m:c", ns):
            col = ord(re.match(r"[A-Z]+", c.get("r")).group(0)[0]) - ord("A")
            t = c.get("t")
            if t == "s":
                v = shared[int(c.find("m:v", ns).text)]
            elif t == "inlineStr":
                v = "".join(x.text or "" for x in c.iter("{%s}t" % ns["m"]))
            else:
                e = c.find("m:v", ns)
                v = e.text if e is not None and e.text else ""
            values[col] = v
        r = int(row.get("r")) - 1
        while len(rows) < r:
            rows.append([])
        rows.append([values.get(i, "") for i in range(4)])
    return rows


def table(path):
    """-> {English: Hebrew} (only rows with Hebrew), and all rows"""
    if not os.path.exists(path):
        return {}, []
    rows = read_xlsx(path)
    mapping = {}
    for row in rows[1:]:
        if len(row) >= 2 and row[0] and row[1].strip():
            mapping[row[0]] = row[1]
    return mapping, rows


# ---------- commands ----------
def rpp_files():
    """every compiled resource but the registration files (<app>_reg.rsc): those carry the program's file name
    (app_file), not text to read. A Hebrew one made notepad_reg.r57 with app_file "פנקס", apparc took it, and S60's
    Notepad did not start (KErrBadName, 2026-12-07); the menu's names come from the localisable resource files"""
    return sorted(p for p in glob.glob(os.path.join(RSC_DIR, "**", "*.rsc.rpp"), recursive=True)
                  if not os.path.basename(p).lower().endswith("_reg.rsc.rpp"))


def extract(xlsx):
    old, old_rows = table(xlsx)
    notes = {r[0]: r[3] for r in old_rows[1:] if len(r) >= 4 and r[0] and r[3]}
    where = {}
    for rpp in rpp_files():
        text, _ = read_rpp(rpp)
        stem = os.path.basename(rpp)[:-len(".rsc.rpp")]
        plain = strip_markers(text)
        for m in LITERAL.finditer(plain):
            s = unescape(m.group(1))
            if is_ui_text(s, plain[plain.rfind("\n", 0, m.start()) + 1:m.start()]):
                where.setdefault(s, set()).add(stem)
    rows = [list(HEADERS)]
    for s in sorted(where, key=lambda x: (sorted(where[x])[0], x.lower())):
        rows.append([s, old.get(s, ""), " ".join(sorted(where[s])), notes.get(s, "")])
    write_xlsx(xlsx, rows)
    print(f"fpi18n: {len(rows) - 1} strings from {len(rpp_files())} resources, "
          f"{sum(1 for r in rows[1:] if r[1])} with Hebrew -> {xlsx}")


def build(xlsx):
    mapping, _ = table(xlsx)
    if not mapping:
        print(f"fpi18n: no translations in {xlsx}")
        return
    made, failed = {}, []
    for rpp in rpp_files():
        text, was_utf8 = read_rpp(rpp)
        count = 0

        def sub(m):
            nonlocal count
            s = unescape(m.group(1))
            if s in mapping and is_ui_text(s, m.string[:m.start()]):
                count += 1
                return '"' + rcomp_escape(mapping[s]) + '"'
            return m.group(0)
        new = "".join(l if l.startswith("#") else LITERAL.sub(sub, l) for l in text.splitlines(True))
        rsc = rpp[:-len(".rpp")]
        r57 = rsc[:-len(".rsc")] + ".r57"
        if not count:
            if os.path.exists(r57):
                os.remove(r57)
            continue
        if "CHARACTER_SET" not in new:
            new = "CHARACTER_SET UTF8\n" + new
        src = r57 + ".rpp"
        open(src, "w", encoding="utf-8").write(new)
        r = subprocess.run(["rcomp", "-u", f"-o{r57}", f"-s{src}", f"-i{src}"], capture_output=True, text=True,
                           errors="replace")
        if r.returncode or not os.path.exists(r57):
            failed.append((os.path.basename(rsc), (r.stdout + r.stderr).strip().splitlines()[-1:]))
            if os.path.exists(r57):
                os.remove(r57)
            continue
        made[os.path.relpath(rsc, RSC_DIR)] = (r57, count)
    # each image's ROM manifest (paths relative to the volume's root): the .r57 beside its .rsc
    by_rsc = {os.path.normpath(r57[:-len(".r57")] + ".rsc"): r57 for r57, _ in made.values()}
    lines_added = 0
    for man in glob.glob("emitter/*.romfiles"):
        old_lines = [l for l in open(man).read().splitlines() if l]
        lines = [l for l in old_lines if not l.split("=")[0].lower().endswith(".r57")]
        extra = []
        for l in lines:
            rom_path, host = l.split("=", 1)
            r57 = by_rsc.get(os.path.normpath(host))
            if r57:
                extra.append(rom_path[:-len(".rsc")] + ".r57=" + r57)
        if lines + extra != old_lines:
            open(man, "w").write("\n".join(lines + extra) + "\n")
        lines_added += len(extra)
    total = sum(c for _, c in made.values())
    print(f"fpi18n: {len(made)} .r57 files ({total} strings replaced), {lines_added} in the ROM manifests")
    for name, log in failed:
        print(f"fpi18n: FAILED {name}: {' '.join(log)[:300]}")


def to_json(xlsx, out):
    _, rows = table(xlsx)
    json.dump([{"en": r[0], "he": r[1], "files": r[2]} for r in rows[1:] if r and r[0]], open(out, "w"),
              ensure_ascii=False, indent=0)


def merge(xlsx, js):
    _, rows = table(xlsx)
    tr = {}
    for f in (js if isinstance(js, list) else [js]):
        d = json.load(open(f, encoding="utf-8"))
        tr.update(d if isinstance(d, dict) else {e["en"]: e["he"] for e in d if e.get("he")})
    n = 0
    for r in rows[1:]:
        if r and r[0] in tr and not r[1]:
            r[1] = tr[r[0]]
            n += 1
    write_xlsx(xlsx, [list(HEADERS)] + [r for r in rows[1:] if r and r[0]])
    print(f"fpi18n: {n} translations merged into {xlsx}")


if __name__ == "__main__":
    cmd = sys.argv[1] if len(sys.argv) > 1 else ""
    if cmd == "extract":
        extract(sys.argv[2])
    elif cmd == "build":
        build(sys.argv[2])
    elif cmd == "json":
        to_json(sys.argv[2], sys.argv[3])
    elif cmd == "merge":
        merge(sys.argv[2], sys.argv[3:])
    else:
        sys.exit(__doc__)
