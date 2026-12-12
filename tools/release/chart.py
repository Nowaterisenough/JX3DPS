"""Validate release workloads and display only within-session timing comparisons."""
import argparse
import json
import math
import statistics
from pathlib import Path
from urllib.parse import quote
from measure import FIGHTS, PAIR_METHOD, REPEATS, SECONDS, SEED, WARMUP

BUILDS = {"windows-x86_64-gcc":"Windows GCC","windows-x86_64-msvc":"Windows MSVC",
          "windows-x86_64-clang":"Windows Clang","linux-x86_64-gcc":"Linux GCC",
          "macos-arm64-appleclang":"macOS AppleClang","web-wasm32-emscripten":"WebAssembly"}
WORKLOAD_FIELDS = ("workers", "iterations", "duration", "seed", "warmup", "repeats")
PAIR_FIELDS = ("session", "build", "runner", "cpu", "arch", "compiler", "browser", "optimization", *WORKLOAD_FIELDS)


def validate_samples(values):
    if not isinstance(values, list) or len(values) != REPEATS or not all(
            type(t) in (int, float) and math.isfinite(t) and t > 0 for t in values):
        raise ValueError("invalid timing")


def paired_scenes(current, previous_tag, previous_sha):
    """A matching CPU or runner label alone cannot identify the same machine."""
    old = current.get("previous")
    if not previous_tag or not previous_sha or not old:
        return {}
    if (not current.get("session") or old.get("method") != PAIR_METHOD
            or old.get("tag") != previous_tag or old.get("sha") != previous_sha
            or any(k not in current or k not in old or old[k] != current[k] for k in PAIR_FIELDS)):
        return {}
    pairs = {}
    for code, row in current["scenes"].items():
        prior = old.get("scenes", {}).get(code)
        if not prior or any(prior.get(key) != row[key] for key in ("name", "checksum", "damage")):
            continue
        try:
            validate_samples(prior.get("seconds"))
        except ValueError:
            continue
        pairs[code] = prior
    return pairs


def median(row):
    return statistics.median(row["seconds"])


def change(current, previous):
    return median(current) / median(previous) - 1


def release_bars(current, previous_scenes, tag, previous_tag, path, cjk):
    import matplotlib.pyplot as plt

    current_scenes = current["scenes"]
    schools = sorted(current_scenes)
    with plt.rc_context({"font.family": cjk or "sans-serif"}):
        fig, ax = plt.subplots(figsize=(9, 1.8 + len(schools) * .48), layout="constrained")
        positions = {school: i for i, school in enumerate(schools)}
        old_label = f"上版同机复测 {previous_tag}" if cjk else f"Previous · retested {previous_tag}"
        new_label = f"本版 {tag}" if cjk else f"Current {tag}"
        series = [(previous_scenes, old_label, -.18, "#96aabd"), (current_scenes, new_label, .18, "#18746a")]
        longest = 0
        for scenes, version, offset, color in series:
            times = {code: median(scenes[code]) for code in schools if code in scenes}
            if times:
                longest = max(longest, max(times.values()))
                bars = ax.barh([positions[s] + (offset if s in previous_scenes else 0) for s in times],
                               list(times.values()), height=.32 if previous_scenes else .52, color=color, label=version)
                ax.bar_label(bars, fmt="%.2f", padding=3, fontsize=8)

        labels = []
        for code, y in positions.items():
            row = current_scenes[code]
            labels.append(row.get("name", code.upper()) if cjk else code.upper())
            if not previous_scenes:
                continue
            delta, color = "—", "#67737a"
            if code in previous_scenes:
                difference = change(row, previous_scenes[code])
                delta = f"{difference:+.1%}"
                if difference:
                    color = "#166958" if difference < 0 else "#98451e"
            ax.text(.99, y, delta, transform=ax.get_yaxis_transform(), ha="right", va="center", color=color, fontsize=10)

        ax.set_yticks(range(len(schools)), labels)
        ax.set_ylim(len(schools) - .5, -.5)
        ax.set_xlim(0, longest * (1.32 if previous_scenes else 1.16))
        title = "各心法批跑耗时" if cjk else "Batch time by school"
        ax.set_title(f"{BUILDS[current['build']]} · {title}", loc="left", fontsize=16, pad=34)
        stats = f"{current['iterations']:,} 场 · {current['repeats']} 轮中位数（秒）" if cjk else f"{current['iterations']:,} fights · median of {current['repeats']} runs (s)"
        ax.set_xlabel(stats)
        if previous_scenes:
            ax.text(.99, 1.01, "耗时变化" if cjk else "Change", transform=ax.transAxes, ha="right")
        ax.legend(loc="lower left", bbox_to_anchor=(0, 1), frameon=False, ncols=2, borderaxespad=0)
        ax.grid(axis="x", alpha=.15)
        ax.set_axisbelow(True)
        ax.spines[["top", "right", "left"]].set_visible(False)
        ax.tick_params(axis="y", length=0)
        fig.savefig(path, dpi=150)
        plt.close(fig)


