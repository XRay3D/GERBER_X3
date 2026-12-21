#!/usr/bin/env python3
"""Справка всех модулей страницами GitHub Wiki.

    make-wiki.py --repo <владелец/репозиторий> [--lang ru] [--site URL] -o <каталог> <каталог doc/ или дерево>...

В <каталоге> -- содержимое wiki-репозитория: страница на каждую страницу
справки, _Sidebar.md с содержанием, Home.md и снимки в images/<модуль>/.
Wiki плоская: страница модуля называется его заголовком, остальные -- своим
заголовком (при совпадении -- с именем модуля впереди). Ссылки help: и
относительные ведут на страницы wiki, якоря -- как на GitHub. Снимки 2x
показываются в натуральную величину. Служебные комментарии вырезаются.
"""
import argparse
import importlib.util
import os
import re
import shutil
import struct
import sys

sys.dont_write_bytecode = True  # make-book.py импортируется: без __pycache__ в дереве

HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location("make_book", os.path.join(HERE, "make-book.py"))
book = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(book)


def first_heading(text):
    m = re.search(r"^#\s+(.*?)\s*#*\s*$", text, flags=re.M)
    return book.plain(m.group(1)) if m else ""


def wiki_name(title):
    """Имя страницы wiki = имя файла без .md; пробелы в адресе -- дефисы."""
    name = re.sub(r"[^\w\s«».,-]", "", title).strip()
    return re.sub(r"\s+", "-", name)


def png_width(path):
    with open(path, "rb") as f:
        head = f.read(24)
    return struct.unpack(">I", head[16:20])[0] if head[1:4] == b"PNG" else None


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("-o", "--output", required=True)
    ap.add_argument("--repo", required=True, help="владелец/репозиторий: адрес снимков в wiki")
    ap.add_argument("--lang", default=book.FALLBACK)
    ap.add_argument("--site", default="", help="адрес сайта справки (GitHub Pages) для Home")
    ap.add_argument("paths", nargs="+")
    args = ap.parse_args()

    modules = book.find_modules(args.paths)
    if not modules:
        sys.exit("no help modules found")
    out = os.path.abspath(args.output)
    os.makedirs(out, exist_ok=True)
    raw = f"https://raw.githubusercontent.com/wiki/{args.repo}/"

    entries = []  # (группа, модуль, файл .md, путь, текст, заголовок)
    for module in book.ordered(modules, args.lang):
        group = book.localized(module.get("group"), args.lang)
        for page in book.pages_of(module, args.lang):
            path = book.page_file(module, page, args.lang)
            if not path:
                continue
            with open(path, encoding="utf-8") as f:
                text = f.read()
            entries.append((group, module, page, path, text, first_heading(text) or page[:-3]))

    # Имена страниц: модуль -- заголовком; совпадения разводятся именем модуля.
    names, taken = {}, {}
    for _, module, page, _, _, title in entries:
        mtitle = book.localized(module.get("title"), args.lang) or module["id"]
        base = mtitle if page == "index.md" else title
        taken.setdefault(wiki_name(base), []).append((module["id"], page, mtitle, title))
    for name, owners in taken.items():
        for mid, page, mtitle, title in owners:
            names[(mid, page)] = name if len(owners) == 1 or page == "index.md" else wiki_name(f"{mtitle} — {title}")

    def target(mid, link):
        if re.match(r"^(https?|mailto):", link):
            return link
        if link.startswith("help:"):
            path_part, _, frag = link[5:].lstrip("/").partition("#")
            mod, _, name = path_part.partition("/")
            key = (mod, name or "index.md")
        else:
            path_part, _, frag = link.partition("#")
            key = (mid, os.path.normpath(path_part)) if path_part else None
        if key and key not in names:
            print(f"нет страницы для ссылки {link} ({mid})", file=sys.stderr)
            return link
        return (names[key] if key else "") + (f"#{frag}" if frag else "")

    def convert(module, path, text):
        mid = module["id"]
        base = os.path.dirname(path)

        def image(m):
            alt, src = m.group(1), m.group(2)
            if src.endswith(".svg"):
                return alt
            file = os.path.join(base, src)
            dest = os.path.join("images", mid, os.path.basename(src))
            os.makedirs(os.path.join(out, "images", mid), exist_ok=True)
            shutil.copy(file, os.path.join(out, dest))
            w = png_width(file)
            width = f' width="{w // 2}"' if w else ""
            return f'<img src="{raw}{dest}" alt="{alt}"{width}>'

        def fix(line):
            line = re.sub(r"!\[([^\]]*)\]\(\s*<?([^)\s>]+)>?\s*\)", image, line)
            return re.sub(r"(?<!!)\[((?:[^\]\\]|\\.)*)\]\(\s*<?([^)\s>]+)>?\s*\)",
                          lambda m: f"[{m.group(1)}]({target(mid, m.group(2))})", line)

        text = re.sub(r"<!--.*?-->\n?", "", text, flags=re.S)
        lines, fence = [], False
        for line in text.split("\n"):
            if line.strip().startswith("```"):
                fence = not fence
                lines.append(line)
            else:
                lines.append(line if fence else fix(line))
        return "\n".join(lines)

    tree = []
    for group, module, page, _, _, title in entries:
        if not tree or tree[-1][0] != group:
            tree.append((group, []))
        mods = tree[-1][1]
        if not mods or mods[-1][0] is not module:
            mods.append((module, []))
        mods[-1][1].append((page, title))

    def contents(heading):
        lines = []
        for group, mods in tree:
            lines.append(f"{heading} {group}\n" if heading else f"**{group}**\n")
            for module, pages in mods:
                lines.append(f"- [{pages[0][1]}]({names[(module['id'], pages[0][0])]})")
                lines += [f"  - [{t}]({names[(module['id'], p)]})" for p, t in pages[1:]]
            lines.append("")
        return "\n".join(lines)

    for group, module, page, path, text, title in entries:
        with open(os.path.join(out, names[(module["id"], page)] + ".md"), "w", encoding="utf-8") as f:
            f.write(convert(module, path, text))

    note = "*Wiki собирается из справки программы (`doc/` модулей в репозитории): правки -- там, здесь они перезапишутся.*"
    with open(os.path.join(out, "_Sidebar.md"), "w", encoding="utf-8") as f:
        f.write(f"[Начало](Home)\n\n{contents('')}")
    with open(os.path.join(out, "_Footer.md"), "w", encoding="utf-8") as f:
        f.write(note + "\n")
    with open(os.path.join(out, "Home.md"), "w", encoding="utf-8") as f:
        site = f"Та же справка сайтом: <{args.site}>.\n\n" if args.site else ""
        f.write(f"# GGEasy\n\nСправка GGEasy -- программы подготовки G-кода из файлов Gerber, Excellon и DXF для "
                f"фрезеровки плат на ЧПУ. Скачать: [выпуски](https://github.com/{args.repo}/releases).\n\n{site}"
                f"Обсуждение: [тема на CNC Club](http://www.cnc-club.ru/forum/viewtopic.php?f=155&t=22277).\n\n"
                f"## Содержание\n\n{contents('###')}")
    print("Wiki:", out, "страниц:", len(entries))


if __name__ == "__main__":
    main()
