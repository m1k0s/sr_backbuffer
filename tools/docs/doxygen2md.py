#!/usr/bin/env python3
"""Generates the wiki: Markdown pages from the public headers' Doxygen comments, and the guides.

Usage: tools/docs/doxygen2md.py OUT_DIR [--xml DIR] [--source-link TEMPLATE]

Runs Doxygen on lib/backbuffer/backbuffer.dox for its XML (or reads the XML in --xml) and
writes to OUT_DIR, a checkout of the repository's wiki:
  Home.md                Every header and its topics, and the licence.
  <header>.md            A header's @file block. A header without Doxygen groups also gets its
                         declarations here.
  <group title>.md       A Doxygen group (@defgroup): its introduction, a summary and every
                         declaration in source order.
  <guide title>.md       A guide (GUIDES), Markdown in docs/, with its links to files in the
                         repository made links to the source, its images shown from there, and
                         links to a header (sr_3d.h) or its group (sr_3d.h#Picking) to its page.
  Index.md, _Sidebar.md  Every symbol A to Z, and the navigation.
Pages that an earlier run wrote and this one doesn't are deleted. Other files are left alone.
Fails on Doxygen's warnings, on a header that mixes grouped and ungrouped declarations and on a
guide's link to a file or a heading that doesn't exist.
Links to the source, and the guides' images, name the commit checked out on the host that
OUT_DIR's origin is on, or on GitHub when OUT_DIR isn't a clone of a wiki (--source-link gives
another link, with {commit}, {path} and {line}). Standard library only.
"""

import argparse
import os
import re
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DOX = os.path.join(REPO, "lib", "backbuffer", "backbuffer.dox")
TOOL = "tools/docs/doxygen2md.py"
# The headers in the order Home and the sidebar list them; any other comes after, A to Z.
HEADER_ORDER = ["sr_backbuffer.h", "sr_3d.h", "sr_3d_scene.h", "sr_assets.h", "nuklear_backbuffer.h", "sr_esp32.h", "sr_esp32_board.h",
                "app.h", "platform.h"]
# The interface between an app and a platform, listed after the libraries under a heading.
APP_HEADERS = {"app.h", "platform.h"}
APP_HEADING = "Writing an app"
# Markdown, under the heading.
APP_INTRODUCTION = ("An app in this repository's `apps/` implements [`app.h`](app) and calls "
                    "[`platform.h`](platform) for what each platform provides. They work only "
                    "within the repository's build.")
# Pages written by hand, in the order Home and the sidebar list them, under a heading. A guide's
# first line is its title, and its first paragraph's first sentence lists it.
GUIDES = ["docs/esp32.md", "docs/profiling.md", "docs/live_profiling.md", "docs/scripting.md"]
GUIDES_HEADING = "Guides"
# The folders the headers are in.
HEADER_FOLDERS = ["lib/backbuffer", "lib/sr_3d", "lib/sr_3d_scene", "lib/sr_assets", "lib/nuklear", "platforms/common",
                  "platforms/esp32/lib/sr_esp32", "platforms/esp32/lib/sr_esp32_board"]
# The prefixes of the symbols the text links where Doxygen didn't.
LINKED_PREFIXES = ("sr_", "nk_", "app_", "platform_")
GITHUB_SOURCE_LINK = "https://github.com/m1k0s/sr_backbuffer/blob/{commit}/{path}#L{line}"
GITEA_SOURCE_LINK = "{host}/src/commit/{{commit}}/{{path}}#L{{line}}"
# Doxygen settings over backbuffer.dox's: XML only, into a folder of the script's.
OVERRIDES = ["GENERATE_XML=YES", "GENERATE_HTML=NO", "HAVE_DOT=NO", "QUIET=YES", "XML_OUTPUT=xml",
             "WARN_LOGFILE="]
# An initialiser short enough to show in a #define's declaration.
MAX_MACRO_VALUE = 70

BLOCK_TAGS = {"parameterlist", "simplesect", "programlisting", "itemizedlist", "orderedlist",
              "variablelist", "xrefsect", "table", "verbatim", "heading", "blockquote"}
SUMMARY_KINDS = [("Types", {"struct", "union", "enum", "typedef"}), ("Functions", {"function"}),
                 ("Macros", {"define"}), ("Variables", {"variable"})]
IDENTIFIER = re.compile(r"[A-Za-z_][A-Za-z0-9_]*")


# ---------------------------------------------------------------------------------------------
# Markdown helpers.

