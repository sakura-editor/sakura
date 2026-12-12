"""Run CTest up to three times, retrying only failed GoogleTest cases.

Locate CTest on PATH, falling back to the executable recorded by CMake.
"""

import argparse
from decimal import Decimal
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET


def cases(report):
    return {
        f"{suite.attrib['name']}.{case.attrib['name']}": (suite, case)
        for suite in report.findall("testsuite")
        for case in suite.findall("testcase")
    }


def failed_cases(report):
    return [
        name for name, (_, case) in cases(report).items()
        if case.find("failure") is not None
    ]


def merge_results(report, retry, selected):
    original_cases = cases(report)
    retry_cases = cases(retry)
    if set(retry_cases) != set(selected):
        raise RuntimeError("GoogleTest retry did not report exactly the selected cases.")
    for name, (_, case) in retry_cases.items():
        if case.get("status") != "run":
            raise RuntimeError(f"GoogleTest retry did not run {name}.")
        suite, previous = original_cases[name]
        index = list(suite).index(previous)
        suite.remove(previous)
        suite.insert(index, case)

    for node in [*report.findall("testsuite"), report]:
        children = (
            node.findall("testcase") if node.tag == "testsuite"
            else node.findall("testsuite/testcase")
        )
        totals = {
            "tests": len(children),
            "failures": sum(case.find("failure") is not None for case in children),
            "disabled": sum(case.get("status") == "notrun" for case in children),
            "errors": sum(case.find("error") is not None for case in children),
            "skipped": sum(case.find("skipped") is not None for case in children),
            "time": sum((Decimal(case.get("time", "0")) for case in children), Decimal(0)),
        }
        for name, value in totals.items():
            if name in node.attrib:
                node.set(name, str(value))


def coverage_tool(build_dir):
    for line in (build_dir / "CMakeCache.txt").read_text(encoding="utf-8").splitlines():
        if line.startswith("OpenCppCoverage_EXECUTABLE:FILEPATH="):
            return line.split("=", 1)[1]
    raise RuntimeError("OpenCppCoverage_EXECUTABLE is missing from CMakeCache.txt.")


def ctest_tool(build_dir: Path) -> str:
    executable = shutil.which("ctest")
    if executable is not None:
        return executable
    cache_path = build_dir / "CMakeCache.txt"
    if cache_path.is_file():
        for line in cache_path.read_text(encoding="utf-8").splitlines():
            if line.startswith("CMAKE_CTEST_COMMAND:INTERNAL="):
                executable = line.split("=", 1)[1]
                if Path(executable).is_file():
                    return executable
                break
    raise FileNotFoundError(
        f"CTest was not found on PATH or at CMAKE_CTEST_COMMAND in {cache_path}. "
        "Add CTest to PATH or regenerate the CMake build directory."
    )


def _prepare_gtest_attempt(
    xml_path: Path,
    coverage_path: Path,
    previous_coverage: Path,
    env: dict[str, str],
    selected: list[str],
    attempt: int,
    runs_coverage: bool,
) -> None:
    xml_path.unlink(missing_ok=True)
    if attempt:
        env["GTEST_FILTER"] = ":".join(selected)
        print(f"Retry {attempt}: GTEST_FILTER={env['GTEST_FILTER']}", flush=True)
    if runs_coverage:
        shutil.copyfile(coverage_path, previous_coverage)
    coverage_path.unlink(missing_ok=True)


def _update_gtest_report(
    xml_path: Path, report: ET.Element | None, selected: list[str]
) -> ET.Element:
    if not xml_path.exists():
        raise RuntimeError("GoogleTest XML is missing; cannot safely retry a crash.")
    current = ET.parse(xml_path).getroot()
    if current.tag != "testsuites":
        raise RuntimeError("Unexpected GoogleTest XML root.")
    if report is None:
        report = current
    else:
        merge_results(report, current, selected)
    ET.ElementTree(report).write(xml_path, encoding="utf-8", xml_declaration=True)
    return report


