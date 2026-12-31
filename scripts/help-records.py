#!/usr/bin/env python3
"""Writes src/help_records.hpp, Plan Paint's help book as GUI.Forms help
topic records (help plan section 4, steps 1 to 3), from src/help_content.hpp.

Each topic keeps its prose; every `refs` entry moves into the prose where
its word already is, as an inline Show me link ("Click [Pencil](tool-2
"show") in Home"), so the "See also" line goes. A ref whose word the prose does not
hold is reported and left out, never guessed. The numbered topics follow
the welcome in their order, without their numbers (the contents order
numbers them); the others follow them in file order. The output is
deterministic: run it after editing help_content.hpp and commit both.

  python3 scripts/help-records.py [--check]

--check compares instead of writing and fails when the file is stale.
"""

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "src" / "help_content.hpp"
OUTPUT = ROOT / "src" / "help_records.hpp"


def cpp_strings(text):
    """The concatenated value of adjacent C++ string literals in `text`."""
    parts = re.findall(r'"((?:[^"\\]|\\.)*)"', text)
    return "".join(parts)


def unescape(value):
    return bytes(value, "utf-8").decode("unicode_escape").encode("latin-1").decode("utf-8")


def escape(value):
    out = []
    for ch in value:
        if ch == "\\":
            out.append("\\\\")
        elif ch == '"':
            out.append('\\"')
        elif ch == "\n":
            out.append("\\n")
        else:
            out.append(ch)
    return "".join(out)


def literal(value, indent):
    """`value` as adjacent literals of at most ~100 columns, split after \\n."""
    if not value:
        return '""'
    pieces = []
    current = ""
    for ch in value:
        current += ch
        if ch == "\n" or len(current) >= 90 and ch == " ":
            pieces.append(current)
            current = ""
    if current:
        pieces.append(current)
    return ("\n" + " " * indent).join('"' + escape(piece) + '"' for piece in pieces)


def topics(source):
    welcome = re.search(r"help_welcome\s*=\s*(.*?);\n", source, re.S)
    body = source[source.index("help_topics[] = {"):]
    entries = []
    depth = 0
    start = None
    in_string = False
    index = body.index("{") + 1
    while index < len(body):
        ch = body[index]
        if in_string:
            if ch == "\\":
                index += 2
                continue
            if ch == '"':
                in_string = False
        elif ch == '"':
            in_string = True
        elif ch == "{":
            if depth == 0:
                start = index
            depth += 1
        elif ch == "}":
            if depth == 0:
                break
            depth -= 1
            if depth == 0:
                entries.append(body[start + 1:index])
        index += 1
    parsed = []
    for entry in entries:
        fields = re.split(r',\s*(?=(?:"|true|false))', entry.strip(), maxsplit=0)
        strings = []
        current = []
        flag = None
        for token in re.finditer(r'"(?:[^"\\]|\\.)*"|\btrue\b|\bfalse\b|,', entry):
            text = token.group(0)
            if text == ",":
                if current:
                    strings.append(unescape(cpp_strings(" ".join(current))))
                    current = []
                continue
            if text in ("true", "false"):
                flag = text == "true"
                continue
            current.append(text)
        if current:
            strings.append(unescape(cpp_strings(" ".join(current))))
        title, prose, stable_id = strings[0], strings[1], strings[2]
        refs = strings[3] if len(strings) > 3 else ""
        parsed.append((title, prose, flag, stable_id, refs))
    return unescape(cpp_strings(welcome.group(1))), parsed


def sentence_at(prose, position):
    """The sentence of `prose` around `position`, links as their words."""
    start = max(prose.rfind(". ", 0, position), prose.rfind("\n", 0, position))
    start = 0 if start < 0 else start + (2 if prose[start] == "." else 1)
    end = prose.find(". ", position)
    end = len(prose) if end < 0 else end + 1
    newline = prose.find("\n", position)
    if 0 <= newline < end:
        end = newline
    text = re.sub(r'\[([^\]]+)\]\([^)]*\)', r"\1", prose[start:end]).strip()
    return text


def xml_attribute(value):
    return (value.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
            .replace('"', "&quot;"))


def inline_refs(stable_id, prose, refs, report, commands, links):
    for word, target in re.findall(r"\[([^\]]+)\]\(([^)]+)\)", refs):
        pattern = re.compile(r"(?<![\w\[])" + re.escape(word) + r"(?![\w\]])")
        match = pattern.search(prose)
        if match is None:
            report.append(f"{stable_id}: the prose does not say \"{word}\" ({target}); left out")
            continue
        if target not in commands:
            commands[target] = (word, sentence_at(prose, match.start()))
        links.append((stable_id, word, target))
        prose = prose[:match.start()] + f'[{word}]({target} "show")' + prose[match.end():]
    return prose