def slugify(text):
    """The anchor Gitea and GitHub give a heading."""
    text = re.sub(r"\s+", " ", text).strip().lower()
    text = re.sub(r"[^\w\- ]", "", text)
    return text.replace(" ", "-")


def escape(text):
    text = text.replace("\\", "\\\\").replace("*", "\\*").replace("`", "\\`")
    text = text.replace("[", "\\[").replace("]", "\\]").replace("<", "&lt;").replace(">", "&gt;")
    return re.sub(r"(?<![A-Za-z0-9])_|_(?![A-Za-z0-9])", r"\\_", text)


def code_span(text):
    text = re.sub(r"\s+", " ", text).strip()
    if not text:
        return ""
    fence = "``" if "`" in text else "`"
    return f"{fence}{text}{fence}"


def page_file(name):
    """A page's file name (without .md) and the target of a link to it."""
    return re.sub(r"[^\w.\-]", "", name.replace(" ", "-"))


def indent(text, prefix):
    return "\n".join(prefix + line if line else line for line in text.split("\n"))


def pointer_style(code):
    """Doxygen's 'type *name' as the headers write it: 'type* name'."""
    return re.sub(r" (\*+)(?=[A-Za-z_(])", r"\1 ", code).replace("*)", "*)")


# ---------------------------------------------------------------------------------------------
# The model: pages and the entries on them.

class Entry:
    """A declaration documented on a page: a member (function, macro, typedef, enum, variable)
    or a struct or union."""

    def __init__(self, kind, name, element, header, line, compound=False):
        self.kind = kind
        self.name = name
        self.element = element
        self.header = header
        self.line = line
        self.compound = compound
        self.page = None
        self.anchor = None


class Page:
    def __init__(self, title, header, intro=None, brief=None):
        self.title = title
        self.file = page_file(title)
        self.header = header        # The header's file name: the page's source.
        self.intro = intro          # The detaileddescription to open with.
        self.brief = brief          # The briefdescription to open with, and to list it by.
        self.line = 1               # Where in the header it starts.
        self.entries = []
        self.anchors = set()

    def add(self, entry):
        anchor = base = slugify(entry.name)
        n = 0
        while anchor in self.anchors:
            n += 1
            anchor = f"{base}-{n}"
        self.anchors.add(anchor)
        entry.page = self
        entry.anchor = anchor
        self.entries.append(entry)


class Guide:
    """A page written by hand in Markdown (GUIDES)."""

    def __init__(self, path):
        self.path = path
        with open(os.path.join(REPO, path), encoding="utf-8") as f:
            first, self.body = f.read().split("\n", 1)
        if not first.startswith("# "):
            sys.exit(f"{path}: its first line isn't a title (# ...)")
        self.title = first[2:].strip()
        self.file = page_file(self.title)
        paragraph = " ".join(self.body.strip().split("\n\n")[0].split())
        self.brief = re.match(r".*?[.!?](?=\s|$)|.*", paragraph).group(0)


