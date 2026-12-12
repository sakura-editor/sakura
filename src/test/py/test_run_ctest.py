import importlib.util
from pathlib import Path
import subprocess
import xml.etree.ElementTree as ET

import pytest


@pytest.fixture
def runner(monkeypatch):
    path = Path(__file__).resolve().parents[2] / "main" / "py" / "run_ctest.py"
    spec = importlib.util.spec_from_file_location("run_ctest", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    monkeypatch.setattr(module.shutil, "which", lambda name: "ctest")
    return module


def test_ctest_tool_prefers_path(tmp_path, monkeypatch, runner):
    executable = str(tmp_path / "ctest.exe")
    monkeypatch.setattr(runner.shutil, "which", lambda name: executable)
    assert runner.ctest_tool(tmp_path) == executable


def test_ctest_tool_uses_cmake_cache_without_path(tmp_path, monkeypatch, runner):
    executable = tmp_path / "CMake with spaces" / "ctest.exe"
    executable.parent.mkdir()
    executable.touch()
    (tmp_path / "CMakeCache.txt").write_text(
        f"CMAKE_CTEST_COMMAND:INTERNAL={executable}\n", encoding="utf-8"
    )
    monkeypatch.setattr(runner.shutil, "which", lambda name: None)
    assert runner.ctest_tool(tmp_path) == str(executable)


@pytest.mark.parametrize("cache", [
    None,
    "CMAKE_COMMAND:INTERNAL=cmake.exe\n",
    "CMAKE_CTEST_COMMAND:INTERNAL=missing-ctest.exe\n",
])
def test_missing_ctest_preserves_reports(tmp_path, monkeypatch, runner, cache):
    if cache is not None:
        (tmp_path / "CMakeCache.txt").write_text(cache, encoding="utf-8")
    xml = tmp_path / "tests1-googletest.xml"
    xml.write_text("previous report")
    log = tmp_path / "Testing" / "Temporary" / "LastTestsFailed.log"
    log.parent.mkdir(parents=True)
    log.write_text("1:UnitTest\n")
    monkeypatch.setattr(runner.shutil, "which", lambda name: None)

    def unexpected(*args, **kwargs):
        pytest.fail("Missing CTest reached subprocess execution.")

    monkeypatch.setattr(runner.subprocess, "run", unexpected)
    with pytest.raises(FileNotFoundError, match="CTest was not found on PATH"):
        runner.run_tests(tmp_path, "Debug", tmp_path)
    assert xml.read_text() == "previous report"
    assert log.read_text() == "1:UnitTest\n"


def write_report(path, results):
    root = ET.Element("testsuites", tests=str(len(results)), failures="0", time="0")
    suite = ET.SubElement(
        root, "testsuite", name="Typed/Example/0", tests=str(len(results)),
        failures="0", disabled="0", skipped="0", errors="0", time="0",
    )
    for name, result in results.items():
        case = ET.SubElement(
            suite, "testcase", name=name, classname="Typed/Example/0",
            status="notrun" if result == "disabled" else "run", time="0.125",
        )
        if result == "failed":
            ET.SubElement(case, "failure", message="failure")
        if result == "skipped":
            ET.SubElement(case, "skipped")
    ET.ElementTree(root).write(path)


@pytest.mark.parametrize("config", ["Debug", "Release"])
def test_first_pass_runs_once_and_discards_stale_reports(
    tmp_path, monkeypatch, runner, config
):
    build = tmp_path / "--build & other"
    log = build / "Testing" / "Temporary" / "LastTestsFailed.log"
    log.parent.mkdir(parents=True)
    log.write_text("1:UnitTest\n")
    monkeypatch.chdir(tmp_path)
    xml = tmp_path / "tests1-googletest.xml"
    write_report(xml, {"Old": "failed"})
    calls = []

    def run(command, *, env, check):
        assert not xml.exists()
        assert not log.exists()
        assert command == [
            "ctest", "--test-dir", str(build), "-C", config,
            "--output-on-failure", "--no-tests=error", "-V",
        ]
        calls.append(command)
        write_report(xml, {"New": "passed"})
        return subprocess.CompletedProcess(command, 0)

    monkeypatch.setattr(runner.subprocess, "run", run)
    assert runner.run_tests(Path(build.name), config, tmp_path) == 0
    assert len(calls) == 1
    assert list(runner.cases(ET.parse(xml).getroot())) == ["Typed/Example/0.New"]


@pytest.mark.parametrize("config", [
    "--interactive-debug-mode=1", "Release -V", "RelWithDebInfo", "", "Debug\0",
])
def test_invalid_config_is_rejected_before_side_effects(
    tmp_path, monkeypatch, runner, config
):
    def unexpected(*args, **kwargs):
        pytest.fail("Invalid configuration reached filesystem or subprocess operations.")

    monkeypatch.setattr(runner.Path, "resolve", unexpected)
    monkeypatch.setattr(runner.subprocess, "run", unexpected)
    with pytest.raises(ValueError, match="config must be Debug or Release"):
        runner.run_tests(tmp_path, config, tmp_path)


@pytest.mark.parametrize(("arguments", "message"), [
    pytest.param(
        [], "the following arguments are required: --test-dir, --config",
        id="both-required-options-missing",
    ),
    pytest.param(
        ["--config", "Release"], "the following arguments are required: --test-dir",
        id="test-dir-missing",
    ),
    pytest.param(
        ["--test-dir", "build"], "the following arguments are required: --config",
        id="config-missing",
    ),
    pytest.param(
        ["--config", "Release", "--test-dir"],
        "argument --test-dir: expected one argument",
        id="test-dir-value-missing",
    ),
    pytest.param(
        ["--test-dir", "build", "--config"],
        "argument --config: expected one argument",
        id="config-value-missing",
    ),
    pytest.param(
        ["--test-dir", "build", "--config", "RelWithDebInfo"],
        "argument --config: invalid choice",
        id="unsupported-config",
    ),
    pytest.param(
        ["--test-dir", "build", "--config", ""],
        "argument --config: invalid choice",
        id="empty-config",
    ),
    pytest.param(
        ["--test-dir", "build", "--config=--interactive-debug-mode=1"],
        "argument --config: invalid choice",
        id="option-like-config",
    ),
    pytest.param(
        ["--test-dir", "build", "--config", "Release -V"],
        "argument --config: invalid choice",
        id="config-with-extra-option",
    ),
    pytest.param(
        ["--test-dir", "build", "--config", "Release", "--interactive-debug-mode=1"],
        "unrecognized arguments: --interactive-debug-mode=1",
        id="unknown-option",
    ),
])
def test_main_rejects_invalid_arguments_with_exit_code_2(
    monkeypatch, runner, capsys, arguments, message
):
    def unexpected(*args, **kwargs):
        pytest.fail("Invalid command-line arguments reached run_tests.")

    monkeypatch.setattr(runner, "run_tests", unexpected)
    with pytest.raises(SystemExit) as error:
        runner.main(arguments)
    assert error.value.code == 2
    output = capsys.readouterr()
    assert output.out == ""
    assert message in output.err


@pytest.mark.parametrize("coverage", [False, True])
def test_retries_shrink_filter_and_merge_reports(tmp_path, monkeypatch, runner, coverage):
    build = tmp_path / "build"
    log = build / "Testing" / "Temporary" / "LastTestsFailed.log"
    log.parent.mkdir(parents=True)
    (build / "CMakeCache.txt").write_text(
        "OpenCppCoverage_EXECUTABLE:FILEPATH=OpenCppCoverage.exe\n"
    )
    xml = tmp_path / "tests1-googletest.xml"
    binary = tmp_path / "tests1-coverage.cov"
    test_name = "CoverageTest" if coverage else "UnitTest"
    attempts = [
        {"Passed": "passed", "First": "failed", "Param/1": "failed",
         "Disabled": "disabled", "Skipped": "skipped"},
        {"First": "passed", "Param/1": "failed"},
        {"Param/1": "passed"},
    ]
    filters = []
    merges = []
    monkeypatch.setenv("GTEST_FILTER", "Must.NotLeak")
    monkeypatch.setenv("GTEST_REPEAT", "99")

    def run(command, *, env=None, check):
        if command[0] == "ctest":
            index = len(filters)
            assert ("--rerun-failed" in command) == (index > 0)
            if index:
                assert log.exists()
            assert "GTEST_REPEAT" not in env
            filters.append(env.get("GTEST_FILTER"))
            write_report(xml, attempts[index])
            if coverage:
                binary.write_text(str(index))
            log.write_text(f"1:{test_name}\n" if index < 2 else "")
            return subprocess.CompletedProcess(command, 8 if index < 2 else 0)
        assert check
        inputs = [
            Path(command[i + 1]).read_text()
            for i, value in enumerate(command) if value == "--input_coverage"
        ]
        merges.append(inputs)
        for i, value in enumerate(command):
            if value == "--export_type":
                kind, path = command[i + 1].split(":", 1)
                Path(path).write_text("".join(inputs) if kind == "binary" else "<coverage/>")
        return subprocess.CompletedProcess(command, 0)

    monkeypatch.setattr(runner.subprocess, "run", run)
    assert runner.run_tests(build, "Debug" if coverage else "Release", tmp_path) == 0
    assert filters == [
        None, "Typed/Example/0.First:Typed/Example/0.Param/1", "Typed/Example/0.Param/1"
    ]
    assert merges == ([["0", "1"], ["01", "2"]] if coverage else [])
    report = ET.parse(xml).getroot()
    assert len(runner.cases(report)) == 5
    assert runner.failed_cases(report) == []
    assert report.get("tests") == "5"
    assert report.get("failures") == "0"
    assert report.get("time") == "0.625"
    suite = report.find("testsuite")
    assert suite.get("disabled") == "1"
    assert suite.get("skipped") == "1"
    assert runner.os.environ["GTEST_FILTER"] == "Must.NotLeak"


@pytest.mark.parametrize("failure", ["persistent", "crash", "empty-filter", "missing-case"])
def test_failures_are_not_hidden(tmp_path, monkeypatch, runner, failure):
    log = tmp_path / "Testing" / "Temporary" / "LastTestsFailed.log"
    log.parent.mkdir(parents=True)
    xml = tmp_path / "tests1-googletest.xml"
    calls = []

    def run(command, *, env, check):
        calls.append(command)
        results = {"Case": "passed" if failure == "empty-filter" else "failed"}
        if failure == "missing-case" and len(calls) > 1:
            results = {}
        if failure != "crash":
            write_report(xml, results)
        log.write_text("1:UnitTest\n")
        return subprocess.CompletedProcess(command, 8)

    monkeypatch.setattr(runner.subprocess, "run", run)
    if failure == "persistent":
        assert runner.run_tests(tmp_path, "Release", tmp_path) == 8
        assert len(calls) == 3
        assert runner.failed_cases(ET.parse(xml).getroot()) == ["Typed/Example/0.Case"]
    else:
        with pytest.raises(RuntimeError):
            runner.run_tests(tmp_path, "Release", tmp_path)
        assert len(calls) == (2 if failure == "missing-case" else 1)


def test_only_pytest_is_retried_after_gtest_passes(tmp_path, monkeypatch, runner):
    log = tmp_path / "Testing" / "Temporary" / "LastTestsFailed.log"
    log.parent.mkdir(parents=True)
    xml = tmp_path / "tests1-googletest.xml"
    calls = []

    def run(command, *, env, check):
        calls.append(command)
        assert "GTEST_FILTER" not in env
        if len(calls) == 1:
            write_report(xml, {"Case": "passed"})
            log.write_text("2:pytest\n")
        else:
            assert xml.exists()
        return subprocess.CompletedProcess(command, 8 if len(calls) == 1 else 0)

    monkeypatch.setattr(runner.subprocess, "run", run)
    assert runner.run_tests(tmp_path, "Release", tmp_path) == 0
    assert len(calls) == 2


def test_retry_targets_reject_missing_gtest_report(tmp_path, runner):
    log = tmp_path / "LastTestsFailed.log"
    log.write_text("1:UnitTest\n")
    with pytest.raises(RuntimeError, match="GoogleTest XML is missing"):
        runner._read_retry_targets(log, None, [])
