"""Extract the Doxygen documentation of C++ headers into a header of docstrings for the Python bindings.

Usage: python doxygen_docstring_extractor.py <header>... <output-header>

The output header defines, in the ``docstrings`` namespace, a constant for every documented public entity,
holding its documentation converted to reStructuredText:

- ``<Class>`` for a class, e.g., ``docstrings::Rational``;
- ``<Class>_<member>`` for a method or field, e.g., ``docstrings::Rational_is_zero``;
- ``<namespace>_<function>`` for a free function, e.g., ``docstrings::lightrat_operator_add``.

Overloads share a single constant, holding the documentation of the first documented overload.
Operators get a descriptive name, e.g., ``operator_add`` for ``operator+``
and ``operator_double`` for ``operator double``.
C++ code examples are dropped, since they would be misleading in Python, where the API may differ.
"""

import re
import sys
import textwrap

from cxxheaderparser.parser import CxxParser
from cxxheaderparser.visitor import CxxVisitor

# Names given to the operators, since they cannot be part of a C++ identifier
OPERATOR_NAMES = {
    "()": "call",
    "[]": "index",
    "++": "increment",
    "--": "decrement",
    "+=": "iadd",
    "-=": "isub",
    "*=": "imul",
    "/=": "idiv",
    "+": "add",
    "-": "sub",
    "*": "mul",
    "/": "div",
    "<<": "shift_left",
    ">>": "shift_right",
    "==": "eq",
    "!=": "ne",
    "<=": "le",
    ">=": "ge",
    "<": "lt",
    ">": "gt",
    "=": "assign",
    "->": "arrow",
    "!": "not",
}

# Macros that cxxheaderparser cannot expand, replaced by what they expand to by default
MACROS = {
    "LIGHTRAT_EXPLICIT_CONSTRUCTOR": "explicit",
    "LIGHTRAT_EXPLICIT_CAST": "explicit",
}

# The Doxygen aliases used in the headers, as defined in docs/BUILD.bazel, by name and number of arguments.
# Each argument replaces the corresponding \1, \2, ... and ^^ is a line break.
# The two `@return` of the checkers are merged into one, since reStructuredText allows only one.
ALIASES = {
    ("constructor", 1): r"Construct a new \1 object.^^",
    ("getter", 2): r"Get read-only access to the \1 of the \2.^^@return \1 of the \2^^",
    ("getter", 3): r"Get read-only access to the \1 of the \2.^^^^\3^^@return \1 of the \2^^",
    ("getter", 4): r"Get read-only access to the \1 of the \2.^^^^\3^^@return \1 of the \2^^@see \4^^",
    ("checker", 2): r"Check whether the \2 is \1.^^@return whether the \2 is \1^^",
    ("checker", 3): r"Check whether the \2 is \1.^^^^\3^^@return whether the \2 is \1^^",
    ("checker", 4): r"Check whether the \2 is \1.^^^^\3^^@return whether the \2 is \1^^@see \4^^",
    ("getsetter", 2): r"Get read-write access to the \1 of the \2.^^@return \1 of the \2^^",
    ("getsetter", 3): r"Get read-write access to the \1 of the \2.^^^^\3^^@return \1 of the \2^^",
    ("getsetter", 4): r"Get read-write access to the \1 of the \2.^^^^\3^^@return \1 of the \2^^@see \4^^",
}


def identifier(name: str) -> str:
    """Turn the name of a C++ function into a valid identifier, e.g., `operator+` into `operator_add`."""
    name = re.sub(r"\s+", " ", name).strip()
    if name.startswith("~"):
        return "destructor"
    if name.startswith("operator"):
        op = name[len("operator") :].strip()
        if op in OPERATOR_NAMES:
            return "operator_" + OPERATOR_NAMES[op]
        # Conversion operators, e.g., `operator double` or `operator std::int32_t`
        return "operator_" + re.sub(r"\W+", "_", re.sub(r"\b\w+::", "", op)).strip("_")
    return name


def find_alias(text: str) -> "tuple[int, int, str, list[str]] | None":
    """Find the first `@alias{args}` in text, with balanced braces, returning its start, end, name and arguments."""
    for match in re.finditer(r"@(\w+)\{", text):
        if not any(name == match.group(1) for name, _ in ALIASES):
            continue
        depth, i = 1, match.end()
        while i < len(text) and depth > 0:
            depth += {"{": 1, "}": -1}.get(text[i], 0)
            i += 1
        # Arguments are separated by commas, unless escaped with a backslash
        args = [arg.replace("\\,", ",").strip() for arg in re.split(r"(?<!\\),", text[match.end() : i - 1])]
        return match.start(), i, match.group(1), args
    return None


