#!/usr/bin/env python3
"""!Scale's one-issue-to-five-OpenCode-workers CI dispatcher.

Each worker runs in an isolated GitHub Actions checkout.  This module has no
GitHub privileges: a separate workflow step publishes reviewed output.
"""
from __future__ import annotations

import argparse
import fnmatch
import json
import os
from pathlib import Path
import re
import subprocess
import sys

ROLES = ("world", "creatures", "graphics", "interface", "quality")
FREE_MODELS = {
    "opencode/deepseek-v4.1-flash-free",
    "opencode/beam-free",
    "opencode/hy4-flash-free",
    "opencode/mimo-v2.6-flash-free",
    "opencode/flint-40b-free",
    "opencode/nemotron-3.5-lightning-free",
}
BANNED = (".github/**", "AGENTS.md", "tools/swarm/**", "opencode.json*", ".opencode/**", ".git/**")


def issue_details(event_path: str) -> dict:
    obj = json.loads(Path(event_path).read_text())
    issue = obj.get("issue", {})
    if issue.get("user", {}).get("login") != "Reblebro":
        raise ValueError("Only owner-authored !Scale jobs are accepted")
    return {"number": issue["number"], "title": str(issue.get("title", ""))[:200],
            "body": str(issue.get("body", ""))[:5000]}


def model_checked(model: str) -> str:
    if model not in FREE_MODELS:
        raise ValueError("Refusing non-allowlisted, potentially billable model: " + model)
    return model


def decode_json(text: str) -> dict:
    # OpenCode stdout can include progress around the requested JSON.
    candidates = re.findall(r"```(?:json)?\s*(\{[\s\S]*?\})\s*```", text, flags=re.I)
    for candidate in [*candidates, text.strip()]:
        try:
            obj = json.loads(candidate)
            if isinstance(obj, dict):
                return obj
        except json.JSONDecodeError:
            pass
    decoder = json.JSONDecoder()
    for match in re.finditer(r"\{", text):
        try:
            obj, _ = decoder.raw_decode(text, match.start())
            if isinstance(obj, dict) and "assignments" in obj:
                return obj
        except json.JSONDecodeError:
            continue
    raise ValueError("Planner did not return usable JSON")


def validate_plan(obj: dict) -> dict:
    jobs = obj.get("assignments")
    if not isinstance(jobs, list) or len(jobs) != len(ROLES):
        raise ValueError("Plan needs exactly five assignments")
    if [v.get("role") for v in jobs] != list(ROLES):
        raise ValueError("Roles must be ordered as world, creatures, graphics, interface, quality")
    for job in jobs:
        task = job.get("task")
        paths = job.get("paths")
        write = job.get("write")
        if not isinstance(task, str) or not (20 <= len(task) <= 2000):
            raise ValueError("Missing or overlong task")
        if type(write) is not bool or not isinstance(paths, list) or len(paths) > 12:
            raise ValueError("Invalid edit scopes")
        if write and not paths:
            raise ValueError("An editing task needs allowed paths")
        for path in paths:
            if (not isinstance(path, str) or path.startswith(("/", "~", "-"))
                    or ".." in Path(path).parts or "\\" in path or not path.strip()):
                raise ValueError("Invalid scoped path")
            if path == "*" or path == "**" or path.startswith((".github", ".git", "tools/swarm")):
                raise ValueError("Overbroad or protected path")
    return obj


def run_opencode(prompt: str, *, model: str, agent: str) -> str:
    completed = subprocess.run(
        ["opencode", "run", "--model", model_checked(model), "--agent", agent, prompt],
        text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        timeout=2700, check=False,
    )
    output = completed.stdout or ""
    print(output[-14000:])
    if completed.returncode:
        raise RuntimeError(f"OpenCode failed (status {completed.returncode})")
    return output


def plan(issue: dict, model: str) -> dict:
    prompt = f"""You are planning independent parallel tasks for C++ game !Scale.
Task: {issue['title']}\n{issue['body']}
Inspect the repository read-only. Do not edit, commit, push, create PRs, or run destructive commands.
Return ONE JSON object, no explanation, with exactly five assignments in this order:
world, creatures, graphics, interface, quality.
For each role: {{"role":"world", "task":"20-2000 character bounded assignment", "write":true, "paths":["src/settlement.cpp", "tests/test_*.py"]}}.
Choose independent useful tasks which contribute toward the USER's requested change.
If a role has no useful independent code work, set write=false and paths=[] and assign it a focused read-only review, research, verification or regression investigation.
Each role edits ONLY its assigned paths; do not overlap editable paths of two workers.
Never grant access to .github, AGENTS.md, agent tools, model config, or entire src/.
The quality role should prefer independent tests / audit. The whole game must stay offline-capable.
There is no agent-to-agent communication during the concurrent step. Tasks must be independently implementable from the same starting commit. Do not assign sequential dependencies.
JSON schema: {{"assignments":[{{"role":"world","task":"...","write":false,"paths":[]}},{{"role":"creatures","task":"...","write":false,"paths":[]}},{{"role":"graphics","task":"...","write":false,"paths":[]}},{{"role":"interface","task":"...","write":false,"paths":[]}},{{"role":"quality","task":"...","write":false,"paths":[]}}]}}"""
    raw = run_opencode(prompt, model=model, agent="plan")
    return validate_plan(decode_json(raw))


