"""Makes README.html from README.md for the installed player (no internet, no Python packages needed).

The player opens it at a section, for example README.html#troubleshooting, which Windows cannot do with README.md.
The section names are the ones GitHub makes from the headings.

make_readme_html.py <README.md> <README.html>
"""
import html
import re
import sys


def slug(text):
    text = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", text).replace("`", "").replace("*", "")
    return re.sub(r"[^\w\- ]", "", text.strip().lower()).replace(" ", "-")


def inline(text):
    codes = []

    def keep(m):
        codes.append("<code>" + html.escape(m.group(1), False) + "</code>")
        return "\x00%d\x00" % (len(codes) - 1)

    text = html.escape(re.sub(r"`([^`]+)`", keep, text), False)
    text = re.sub(r"\[([^\]]+)\]\(([^)\s]+)\)", lambda m: '<a href="%s">%s</a>' % (m.group(2).replace('"', "%22"), m.group(1)), text)
    text = re.sub(r"\*\*(.+?)\*\*", r"<b>\1</b>", text)
    text = re.sub(r'(?<!["=>\w/])(https?://[^\s<)]+[^\s<).,;:])', r'<a href="\1">\1</a>', text)
    return re.sub("\x00(\\d+)\x00", lambda m: codes[int(m.group(1))], text)


def convert(lines):
    out, lists, i, used = [], [], 0, {}

    def close(depth):
        while len(lists) > depth:
            out.append("</li></%s>" % lists.pop()[1])

    while i < len(lines):
        line = lines[i]
        item = re.match(r"^( *)([-*]|\d+\.) +(.*)$", line)
        if line.strip().startswith("```"):
            i += 1
            code = []
            while not lines[i].strip().startswith("```"):
                code.append(lines[i])
                i += 1
            if not lines[i].startswith(" "):
                close(0)
            out.append("<pre>%s</pre>" % html.escape("\n".join(code), False))
        elif re.match(r"^#{1,6} ", line):
            close(0)
            level, text = len(line) - len(line.lstrip("#")), line.lstrip("#").strip()
            name = slug(text)
            used[name] = used.get(name, -1) + 1
            if used[name]:
                name += "-%d" % used[name]
            out.append('<h%d id="%s">%s</h%d>' % (level, name, inline(text), level))
        elif line.startswith("|"):
            close(0)
            rows = []
            while i < len(lines) and lines[i].startswith("|"):
                rows.append([c.strip() for c in lines[i].strip().strip("|").split("|")])
                i += 1
            i -= 1
            out.append("<table>")
            for n, row in enumerate(rows):
                if n != 1:
                    tag = "td" if n else "th"
                    out.append("<tr>%s</tr>" % "".join("<%s>%s</%s>" % (tag, inline(c), tag) for c in row))
            out.append("</table>")
        elif item:
            indent, tag = len(item.group(1)), "ul" if item.group(2) in "-*" else "ol"
            while lists and lists[-1][0] > indent:
                close(len(lists) - 1)
            if lists and lists[-1][0] == indent and lists[-1][1] != tag:
                close(len(lists) - 1)
            if lists and lists[-1][0] == indent:
                out.append("</li>")
            else:
                start = "" if tag == "ul" else ' start="%s"' % item.group(2)[:-1]
                out.append("<%s%s>" % (tag, start))
                lists.append((indent, tag))
            out.append("<li>" + inline(item.group(3)))
        elif line.strip():
            if not line.startswith(" "):
                close(0)
            text = [inline(line.strip())]
            while i + 1 < len(lines) and lines[i + 1].strip() and not re.match(r"^( *([-*]|\d+\.) |#|\||\s*```)", lines[i + 1]):
                i += 1
                # a bold line alone is the title of what follows
                text.append(("<br>" if text[-1].startswith("<b>") and text[-1].endswith("</b>") else " ") + inline(lines[i].strip()))
            out.append("<p>%s</p>" % "".join(text))
        i += 1
    close(0)
    return "\n".join(out)


STYLE = """body{font:16px/1.5 "Segoe UI",sans-serif;max-width:900px;margin:32px auto;padding:0 20px;color:#1f2328;background:#fff}
h1,h2{border-bottom:1px solid #d0d7de;padding-bottom:6px}h2{margin-top:36px}:target{background:#fff3b0;color:#1f2328}
code,pre{font-family:Consolas,monospace;font-size:14px;background:#f0f2f4;border-radius:4px}code{padding:1px 5px}pre{padding:12px;overflow:auto}
table{border-collapse:collapse}th,td{border:1px solid #d0d7de;padding:5px 12px;text-align:left;vertical-align:top}a{color:#0969da}
@media(prefers-color-scheme:dark){body{color:#e6edf3;background:#0d1117}h1,h2,th,td{border-color:#3d444d}code,pre{background:#1f242c}a{color:#58a6ff}}"""

if __name__ == "__main__":
    with open(sys.argv[1], encoding="utf-8-sig") as f:
        source = f.read().splitlines()
    with open(sys.argv[2], "w", encoding="utf-8", newline="\r\n") as f:
        f.write('<!DOCTYPE html>\n<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width">'
                "<title>MPC-3D README</title><style>\n%s\n</style></head><body>\n%s\n</body></html>\n" % (STYLE, convert(source)))