def expand_aliases(text: str) -> str:
    """Expand the Doxygen aliases in text."""
    while (found := find_alias(text)) is not None:
        start, end, name, args = found
        # Like Doxygen, which leaves the alias unexpanded, reject a wrong number of arguments, e.g., an unescaped comma
        if (name, len(args)) not in ALIASES:
            raise ValueError(f"no alias @{name} with {len(args)} arguments, used in '{text[start:end]}'")
        expansion = ALIASES[(name, len(args))].replace("^^", "\n")
        expansion = re.sub(r"\\(\d)", lambda m: args[int(m.group(1)) - 1], expansion)
        text = text[:start] + expansion + text[end:]
    return text


def strip_comment(doxygen: str) -> str:
    """Remove the comment markers and the leading asterisks from a Doxygen comment."""
    text = re.sub(r"^\s*(/\*\*<?|///<?)|\*/\s*$", "", doxygen.strip())
    lines = [re.sub(r"^\s*(///<?\s?|\*\s?(?!/))", "", line) for line in text.splitlines()]
    return textwrap.dedent("\n".join(lines)).strip()


def doxygen_to_rst(text: str) -> str:
    """Convert the body of a Doxygen comment to reStructuredText."""
    text = expand_aliases(text)
    # Drop the code examples, together with the unfinished line introducing them, e.g., "It is equivalent to"
    text = re.sub(r"(^[^\n]*[^.\s][ \t]*\n)?[ \t]*@code\b.*?@endcode[ \t]*\n?", "", text, flags=re.S | re.M)
    text = re.sub(r"\\f\$\s*(.*?)\s*\\f\$", r":math:`\1`", text)
    text = re.sub(r'@ref\s+\S+\s+"([^"]*)"', r"\1", text)
    text = re.sub(r"@ref\s+(\S+)", r"``\1``", text)
    # Markdown code spans become reStructuredText literals
    text = re.sub(r"(?<![`:])`([^`\n]+)`(?!`)", r"``\1``", text)
    text = re.sub(r"@tparam\s.*(\n(?!\s*@|\s*$).*)*", "", text)
    text = re.sub(r"@param\s+(\S+)\s*", r"\n:param \1: ", text)
    text = re.sub(r"@throws?\s+(?:\w+::)*(\w+)\s*", r"\n:raises \1: ", text)
    text = re.sub(r"@returns?\s*", "\n:return: ", text)
    text = re.sub(r"@pre\s*", "\n\n.. note:: Precondition: ", text)
    text = re.sub(r"@post\s*", "\n\n.. note:: Postcondition: ", text)
    text = re.sub(r"@note\s*", "\n\n.. note:: ", text)
    text = re.sub(r"@warning\s*", "\n\n.. warning:: ", text)
    text = re.sub(r"@(?:see|sa)\s*", "\n\n.. seealso:: ", text)
    text = re.sub(r"@brief\s*", "", text)
    # Doxygen headings, e.g., `### Special values`, become emphasized paragraphs
    text = re.sub(r"^#+\s*(.+)$", r"**\1**", text, flags=re.M)
    # Tidy up the whitespace left behind by the replacements, and separate the field list from the description
    text = re.sub(r"[ \t]+\n", "\n", text)
    text = re.sub(r"\n{3,}", "\n\n", text)
    text = re.sub(r"\n+(:(?:param|return|raises))", r"\n\1", text)
    text = re.sub(r"([^\n])\n(:(?:param|return|raises))", r"\1\n\n\2", text, count=1)
    return text.strip()


