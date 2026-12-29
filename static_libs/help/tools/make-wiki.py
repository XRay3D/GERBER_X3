#!/usr/bin/env python3
"""Справка всех модулей страницами GitHub Wiki.

    make-wiki.py --repo <владелец/репозиторий> [--lang ru,en] [--site URL] -o <каталог> <каталог doc/ или дерево>...

В <каталоге> -- содержимое wiki-репозитория: страница на каждую страницу
справки, _Sidebar.md с содержанием, Home.md и снимки в images/<модуль>/.
Wiki плоская: страница модуля называется его заголовком, остальные -- своим
заголовком (при совпадении -- с именем модуля впереди). Ссылки help: и
относительные ведут на страницы wiki, якоря -- как на GitHub. Снимки 2x
показываются в натуральную величину. Служебные комментарии вырезаются.
Языков может быть несколько: у первого начальная страница Home, у английского --
English, одинаковые имена страниц разводятся языком.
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


# Начальная страница языка и её слова.
HOME = {"ru": "Home", "en": "English"}
TEXTS = {
    "ru": {
        "start": "Начало",
        "note": "Wiki собирается из справки программы (`doc/` модулей в репозитории): правки -- там, здесь они перезапишутся.",
        "intro": "Справка GGEasy -- программы подготовки G-кода из файлов Gerber, Excellon и DXF для фрезеровки плат на ЧПУ. "
                 "Скачать: [выпуски](https://github.com/{repo}/releases).",
        "site": "Та же справка сайтом",
        "forum": "Обсуждение: [тема на CNC Club](http://www.cnc-club.ru/forum/viewtopic.php?f=155&t=22277).",
    },
    "en": {
        "start": "Start page",
        "note": "This wiki is generated from the program help (`doc/` of the modules in the repository): edit it there, changes made here are overwritten.",
        "intro": "Help for GGEasy, a program that prepares G-code from Gerber, Excellon and DXF files for milling PCBs on a CNC machine. "
                 "Download: [releases](https://github.com/{repo}/releases).",
        "site": "The same help as a website",
        "forum": "Questions and bug reports: [issues](https://github.com/{repo}/issues).",
    },
}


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
    ap.add_argument("--lang", default=book.FALLBACK, help="языки через запятую, первый -- основной")
    ap.add_argument("--site", default="", help="адрес сайта справки (GitHub Pages) для Home")
    ap.add_argument("paths", nargs="+")
    args = ap.parse_args()

    modules = book.find_modules(args.paths)
    if not modules:
        sys.exit("no help modules found")
    out = os.path.abspath(args.output)
    os.makedirs(out, exist_ok=True)
    raw = f"https://raw.githubusercontent.com/wiki/{args.repo}/"
    langs = args.lang.split(",")

    entries = []  # (язык, группа, модуль, файл .md, путь, текст, заголовок)
    for lang in langs:
        for module in book.ordered(modules, lang):
            group = book.localized(module.get("group"), lang)
            for page in book.pages_of(module, lang):
                path = book.page_file(module, page, lang)
                if not path:
                    continue
                with open(path, encoding="utf-8") as f:
                    text = f.read()
                entries.append((lang, group, module, page, path, text, first_heading(text) or page[:-3]))

    # Имена страниц: модуль -- заголовком; совпадения разводятся именем модуля,
    # а у разных языков (Gerber, DXF) -- языком: первый остаётся как есть.
    names, used = {}, set(HOME.values())
    for lang in langs:
        taken = {}
        for l, _, module, page, _, _, title in entries:
            if l == lang:
                mtitle = book.localized(module.get("title"), lang) or module["id"]
                taken.setdefault(wiki_name(mtitle if page == "index.md" else title), []).append((module["id"], page, mtitle, title))
        for name, owners in taken.items():
            for mid, page, mtitle, title in owners:
                own = name if len(owners) == 1 or page == "index.md" else wiki_name(f"{mtitle} — {title}")
                if own in used:
                    own += f"-in-{book.words(lang)['name']}"
                used.add(own)
                names[(lang, mid, page)] = own

    def target(lang, mid, link):
        if re.match(r"^(https?|mailto):", link):
            return link
        if link.startswith("help:"):
            path_part, _, frag = link[5:].lstrip("/").partition("#")
            mod, _, name = path_part.partition("/")
            key = (lang, mod, name or "index.md")
        else:
            path_part, _, frag = link.partition("#")
            key = (lang, mid, os.path.normpath(path_part)) if path_part else None
        if key and key not in names:
            print(f"нет страницы для ссылки {link} ({mid})", file=sys.stderr)
            return link
        return (names[key] if key else "") + (f"#{frag}" if frag else "")

    def convert(lang, module, path, text):
        mid = module["id"]
        base = os.path.dirname(path)
        folder = os.path.join("images", mid) if lang == langs[0] else os.path.join("images", lang, mid)

        def image(m):
            alt, src = m.group(1), m.group(2)
            if src.endswith(".svg"):
                return alt
            file = os.path.join(base, src)
            dest = os.path.join(folder, os.path.basename(src))
            os.makedirs(os.path.join(out, folder), exist_ok=True)
            shutil.copy(file, os.path.join(out, dest))
            w = png_width(file)
            width = f' width="{w // 2}"' if w else ""
            return f'<img src="{raw}{dest}" alt="{alt}"{width}>'

        def fix(line):
            line = re.sub(r"!\[([^\]]*)\]\(\s*<?([^)\s>]+)>?\s*\)", image, line)
            return re.sub(r"(?<!!)\[((?:[^\]\\]|\\.)*)\]\(\s*<?([^)\s>]+)>?\s*\)",
                          lambda m: f"[{m.group(1)}]({target(lang, mid, m.group(2))})", line)

        text = re.sub(r"<!--.*?-->\n?", "", text, flags=re.S)
        lines, fence = [], False
        for line in text.split("\n"):
            if line.strip().startswith("```"):
                fence = not fence
                lines.append(line)
            else:
                lines.append(line if fence else fix(line))
        return "\n".join(lines)

    def contents(lang, heading):
        tree = []
        for l, group, module, page, _, _, title in entries:
            if l != lang:
                continue
            if not tree or tree[-1][0] != group:
                tree.append((group, []))
            mods = tree[-1][1]
            if not mods or mods[-1][0] is not module:
                mods.append((module, []))
            mods[-1][1].append((page, title))
        lines = []
        for group, mods in tree:
            lines.append(f"{heading} {group}\n" if heading else f"**{group}**\n")
            for module, pages in mods:
                lines.append(f"- [{pages[0][1]}]({names[(lang, module['id'], pages[0][0])]})")
                lines += [f"  - [{t}]({names[(lang, module['id'], p)]})" for p, t in pages[1:]]
            lines.append("")
        return "\n".join(lines)

    for lang, _, module, page, path, text, _ in entries:
        with open(os.path.join(out, names[(lang, module["id"], page)] + ".md"), "w", encoding="utf-8") as f:
            f.write(convert(lang, module, path, text))

    # Боковая панель у wiki одна на все страницы: содержания языков -- раскрывающимися списками.
    with open(os.path.join(out, "_Sidebar.md"), "w", encoding="utf-8") as f:
        for lang in langs:
            state = " open" if lang == langs[0] else ""
            f.write(f"<details{state}>\n<summary><b>{book.words(lang)['name']}</b></summary>\n\n"
                    f"[{TEXTS[lang]['start']}]({HOME[lang]})\n\n{contents(lang, '')}\n</details>\n\n")
    with open(os.path.join(out, "_Footer.md"), "w", encoding="utf-8") as f:
        f.write("  \n".join(f"*{TEXTS[lang]['note']}*" for lang in langs) + "\n")
    for lang in langs:
        say = TEXTS[lang]
        others = " · ".join(f"[{book.words(l)['name']}]({HOME[l]})" for l in langs if l != lang)
        site = args.site if lang == langs[0] else f"{args.site.rstrip('/')}/{lang}/"
        with open(os.path.join(out, HOME[lang] + ".md"), "w", encoding="utf-8") as f:
            f.write((f"{others}\n\n" if others else "") + f"# GGEasy\n\n{say['intro'].format(repo=args.repo)}\n\n"
                    + (f"{say['site']}: <{site}>.\n\n" if args.site else "")
                    + f"{say['forum'].format(repo=args.repo)}\n\n## {book.words(lang)['contents']}\n\n{contents(lang, '###')}")
    print("Wiki:", out, "языки:", ", ".join(langs), "страниц:", len(entries))


if __name__ == "__main__":
    main()
