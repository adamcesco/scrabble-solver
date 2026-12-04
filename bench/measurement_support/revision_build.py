"""Build a measurement worker with the solver and driver belonging to its Git revision."""
import subprocess
from pathlib import Path

from .benchmark_inputs import ROOT, sha256

BASELINE = "2dde5e1500ac6ce61382359c2b88f6b16a212eef"
FLAGS = ["-std=c++17", "-O2", "-march=x86-64", "-Iinclude", "-Isrc", "-Ibench/measurement_support"]


def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT, text=True).strip()


def build_worker(target, revision, name, *, shared_driver=None, extra_flags=()):
    revision = git("rev-parse", "--verify", revision + "^{commit}")
    driver = f"bench/selective_anagram/{name}.cpp"
    paths = ["src", "include", "bench/measurement_support"]
    current_api = bool(git("ls-tree", "--name-only", revision, "include/solver.h"))
    if shared_driver and not current_api:
        raise ValueError(f"{revision} predates the supported solver API")
    if current_api:
        if shared_driver is None:
            paths.append(driver)
        if name == "qualification":
            paths.append("tests")
    target.mkdir()
    archive = target / "source.tar"
    subprocess.run(["git", "archive", "--output", archive, revision, *paths], cwd=ROOT, check=True)
    subprocess.run(["tar", "-xf", archive, "-C", target], check=True)
    flags = [*FLAGS, *extra_flags]
    if shared_driver:
        driver = shared_driver.name
        (target / driver).write_bytes(shared_driver.read_bytes())
    if current_api:
        sources = [str(p.relative_to(target)) for p in sorted((target / "src").glob("*.cpp"))
                   if p.name != "main.cpp"]
        if name == "qualification":
            flags.extend(["-Itests", "-DSCRABBLE_TRACE_PLACEMENTS", "-UNDEBUG"])
            sources.append("tests/placement_trace.cpp")
    else:
        # Inputs from rack_neighbor_build.py at the pinned pre-refactor baseline.
        sources = [
            "src/board.cpp", "src/perpendicular_checks.cpp", "src/word_table.cpp",
            "src/word_pattern_table.cpp", "src/utils.cpp", "src/solvers/shared/rack_subsets.cpp",
            "src/solvers/rack_neighbor/solver.cpp",
        ]
        # The reference cache reader predates the driver, so take it from the release checkout.
        source = subprocess.check_output(["git", "show", f"{BASELINE}:{driver}"], cwd=ROOT)
        driver = f"{name}.cpp"
        (target / driver).write_bytes(source)
    command = ["clang++", *flags, driver, *sources, "-o", "worker"]
    subprocess.run(command, cwd=target, check=True)
    return dict(revision=revision, command=command, driver_sha256=sha256(target / driver),
                binary_sha256=sha256(target / "worker"))
