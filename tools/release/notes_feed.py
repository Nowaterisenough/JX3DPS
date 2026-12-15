"""Portable changelog.json v1. No network access, build credentials or app-specific sections."""
import json
import re
import subprocess
from pathlib import Path

KINDS = {
    "feat": "feature", "feature": "feature", "fix": "fix", "bugfix": "fix", "revert": "fix",
    "perf": "performance", "improve": "improvement", "improvement": "improvement",
    "security": "security", "docs": "documentation", "doc": "documentation",
}
SUBJECT = re.compile(r"^([a-zA-Z]+)(?:\(([^()]+)\))?(!)?:\s*(.+)$")


def entries(subjects):
    result, seen = [], set()
    for subject in subjects:
        match = SUBJECT.match(subject.strip())
        kind, scope, breaking, title = match.groups() if match else ("", "", "", subject)
        title = title.strip()
        category = KINDS.get(kind.lower(), "other")
        if not title or (category, scope, title, breaking) in seen:
            continue
        seen.add((category, scope, title, breaking))
        result.append(dict(type=category, scope=scope or "", title=title, breaking=bool(breaking)))
    return result


def release(version, previous, subjects):
    return dict(version=version, previous=previous or "", changes=entries(subjects))


def git(*args):
    return subprocess.check_output(["git", *args]).decode("utf8", "replace").splitlines()


def history(tag, base, subjects, published, limit=101):
    """Use the CI-pinned predecessor, then walk published ancestors, never tag-number gaps.

    The input is the list of published tags, not every local tag. Stay on this
    release line. Never attribute an unbounded log to a truncated last entry.
    """
    result = [release(tag, base, subjects)]
    if base and limit > 1:
        tags = {}
        for line in git("for-each-ref", "--format=%(refname:strip=2) %(objectname) %(*objectname)", "refs/tags"):
            name, commit, *peeled = line.split()
            if name in published and name not in (base, tag):
                tags.setdefault(peeled[0] if peeled else commit, name)
        ancestors = git("rev-list", "--first-parent", f"refs/tags/{base}^{{commit}}")
        chain = [base] + [tags[sha] for sha in ancestors[1:] if sha in tags]
        for i, version in enumerate(chain[:limit-1]):
            prev = chain[i+1] if i+1 < len(chain) else ""
            end = f"refs/tags/{version}"
            revision = f"refs/tags/{prev}..{end}" if prev else end
            args = [] if prev else ["-n", "100"]
            messages = git("log", "--no-merges", "--topo-order", "--reverse", "--format=%s", *args, revision)
            result.append(release(version, prev, messages))
    return {"schema": 1, "releases": result}


def write(path, feed):
    Path(path).write_text(json.dumps(feed, ensure_ascii=False, separators=(",", ":")) + "\n", encoding="utf8")
