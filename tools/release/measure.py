"""Measure the current build and a local rebuild of the previous release in one job."""
import argparse
import functools
import json
import math
import os
import platform
import shutil
import subprocess
import tempfile
import threading
import uuid
from contextlib import contextmanager, ExitStack
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

FIGHTS, SECONDS, SEED, REPEATS = 100000, 300, "42", 3
WARMUP = 256
PAIR_METHOD = "same-job-rebuild-v1"


def native(exe, output, scene, count):
    output.unlink(missing_ok=True)
    subprocess.run([exe, "--pgo-workload", scene, "batch", str(count), "1", SEED, output],
                   check=True, timeout=360)
    r = json.loads(output.read_text(encoding="utf8"))
    return {"elapsed": r["seconds"], "count": int(r["primary"]["count"]),
            "checksum": r["primary"]["checksum"], "damage": r["totalDamage"]}


def desktop_schools(exe):
    catalog = json.loads(subprocess.check_output([exe, "--pgo-workload", "--list-schools"], encoding="utf8", timeout=60))
    if not isinstance(catalog, dict) or not catalog:
        raise ValueError("invalid desktop school catalog")
    return catalog


def collect(schools, run, baseline=None, fights=FIGHTS, repeats=REPEATS, *, previous=None):
    """Interleave local executables/workers. Never accept timings from another job."""
    if not schools:
        raise ValueError("empty school catalog")
    rows = {}
    for index, (scene, name) in enumerate(schools.items()):
        variants = [("seconds", run)]
        row = {"name": name, "seconds": []}
        if baseline:
            variants.append(("baseline_seconds", baseline))
            row["baseline_seconds"] = []
        if previous and previous[0].get(scene) == name:
            variants.append(("previous", previous[1]))
            row["previous"] = {"name": name, "seconds": []}
        for repeat in range(-1, repeats):
            count = WARMUP if repeat < 0 else fights
            # With GCC's third (non-PGO) variant each one gets every position once.
            start = (index + repeat) % len(variants)
            for key, sample in variants[start:] + variants[:start]:
                if key == "previous" and key not in row:
                    continue
                try:
                    result = sample(scene, count)
                    elapsed = result["elapsed"]
                    if result["count"] != count or not math.isfinite(elapsed) or elapsed <= 0:
                        raise ValueError(f"invalid {key} timing: {scene}, round {repeat + 1}")
                    if repeat < 0:
                        continue
                    # PGO must preserve results. A release can legitimately change
                    # the default rotation, so validate its repetitions separately.
                    target = row["previous"] if key == "previous" else row
                    for field in ("damage", "checksum"):
                        if target.setdefault(field, result[field]) != result[field]:
                            raise ValueError(f"inconsistent {key} {field}: {scene}, round {repeat + 1}")
                    target["seconds" if key == "previous" else key].append(elapsed)
                except Exception as error:
                    if key != "previous":
                        raise
                    print(f"Skipping previous revision for {scene}: {error}", flush=True)
                    del row["previous"]
        rows[scene] = row
        print(f"Measured {scene} ({index + 1}/{len(schools)})", flush=True)
    return rows


def train_release_gcc(build_dir, exe, output, schools, *, source=None, env=None):
    """Train the exact CI build directory; keep its selected compiler, Qt and package identity."""
    def rebuild(mode):
        subprocess.run(["cmake", "-S", source or Path(__file__).resolve().parents[2], "-B", build_dir,
                        f"-DJX3DPS_DESKTOP_PGO={mode}"], check=True, env=env)
        subprocess.run(["cmake", "--build", build_dir, "--target", "JX3DPSDesktop"], check=True, env=env)

    rebuild("GENERATE")
    # GCC otherwise merges stale execution counts on a repeated build.
    profiles = [build_dir / "src/CMakeFiles/JX3DPS.dir/engine/engine.cpp.gcda",
                build_dir / "apps/desktop/CMakeFiles/DesktopWorkbench.dir/batch_worker.cpp.gcda"]
    for path in profiles:
        path.unlink(missing_ok=True)
    for scene in schools:
        for mode, count in (("batch", 512), ("gains", 64)):
            subprocess.run([exe, "--pgo-workload", scene, mode, str(count), "1", "713", output], check=True, timeout=360, env=env)
    for path in profiles:
        if not path.is_file() or not path.stat().st_size:
            raise ValueError(f"missing GCC training data: {path}")
    rebuild("USE")