class DoxygenVisitor(CxxVisitor):
    """Collect the raw Doxygen comments of the public classes, methods, fields and free functions."""

    def __init__(self):
        super().__init__()
        self._namespaces: "list[str]" = []
        self._classes: "list[str]" = []
        # (scope, name) -> raw comment, keeping only the first documented overload
        self.raw: "dict[tuple[str, str], str]" = {}

    def _add(self, scope: str, name: str, doxygen: "str | None"):
        if doxygen is not None and (scope, name) not in self.raw:
            self.raw[(scope, name)] = strip_comment(doxygen)

    def on_namespace_start(self, state):
        self._namespaces.append(state.namespace.names[-1] if state.namespace.names else "")
        return True

    def on_namespace_end(self, state):
        self._namespaces.pop()

    def on_class_start(self, state):
        # Nested classes are not exposed to Python: their members are skipped
        name = "" if self._classes else state.class_decl.typename.segments[-1].name
        self._classes.append(name)
        if name:
            self._add(name, "", state.class_decl.doxygen)
        return True

    def on_class_end(self, state):
        self._classes.pop()

    def on_class_field(self, state, f):
        if f.name is not None and f.access == "public" and self._classes[-1]:
            self._add(self._classes[-1], f.name, f.doxygen)

    def on_class_method(self, state, method):
        if method.access != "public" or not self._classes[-1]:
            return
        if method.operator == "conversion":
            name = "operator " + method.return_type.format()
        else:
            name = method.name.segments[-1].name
        self._add(self._classes[-1], identifier(name), method.doxygen)

    def on_function(self, state, fn):
        scope = next((ns for ns in reversed(self._namespaces) if ns), "global")
        self._add(scope, identifier(fn.name.segments[-1].name), fn.doxygen)


def resolve_copydoc(raw: "dict[tuple[str, str], str]") -> "dict[tuple[str, str], str]":
    """Replace `@copydoc target` with the documentation of the target, looked up by name in the same scope."""
    resolved = {}
    for (scope, name), text in raw.items():
        match = re.search(r"@copydoc\s+(?:\w+::)*(operator\s*[^\s(]+|\w+)(\([^)]*\)(?:\s*const)?)?", text)
        if match is not None:
            target = (scope, identifier(match.group(1)))
            if target not in raw:
                raise ValueError(f"cannot resolve '{match.group(0)}' in the documentation of {scope}::{name}")
            text = text[: match.start()] + raw[target] + text[match.end() :]
        resolved[(scope, name)] = text
    return resolved


def drop_bodies_with_comparisons(content: str) -> str:
    """Replace the function bodies containing `<` or `>` with `;`, since the parser can mistake them for templates.

    Only declarations matter to extract the documentation, so the bodies can be dropped safely.
    Line breaks are kept, so that the line numbers in the parser errors still match the header.
    """
    out, pos = [], 0
    for match in re.finditer(r"\)(?:\s*const)?(?:\s*noexcept)?\s*\{", content):
        line_start = content.rfind("\n", 0, match.start()) + 1
        if match.start() < pos or re.match(r"\s*(/\*|\*|//)", content[line_start : match.start()]):
            continue  # Already dropped, or inside a comment
        depth, i = 1, match.end()
        while i < len(content) and depth > 0:
            depth += {"{": 1, "}": -1}.get(content[i], 0)
            i += 1
        body = content[match.end() - 1 : i]
        if re.search(r"[<>]", body):
            out.append(content[pos : match.end() - 1] + ";" + "\n" * body.count("\n"))
            pos = i
    out.append(content[pos:])
    return "".join(out)


def preprocess(content: str) -> str:
    """Remove what cxxheaderparser cannot parse: preprocessor directives, requires clauses and unknown macros."""
    content = re.sub(r"^[ \t]*#.*(\\\n.*)*$", "", content, flags=re.M)
    content = re.sub(r"^[ \t]*requires[ \t]*\(.*\)[ \t]*$", "", content, flags=re.M)
    content = drop_bodies_with_comparisons(content)
    for macro, expansion in MACROS.items():
        content = re.sub(r"\b" + macro + r"\b", expansion, content)
    return content


def main():
    if len(sys.argv) < 3:
        print("Usage: python doxygen_docstring_extractor.py <header>... <output-header>")
        sys.exit(1)
    *headers, output_file = sys.argv[1:]

    visitor = DoxygenVisitor()
    for header in headers:
        with open(header, "r", encoding="utf-8") as f:
            CxxParser(header, preprocess(f.read()), visitor=visitor).parse()

    lines = [
        "// Generated by doxygen_docstring_extractor.py from the Doxygen documentation of the C++ headers.",
        "// Do not edit: update the documentation in the headers instead.",
        "#pragma once",
        "",
        "namespace docstrings {",
        "",
    ]
    for (scope, name), text in sorted(resolve_copydoc(visitor.raw).items()):
        doc = doxygen_to_rst(text)
        if not doc:
            continue
        if ')doc"' in doc:
            raise ValueError(f"the documentation of {scope}::{name} contains the raw string delimiter")
        constant = f"{scope}_{name}" if name else scope
        lines.append(f'constexpr const char* {constant} = R"doc({doc})doc";')
    lines += ["", "}  // namespace docstrings", ""]
    with open(output_file, "w", encoding="utf-8") as f:
        f.write("\n".join(lines))


if __name__ == "__main__":
    main()