def _merge_coverage(
    build_dir: Path,
    source_dir: Path,
    coverage_path: Path,
    previous_coverage: Path,
    merged_coverage: Path,
) -> None:
    if not coverage_path.exists():
        raise RuntimeError("OpenCppCoverage did not produce binary coverage.")
    subprocess.run([
        coverage_tool(build_dir),
        "--input_coverage", str(previous_coverage),
        "--input_coverage", str(coverage_path),
        "--export_type", f"binary:{merged_coverage}",
        "--export_type", f"cobertura:{source_dir / 'tests1-coverage.xml'}",
    ], check=True)
    shutil.copyfile(merged_coverage, coverage_path)


def _validate_success(report: ET.Element | None) -> None:
    if report is not None and failed_cases(report):
        raise RuntimeError("CTest succeeded but GoogleTest still reports failures.")


def _read_retry_targets(
    failed_log: Path, report: ET.Element | None, selected: list[str]
) -> tuple[set[str], list[str]]:
    if not failed_log.exists():
        raise RuntimeError("CTest failed without LastTestsFailed.log.")
    failed = {
        line.split(":", 1)[1]
        for line in failed_log.read_text(encoding="utf-8").splitlines() if line
    }
    if not failed:
        raise RuntimeError("CTest failed without identifying failed tests.")
    if failed & {"CoverageTest", "UnitTest"}:
        if report is None:
            raise RuntimeError("GoogleTest XML is missing; cannot safely retry a crash.")
        selected = failed_cases(report)
        if not selected:
            raise RuntimeError("CTest failed without retryable GoogleTest case failures.")
    return failed, selected


def run_tests(build_dir: Path, config: str, source_dir: Path) -> int:
    configuration = {"Debug": "Debug", "Release": "Release"}.get(config)
    if configuration is None:
        raise ValueError("config must be Debug or Release.")
    build_dir = build_dir.resolve()
    xml_path = source_dir / "tests1-googletest.xml"
    coverage_path = source_dir / "tests1-coverage.cov"
    failed_log = build_dir / "Testing" / "Temporary" / "LastTestsFailed.log"
    command = [
        ctest_tool(build_dir), "--test-dir", str(build_dir), "-C", configuration,
        "--output-on-failure", "--no-tests=error", "-V",
    ]
    env = os.environ.copy()
    # Always start with the whole suite, regardless of the caller's filter.
    env.pop("GTEST_FILTER", None)
    env.pop("GTEST_REPEAT", None)
    report = None
    selected = []
    failed = set()
    with tempfile.TemporaryDirectory(prefix="ctest-retry-", dir=build_dir) as temporary:
        previous_coverage = Path(temporary) / "previous.cov"
        merged_coverage = Path(temporary) / "merged.cov"
        failed_log.unlink(missing_ok=True)
        attempt = 0
        while True:
            runs_gtest = attempt == 0 or bool(failed & {"CoverageTest", "UnitTest"})
            runs_coverage = "CoverageTest" in failed
            if runs_gtest:
                _prepare_gtest_attempt(
                    xml_path, coverage_path, previous_coverage, env, selected,
                    attempt, runs_coverage,
                )
            result = subprocess.run(
                command + (["--rerun-failed"] if attempt else []), env=env, check=False
            )
            if runs_gtest:
                report = _update_gtest_report(xml_path, report, selected)
            if runs_coverage:
                _merge_coverage(
                    build_dir, source_dir, coverage_path, previous_coverage,
                    merged_coverage,
                )
            if result.returncode == 0:
                _validate_success(report)
                return 0
            failed, selected = _read_retry_targets(failed_log, report, selected)
            if attempt == 2:
                return result.returncode
            attempt += 1


def main(argv: list[str]) -> int:
    """Validate command-line arguments and return a process exit code."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--test-dir", type=Path, required=True)
    parser.add_argument("--config", choices=["Debug", "Release"], required=True)
    args = parser.parse_args(argv)
    return run_tests(args.test_dir, args.config, Path(__file__).resolve().parents[3])


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