@contextmanager
def worker(client, site):
    class Static(SimpleHTTPRequestHandler):
        def log_message(self, *args): pass
    handler = functools.partial(Static, directory=str(site))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server:
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        page = client.new_page()
        thread.start()
        try:
            # A same-origin blank asset avoids starting the UI's automatic first run.
            page.goto(f"http://127.0.0.1:{server.server_port}/icons.json")
            schools = page.evaluate("""async () => {
                const w = new Worker('./ui/worker.js', {type:'module'});
                window.simWorker = w;
                const ready = await new Promise((resolve,reject)=>{
                    const timeout=setTimeout(()=>reject(Error("WASM initialization timeout")),60000);
                    w.onerror=e=>{clearTimeout(timeout);reject(Error(e.message));};
                    w.onmessage=e=>{clearTimeout(timeout);if(e.data.type==='ready')resolve(e.data);else reject(Error(e.data.error));};
                });
                window.macros = ready.defaults;
                return Object.fromEntries(ready.schools.map(s => [s.code, s.name]));
            }""")
            def once(scene, count):
                page.bring_to_front()
                return page.evaluate("""async args => {
                    const [scene,iterations,seconds,seed] = args;
                    const worker = window.simWorker;
                    return new Promise((resolve,reject)=>{
                        const timer=setTimeout(()=>reject(Error('WASM benchmark timeout')),360000);
                        worker.onerror=e=>{clearTimeout(timer);reject(Error(e.message));};
                        worker.onmessage=({data})=>{
                            if(data.type==='progress')return;
                            clearTimeout(timer);
                            if(data.type!=='result'){reject(Error(data.error || data.type));return;}
                            const r=data.result;
                            resolve({elapsed:data.elapsed,count:r.completed,checksum:r.checksum,
                                damage:r.skills.reduce((n,s)=>n+BigInt(s.damage),0n).toString()});
                        };
                        worker.postMessage({type:'run',request:{scenario:scene,iterations,seconds,seed,
                            attributes:{},macro:window.macros[scene]}});
                    });
                }""", [scene,count,SECONDS,SEED])
            yield schools, once
        finally:
            server.shutdown()
            thread.join()
            page.close()


def cpu_model():
    if Path("/proc/cpuinfo").is_file():
        for line in Path("/proc/cpuinfo").read_text().splitlines():
            if line.startswith("model name"): return line.split(":",1)[1].strip()
    if platform.system()=="Darwin":
        return subprocess.check_output(["sysctl","-n","machdep.cpu.brand_string"],text=True).strip()
    return platform.processor() or platform.machine()


def configure_desktop(source, build, env):
    """Use the same Release configuration for both checkouts in the matrix job."""
    query = build / ".cmake/api/v1/query"
    query.mkdir(parents=True, exist_ok=True)
    (query / "toolchains-v1").touch()
    command = ["cmake", "-S", source, "-B", build, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
               "-DJX3DPS_DESKTOP_WORKLOAD=ON", "-DCMAKE_POLICY_VERSION_MINIMUM=3.5",
               f"-DCMAKE_LIBRARY_OUTPUT_DIRECTORY={build.resolve().as_posix()}/bin",
               "-DCMAKE_BUILD_RPATH_USE_ORIGIN=ON"]
    if env["JX3DPS_BUILD_ID"] == "macos-arm64-appleclang":
        command.append("-DCMAKE_OSX_ARCHITECTURES=arm64")
    subprocess.run(command, check=True, env=env)


def desktop_compiler(build):
    reply = build / ".cmake/api/v1/reply"
    index = json.loads(next(reply.glob("index-*.json")).read_bytes())
    chains = json.loads((reply / index["reply"]["toolchains-v1"]["jsonFile"]).read_bytes())
    compiler = next(t["compiler"] for t in chains["toolchains"] if t["language"] == "CXX")
    family = {"GNU": "gcc", "MSVC": "msvc", "Clang": "clang", "AppleClang": "appleclang"}[compiler["id"]]
    return family, compiler["version"]


def build_previous(args, tmp):
    """Rebuild the pinned release with this job's compiler, outside the package directory."""
    source = args.previous_source.resolve()
    actual = subprocess.check_output(["git", "-C", source, "rev-parse", "HEAD"], text=True).strip()
    if actual != args.previous_sha or not (source / ".git").exists():
        raise ValueError("previous checkout does not match the pinned commit")
    build = tmp / "previous-build"
    if args.site:
        subprocess.run(["emcmake", "cmake", "-S", source, "-B", build, "-G", "Ninja",
                        "-DCMAKE_BUILD_TYPE=Release"], check=True)
        subprocess.run(["cmake", "--build", build, "--target", "jx3dps_web"], check=True)
        return build / "out"

    env = dict(os.environ, JX3DPS_RELEASE_TAG=args.previous_tag, JX3DPS_BUILD_ID=args.build)
    configure_desktop(source, build, env)
    if " ".join(desktop_compiler(build)) != args.compiler:
        raise ValueError("previous build selected a different compiler")
    subprocess.run(["cmake", "--build", build, "--target", "JX3DPSDesktop"], check=True, env=env)
    exe = Path((build / "desktop-workload-Release.txt").read_text(encoding="utf8").strip())
    if not exe.resolve().is_relative_to(build.resolve()):
        raise ValueError("previous executable is outside its build directory")
    if args.train_gcc_build:
        train_release_gcc(build, exe, tmp / "train.json", desktop_schools(exe), source=source, env=env)
    return exe


