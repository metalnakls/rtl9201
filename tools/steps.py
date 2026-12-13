"""Turn the editable step sheet into string literals. Never evaluate its content."""
import json
import re
import sys
from pathlib import Path

FORMATS = {
    "transport_12": [["{1}","%zu"],["{2}","%zu"]],
    "firmware_2": [["{1}","%02x"],["{2}","%02x"]],
    "firmware_7": [["{1}","%02x"],["{2}","%02x"],["{3}","%02x"]],
    "firmware_8": [["{1}","%u"],["{2}","%u"],["{3}","%u"]],
    "firmware_14": [["{1}","%02x"]],
    "firmware_15": [["{1}","%02x"]],
    "recovery_3": [["{1}","%s"]],
    "recovery_9": [["{1}","%s"],["{2}","%s"]],
    "unmount": [["{disk}","%s"]],
    "success": [["{state}","%s"]],
    "unchanged": [["{state}","%s"]],
    "preview": [["{state}","%s"]],
}


def read_steps(path):
    steps = {}
    key = None
    for line in Path(path).read_text(encoding="utf-8").splitlines():
        if line.startswith("#"):
            key = line[4:].strip() if line.startswith("### ") else None
            if key:
                if not re.fullmatch(r"[a-zA-Z0-9_]+", key) or key in steps:
                    raise ValueError(f"invalid or duplicate heading {key!r}")
                steps[key] = []
        elif key and line.strip():
            steps[key].append(line.strip())
    return {k: "\n".join(v) for k, v in steps.items()}


def compile_steps(steps):
    for key, text in steps.items():
        fields = FORMATS.get(key, [])
        if not text or not text.replace("\n","").isprintable() or len(text.encode()) > 380:
            raise ValueError(f"check text under {key}")
        if re.findall(r"\{[^}]*\}", text) != [pair[0] for pair in fields]:
            raise ValueError(f"keep placeholders in order under {key}")
        if fields:
            text = text.replace("%", "%%")
            for marker, spec in fields:
                text = text.replace(marker, spec)
        yield "#define STEP_" + key.upper() + " " + json.dumps(text, ensure_ascii=False)


if __name__ == "__main__":
    print("\n".join(compile_steps(read_steps(sys.argv[1]))))
