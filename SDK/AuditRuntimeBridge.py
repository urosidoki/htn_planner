# Copyright (c) 2026 Jose Antonio Escribano joseantonioescribanoayllon@gmail.com
"""Audit emitted runtime dependencies, including macro and inline-helper expansion."""
import argparse
from pathlib import Path
import re

HEADERS = ("Core/HTNAtomC.h", "Core/HTNBuiltinNumeric.h", "Core/HTNCallTermError.h", "Core/HtnSymbolGenerated.h",
           "Translator/HTNCallTermBridge.h", "Translator/HTNGeneratedBacktracking.h",
           "Translator/HTNGeneratedDebug.h", "Translator/HTNGeneratedProfiling.h",
           "Translator/HTNGeneratedPlanner.h", "WorldState/HTNGeneratedWorldState.h")
# These execute in the translator; they are never emitted into a domain.
COMPILER_ONLY = {"HTNBuildCompilerIR", "HTNAnalyzeCompilerReachability"}
CALL = re.compile(r"\b((?:HTN|Htn)[A-Za-z0-9_]+)\s*\(")


def clean(text):
    return re.sub(r"/\*.*?\*/|//[^\n]*", "", text, flags=re.S)


def audit(root):
    source = root / "HTNFramework/src"
    pending = [source / "Translator/HTNCCodeGenerator.cpp"]
    included, fragments = set(), []
    while pending:
        path = pending.pop()
        if path in included:
            continue
        included.add(path)
        text = clean(path.read_text(encoding="utf-8"))
        fragments.append(text)
        for name in re.findall(r'#include "([^"\n]+\.(?:inl|inc))"', text):
            pending.append(source / name)
    generator = "\n".join(fragments)
    table = clean((source / "Translator/HTNRuntimeBridge.h").read_text(encoding="utf-8"))
    entries = set(re.findall(r"X\([^,]+,\s*((?:HTN|Htn)\w+),", table))
    declarations, definitions = set(), {}
    for header in HEADERS:
        text = clean((source / header).read_text(encoding="utf-8"))
        declarations.update(re.findall(r"(?m)^\s*(?!(?:return|typedef|static)\b)(?:const\s+)?\w+\s*\*?\s+((?:HTN|Htn)\w+)\s*\([^;{}]*\)\s*;", text))
        for match in re.finditer(r"static inline[^;{}]*?\b((?:HTN|Htn)\w+)\s*\([^;{}]*\)\s*\{", text):
            begin, end, depth = match.end(), match.end(), 1
            while depth and end < len(text):
                depth += (text[end] == "{") - (text[end] == "}")
                end += 1
            definitions[match[1]] = definitions.get(match[1], "") + "\n" + text[begin:end - 1]
        # Join preprocessor continuations, then inspect macro bodies recursively.
        logical = text.replace("\\\n", " ")
        for match in re.finditer(r"(?m)^\s*#\s*define\s+((?:HTN|Htn)\w+)(?:\([^\n]*?\))?[^\S\n]+([^\n]*)", logical):
            definitions[match[1]] = definitions.get(match[1], "") + "\n" + match[2]
    # Emitted local macros are defined in the generator itself. Their call targets
    # are already part of the generator scan; do not blanket-ignore HTN_ names.
    for name in re.findall(r"#\s*define\s+((?:HTN|Htn)\w+)", generator):
        definitions.setdefault(name, "")
    for name in re.findall(r"\bstatic\s+(?:inline\s+)?\w+\s+((?:HTN|Htn)\w+)\s*\(", generator):
        definitions.setdefault(name, "")
    required, visited = set(), set()

    def visit(name):
        if name in visited or name in COMPILER_ONLY:
            return
        visited.add(name)
        if name in declarations:
            required.add(name)
        elif name in definitions:
            for dependency in CALL.findall(definitions[name]):
                visit(dependency)
        else:
            raise ValueError(f"Unclassified emitted function or macro: {name}")

    for name in CALL.findall(generator):
        visit(name)
    if not required:
        raise ValueError("No runtime dependencies inventoried; source audit did not run")
    missing = required - entries
    if missing:
        raise ValueError("Runtime functions absent from bridge table: " + ", ".join(sorted(missing)))
    if entries - declarations:
        raise ValueError("Bridge entries without public declarations: " + ", ".join(sorted(entries - declarations)))
    return required


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parent.parent)
    parser.add_argument("--report", type=Path)
    args = parser.parse_args()
    required = audit(args.root)
    report = "PASS: emitted functions, macros and inline dependencies covered by bridge table\n"
    report += "Signatures are compiler-checked by HTNCreateHostRuntimeAPI assignments.\n"
    report += "\n".join(sorted(required)) + "\n"
    if args.report:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(report, encoding="utf-8")
    print(report, end="")
