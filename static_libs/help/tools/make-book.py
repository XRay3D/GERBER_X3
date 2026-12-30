#!/usr/bin/env python3
"""Справка всех модулей одной книгой: pandoc (gfm) -> HTML, из него PDF.

    make-book.py [--lang ru] [--title "..."] -o book.html|book.pdf <каталог doc/ или дерево>...

book.html -- один файл со снимками внутри, его можно и распечатать из браузера.
book.pdf -- через Chromium (как в KT_XXX), без него -- через xelatex.

Порядок -- как в содержании окна справки: группы по первому модулю, модули по
"order", страницы по "pages". Заголовки страниц сдвигаются на уровень вниз,
группы становятся частями книги. Ссылки help:<id>/<стр>#<якорь>, относительные
и на разделы своей страницы ведут внутрь книги; якоря -- как в окне справки
(GitHub), с приставкой модуля и страницы. Снимки 2x -- в натуральную величину,
но не шире полосы набора. Значки .svg в тексте заменяются подписью.
"""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

FALLBACK = "ru"
# Слова, которые в книгу и на сайт добавляют сами скрипты.
WORDS = {
    "ru": {"title": "Справка GGEasy", "contents": "Содержание", "releases": "Выпуски", "book": "Одной страницей", "name": "Русский"},
    "en": {"title": "GGEasy Help", "contents": "Contents", "releases": "Releases", "book": "Single page", "name": "English"},
}


def words(lang):
    return WORDS.get(lang, WORDS["en"])


def heading_anchor(title):
    """Как Help::headingAnchor: нижний регистр, пробел -> '-', прочие знаки выпадают."""
    out = []
    for c in title.lower():
        if c.isalnum() or c in "-_":
            out.append(c)
        elif c == " ":
            out.append("-")
    return "".join(out)


def plain(text):
    """Текст заголовка без разметки markdown (как его видит QTextDocument)."""
    text = re.sub(r"!\[([^\]]*)\]\([^)]*\)", r"\1", text)
    text = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", text)
    text = re.sub(r"<[^>]+>", "", text)
    # Черта внутри слова (common_gcode.js) -- не разметка.
    return re.sub(r"[*`]|(?<!\w)_|_(?!\w)", "", text).strip()


def find_modules(paths):
    roots = []
    for path in paths:
        if os.path.exists(os.path.join(path, "help.json")):
            roots.append(path)
            continue
        for dirpath, dirnames, filenames in os.walk(path):
            dirnames[:] = [d for d in dirnames if d not in (".git", "bin", "third_party", "build", "tests")]
            if "help.json" in filenames and os.path.basename(dirpath) == "doc":
                roots.append(dirpath)
    modules = {}
    for root in roots:
        with open(os.path.join(root, "help.json"), encoding="utf-8") as f:
            info = json.load(f)
        info["root"] = root
        modules[info["id"]] = info
    return modules


def localized(value, lang):
    if isinstance(value, dict):
        return value.get(lang) or value.get(FALLBACK) or next(iter(value.values()), "")
    return value or ""


def page_file(module, name, lang):
    for l in (lang, FALLBACK):
        path = os.path.join(module["root"], l, name)
        if os.path.exists(path):
            return path
    return None


def ordered(modules, lang):
    mods = sorted(modules.values(), key=lambda m: (m.get("order", 0), localized(m.get("title"), lang)))
    groups = []
    for m in mods:
        g = localized(m.get("group"), lang)
        if g not in groups:
            groups.append(g)
    return sorted(mods, key=lambda m: groups.index(localized(m.get("group"), lang)))


def pages_of(module, lang):
    pages = list(module.get("pages", []))
    for l in (lang, FALLBACK):
        d = os.path.join(module["root"], l)
        if os.path.isdir(d):
            for f in sorted(os.listdir(d)):
                if f.endswith(".md") and f not in pages:
                    pages.append(f)
    if "index.md" in pages:
        pages.remove("index.md")
        pages.insert(0, "index.md")
    return pages


def page_id(module_id, page):
    return f"{module_id}--{page[:-3] if page.endswith('.md') else page}"


def convert(module, page, path, text, shift):
    """Страница -> кусок книги: заголовки с явными якорями, ссылки внутрь книги."""
    mid = module["id"]
    pid = page_id(mid, page)
    base = os.path.dirname(path)
    used = {}
    out = []
    fence = False
    first = True

    def target(link):
        if re.match(r"^(https?|mailto):", link):
            return link
        if link.startswith("help:"):
            rest = link[5:].lstrip("/")
            path_part, _, frag = rest.partition("#")
            mod, _, name = path_part.partition("/")
            name = name or "index.md"
            return "#" + page_id(mod, name) + (("--" + frag) if frag else "")
        path_part, _, frag = link.partition("#")
        if not path_part:
            return "#" + pid + "--" + frag
        if path_part.endswith(".md"):
            return "#" + page_id(mid, os.path.normpath(path_part)) + (("--" + frag) if frag else "")
        return os.path.abspath(os.path.join(base, path_part))  # снимок

    def links(line):
        def image(m):
            alt, src = m.group(1), m.group(2)
            if src.endswith(".svg"):
                return alt
            return f"![{alt}]({target(src)})"
        line = re.sub(r"<img\b[^>]*?\bsrc=\"([^\"]+)\"[^>]*>",
                      lambda m: "" if m.group(1).endswith(".svg") else f"![]({target(m.group(1))})", line)
        line = re.sub(r"!\[([^\]]*)\]\(\s*<?([^)\s>]+)>?\s*\)", image, line)
        line = re.sub(r"(?<!!)\[((?:[^\]\\]|\\.)*)\]\(\s*<?([^)\s>]+)>?\s*\)",
                      lambda m: f"[{m.group(1)}]({target(m.group(2))})", line)
        return line

    text = re.sub(r"<!--.*?-->", "", text, flags=re.S)
    for line in text.split("\n"):
        if line.strip().startswith("```"):
            fence = not fence
            out.append(line)
            continue
        if fence:
            out.append(line)
            continue
        m = re.match(r"^(#{1,6})\s+(.*?)\s*#*\s*$", line)
        if m:
            level = len(m.group(1))
            title = plain(m.group(2))
            anchor = heading_anchor(title)
            n = used.get(anchor, 0)
            used[anchor] = n + 1
            if n:
                anchor += f"-{n}"
            ident = pid if first else f"{pid}--{anchor}"
            if first:
                # якорь начала страницы и якорь её первого заголовка -- одно место
                out.append(f'<span id="{pid}--{anchor}"></span>\n')
            first = False
            out.append(f"{'#' * min(6, level + shift)} {links(m.group(2))} {{#{ident}}}")
            continue
        out.append(links(line))
    return "\n".join(out) + "\n"


