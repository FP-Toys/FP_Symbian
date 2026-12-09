#!/usr/bin/env python3
# FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
"""mktemplates -- the empty Writer document and Calc spreadsheet that S60's File manager copies for Options > New file
(patches_fpsym/oss.FCL.sf.app.files.patch, FpSymNewFileL; 2026-12-07). apply.sh puts them in Z:\\resource\\fpsym.
Both are what Documents (apps/fpword) writes itself: one empty paragraph, one empty sheet.

    python3 mktemplates.py <out dir>      writes new.docx and new.xlsx
"""
import os
import sys
import zipfile

XML = '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>\r\n'
REL = "http://schemas.openxmlformats.org/officeDocument/2006/relationships"
PKG = "http://schemas.openxmlformats.org/package/2006"
OOX = "application/vnd.openxmlformats-officedocument."


def write(path, members):
    with zipfile.ZipFile(path, "w", zipfile.ZIP_STORED) as z:
        for name, text in members:
            info = zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0))
            z.writestr(info, text.encode("utf-8"))


def docx(path):
    write(path, [
        ("[Content_Types].xml", XML + f'<Types xmlns="{PKG}/content-types">'
         f'<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>'
         '<Default Extension="xml" ContentType="application/xml"/>'
         f'<Override PartName="/word/document.xml" ContentType="{OOX}wordprocessingml.document.main+xml"/></Types>'),
        ("_rels/.rels", XML + f'<Relationships xmlns="{PKG}/relationships">'
         f'<Relationship Id="rId1" Type="{REL}/officeDocument" Target="word/document.xml"/></Relationships>'),
        ("word/_rels/document.xml.rels", XML + f'<Relationships xmlns="{PKG}/relationships"></Relationships>'),
        ("word/document.xml", XML + '<w:document xmlns:w="http://schemas.openxmlformats.org/wordprocessingml/2006/main">'
         '<w:body><w:p/></w:body></w:document>'),
    ])


def xlsx(path):
    main = "http://schemas.openxmlformats.org/spreadsheetml/2006/main"
    write(path, [
        ("[Content_Types].xml", XML + f'<Types xmlns="{PKG}/content-types">'
         f'<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>'
         '<Default Extension="xml" ContentType="application/xml"/>'
         f'<Override PartName="/xl/workbook.xml" ContentType="{OOX}spreadsheetml.sheet.main+xml"/>'
         f'<Override PartName="/xl/worksheets/sheet1.xml" ContentType="{OOX}spreadsheetml.worksheet+xml"/></Types>'),
        ("_rels/.rels", XML + f'<Relationships xmlns="{PKG}/relationships">'
         f'<Relationship Id="rId1" Type="{REL}/officeDocument" Target="xl/workbook.xml"/></Relationships>'),
        ("xl/workbook.xml", XML + f'<workbook xmlns="{main}" xmlns:r="{REL}"><sheets>'
         '<sheet name="Sheet1" sheetId="1" r:id="rId1"/></sheets></workbook>'),
        ("xl/_rels/workbook.xml.rels", XML + f'<Relationships xmlns="{PKG}/relationships">'
         f'<Relationship Id="rId1" Type="{REL}/worksheet" Target="worksheets/sheet1.xml"/></Relationships>'),
        ("xl/worksheets/sheet1.xml", XML + f'<worksheet xmlns="{main}"><sheetData/></worksheet>'),
    ])


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    os.makedirs(sys.argv[1], exist_ok=True)
    docx(os.path.join(sys.argv[1], "new.docx"))
    xlsx(os.path.join(sys.argv[1], "new.xlsx"))
    print("mktemplates: new.docx, new.xlsx")
