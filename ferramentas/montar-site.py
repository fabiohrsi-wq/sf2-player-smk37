#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Monta o site de download (GitHub Pages): montar-site.py PASTA_COM_FWSC VERSAO SAIDA"""
import hashlib, json, shutil, sys
from pathlib import Path
src, versao, out = Path(sys.argv[1]), sys.argv[2].lstrip("v"), Path(sys.argv[3])
RAIZ = Path(__file__).resolve().parents[1]
MODELOS = (("SMK-37 Pro", "sf2player-smk37.fwsc"), ("SMK-37 Elite", "sf2player-smk37-elite.fwsc"), ("MKE-P37", "sf2player-smk37-mke.fwsc"))
shutil.rmtree(out, ignore_errors=True)
out.mkdir(parents=True)
arq = []
for modelo, nome in MODELOS:
    b = (src / nome).read_bytes()
    if b"FELUCCA-LOADER-1" not in b:
        raise SystemExit(f"{nome}: nao e um pacote inteiro")
    (out / nome).write_bytes(b)
    arq.append({"modelo": modelo, "arquivo": nome, "bytes": len(b), "sha256": hashlib.sha256(b).hexdigest()})
(out / "versao.json").write_text(json.dumps({"versao": versao, "arquivos": arq}, ensure_ascii=False, indent=1), encoding="utf-8")
for f in ("instalar.html", "meus-sons.html"):
    shutil.copy(src / f, out / f)
shutil.copy(RAIZ / "site" / "index.html", out / "index.html")
(out / ".nojekyll").write_text("")
print("site", versao, "em", out)
