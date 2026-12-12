import tempfile
import unittest
from argparse import Namespace
from pathlib import Path
from unittest.mock import Mock, patch

import chart
import measure


SCHOOLS = {"tx": "太虚剑意", "mw": "莫问"}


def sample(seconds, calls=None, label=None, checksum="42"):
    def run(scene, count):
        if calls is not None:
            calls.append((label, scene, count))
        return dict(elapsed=seconds, count=count, damage="10000000000000001", checksum=checksum)
    return run


def paired_report():
    args = Namespace(build="macos-arm64-appleclang", sha="current", previous_tag="v1", previous_sha="previous",
                     runner="macos", compiler="clang", train_gcc_build=None, site=None)
    with patch.object(measure, "build_previous", return_value=Path("previous")), \
         patch.object(measure, "desktop_variants", return_value=(SCHOOLS, sample(3), None)), \
         patch.object(measure, "desktop_schools", return_value=SCHOOLS), \
         patch.object(measure, "native", side_effect=lambda exe, output, scene, count: sample(4)(scene, count)), \
         patch.object(measure, "cpu_model", return_value="CPU"):
        return measure.measure(args, fights=100)


class SamplingTest(unittest.TestCase):
    def test_alternating_revisions_and_warmup(self):
        calls = []
        rows = measure.collect(SCHOOLS, sample(1, calls, "current"), fights=100,
                               previous=(SCHOOLS, sample(2, calls, "previous")))
        self.assertEqual([c[0] for c in calls if c[1:] == ("tx", 100)],
                         ["current", "previous", "previous", "current", "current", "previous"])
        self.assertEqual([c[0] for c in calls if c[1:] == ("mw", 100)],
                         ["previous", "current", "current", "previous", "previous", "current"])
        self.assertEqual(sum(c[2] == measure.WARMUP for c in calls), 4)
        self.assertEqual(rows["tx"]["previous"]["seconds"], [2, 2, 2])

    def test_gcc_keeps_plain_pgo_and_previous_separate(self):
        calls = []
        rows = measure.collect(SCHOOLS, sample(3, calls, "pgo"), sample(5, calls, "plain"),
                               previous=(SCHOOLS, sample(4, calls, "old", checksum="18")))
        self.assertEqual(rows["tx"]["seconds"], [3]*3)
        self.assertEqual(rows["tx"]["baseline_seconds"], [5]*3)
        self.assertEqual(rows["tx"]["previous"]["seconds"], [4]*3)
        self.assertEqual(rows["tx"]["previous"]["checksum"], "18")
        order = [c[0] for c in calls if c[1:] == ("tx", measure.FIGHTS)]
        for i in range(3):
            self.assertEqual(set(order[i::3]), {"pgo", "plain", "old"})
        with self.assertRaisesRegex(ValueError, "inconsistent"):
            measure.collect(SCHOOLS, sample(3), sample(2, checksum="18"))

    def test_old_failure_never_substitutes_historical_or_partial_samples(self):
        old = Mock(side_effect=[sample(1)("tx", measure.WARMUP), sample(1)("tx", 100), OSError("failed")])
        rows = measure.collect(SCHOOLS, sample(2), fights=100, previous=({"tx": "太虚剑意"}, old))
        self.assertEqual(old.call_count, 3)
        self.assertTrue(all("previous" not in row and row["seconds"] == [2]*3 for row in rows.values()))
        with self.assertRaises(ValueError):
            measure.collect(SCHOOLS, sample(0), previous=(SCHOOLS, sample(1)))

    def test_unavailable_checkout_uses_only_current(self):
        args = Namespace(build="macos-arm64-appleclang", sha="current", previous_tag="v1", previous_sha="old",
                         runner="macos", compiler="clang", train_gcc_build=None, site=None)
        with patch.object(measure, "build_previous", side_effect=OSError("missing checkout")), \
             patch.object(measure, "desktop_variants", return_value=(SCHOOLS, sample(3), None)), \
             patch.object(measure, "cpu_model", return_value="CPU"):
            report = measure.measure(args)
        self.assertNotIn("previous", report)
        self.assertEqual(report["scenes"]["tx"]["seconds"], [3]*3)