def overview(by_id, pairs, catalog, path, cjk):
    """Each cell compares one build to itself. No cross-machine speed ranking."""
    import matplotlib.pyplot as plt
    from matplotlib.colors import LinearSegmentedColormap

    ids = list(by_id)
    schools = sorted(catalog)
    with plt.rc_context({"font.family": cjk or "sans-serif"}):
        if any(pairs.values()):
            values = [[change(by_id[k]["scenes"][s], pairs[k][s]) if s in pairs[k] else math.nan
                       for k in ids] for s in schools]
            fig, ax = plt.subplots(figsize=(max(7, len(ids)*1.7), 2+len(schools)*.41), layout="constrained")
            cmap = LinearSegmentedColormap.from_list("changes", ["#92d4be", "#f9fafa", "#edb487"])
            cmap.set_bad("#eef0f2")
            ax.imshow(values, cmap=cmap, vmin=-.2, vmax=.2, aspect="auto")
            for i, row in enumerate(values):
                for j, value in enumerate(row):
                    ax.text(j, i, "—" if math.isnan(value) else f"{value:+.1%}",
                            ha="center", va="center", fontsize=9)
            ax.set_yticks(range(len(schools)), [catalog[s] if cjk else s.upper() for s in schools])
            ax.set_xticks(range(len(ids)), [BUILDS[k].replace(" ", "\n") for k in ids])
            ax.xaxis.tick_top()
            ax.tick_params(length=0, pad=7)
            ax.set_title("各构建相对上版的同机耗时变化" if cjk else "Time change vs. previous release on the same machine",
                         pad=15)
            ax.set_xlabel("每列独立复测，负值表示用时缩短。灰色表示缺少可比数据。" if cjk else
                          "Each column uses its own local baseline. Negative is faster. Grey means unpaired.", labelpad=10)
        else:
            # Keep the existing overview asset even for a first release.
            fig, ax = plt.subplots(figsize=(9, 1.6 + .45 * len(ids)), layout="constrained")
            ax.axis("off")
            ax.set_title("本版测试覆盖范围 · 暂无同机对照" if cjk else "Current release coverage · no paired measurements")
            rows = [[BUILDS[k], by_id[k]["arch"], str(len(by_id[k]["scenes"]))] for k in ids]
            headers = ["构建", "架构", "已验证心法"] if cjk else ["Build", "Architecture", "Verified schools"]
            table = ax.table(cellText=rows, colLabels=headers, cellLoc="center", loc="center")
            table.scale(1, 1.6)
        fig.savefig(path, dpi=150)
        plt.close(fig)


def comparison_section(by_id, pairs, out, download_url, tag, previous_tag, cjk):
    url = f"{download_url}/{quote(tag, safe='')}/"
    sample = next(iter(by_id.values()))
    lines = ["## 各心法批跑耗时", "",
             f"本版 `{tag}` 使用各心法的默认宏和配置。每个程序先预热 {WARMUP} 场，"
             f"每轮 {sample['iterations']:,} 场，每场 {SECONDS} 秒，单工作线程，种子 {SEED}，取 {REPEATS} 轮中位数。",
             ""]
    if any(pairs.values()):
        lines += [f"每种构建在同一台机器上用相同工具链重编上版 `{previous_tag}`，与本版交替运行。"
                  "耗时变化为 `（本版 ÷ 上版同机复测 − 1）× 100%`，负值表示用时缩短。"
                  "各构建使用各自的测试机，不能据此给不同平台或编译器排名。",
                  "", f"![各心法同机耗时变化]({url}performance.png)", ""]
    elif previous_tag:
        lines += [f"没有上版 `{previous_tag}` 的有效同机复测数据，仅展示本版实测耗时。", ""]
    else:
        lines += ["首次发布，仅展示本版实测耗时。", ""]
    lines += ["桌面计时包含批跑和统计汇总，Web 在 Chromium Worker 中计时。"
              "仅对两版总伤害与校验值一致且采样完整的心法计算变化，其他心法只列本版。"
              f"[下载本次逐轮数据和校验值]({url}performance.json)", ""]
    for build, current in by_id.items():
        prior = pairs[build]
        compiler = current["compiler"] + (f" / Chromium {current['browser']}" if current["browser"] else "")
        lines += [f"### {BUILDS[build]}", "", f"{current['runner']} · {current['cpu']} · {compiler}", ""]
        if previous_tag and len(prior) != len(current["scenes"]):
            if not prior:
                lines += ["本构建没有可比的上版同机样本。", ""]
            else:
                lines += ["部分心法缺少同机样本或模拟结果不同，变化栏标为「—」。", ""]
        filename = f"performance-comparison-{build}.png"
        release_bars(current, prior, tag, previous_tag, out / filename, cjk)
        lines += [f"![{BUILDS[build]} 各心法批跑耗时]({url}{filename})", ""]
        gcc = build.endswith("-gcc")
        headings = ["心法", "本版（秒）"]
        if prior:
            headings += ["上版同机复测（秒）", "耗时变化"]
        if gcc:
            headings += ["本版普通 GCC（秒）", "PGO 耗时降幅"]
        lines += ["<details>", "<summary>查看逐心法数据" + ("及 GCC 优化前后对照" if gcc else "") + "</summary>", ""]
        if gcc:
            lines += ["本版 GCC 发行程序使用 PGO。普通版在同一台机器交替测试，降幅为 `1 − PGO 耗时 ÷ 普通版耗时`。", ""]
        lines += ["| " + " | ".join(headings) + " |", "|---|" + "---:|"*(len(headings)-1)]
        for code in sorted(current["scenes"]):
            row = current["scenes"][code]
            cells = [row["name"], f"{median(row):.3f}"]
            if prior:
                cells += ([f"{median(prior[code]):.3f}", f"{change(row, prior[code]):+.1%}"]
                          if code in prior else ["—", "—"])
            if gcc:
                plain = statistics.median(row["baseline_seconds"])
                cells += [f"{plain:.3f}", f"{1-median(row)/plain:.1%}"]
            lines.append("| " + " | ".join(cells) + " |")
        lines += ["", "</details>", ""]
    return lines


