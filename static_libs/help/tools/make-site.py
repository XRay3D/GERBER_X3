#!/usr/bin/env python3
"""Справка всех модулей сайтом: страница справки -- страница HTML (pandoc).

    make-site.py [--lang ru,en] [--book] [--repo владелец/репо] -o <каталог> <каталог doc/ или дерево>...

Слева на каждой странице -- содержание всей справки в порядке окна справки:
группы, модули, страницы. Ссылки help:<id>/<стр>#<якорь> и относительные
ведут на страницы сайта, якоря заголовков -- как на GitHub и в окне справки.
Снимки 2x показываются в натуральную величину. index.html ведёт на первую
страницу первого модуля; --book кладёт рядом book.html -- всю справку одной
страницей (make-book.py). Для GitHub Pages: каталог отдаётся как есть.

Языков может быть несколько: первый лежит в корне сайта, остальные -- в <язык>/,
и на каждой странице есть ссылка на неё же на другом языке.
"""
import argparse
import html
import importlib.util
import os
import re
import shutil
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True  # make-book.py импортируется: без __pycache__ в дереве

HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location("make_book", os.path.join(HERE, "make-book.py"))
book = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(book)

TEMPLATE = """<!DOCTYPE html>
<html lang="$lang$">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>$pagetitle$ — $site$</title>
<link rel="stylesheet" href="$root$site.css">
</head>
<body>
<nav id="side">
<p class="site"><a href="$root$index.html">$site$</a></p>
$if(switch)$<p class="langs">$switch$</p>$endif$
$nav$
<p class="extra">$extra$</p>
</nav>
<main>
$body$
</main>
</body>
</html>
"""


def page_html(page):
    return (page[:-3] if page.endswith(".md") else page) + ".html"


def first_heading(text):
    m = re.search(r"^#\s+(.*?)\s*#*\s*$", text, flags=re.M)
    return book.plain(m.group(1)) if m else ""


def rewrite(text, mid):
    """Ссылки страницы -- на страницы сайта; служебные комментарии -- прочь."""
    def target(link):
        if re.match(r"^(https?|mailto):", link):
            return link
        if link.startswith("help:"):
            path_part, _, frag = link[5:].lstrip("/").partition("#")
            mod, _, name = path_part.partition("/")
            return f"../{mod}/{page_html(name or 'index.md')}" + (f"#{frag}" if frag else "")
        path_part, _, frag = link.partition("#")
        if path_part.endswith(".md"):
            return page_html(path_part) + (f"#{frag}" if frag else "")
        return link

    def fix(line):
        line = re.sub(r"!\[([^\]]*)\]\(\s*<?([^)\s>]+)>?\s*\)",
                      lambda m: m.group(1) if m.group(2).endswith(".svg") else f"![{m.group(1)}]({target(m.group(2))})", line)
        return re.sub(r"(?<!!)\[((?:[^\]\\]|\\.)*)\]\(\s*<?([^)\s>]+)>?\s*\)",
                      lambda m: f"[{m.group(1)}]({target(m.group(2))})", line)

    text = re.sub(r"<!--.*?-->", "", text, flags=re.S)
    out, fence = [], False
    for line in text.split("\n"):
        if line.strip().startswith("```"):
            fence = not fence
        out.append(line if fence or line.strip().startswith("```") else fix(line))
    return "\n".join(out)