HIDPI = r"""
-- Снимки сняты с плотностью 2x (doc/tools): ширина на странице -- половина
-- пикселей PNG, чтобы окна были в натуральную величину, но чётче.
local function png_width(path)
  local f = io.open(path, "rb")
  if not f then return nil end
  local head = f:read(24)
  f:close()
  if not head or head:sub(2, 4) ~= "PNG" then return nil end
  local a, b, c, d = head:byte(17, 20)
  return ((a * 256 + b) * 256 + c) * 256 + d
end
function Image(img)
  if img.attributes.width then return nil end
  local w = png_width(img.src)
  if w then img.attributes.width = tostring(math.floor(w / 2)) .. "px" end
  return img
end
"""

HERE = os.path.dirname(os.path.abspath(__file__))


def chromium():
    # Сперва Chrome из пакета: голой сборке chromium (раннеры GitHub) Ubuntu не
    # даёт песочницы, и она падает на старте.
    for name in ("google-chrome-stable", "google-chrome", "chromium", "chromium-browser"):
        if shutil.which(name):
            return shutil.which(name)
    return None


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("-o", "--output", required=True)
    ap.add_argument("--lang", default=FALLBACK)
    ap.add_argument("--title", help="по умолчанию -- «Справка GGEasy» на языке книги")
    ap.add_argument("--keep", help="сохранить собранный markdown сюда")
    ap.add_argument("paths", nargs="+")
    args = ap.parse_args()
    args.title = args.title or words(args.lang)["title"]

    modules = find_modules(args.paths)
    if not modules:
        sys.exit("no help modules found")
    parts = []
    group = None
    for module in ordered(modules, args.lang):
        g = localized(module.get("group"), args.lang)
        if g and g != group:
            group = g
            parts.append(f"# {g} {{#group--{heading_anchor(g)} .unnumbered}}\n")
        for page in pages_of(module, args.lang):
            path = page_file(module, page, args.lang)
            if not path:
                continue
            with open(path, encoding="utf-8") as f:
                parts.append(convert(module, page, path, f.read(), 1 if group else 0))
    book = "\n".join(parts)

    with tempfile.TemporaryDirectory() as tmp:
        md = os.path.join(tmp, "book.md")
        with open(md, "w", encoding="utf-8") as f:
            f.write(book)
        if args.keep:
            shutil.copy(md, args.keep)
        lua = os.path.join(tmp, "hidpi.lua")
        with open(lua, "w", encoding="utf-8") as f:
            f.write(HIDPI)
        out = os.path.abspath(args.output)
        html = out if out.endswith(".html") else os.path.join(tmp, "book.html")
        subprocess.run(["pandoc", "-f", "gfm+attributes", md, "-t", "html5", "-o", html, "--standalone",
                        "--embed-resources", "--toc", "--toc-depth=3", "--lua-filter", lua,
                        "--css", os.path.join(HERE, "book.css"), "-M", f"title={args.title}",
                        "-M", f"lang={args.lang}", "-M", f"toc-title={words(args.lang)['contents']}"], check=True, cwd=tmp)
        if out.endswith(".pdf"):
            if chrome := chromium():
                # Закладки PDF -- из заголовков, ссылки внутри книги работают.
                run = subprocess.run([chrome, "--headless", "--disable-gpu", "--no-first-run",
                                      f"--user-data-dir={tmp}/profile", "--no-pdf-header-footer",
                                      "--generate-pdf-document-outline", f"--print-to-pdf={out}",
                                      "file://" + html], stderr=subprocess.PIPE, text=True)
                if run.returncode or not os.path.exists(out):
                    sys.exit(f"PDF: {chrome} завершился с кодом {run.returncode}\n{run.stderr}")
            elif shutil.which("xelatex"):
                subprocess.run(["pandoc", "-f", "gfm+attributes", md, "-o", out, "--pdf-engine=xelatex",
                                "--toc", "--toc-depth=3", "-V", "mainfont=DejaVu Serif",
                                "-V", "geometry:a4paper,margin=2cm", "-V", "colorlinks=true",
                                "-M", f"title={args.title}"], check=True, cwd=tmp)
            else:
                sys.exit("PDF: нужен chromium или xelatex; соберите .html и распечатайте его из браузера")
    print("Книга:", args.output)


if __name__ == "__main__":
    main()