class Converter:
    def __init__(self, xml_dir, source_link, commit):
        self.xml = xml_dir
        self.source_link = source_link
        self.commit = commit
        self.headers = {}       # File name: {"path", "brief", "detail", "page", "groups"}
        self.pages = []         # Every page but Home, Index and the sidebar.
        self.groups = []        # The group pages.
        self.guides = [Guide(path) for path in GUIDES]
        self.refs = {}          # Doxygen id: Entry, for links.
        self.names = {}         # Symbol name: Entry, for the links Doxygen doesn't make.
        self.page = None        # The page being written, so links to it stay on it.
        self.entry = None       # The entry being written, which doesn't link to itself.
        self.unknown = set()
        self.typedef_aliases = []   # (Doxygen id, name) of typedefs documented with their struct.
        self.sources = {}           # Header path: its lines.

    # ---- Reading ----

    def load(self, refid):
        return ET.parse(os.path.join(self.xml, refid + ".xml")).getroot().find("compounddef")

    def header_path(self, name):
        for folder in HEADER_FOLDERS:
            path = os.path.join(folder, name)
            if os.path.exists(os.path.join(REPO, path)):
                return path
        sys.exit(f"{name}: not in any of {HEADER_FOLDERS}")

    def read(self):
        index = ET.parse(os.path.join(self.xml, "index.xml")).getroot()
        compounds = [(c.get("refid"), c.get("kind")) for c in index.findall("compound")]
        files = [self.load(r) for r, k in compounds if k == "file"]
        groups = [self.load(r) for r, k in compounds if k == "group"]
        records = {r: self.load(r) for r, k in compounds if k in ("struct", "union")}

        for f in files:
            name = f.findtext("compoundname")
            grouped = f.find("sectiondef/member") is not None
            own = f.find("sectiondef/memberdef") is not None
            if grouped and own:
                sys.exit(f"{name}: some declarations are in Doxygen groups and some aren't: put each "
                         "in a group (@addtogroup)")
            self.headers[name] = {"path": self.header_path(name), "compound": f, "groups": []}

        typedef_names = {r.findtext("compoundname") for r in records.values()}
        placed = set()

        # A page per group, in the order the groups first appear in their header.
        group_pages = []
        for g in groups:
            entries = []
            for m in g.iter("memberdef"):
                entries.extend(self.member_entries(m, typedef_names))
            for inner in g.findall("innerclass"):
                entries.append(self.record_entry(records[inner.get("refid")]))
                placed.add(inner.get("refid"))
            if not entries:
                continue
            files = {e.header for e in entries}
            if len(files) != 1:
                sys.exit(f"group {g.findtext('compoundname')}: declarations in {sorted(files)}")
            page = Page(g.findtext("title"), files.pop(), g.find("detaileddescription"),
                        g.find("briefdescription"))
            # The XML doesn't say where a group is defined: its @defgroup line.
            defgroup = re.compile(r"[@\\]defgroup\s+" + re.escape(g.findtext("compoundname")) + r"\b")
            lines = self.source_lines(page.header, 1)
            page.line = next((n + 1 for n, l in enumerate(lines) if defgroup.search(l)), entries[0].line)
            for e in sorted(entries, key=lambda e: e.line):
                page.add(e)
            group_pages.append(page)
        group_pages.sort(key=lambda p: (self.header_rank(p.header), p.line))

        titles = {}
        for page in group_pages:
            if page.file in titles:
                sys.exit(f"two groups are titled {page.title!r}: page names must differ")
            titles[page.file] = page
            self.headers[page.header]["groups"].append(page)

        # A page per header, holding its @file block and any declarations not in a group.
        for name in sorted(self.headers, key=self.header_rank):
            h = self.headers[name]
            f = h["compound"]
            page = Page(name, name, f.find("detaileddescription"), f.find("briefdescription"))
            page.file = page_file(os.path.splitext(name)[0])
            if page.file in titles:
                sys.exit(f"a group is titled as the page of {name}")
            entries = []
            for m in f.iter("memberdef"):
                entries.extend(self.member_entries(m, typedef_names))
            for inner in f.findall("innerclass"):
                if inner.get("refid") not in placed:
                    entries.append(self.record_entry(records[inner.get("refid")]))
            for e in sorted(entries, key=lambda e: e.line):
                page.add(e)
            h["page"] = page
            self.pages.append(page)
            self.pages.extend(h["groups"])
        self.groups = group_pages

        # Without case, as some file systems have it.
        taken = {page.file.lower() for page in self.pages} | {"home", "index", "_sidebar"}
        for guide in self.guides:
            if guide.file.lower() in taken:
                sys.exit(f"{guide.path}: another page is titled {guide.title!r}")
            taken.add(guide.file.lower())

        # Typedefs of a struct link to the struct.
        for m_id, name in self.typedef_aliases:
            if name in self.names:
                self.refs[m_id] = self.names[name]

    def header_rank(self, name):
        return (HEADER_ORDER.index(name), "") if name in HEADER_ORDER else (len(HEADER_ORDER), name)

    def location(self, element):
        loc = element.find("location")
        return os.path.basename(loc.get("file")), int(loc.get("line"))

    def member_entries(self, m, typedef_names):
        kind = m.get("kind")
        name = m.findtext("name")
        if kind == "typedef" and name in typedef_names:
            # typedef struct {...} name: documented with the struct.
            self.typedef_aliases.append((m.get("id"), name))
            return []
        header, line = self.location(m)
        entry = Entry(kind, name, m, header, line)
        self.refs[m.get("id")] = entry
        for value in m.findall("enumvalue"):
            self.refs[value.get("id")] = entry
            self.names.setdefault(value.findtext("name"), entry)
        self.names[name] = entry
        return [entry]

    def record_entry(self, c):
        name = c.findtext("compoundname")
        header, line = self.location(c)
        entry = Entry(c.get("kind"), name, c, header, line, compound=True)
        self.refs[c.get("id")] = entry
        for m in c.iter("memberdef"):
            self.refs[m.get("id")] = entry
        self.names[name] = entry
        return entry

    # ---- Links ----

    def source_url(self, header, line):
        return self.source_link.format(commit=self.commit, path=self.headers[header]["path"], line=line)

    def file_url(self, path):
        """A link to a file of the repository, rather than to a line of it."""
        return self.source_link.format(commit=self.commit, path=path, line=1).partition("#")[0]

    def image_url(self, path):
        """An image of the repository itself, rather than the page that shows it."""
        # GitHub's pages are at /blob/COMMIT/ and Gitea's at /src/commit/COMMIT/.
        return re.sub(r"/(?:blob|src(?=/commit))/", "/raw/", self.file_url(path), count=1)

    def link(self, entry, text):
        if entry is self.entry:
            return code_span(text)
        target = f"#{entry.anchor}" if entry.page is self.page else f"{entry.page.file}#{entry.anchor}"
        return f"[{code_span(text)}]({target})"

    def text(self, text):
        """Plain text, with the symbols Doxygen didn't link linked."""
        out = []
        pos = 0
        for m in IDENTIFIER.finditer(text):
            entry = self.names.get(m.group(0))
            if entry is None or not m.group(0).lower().startswith(LINKED_PREFIXES):
                continue
            out.append(escape(text[pos:m.start()]))
            name = m.group(0)
            end = m.end()
            if text.startswith("()", end):
                name += "()"
                end += 2
            out.append(self.link(entry, name))
            pos = end
        out.append(escape(text[pos:]))
        return "".join(out)

    # ---- Descriptions ----

    def inline(self, e, parts=None):
        """The inline content of e, its own text and its children's, as a list of Markdown."""
        parts = [] if parts is None else parts
        if e.text:
            parts.append(self.text(e.text))
        for c in e:
            self.inline_child(c, parts)
            self.tail(c, parts)
        return parts

    def tail(self, c, parts):
        """The text after an element; a link to a function took its "()"."""
        if not c.tail:
            return
        text = c.tail
        if c.tag == "ref" and text.startswith("()") and c.get("refid") in self.refs:
            text = text[2:]
        parts.append(self.text(text))

    def inline_child(self, c, parts):
        tag = c.tag
        if tag == "ref":
            name = "".join(c.itertext())
            entry = self.refs.get(c.get("refid"))
            if entry is None:
                parts.append(code_span(name))
                return
            if c.tail and c.tail.startswith("()"):
                name += "()"
            parts.append(self.link(entry, name))
        elif tag in ("bold", "emphasis"):
            mark = "**" if tag == "bold" else "*"
            inner = "".join(self.inline(c)).strip()
            parts.append(f"{mark}{inner}{mark}" if inner else "")
        elif tag == "computeroutput":
            parts.append(code_span("".join(c.itertext())))
        elif tag == "ulink":
            parts.append(f"[{''.join(self.inline(c)).strip()}]({c.get('url')})")
        elif tag == "linebreak":
            parts.append("\x00BR\x00")
        elif tag == "sp":
            parts.append(" ")
        elif tag == "anchor":
            pass
        else:
            if tag not in self.unknown:
                self.unknown.add(tag)
                print(f"warning: <{tag}> rendered as plain text", file=sys.stderr)
            self.inline(c, parts)

    @staticmethod
    def finish(parts):
        text = re.sub(r"\s+", " ", "".join(parts)).strip()
        text = text.replace(" \x00BR\x00 ", "\x00BR\x00").replace("\x00BR\x00", "\\\n")
        if re.match(r">|(#+|[+\-]|\d+[.)])(\s|$)", text):
            text = "\\" + text
        return text

    def blocks(self, e, lead=None):
        """The blocks of a description (or of a list item, a parameter's...) as Markdown blocks.
        lead is inline Markdown that starts the first paragraph: the brief description."""
        out = []
        pending = [lead + " "] if lead else []
        children = list(e) if e is not None else []
        for child in children:
            if child.tag == "para":
                parts = pending
                pending = []
                if child.text:
                    parts.append(self.text(child.text))
                for c in child:
                    if c.tag in BLOCK_TAGS:
                        if self.finish(parts):
                            out.append(self.finish(parts))
                        parts = []
                        out.append(self.block(c))
                    else:
                        self.inline_child(c, parts)
                    self.tail(c, parts)
                if self.finish(parts):
                    out.append(self.finish(parts))
            elif child.tag in BLOCK_TAGS:
                out.append(self.block(child))
            elif child.tag not in ("title",):
                parts = self.inline(child)
                if self.finish(parts):
                    out.append(self.finish(parts))
        if pending and self.finish(pending):
            out.insert(0, self.finish(pending))
        return [b for b in out if b]

    def item(self, marker, blocks):
        """A list item: the first block after the marker, the rest indented under it."""
        if not blocks:
            return marker.rstrip()
        pad = " " * len(marker)
        text = marker + indent(blocks[0], pad)[len(pad):]
        for b in blocks[1:]:
            text += "\n" + indent(b, pad)
        return text

    def block(self, e):
        tag = e.tag
        if tag == "programlisting":
            lines = ["".join(self.code_text(line)) for line in e.findall("codeline")]
            return "```c\n" + "\n".join(lines).rstrip() + "\n```"
        if tag == "verbatim":
            return "```\n" + (e.text or "").strip("\n") + "\n```"
        if tag in ("itemizedlist", "orderedlist"):
            items = []
            for n, li in enumerate(e.findall("listitem")):
                marker = f"{n + 1}. " if tag == "orderedlist" else "- "
                items.append(self.item(marker, self.blocks(li)))
            return "\n".join(items)
        if tag == "parameterlist":
            title = {"param": "Parameters", "retval": "Return values", "exception": "Exceptions",
                     "templateparam": "Template parameters"}.get(e.get("kind"), "Parameters")
            items = []
            for pi in e.findall("parameteritem"):
                names = []
                for pn in pi.findall("parameternamelist/parametername"):
                    d = pn.get("direction")
                    names.append(code_span("".join(pn.itertext())) + (f" ({d})" if d else ""))
                blocks = self.blocks(pi.find("parameterdescription"))
                if blocks:
                    blocks[0] = f"{', '.join(names)}: {blocks[0]}"
                else:
                    blocks = [", ".join(names)]
                items.append(self.item("- ", blocks))
            return f"**{title}**\n\n" + "\n".join(items)
        if tag == "simplesect":
            kind = e.get("kind")
            label = {"return": "Returns", "see": "See also", "note": "Note", "warning": "Warning",
                     "pre": "Precondition", "post": "Postcondition", "since": "Since",
                     "attention": "Attention", "remark": "Remark", "par": None}.get(kind, kind.title())
            if label is None:
                label = "".join(e.find("title").itertext()) if e.find("title") is not None else ""
            blocks = self.blocks(e)
            first = blocks[0] if blocks else ""
            return "\n\n".join([f"**{label}:** {first}"] + blocks[1:])
        if tag == "xrefsect":
            blocks = self.blocks(e.find("xrefdescription"))
            first = blocks[0] if blocks else ""
            return "\n\n".join([f"**{e.findtext('xreftitle')}:** {first}"] + blocks[1:])
        if tag == "variablelist":
            items = []
            entries = list(e)
            for term, li in zip(entries[0::2], entries[1::2]):
                head = "**" + self.finish(self.inline(term.find("term"))) + "**"
                blocks = self.blocks(li)
                blocks[0:1] = [head + (": " + blocks[0] if blocks else "")]
                items.append(self.item("- ", blocks))
            return "\n".join(items)
        if tag == "heading":
            return "#" * (int(e.get("level", "2")) + 2) + " " + self.finish(self.inline(e))
        if tag == "blockquote":
            return indent("\n\n".join(self.blocks(e)), "> ")
        if tag == "table":
            rows = []
            for row in e.findall("row"):
                cells = [self.finish(self.inline(entry)).replace("|", "\\|") for entry in row.findall("entry")]
                rows.append("| " + " | ".join(cells) + " |")
                if len(rows) == 1:
                    rows.append("|" + "---|" * len(cells))
            return "\n".join(rows)
        return self.finish(self.inline(e))

    def code_text(self, e, parts=None):
        parts = [] if parts is None else parts
        if e.text:
            parts.append(e.text)
        for c in e:
            if c.tag == "sp":
                parts.append(" ")
            else:
                self.code_text(c, parts)
            if c.tail:
                parts.append(c.tail)
        return parts

    def description(self, element):
        """A declaration's brief and detailed descriptions, the brief opening the first
        paragraph as it does in the comment."""
        brief = self.finish(self.inline(element.find("briefdescription/para"))) \
            if element.find("briefdescription/para") is not None else ""
        return self.blocks(element.find("detaileddescription"), brief)

    def brief(self, element):
        para = element.find("briefdescription/para")
        return self.finish(self.inline(para)) if para is not None else ""

    # ---- Declarations ----

    def source_lines(self, header, line):
        path = os.path.join(REPO, self.headers[header]["path"])
        if path not in self.sources:
            with open(path, encoding="utf-8") as f:
                self.sources[path] = f.read().split("\n")
        return self.sources[path][line - 1:]

    def declaration(self, entry):
        """The declaration as the header writes it."""
        m = entry.element
        if entry.kind == "define":
            params = [p.findtext("defname") for p in m.findall("param") if p.findtext("defname")]
            head = "#define " + entry.name + (f"({', '.join(params)})" if m.find("param") is not None else "")
            value = "".join(m.find("initializer").itertext()) if m.find("initializer") is not None else ""
            # A macro defined in several #if branches shows none: Doxygen read only one.
            source = "\n".join(self.source_lines(entry.header, 1))
            branches = len(re.findall(r"^\s*#\s*define\s+" + re.escape(entry.name) + r"\b", source, re.M))
            if value and "\n" not in value and len(value) <= MAX_MACRO_VALUE and branches == 1:
                head += " " + value
            return head
        if entry.kind in ("function", "typedef", "variable"):
            lines = self.source_lines(entry.header, entry.line)
            text = []
            for line in lines[:12]:
                line = re.sub(r"\s*///<.*$", "", line).rstrip()
                if line.strip() in ("{", ""):
                    break
                text.append(line)
                if line.endswith(";") or line.endswith("{"):
                    break
            code = "\n".join(text).rstrip("{").rstrip()
            if not code.endswith(";"):
                code += ";"
            if entry.name in code:
                return code
            # Not where Doxygen says (a macro made it): Doxygen's own.
            return pointer_style(f"{m.findtext('definition')}{m.findtext('argsstring') or ''};")
        return None

    def members(self, entry):
        """A struct's members, or an enum's values, as a list."""
        items = []
        if entry.compound:
            for m in entry.element.iter("memberdef"):
                if m.get("kind") != "variable":
                    continue
                decl = "".join(m.find("type").itertext()) + " " + m.findtext("name") + (m.findtext("argsstring") or "")
                decl = pointer_style(decl.replace(" *", "*").replace("* ", "* ").strip())
                desc = self.description(m)
                items.append(self.item("- ", [code_span(decl) + (": " + desc[0] if desc else "")] + desc[1:]))
            return "**Members**\n\n" + "\n".join(items) if items else ""
        if entry.kind == "enum":
            for v in entry.element.findall("enumvalue"):
                init = v.findtext("initializer") or ""
                name = code_span(v.findtext("name") + (" " + init.strip() if init else ""))
                desc = self.description(v)
                items.append(self.item("- ", [name + (": " + desc[0] if desc else "")] + desc[1:]))
            return "**Values**\n\n" + "\n".join(items) if items else ""
        return ""

    # ---- Pages ----

    def generated(self, page):
        h = self.headers[page.header]
        url = self.source_url(page.header, page.line)
        return (f"> Generated from [`{h['path']}`]({url}) at `{self.commit[:8]}` by `{TOOL}`. "
                f"[sr_backbuffer](Home)")

    def summary(self, page):
        out = []
        for title, kinds in SUMMARY_KINDS:
            items = []
            for e in page.entries:
                if e.kind not in kinds:
                    continue
                name = e.name + ("()" if e.kind == "function" else "")
                brief = self.brief(e.element)
                items.append(f"- [{code_span(name)}](#{e.anchor})" + (f": {brief}" if brief else ""))
            if items:
                out.append(f"### {title}\n\n" + "\n".join(items))
        return out

    def render_entry(self, entry):
        self.entry = entry
        parts = [f"### {entry.name}"]
        decl = self.declaration(entry)
        if decl:
            parts.append("```c\n" + decl + "\n```")
        parts.extend(self.description(entry.element))
        members = self.members(entry)
        if members:
            parts.append(members)
        parts.append(f"[{entry.header} line {entry.line}]({self.source_url(entry.header, entry.line)})")
        self.entry = None
        return "\n\n".join(parts)

    def render_page(self, page):
        self.page = page
        parts = [f"# {page.title}", self.generated(page)]
        lead = self.finish(self.inline(page.brief.find("para"))) if page.brief.find("para") is not None else ""
        parts.extend(self.blocks(page.intro, lead))
        h = self.headers[page.header]
        if page is h["page"] and h["groups"]:
            items = [f"- [{g.title}]({g.file}): {self.brief_of(g)}" for g in h["groups"]]
            parts.append("## Topics\n\n" + "\n".join(items))
        if page.entries:
            parts.append("## Summary")
            parts.extend(self.summary(page))
            parts.append("## Details")
            parts.extend(self.render_entry(e) for e in page.entries)
        self.page = None
        return "\n\n".join(parts) + "\n"

    def render_guide(self, guide):
        """The guide as it is in the repository, but for its links."""
        # Outside code blocks, whose lines can look like headings and links.
        blocks = re.split(r"(^```.*?^```$)", guide.body, flags=re.M | re.S)
        anchors = {slugify(h) for block in blocks[0::2] for h in re.findall(r"^#+ (.+)$", block, re.M)}

        groups = {h["path"]: {g.file for g in h["groups"]} for h in self.headers.values()}
        header_pages = {h["path"]: h["page"].file for h in self.headers.values()}

        def link(m):
            image, target = m.groups()
            if re.match(r"[a-z]+:", target):
                return m.group(0)
            path, _, anchor = target.partition("#")
            if not path:
                if anchor not in anchors:
                    sys.exit(f"{guide.path}: no heading for the link to #{anchor}")
                return m.group(0)
            path = os.path.normpath(os.path.join(os.path.dirname(guide.path), path))
            if not os.path.exists(os.path.join(REPO, path)):
                sys.exit(f"{guide.path}: links to {path}, which doesn't exist")
            if image:
                return f"{image}]({self.image_url(path)})"
            if anchor and path in groups:
                if anchor not in groups[path]:
                    sys.exit(f"{guide.path}: {path} has no group whose page is {anchor}")
                return f"]({anchor})"
            if path in header_pages:
                return f"]({header_pages[path]})"
            return f"]({self.file_url(path)}{'#' + anchor if anchor else ''})"

        blocks[0::2] = [re.sub(r"(!\[[^\]]*)?\]\(([^)\s]+)\)", link, block) for block in blocks[0::2]]
        note = (f"> Generated from [`{guide.path}`]({self.file_url(guide.path)}) at `{self.commit[:8]}` by "
                f"`{TOOL}`. [sr_backbuffer](Home)")
        return f"# {guide.title}\n\n{note}\n\n" + "".join(blocks).strip() + "\n"

    def brief_of(self, page):
        para = page.brief.find("para") if page.brief is not None else None
        return self.finish(self.inline(para)) if para is not None else ""

    def render_home(self):
        parts = ["# sr_backbuffer",
                 f"> Generated from the headers at `{self.commit[:8]}` by `{TOOL}`: regenerate the pages "
                 "rather than edit them, or the next run will overwrite the edits.",
                 "The API of sr_backbuffer's libraries, from the Doxygen comments in their headers. Each "
                 "page links to the lines it came from. Every symbol is in the [Index](Index).",
                 f"## {GUIDES_HEADING}\n\n" + "\n".join(f"- [{g.title}]({g.file}): {g.brief}" for g in self.guides)]
        for name in sorted(self.headers, key=self.header_rank):
            h = self.headers[name]
            if name in APP_HEADERS and not any(p.startswith(f"# {APP_HEADING}") for p in parts):
                parts.append(f"# {APP_HEADING}\n\n{APP_INTRODUCTION}")
            lines = [f"## [{name}]({h['page'].file})", self.brief_of(h["page"])]
            if h["groups"]:
                lines.append("\n".join(f"- [{g.title}]({g.file}): {self.brief_of(g)}" for g in h["groups"]))
            parts.append("\n\n".join(l for l in lines if l))
        with open(os.path.join(REPO, "LICENSE"), encoding="utf-8") as f:
            licence = f.read().strip()
        parts.append("# Licence\n\n```\n" + licence + "\n```")
        return "\n\n".join(parts) + "\n"

    def render_sidebar(self):
        lines = ["**[sr_backbuffer](Home)**", "", "- [Index](Index)", "", f"*{GUIDES_HEADING}*", ""]
        lines += [f"- [{g.title}]({g.file})" for g in self.guides]
        for name in sorted(self.headers, key=self.header_rank):
            h = self.headers[name]
            if name in APP_HEADERS and f"*{APP_HEADING}*" not in lines:
                lines += ["", f"*{APP_HEADING}*"]
            lines += ["", f"**[{name}]({h['page'].file})**"]
            if h["groups"]:
                lines.append("")
                lines += [f"- [{g.title}]({g.file})" for g in h["groups"]]
        lines += ["", f"<!-- Generated by {TOOL}. -->"]
        return "\n".join(lines) + "\n"

    def render_index(self):
        entries = [e for p in self.pages for e in p.entries]
        entries.sort(key=lambda e: (e.name.lower().lstrip("_"), e.name))
        rows = ["| Name | Kind | Page |", "|---|---|---|"]
        for e in entries:
            name = e.name + ("()" if e.kind == "function" else "")
            rows.append(f"| [{code_span(name)}]({e.page.file}#{e.anchor}) | {e.kind} | "
                        f"[{e.page.title}]({e.page.file}) |")
        return "\n\n".join(["# Index", f"> Generated by `{TOOL}`. [sr_backbuffer](Home)",
                            f"Every symbol of the headers, A to Z: {len(entries)} of them.", "\n".join(rows)]) + "\n"

    def write(self, out):
        os.makedirs(out, exist_ok=True)
        written = {}
        written["Home"] = self.render_home()
        written["_Sidebar"] = self.render_sidebar()
        written["Index"] = self.render_index()
        for page in self.pages:
            written[page.file] = self.render_page(page)
        for guide in self.guides:
            written[guide.file] = self.render_guide(guide)
        for name, text in written.items():
            path = os.path.join(out, name + ".md")
            old = None
            if os.path.exists(path):
                with open(path, encoding="utf-8") as f:
                    old = f.read()
            if old != text:
                with open(path, "w", encoding="utf-8") as f:
                    f.write(text)
        removed = []
        for name in sorted(os.listdir(out)):
            if name.endswith(".md") and name[:-3] not in written:
                path = os.path.join(out, name)
                with open(path, encoding="utf-8", errors="replace") as f:
                    if TOOL in f.read(4096):
                        os.remove(path)
                        removed.append(name)
        return len(written), removed


