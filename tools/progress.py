#!/usr/bin/env python3
"""Compute weighted project progress from docs/ROADMAP.md (standard library only)."""
from __future__ import annotations

import argparse
import re
from pathlib import Path

DEFAULT = Path(__file__).resolve().parents[1] / "docs" / "ROADMAP.md"
STAGE = re.compile(r"^## (E\d+) · (.+) \[(\d+)\]$")
TASK = re.compile(r"^- \[([ xX])\] \((\d+)\) .+$")
START = "<!-- progress:start -->"
END = "<!-- progress:end -->"


def compute(text: str) -> list[dict]:
    stages: list[dict] = []
    current = None
    ids: set[str] = set()
    for line in text.splitlines():
        stage = STAGE.fullmatch(line)
        if stage:
            ident, name, weight = stage.groups()
            if ident in ids:
                raise ValueError(f"Duplicate stage: {ident}")
            ids.add(ident)
            current = {
                "id": ident, "name": name, "weight": int(weight),
                "total": 0, "done": 0, "tasks": 0, "completed": 0
            }
            stages.append(current)
            continue
        if line.startswith("## "):
            current = None
        if current and line.startswith("- ["):
            task = TASK.fullmatch(line)
            if task is None:
                raise ValueError(f"Invalid weighted checklist item: {line}")
            mark, weight = task.groups()
            amount = int(weight)
            if amount <= 0:
                raise ValueError(f"Non-positive task weight: {line}")
            current["total"] += amount
            current["tasks"] += 1
            if mark.lower() == "x":
                current["done"] += amount
                current["completed"] += 1
    if not stages:
        raise ValueError("No weighted stages found.")
    for stage in stages:
        if stage["total"] != stage["weight"]:
            raise ValueError(
                f"{stage['id']}: task weights {stage['total']} != stage weight {stage['weight']}"
            )
    if sum(s["weight"] for s in stages) != 100:
        raise ValueError("Stage weights must sum to 100.")
    return stages


def render(stages: list[dict]) -> str:
    points = sum(s["done"] for s in stages)
    done_tasks = sum(s["completed"] for s in stages)
    all_tasks = sum(s["tasks"] for s in stages)
    lines = [
        f"**Общий прогресс: {points}%** · {done_tasks} из {all_tasks} задач.",
        "",
        "| Этап | Вес | Выполнено | Прогресс этапа |",
        "|---|---:|---:|---:|",
    ]
    for s in stages:
        percent = round(s["done"] * 100 / s["weight"])
        lines.append(
            f"| {s['id']} · {s['name']} | {s['weight']} | {s['done']} | {percent}% |"
        )
    lines.append(f"| **Итого** | **100** | **{points}** | **{points}%** |")
    return "\n".join(lines)


def update(text: str, table: str) -> str:
    if text.count(START) != 1 or text.count(END) != 1:
        raise ValueError("Expected exactly one progress block.")
    top, tail = text.split(START, 1)
    if END not in tail:
        raise ValueError("Progress block markers are out of order.")
    _, bottom = tail.split(END, 1)
    return f"{top}{START}\n{table}\n{END}{bottom}"


def main() -> int:
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--file", type=Path, default=DEFAULT)
    mode = p.add_mutually_exclusive_group()
    mode.add_argument("--write", action="store_true", help="Update the roadmap progress table.")
    mode.add_argument("--check", action="store_true", help="Exit 1 if the table is stale.")
    args = p.parse_args()
    try:
        text = args.file.read_text(encoding="utf-8")
        table = render(compute(text))
        updated = update(text, table)
    except (OSError, ValueError) as e:
        p.exit(2, f"Error: {e}\n")
    if args.write:
        args.file.write_text(updated, encoding="utf-8")
    elif args.check and text != updated:
        print("Progress table is stale; run with --write.")
        return 1
    print(table)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