def main():
    check = "--check" in sys.argv[1:]
    welcome, entries = topics(SOURCE.read_text(encoding="utf-8"))
    report = []
    commands = {}
    links = []
    numbered = []
    others = []
    for title, prose, opened, stable_id, refs in entries:
        number = re.match(r"(\d+)\.\s+(.*)", title)
        record = (number.group(2) if number else title, inline_refs(stable_id, prose, refs, report, commands, links), stable_id,
                  title, prose)
        (numbered if number else others).append(record)
    lines = [
        "#pragma once",
        "// Generated by scripts/help-records.py from help_content.hpp. Do not edit.",
        "//",
        "// Plan Paint's help book as GUI.Forms help topic records: the welcome,",
        "// the numbered topics in order, then the others; every stable ID the",
        "// prose names is an inline link.",
        "#include \"help_content.hpp\"",
        "#include <gui_forms/help/help_contents/help_contents.hpp>",
        "#include <string_view>",
        "namespace paint {",
        "inline constexpr gui_forms::HelpTopicRecord help_records[] = {",
        "    {gui_forms::StableIdLiteral(\"help.welcome\"), \"Welcome\",",
        "     " + literal(welcome, 5) + ",",
        "     gui_forms::HelpTopicPlace::top(), \"Where Plan Paint's help starts.\", \"help; start; welcome\"},",
    ]
    previous = "help.welcome"
    for title, prose, stable_id, _, _ in numbered + others:
        lines.append("    {gui_forms::StableIdLiteral(\"" + stable_id + "\"), \"" + escape(title) + "\",")
        lines.append("     " + literal(prose, 5) + ",")
        lines.append("     gui_forms::HelpTopicPlace::after(gui_forms::StableIdLiteral(\"" + previous + "\"))},")
        previous = stable_id
    lines += [
        "};",
        "// Each record's English as help_content.hpp gives it, the key of its",
        "// translation in Plan Paint's language packs (tr_value): a translated",
        "// title loses its number, as the record's does.",
        "struct HelpRecordSource {",
        "    std::string_view stable_id, title, body;",
        "};",
        "inline constexpr HelpRecordSource help_record_sources[] = {",
        "    {\"help.welcome\", \"\", help_welcome},",
    ]
    for _, _, stable_id, english_title, english_body in numbered + others:
        lines.append("    {\"" + stable_id + "\", \"" + escape(english_title) + "\",")
        lines.append("     " + literal(english_body, 5) + "},")
    lines += [
        "};",
        "// Each Show me link the records hold, in record order: the record, the",
        "// word the prose says and the command it shows. A translated body gets",
        "// its links again where it says the word's translation (tr_value).",
        "struct HelpRecordLink {",
        "    std::string_view stable_id, word, target;",
        "};",
        "inline constexpr HelpRecordLink help_record_links[] = {",
    ]
    for stable_id, word, target in links:
        lines.append("    {\"" + stable_id + "\", \"" + escape(word) + "\", \"" + escape(target) + "\"},")
    lines += [
        "};",
        "// The built-in locale file's commands as a table: the label and help",
        "// line their translations are looked up by.",
        "struct HelpCommandSource {",
        "    std::string_view target, text, help_line;",
        "};",
        "inline constexpr HelpCommandSource help_command_sources[] = {",
    ]
    for target in sorted(commands):
        word, line = commands[target]
        lines.append("    {\"" + escape(target) + "\", \"" + escape(word) + "\",")
        lines.append("     " + literal(line, 5) + "},")
    lines += [
        "};",
        "// The built-in locale file of the help book: one record per command the",
        "// prose names, its label as written there and, as its help line, the",
        "// sentence that names it first (what a task file and a card show).",
        "inline constexpr std::string_view help_built_in_xml =",
        '    "<locale xml:lang=\\"en-us\\" name=\\"English (built in)\\">\\n"',
        '    "  <controls>\\n"',
    ]
    for target in sorted(commands):
        word, line = commands[target]
        element = ('    <control name="' + xml_attribute(target) + '" text="' + xml_attribute(word) +
                   '" help-line="' + xml_attribute(line) + '"/>\n')
        lines.append('    "' + escape(element) + '"')
    lines += [
        '    "  </controls>\\n"',
        '    "</locale>\\n";',
        "} // namespace paint",
        "",
    ]
    text = "\n".join(lines)
    for line in report:
        print(line, file=sys.stderr)
    if check:
        if OUTPUT.read_text(encoding="utf-8") != text:
            print("src/help_records.hpp is stale: run scripts/help-records.py", file=sys.stderr)
            return 1
        return 0
    OUTPUT.write_text(text, encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
