from pathlib import Path

Import("env")


def _raw_literal_delimiter(text):
    base = "WEBHTML"
    delimiter = base
    suffix = 0
    while f"){delimiter}\"" in text:
        suffix += 1
        delimiter = f"{base}{suffix}"
    return delimiter


def generate_web_header(*_args, **_kwargs):
    project_dir = Path(env.subst("$PROJECT_DIR"))
    source_path = project_dir / "src" / "web" / "index.html"
    target_path = project_dir / "include" / "web_index_generated.h"

    text = source_path.read_text(encoding="utf-8")
    delimiter = _raw_literal_delimiter(text)
    header = (
        "#pragma once\n"
        "#include <Arduino.h>\n\n"
        "// Generated from src/web/index.html by tools/generate_web_header.py.\n"
        "// Edit the HTML source, not this file.\n"
        f"static const char HTML_INDEX[] PROGMEM = R\"{delimiter}({text}){delimiter}\";\n"
    )

    if target_path.exists() and target_path.read_text(encoding="utf-8") == header:
        return

    with target_path.open("w", encoding="utf-8", newline="\n") as output:
        output.write(header)
    print(f"Generated {target_path.relative_to(project_dir)} from {source_path.relative_to(project_dir)}")


generate_web_header()