def build(args, lang, modules, out, langs):
    """Сайт на одном языке в каталоге out; langs -- {язык: путь от out до его сайта}."""
    say = book.words(lang)
    title = say["title"]
    os.makedirs(out, exist_ok=True)
    shutil.copy(os.path.join(HERE, "site.css"), os.path.join(out, "site.css"))

    # Страницы по порядку содержания: (группа, модуль, файл .md, путь, текст, заголовок).
    entries = []
    for module in book.ordered(modules, lang):
        group = book.localized(module.get("group"), lang)
        for page in book.pages_of(module, lang):
            path = book.page_file(module, page, lang)
            if not path:
                continue
            with open(path, encoding="utf-8") as f:
                text = f.read()
            entries.append((group, module, page, path, text, first_heading(text) or page))

    # Содержание: группа -> модуль (первая страница -- его заголовок) -> страницы.
    tree = []
    for group, module, page, _, _, heading in entries:
        if not tree or tree[-1][0] != group:
            tree.append((group, []))
        mods = tree[-1][1]
        if not mods or mods[-1][0] is not module:
            mods.append((module, []))
        mods[-1][1].append((page, heading))

    def nav(current):
        def link(module, page, heading):
            cls = ' class="current"' if (module["id"], page) == current else ""
            return f'<a{cls} href="../{module["id"]}/{page_html(page)}">{html.escape(heading)}</a>'
        s = ['<ul class="groups">']
        for group, mods in tree:
            s.append(f'<li class="group"><span>{html.escape(group)}</span><ul>')
            for module, pages in mods:
                s.append('<li class="module">' + link(module, *pages[0]))
                if len(pages) > 1:
                    s.append("<ul>" + "".join(f"<li>{link(module, *p)}</li>" for p in pages[1:]) + "</ul>")
                s.append("</li>")
            s.append("</ul></li>")
        s.append("</ul>")
        return "".join(s)

    # Та же страница на других языках: состав страниц у языков один.
    def switch(module, page):
        if len(langs) < 2:
            return ""
        return " · ".join(
            f"<b>{book.words(l)['name']}</b>" if l == lang else
            f'<a href="../{path}{module["id"]}/{page_html(page)}" lang="{l}" hreflang="{l}">{book.words(l)["name"]}</a>'
            for l, path in langs.items())

    extra = []
    if args.repo:
        url = f"https://github.com/{args.repo}"
        extra = [f'<a href="{url}">GitHub</a>', f'<a href="{url}/releases">{say["releases"]}</a>', f'<a href="{url}/wiki">Wiki</a>']
    if args.book:
        extra.append(f'<a href="../book.html">{say["book"]}</a>')

    with tempfile.TemporaryDirectory() as tmp:
        template = os.path.join(tmp, "page.html")
        with open(template, "w", encoding="utf-8") as f:
            f.write(TEMPLATE)
        lua = os.path.join(tmp, "hidpi.lua")
        with open(lua, "w", encoding="utf-8") as f:
            f.write(book.HIDPI)
        for group, module, page, path, text, heading in entries:
            mdir = os.path.join(out, module["id"])
            os.makedirs(mdir, exist_ok=True)
            images = os.path.join(os.path.dirname(path), "images")
            if os.path.isdir(images):
                shutil.copytree(images, os.path.join(mdir, "images"), dirs_exist_ok=True)
            md = os.path.join(tmp, "page.md")
            with open(md, "w", encoding="utf-8") as f:
                f.write(rewrite(text, module["id"]))
            # cwd -- каталог модуля: фильтр 2x читает снимки по относительному пути.
            subprocess.run(["pandoc", "-f", "gfm", md, "-t", "html5", "--standalone", "--template", template,
                            "--lua-filter", lua, "-o", os.path.join(mdir, page_html(page)),
                            "-M", f"pagetitle={heading}", "-V", f"site={title}", "-V", f"lang={lang}",
                            "-V", "root=../", "-V", f"nav={nav((module['id'], page))}",
                            "-V", f"switch={switch(module, page)}",
                            "-V", f"extra={' · '.join(extra)}"], check=True, cwd=mdir)
        first = entries[0]
        start = f"{first[1]['id']}/{page_html(first[2])}"
        with open(os.path.join(out, "index.html"), "w", encoding="utf-8") as f:
            f.write(f"<!DOCTYPE html><meta charset=\"utf-8\"><title>{html.escape(title)}</title>"
                    f"<meta http-equiv=\"refresh\" content=\"0; url={start}\"><a href=\"{start}\">{html.escape(title)}</a>\n")
    if args.book:
        subprocess.run([sys.executable, os.path.join(HERE, "make-book.py"), "--lang", lang,
                        "-o", os.path.join(out, "book.html"), *args.paths], check=True)
    print("Сайт:", out, "язык:", lang, "страниц:", len(entries))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("-o", "--output", required=True)
    ap.add_argument("--lang", default=book.FALLBACK, help="языки через запятую; первый -- в корне сайта, прочие -- в <язык>/")
    ap.add_argument("--book", action="store_true", help="положить рядом book.html одной страницей")
    ap.add_argument("--repo", help="владелец/репозиторий: ссылки на проект под содержанием")
    ap.add_argument("paths", nargs="+")
    args = ap.parse_args()

    modules = book.find_modules(args.paths)
    if not modules:
        sys.exit("no help modules found")
    langs = args.lang.split(",")
    home = {l: "" if l == langs[0] else l + "/" for l in langs}
    for lang in langs:
        up = "../" if home[lang] else ""
        build(args, lang, modules, os.path.join(os.path.abspath(args.output), home[lang]),
              {l: up + path for l, path in home.items()})


if __name__ == "__main__":
    main()