def run_doxygen(folder):
    with open(DOX, encoding="utf-8") as f:
        config = f.read()
    config += "\n" + "\n".join(OVERRIDES + [f"OUTPUT_DIRECTORY={folder}"]) + "\n"
    result = subprocess.run(["doxygen", "-"], input=config, text=True, cwd=os.path.dirname(DOX),
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    # Tags backbuffer.dox has and an older Doxygen doesn't know aren't the comments' fault.
    lines = result.stderr.strip().split("\n") if result.stderr.strip() else []
    for line in lines:
        if re.search(r"ignoring (unsupported|obsolete) tag", line):
            print("note: " + line, file=sys.stderr)
    warnings = "\n".join(l for l in lines if not re.search(r"ignoring (unsupported|obsolete) tag", l))
    if result.returncode != 0 or warnings:
        print(warnings or f"doxygen failed ({result.returncode})", file=sys.stderr)
        sys.exit("doxygen: fix the warnings above")
    return os.path.join(folder, "xml")


def head_commit():
    commit = subprocess.run(["git", "rev-parse", "HEAD"], cwd=REPO, capture_output=True, text=True,
                            check=True).stdout.strip()
    dirty = subprocess.run(["git", "status", "--porcelain", "--"] + HEADER_FOLDERS + GUIDES, cwd=REPO, capture_output=True,
                           text=True, check=True).stdout.strip()
    if dirty:
        print("warning: the headers or guides have uncommitted changes: the pages link to HEAD",
              file=sys.stderr)
    return commit


def wiki_source_link(out):
    """The link to a line of the source on the host of the wiki that out is a clone of."""
    # Fails when out doesn't exist or has no origin; a folder within the repository has its origin.
    url = subprocess.run(["git", "-C", out, "remote", "get-url", "origin"], capture_output=True,
                         text=True).stdout.strip()
    # ssh://git@host:2222/owner/name.wiki.git or git@host:owner/name.wiki.git: the local Gitea's
    # web UI is on port 3000 (tools/ci). An https:// URL is the web UI's own.
    m = re.match(r"(?:[a-z]+://)?(?:[^@/]+@)?([^:/]+)(?::\d+)?[:/](.+)\.wiki(?:\.git)?$", url)
    if not m or m.group(1) == "github.com":
        return GITHUB_SOURCE_LINK
    host = f"https://{m.group(1)}" if url.startswith("https://") else f"http://{m.group(1)}:3000"
    return GITEA_SOURCE_LINK.format(host=f"{host}/{m.group(2)}")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out", help="the folder to write the pages to: a checkout of the wiki")
    ap.add_argument("--xml", help="Doxygen's XML, already generated, instead of running Doxygen")
    ap.add_argument("--source-link",
                    help="a link to a line of a header, with {commit}, {path} and {line} "
                         "(default: on the host of the wiki that OUT_DIR is a clone of, or GitHub)")
    a = ap.parse_args()
    commit = head_commit()
    with tempfile.TemporaryDirectory() as folder:
        xml_dir = a.xml or run_doxygen(folder)
        c = Converter(xml_dir, a.source_link or wiki_source_link(a.out), commit)
        c.read()
        pages, removed = c.write(a.out)
    print(f"{pages} pages -> {a.out}" + (f", removed {', '.join(removed)}" if removed else ""))


if __name__ == "__main__":
    sys.stdout.reconfigure(line_buffering=True)
    main()