class RebuildTest(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.tmp = Path(folder.name)
        self.source = self.tmp / "checkout"
        (self.source / ".git").mkdir(parents=True)
        self.build = self.tmp / "previous-build"
        self.args = Namespace(previous_source=self.source, previous_sha="old", previous_tag="v1",
                              site=None, build="linux-x86_64-gcc", compiler="gcc 16.2", train_gcc_build=Path("build"))

    def test_wrong_revision_is_never_built(self):
        with patch.object(measure.subprocess, "check_output", return_value="other"), \
             patch.object(measure.subprocess, "run") as run:
            with self.assertRaisesRegex(ValueError, "pinned commit"):
                measure.build_previous(self.args, self.tmp)
            run.assert_not_called()

    def test_previous_gcc_build_uses_separate_directory_and_profile(self):
        exe = self.build / "bin" / "JX3DPS Desktop"
        self.build.mkdir()
        (self.build / "desktop-workload-Release.txt").write_text(str(exe))
        with patch.object(measure.subprocess, "check_output", return_value="old"), \
             patch.object(measure.subprocess, "run") as run, \
             patch.object(measure, "desktop_compiler", return_value=("gcc", "16.2")), \
             patch.object(measure, "desktop_schools", return_value=SCHOOLS), \
             patch.object(measure, "train_release_gcc") as train:
            self.assertEqual(measure.build_previous(self.args, self.tmp), exe)
            configure, compile_step = run.call_args_list
            self.assertEqual(configure.args[0][1:5], ["-S", self.source.resolve(), "-B", self.build])
            self.assertIn("-DJX3DPS_DESKTOP_WORKLOAD=ON", configure.args[0])
            self.assertEqual(compile_step.args[0], ["cmake", "--build", self.build, "--target", "JX3DPSDesktop"])
            self.assertEqual(train.call_args.args[:2], (self.build, exe))
            self.assertEqual(train.call_args.kwargs["source"], self.source.resolve())
            self.assertEqual(train.call_args.kwargs["env"]["JX3DPS_RELEASE_TAG"], "v1")

    def test_previous_web_uses_the_same_sdk_and_an_isolated_site(self):
        self.args.site = Path("build-web/out")
        with patch.object(measure.subprocess, "check_output", return_value="old"), \
             patch.object(measure.subprocess, "run") as run:
            self.assertEqual(measure.build_previous(self.args, self.tmp), self.build / "out")
            configure, compile_step = run.call_args_list
            self.assertEqual(configure.args[0][:6], ["emcmake", "cmake", "-S", self.source.resolve(), "-B", self.build])
            self.assertEqual(compile_step.args[0], ["cmake", "--build", self.build, "--target", "jx3dps_web"])


class ComparisonTest(unittest.TestCase):
    def test_only_the_same_session_and_pinned_tag_qualify(self):
        current = paired_report()
        old = current["previous"]
        self.assertEqual(set(chart.paired_scenes(current, "v1", "previous")), set(SCHOOLS))
        self.assertEqual(chart.change(current["scenes"]["tx"], old["scenes"]["tx"]), -.25)
        for field in (*chart.PAIR_FIELDS, "tag", "sha", "method"):
            with self.subTest(field=field):
                edited = dict(old, **{field: "different"})
                self.assertFalse(chart.paired_scenes(dict(current, previous=edited), "v1", "previous"))
        # Identical machine model, label and workload in two separate jobs still do not qualify.
        other = paired_report()
        self.assertFalse(chart.paired_scenes(dict(current, previous=other["previous"]), "v1", "previous"))
        self.assertFalse(chart.paired_scenes(current, None, None))

    def test_incompatible_results_exclude_only_that_school(self):
        for key, value in (("checksum", "7"), ("damage", "0"), ("name", "other"),
                           ("seconds", [1, 2]), ("seconds", [1, 2, float("nan")])):
            current = paired_report()
            current["previous"]["scenes"]["tx"][key] = value
            self.assertEqual(set(chart.paired_scenes(current, "v1", "previous")), {"mw"})

    def test_report_contains_no_unpaired_delta_or_cross_build_ranking(self):
        current = paired_report()
        by_id = {current["build"]: current}
        with patch.object(chart, "release_bars") as plot:
            for sha, expected in (("previous", True), ("wrong", False)):
                pairs = {k: chart.paired_scenes(r, "v1", sha) for k, r in by_id.items()}
                body = "\n".join(chart.comparison_section(by_id, pairs, Path("."), "url", "v2", "v1", None))
                self.assertEqual("-25.0%" in body, expected)
                self.assertEqual(bool(plot.call_args.args[1]), expected)
                self.assertNotIn("v1/performance.json", body)
                self.assertNotIn("最快", body)


if __name__ == "__main__":
    unittest.main()