def desktop_variants(args, tmp, stack):
    exe = args.desktop.resolve()
    schools = desktop_schools(exe)
    run = functools.partial(native, exe, tmp / "current.json")
    baseline = None
    if args.train_gcc_build:
        build_dir = args.train_gcc_build.resolve()
        cache = (build_dir / "CMakeCache.txt").read_text(encoding="utf8").splitlines()
        if "JX3DPS_SHARED_ENGINE:BOOL=OFF" not in cache or "JX3DPS_DESKTOP_PGO:STRING=OFF" not in cache:
            raise ValueError("paired GCC benchmark requires the initial static, non-PGO Release build")
        # Keep the loader search paths; never archive the temporary non-PGO copy.
        fd, path = tempfile.mkstemp(prefix="benchmark-off-", suffix=exe.suffix, dir=exe.parent)
        os.close(fd)
        plain = Path(path)
        stack.callback(plain.unlink, missing_ok=True)
        shutil.copy2(exe, plain)
        train_release_gcc(build_dir, exe, tmp / "train.json", schools)
        baseline = functools.partial(native, plain, tmp / "plain.json")
    return schools, run, baseline


def measure(args, *, fights=FIGHTS):
    # The ID belongs to this invocation, never to a runner label or CPU model.
    session = uuid.uuid4().hex
    with tempfile.TemporaryDirectory() as directory, ExitStack() as stack:
        tmp = Path(directory).resolve()
        previous = None
        if args.previous_sha:
            try:
                previous = build_previous(args, tmp)
            except (OSError, subprocess.SubprocessError, ValueError, KeyError, StopIteration) as error:
                print(f"Previous build unavailable, measuring current only: {error}", flush=True)

        version = None
        baseline = None
        if args.site:
            from playwright.sync_api import sync_playwright
            pw = stack.enter_context(sync_playwright())
            client = pw.chromium.launch(channel=args.channel, headless=True)
            stack.callback(client.close)
            version = client.version
            schools, run = stack.enter_context(worker(client, args.site.resolve()))
        else:
            schools, run, baseline = desktop_variants(args, tmp, stack)

        reference = None
        if previous:
            try:
                if args.site:
                    reference = stack.enter_context(worker(client, previous))
                else:
                    reference = (desktop_schools(previous), functools.partial(native, previous, tmp / "previous.json"))
            except Exception as error:
                print(f"Previous workload unavailable, measuring current only: {error}", flush=True)

        rows = collect(schools, run, baseline, fights=fights, previous=reference)

    metadata = dict(session=session, build=args.build, compiler=args.compiler, runner=args.runner,
                    cpu=cpu_model(), arch=platform.machine(), browser=version, workers=1, iterations=fights,
                    duration=SECONDS, seed=SEED, warmup=WARMUP, repeats=REPEATS,
                    optimization="GCC PGO" if args.train_gcc_build else "Release")
    old_rows = {code: row.pop("previous") for code, row in rows.items() if "previous" in row}
    report = dict(metadata, sha=args.sha, scenes=rows)
    if old_rows:
        report["previous"] = dict(metadata, tag=args.previous_tag, sha=args.previous_sha,
                                  method=PAIR_METHOD, scenes=old_rows)
    return report


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--desktop", type=Path)
    group.add_argument("--site", type=Path)
    parser.add_argument("--train-gcc-build", type=Path, help="Train GCC and compare with the original static Release executable")
    parser.add_argument("--channel", help="Installed Chromium channel, e.g. msedge")
    parser.add_argument("--previous-source", type=Path)
    parser.add_argument("--previous-tag", default="")
    parser.add_argument("--previous-sha", default="")
    for name in ("build", "compiler", "runner", "sha", "output"):
        parser.add_argument("--" + name, required=True)
    args = parser.parse_args()
    if args.train_gcc_build and (not args.desktop or not args.build.endswith("-gcc")):
        parser.error("--train-gcc-build requires a GCC desktop build")
    if bool(args.previous_tag) != bool(args.previous_sha) or (args.previous_sha and not args.previous_source):
        parser.error("a previous release requires its checkout, tag and commit")
    report = measure(args)
    output = Path(args.output)
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf8")
