"""Report GCC line coverage for the application source files in src/."""

import argparse
from collections import defaultdict
import json
from pathlib import Path
import subprocess


def read_lines(build_dir):
    source_dir = Path("src").resolve()
    covered = defaultdict(dict)
    for notes in sorted(build_dir.rglob("*.gcno")):
        result = subprocess.run(
            ["gcov", "--json-format", "--stdout", str(notes)],
            capture_output=True,
            text=True,
        )
        if result.returncode:
            raise SystemExit(f"gcov failed for {notes}: {result.stderr}")
        data = json.loads(result.stdout)
        base = Path(data["current_working_directory"])
        for record in data["files"]:
            path = (base / record["file"]).resolve()
            if path.parent != source_dir or not path.is_file():
                continue
            lines = covered[path.relative_to(source_dir)]
            for item in record["lines"]:
                number = item["line_number"]
                lines[number] = lines.get(number, False) or item["count"] > 0
    return covered


def main():
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("build_dir", type=Path)
    gate = args.add_mutually_exclusive_group()
    gate.add_argument("--above", type=float, help="fail unless coverage is above this percentage")
    gate.add_argument("--at-least", type=float, help="fail if coverage is below this percentage")
    options = args.parse_args()
    covered = read_lines(options.build_dir)
    tested = total = 0
    for path, lines in sorted(covered.items()):
        if not lines:
            continue
        hits = sum(lines.values())
        print(f"src/{str(path):34} {hits:4}/{len(lines):4} {hits/len(lines):7.2%}")
        tested += hits
        total += len(lines)
    if not total:
        raise SystemExit("No source coverage data")
    print(f"{'TOTAL':38} {tested:4}/{total:4} {tested/total:7.2%}")
    if options.above is not None and 100 * tested <= options.above * total:
        raise SystemExit(f"Coverage must be greater than {options.above:g}%.")
    if options.at_least is not None and 100 * tested < options.at_least * total:
        raise SystemExit(f"Coverage must be at least {options.at_least:g}%.")


if __name__ == "__main__":
    main()
