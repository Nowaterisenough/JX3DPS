import os
from pathlib import Path
import subprocess
import tempfile
import unittest

from changelog import changes, previous_release, release_base, render
from notes_feed import entries, history


class ReleaseNotesTest(unittest.TestCase):
    def test_structured_entries(self):
        rows = entries(["feat(editor)!: 新命令", "feat(editor)!: 新命令", "perf: 加速",
                        "fix: 修复输出", "docs: 说明", "ci: 打包", "another subject"])
        self.assertEqual([r["type"] for r in rows],
                         ["feature", "performance", "fix", "documentation", "other", "other"])
        self.assertEqual(rows[0], dict(type="feature", scope="editor", title="新命令", breaking=True))
        self.assertEqual(history("v1", "", ["fix: 修复"], set())["releases"][0]["previous"], "")

    def test_published_ancestor_and_grouping(self):
        cwd = Path.cwd()
        with tempfile.TemporaryDirectory() as temp:
            os.chdir(temp)
            try:
                def git(*args):
                    return subprocess.check_output(["git", *args], encoding="utf-8").strip()

                def commit(message):
                    git("commit", "--allow-empty", "-m", message)
                    return git("rev-parse", "HEAD")

                git("init", "-q", "-b", "master")
                git("config", "user.email", "dev@example.org")
                git("config", "user.name", "Local Author")
                commit("first")
                git("tag", "-a", "v1", "-m", "first release")
                git("checkout", "-qb", "feature")
                first = commit("fix(core): 修复输出")
                git("tag", "v2-rc")
                git("tag", "draft")
                git("tag", "tag-only")
                second = commit("fix(core): 修复输出")
                third = commit("feat(core)!: 增加会话")
                git("checkout", "-q", "master")
                commit("ordinary [change]")
                git("merge", "--no-ff", "feature", "-m", "merge feature")
                head = git("rev-parse", "HEAD")
                git("tag", "v2")
                releases = [dict(tag_name=n, prerelease=n=="v2-rc", draft=n=="draft")
                            for n in ("v2", "draft", "v2-rc", "v1")]
                base = previous_release(head, "v2", releases)
                self.assertEqual(base, "v1")
                previous = git("rev-parse", "v1^{commit}")
                self.assertEqual(release_base("owner/repo", head, "v2", base, previous), (base, previous))
                self.assertEqual(release_base("owner/repo", head, "v2", "", ""), ("", ""))
                with self.assertRaises(ValueError):
                    release_base("owner/repo", head, "v2", base, head)
                git("tag", "v3")  # A second publication of the same commit.
                published = [dict(tag_name=name, published_at=date, draft=False, prerelease=False)
                             for name, date in (("v3", "2026-11-03"), ("v2", "2026-11-02"), ("v1", "2026-11-01"))]
                self.assertEqual(previous_release(head, "v2", published), "v1")
                self.assertEqual(previous_release(head, "v3", published), "v2")
                commits = changes(head, base)
                self.assertEqual(len(commits), 4)
                body = render("owner/repo", "v2", base, commits, {first: "one", second: "two"})
                self.assertIn("### Bug Fixes（2）", body)
                self.assertIn("### Features（1）", body)
                self.assertEqual(body.count("修复输出"), 1)
                fix = next(line for line in body.splitlines() if "修复输出" in line)
                for value in (first, second, "@one", "@two"):
                    self.assertIn(value, fix)
                self.assertIn(third, body)
                self.assertIn("破坏性变更", body)
                self.assertIn(r"ordinary \[change\] by Local Author", body)
                self.assertNotIn("merge feature", body)
                self.assertIsNone(previous_release(head, "first", []))
                self.assertEqual(len(changes(head, None)), 5)
                self.assertEqual(changes(head, "v2"), [])
                # Neither unpublished tags nor tags reachable only on a side branch
                # are release boundaries. The same commit may have multiple tags.
                git("tag", "v7")
                next_sha = commit("perf(runtime): 加速")
                feed = history("v8", "v7", [row[2] for row in changes(next_sha, "v7")],
                               {"v1", "v2", "v2-rc", "v3", "v7"})
                self.assertEqual(feed["schema"], 1)
                self.assertEqual([r["version"] for r in feed["releases"]], ["v8", "v7", "v1"])
                self.assertEqual(feed["releases"][0]["changes"][0]["title"], "加速")
                self.assertEqual(len(feed["releases"][1]["changes"]), 3)
                self.assertEqual(len(history("v8", "v7", [], {"v1"}, limit=2)["releases"]), 2)
            finally:
                os.chdir(cwd)


if __name__ == "__main__":
    unittest.main()