def render(reports, out, sha, repo, tag, preview=False, *, previous_tag=None, previous_sha=None):
    expected = set(BUILDS)
    by_id = {r["build"]:r for r in reports}
    if len(by_id)!=len(reports) or (not preview and set(by_id)!=expected) or not by_id or set(by_id)-expected:
        raise ValueError("missing, duplicate or unexpected release build")
    names = {p.stem for p in (Path(__file__).resolve().parents[2] / "src/class").glob("*.cpp")}
    catalog = {code: row["name"] for code, row in reports[0]["scenes"].items()}
    if set(catalog.values()) != names or len(catalog) != len(names):
        raise ValueError("benchmark catalog differs from the shipped schools")
    iterations = reports[0]["iterations"] if preview else FIGHTS
    signatures = {}
    for r in reports:
        if (r["sha"],r["workers"],r["iterations"],r["duration"],r["seed"],r["warmup"],r["repeats"]) != (sha,1,iterations,SECONDS,SEED,WARMUP,REPEATS):
            raise ValueError(f"workload mismatch: {r['build']}")
        if {k: v["name"] for k, v in r["scenes"].items()} != catalog:
            raise ValueError(f"incomplete school set: {r['build']}")
        for scene, row in r["scenes"].items():
            validate_samples(row["seconds"])
            if r["build"].endswith("-gcc"):
                if r.get("optimization") != "GCC PGO":
                    raise ValueError(f"expected trained GCC build: {r['build']}")
                validate_samples(row["baseline_seconds"])
            sig=(int(row["checksum"]),int(row["damage"]))
            if signatures.setdefault(scene,sig)!=sig:raise ValueError(f"damage mismatch: {r['build']} / {scene}")
    import matplotlib
    matplotlib.use("Agg")
    from matplotlib import font_manager
    out.mkdir(parents=True, exist_ok=True)
    by_id = {k: by_id[k] for k in BUILDS if k in by_id}
    pairs = {k: paired_scenes(r, previous_tag, previous_sha) for k, r in by_id.items()}
    fonts = {f.name for f in font_manager.fontManager.ttflist}
    cjk = next((f for f in ("Noto Sans CJK SC", "Noto Sans CJK JP", "Microsoft YaHei", "SimHei", "PingFang SC", "Hiragino Sans GB")
                if f in fonts), None)
    overview(by_id, pairs, catalog, out / "performance.png", cjk)
    (out / "performance.json").write_text(json.dumps(list(by_id.values()), ensure_ascii=False, indent=2)+"\n", encoding="utf8")
    download_url = f"https://github.com/{repo}/releases/download"
    lines = comparison_section(by_id, pairs, out, download_url, tag, previous_tag, cjk)
    (out / "performance.md").write_text("\n".join(lines), encoding="utf8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for k in ("input", "output", "sha", "repo", "tag"):
        parser.add_argument("--" + k, required=True)
    parser.add_argument("--previous-tag")
    parser.add_argument("--previous-sha")
    args = parser.parse_args()
    render([json.loads(f.read_bytes()) for f in Path(args.input).glob("bench-*.json")],
           Path(args.output), args.sha, args.repo, args.tag,
           previous_tag=args.previous_tag, previous_sha=args.previous_sha)
