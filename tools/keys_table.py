#!/usr/bin/env python3
"""Tabela de teclas do README gerada a partir da tabela unica do modulo Input
(kBindings em src/Input.cpp), para o README nunca divergir da app.

Uso: python3 tools/keys_table.py [README.md]
  sem argumentos imprime a tabela em Markdown; com o README substitui o texto entre
  <!-- teclas:inicio --> e <!-- teclas:fim -->. So usa a biblioteca padrao.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
# {Action::X, {..}, ch, "tecla", "descricao", "grupo"},
LINE = re.compile(r'\{Action::\w+,\s*\{[^}]*\},\s*[^,]+,\s*"([^"]*)",\s*"([^"]*)",\s*"([^"]*)"\}')


def table():
    src = (ROOT / "src" / "Input.cpp").read_text(encoding="utf-8")
    block = src[src.index("kBindings[]"):]
    block = block[:block.index("};")]
    rows = LINE.findall(block)
    if not rows:
        sys.exit("keys_table.py: nao encontrei a tabela kBindings em src/Input.cpp")
    out = ["| Tecla | Ação | Grupo |", "|---|---|---|"]
    for key, desc, group in rows:
        out.append(f"| `{key.replace('|', '/')}` | {desc} | {group} |")
    out.append("| Rato | olhar à volta (na câmara do trilho volta ao centro sozinho; "
               "na 3.ª pessoa roda à volta da bicicleta) | Câmara |")
    return "\n".join(out)


def main():
    t = table()
    if len(sys.argv) < 2:
        print(t)
        return
    path = Path(sys.argv[1])
    text = path.read_text(encoding="utf-8")
    a, b = "<!-- teclas:inicio -->", "<!-- teclas:fim -->"
    i, j = text.index(a) + len(a), text.index(b)
    path.write_text(text[:i] + "\n" + t + "\n" + text[j:], encoding="utf-8")
    print(f"{path}: tabela de teclas atualizada ({t.count(chr(10)) - 1} linhas)")


if __name__ == "__main__":
    main()