def permitted(path: str, patterns: list[str]) -> bool:
    return bool(patterns) and any(fnmatch.fnmatchcase(path, p) for p in patterns) and not any(
        fnmatch.fnmatchcase(path, p) for p in BANNED)


def changed_files() -> list[str]:
    out = subprocess.check_output(["git", "status", "--porcelain", "--untracked-files=all"], text=True)
    paths = []
    for row in out.splitlines():
        name = row[3:]
        if " -> " in name:
            old, new = name.split(" -> ", 1)
            paths.extend((old.strip('"'), new.strip('"')))
        else:
            paths.append(name.strip('"'))
    return paths


def worker(issue: dict, obj: dict, role: str, model: str) -> tuple[str, int]:
    validate_plan(obj)
    job = next(x for x in obj["assignments"] if x["role"] == role)
    prompt = f"""You are the '{role}' independent coding worker for !Scale.
Global goal from project owner: {issue['title']}\n{issue['body']}
Your specific independent assignment: {job['task']}
Code writing permitted: {str(job['write']).lower()}
Allowed paths: {json.dumps(job['paths'])}
Your workspace is an isolated checkout of the latest development candidate, not stable main.
You may inspect the whole repository, but may ONLY edit allowed paths when writing is permitted.
Do not modify .github, AGENTS.md, tools/swarm, model configurations or git metadata.
Never push, merge, tag, or publish, and never delete unrelated code.
Do not run commands that contact private credentials or external integrations.
Preserve old saves, updater safety, performance targets and offline operation.
Implement this task with focused tests where allowed. If the task is read-only, give concrete findings, affected paths, and suggested changes.
At completion produce a concise summary with observed commands/tests; clearly label anything not executed.
"""
    output = run_opencode(prompt, model=model, agent="build" if job["write"] else "plan")
    paths = changed_files()
    unexpected = [p for p in paths if not job["write"] or not permitted(p, job["paths"])]
    if unexpected:
        raise ValueError("Agent touched paths outside its scope: " + ", ".join(unexpected))
    report = Path(".scale-swarm/reports") / f"issue-{issue['number']}-{role}.md"
    report.parent.mkdir(parents=True, exist_ok=True)
    report.write_text(
        f"# !Scale swarm issue #{issue['number']} — {role}\n\n"
        f"## Assignment\n{job['task']}\n\n## Agent output (last 12,000 characters)\n\n"
        f"```text\n{output[-12000:].replace('```', "'''\n")}\n```\n\n"
        "**Note:** The branch is a candidate for review. A passing model run is not a game-build or hardware verification.\n"
    )
    return str(report), len(paths)


def main() -> None:
    p = argparse.ArgumentParser()
    p.add_argument("command", choices=("plan", "work", "validate"))
    p.add_argument("--event", default=os.environ.get("GITHUB_EVENT_PATH"))
    p.add_argument("--model", default=os.environ.get("SCALE_SWARM_MODEL", "opencode/deepseek-v4.1-flash-free"))
    p.add_argument("--plan", default="swarm-plan.json")
    p.add_argument("--role", choices=ROLES)
    a = p.parse_args()
    model_checked(a.model)
    if a.command == "validate":
        validate_plan(json.loads(Path(a.plan).read_text()))
        print("validated")
        return
    if not a.event:
        p.error("--event or GITHUB_EVENT_PATH is required")
    issue = issue_details(a.event)
    if a.command == "plan":
        obj = plan(issue, a.model)
        Path(a.plan).write_text(json.dumps(obj, separators=(",", ":")))
        outpath = os.environ.get("GITHUB_OUTPUT")
        if outpath:
            with open(outpath, "a") as file:
                file.write("matrix=" + json.dumps({"include": [{"role": x} for x in ROLES]}) + "\n")
        print(json.dumps(obj, indent=2))
    elif a.command == "work":
        if not a.role:
            p.error("work requires --role")
        obj = json.loads(Path(a.plan).read_text())
        Path(a.plan).unlink(missing_ok=True)  # artifact must not count as an agent edit
        report, edits = worker(issue, obj, a.role, a.model)
        print(f"Report: {report}; agent edits: {edits}")


if __name__ == "__main__":
    try:
        main()
    except (ValueError, RuntimeError, subprocess.TimeoutExpired) as e:
        print("SWARM ERROR:", str(e), file=sys.stderr)
        sys.exit(1)