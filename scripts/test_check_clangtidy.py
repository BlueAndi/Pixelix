"""Tests of the Windows friendly clang-tidy runner."""

# MIT License
#
# Copyright (c) 2019 - 2026 Andreas Merkle <web@blue-andi.de>
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in all
# copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
# SOFTWARE.

################################################################################
# Imports
################################################################################
import json
import subprocess
from pathlib import Path

import pytest

import check_clangtidy as cct

################################################################################
# Helpers
################################################################################


def create_tree(root: Path) -> None:
    """Create a small project tree with sources, headers and excluded folders."""
    for relative in (
        "src/main.cpp",
        "src/Hal/Board.c",
        "include/Config.h",
        "lib/FooPlugin/src/FooPlugin.cpp",
        "lib/FooPlugin/src/FooPlugin.h",
        "lib/libwebp/src/dec.c",
        "lib/HalLedMatrixNative/src/imgui/imgui.cpp",
        "doc/notes.txt",
        "src/readme.md",
    ):
        path = root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("", encoding="utf-8")


################################################################################
# Tests: configuration
################################################################################


def test_extract_check_config_from_pio_json() -> None:
    """The checker options of one environment are taken from the resolved PlatformIO config."""
    pio_config = [
        ["platformio", [["default_envs", ["envA"]], ["packages_dir", "C:/pkgs"]]],
        ["env:envA", [
            ["check_tool", ["clangtidy"]],
            ["check_severity", ["high", "medium"]],
            ["check_src_filters", ["+<src/>", "-<lib/libwebp/>"]],
            ["check_flags", ["clangtidy: --checks=-*,performance-*"]],
            ["check_skip_packages", True],
        ]],
    ]
    config = cct.extract_check_config(pio_config, "envA")
    assert ["clangtidy"] == config.tools
    assert ["high", "medium"] == config.severities
    assert ["+<src/>", "-<lib/libwebp/>"] == config.src_filters
    assert ["--checks=-*,performance-*"] == config.clangtidy_flags
    assert config.skip_packages is True
    assert Path("C:/pkgs") == config.packages_dir


def test_extract_check_config_falls_back_to_check_patterns() -> None:
    """The deprecated check_patterns option is used when check_src_filters is missing."""
    pio_config = [
        ["env:envA", [["check_patterns", ["src", "lib"]]]],
    ]
    config = cct.extract_check_config(pio_config, "envA")
    assert ["+<src>", "+<lib>"] == config.src_filters
    assert ["clangtidy"] == config.tools
    assert ["low", "medium", "high"] == config.severities
    assert config.packages_dir is None


def test_extract_check_config_default_src_filters() -> None:
    """Without filters the project source and include directories are checked like PlatformIO does."""
    config = cct.extract_check_config([["env:envA", []]], "envA")
    assert ["+<src>", "+<include>"] == config.src_filters
    pio_config = [["platformio", [["src_dir", "code"], ["include_dir", "inc"]]], ["env:envA", []]]
    assert ["+<code>", "+<inc>"] == cct.extract_check_config(pio_config, "envA").src_filters


def test_extract_check_config_unknown_environment() -> None:
    """An unknown environment is rejected."""
    with pytest.raises(ValueError):
        cct.extract_check_config([["env:envA", []]], "envB")


def test_default_environment() -> None:
    """The first default environment of the project is used."""
    assert "envA" == cct.default_environment([["platformio", [["default_envs", ["envA", "envB"]]]]])
    assert cct.default_environment([["platformio", []]]) is None


@pytest.mark.parametrize("flags,expected", [
    (["clangtidy: --checks=-*,a-* --warnings-as-errors=a-*"], ["--checks=-*,a-*", "--warnings-as-errors=a-*"]),
    (["cppcheck: --std=c++17", "clangtidy: --header-filter=''"], ["--header-filter="]),
    (["--quiet"], ["--quiet"]),
    (["-extra-arg=-Wall"], ["-extra-arg=-Wall"]),
    (["cppcheck: --inline-suppr"], []),
    ([], []),
])
def test_tool_flags(flags: list[str], expected: list[str]) -> None:
    """Only the clang-tidy specific and the tool independent flags are selected."""
    assert expected == cct.tool_flags(flags, "clangtidy")


def test_checks_default_added_only_without_explicit_checks() -> None:
    """Without --checks or --config all checks are enabled like PlatformIO does."""
    assert ["--quiet", "--checks=*"] == cct.clangtidy_options([])
    assert ["--quiet", "--checks=-*,a"] == cct.clangtidy_options(["--checks=-*,a"])
    assert ["--quiet", "--config-file=x"] == cct.clangtidy_options(["--config-file=x"])


################################################################################
# Tests: source selection
################################################################################


def test_match_src_files(tmp_path: Path) -> None:
    """Sources and headers are collected by the PlatformIO like +<>/-<> filters."""
    create_tree(tmp_path)
    filters = ["+<include/>", "+<src/>", "+<lib/>", "-<lib/HalLedMatrixNative/src/imgui/>", "-<lib/libwebp/>"]
    files = cct.match_src_files(tmp_path, filters)
    expected = sorted([
        tmp_path / "include/Config.h",
        tmp_path / "src/main.cpp",
        tmp_path / "src/Hal/Board.c",
        tmp_path / "lib/FooPlugin/src/FooPlugin.cpp",
        tmp_path / "lib/FooPlugin/src/FooPlugin.h",
    ])
    assert expected == files


def test_match_src_files_with_glob_and_plain_pattern(tmp_path: Path) -> None:
    """Glob patterns are supported and a pattern without +<> is treated as include."""
    create_tree(tmp_path)
    assert [tmp_path / "src/main.cpp"] == cct.match_src_files(tmp_path, ["+<src/*.cpp>"])
    assert [tmp_path / "include/Config.h"] == cct.match_src_files(tmp_path, "include")


@pytest.mark.parametrize("name,language", [
    ("a.c", "c"), ("a.cpp", "c++"), ("a.cc", "c++"), ("a.cxx", "c++"), ("a.ino", "c++"),
    ("a.h", "header"), ("a.hpp", "header"), ("a.hh", "header"), ("a.hxx", "header"),
])
def test_language_of(name: str, language: str) -> None:
    """The language is derived from the file extension."""
    assert language == cct.language_of(Path(name))


################################################################################
# Tests: compile database
################################################################################


def test_write_compile_database(tmp_path: Path) -> None:
    """One compile command per file with language specific defines and standard."""
    files = [tmp_path / "src/a.c", tmp_path / "src/b.cpp", tmp_path / "include/c.h"]
    build = cct.BuildInfo(
        target="xtensa-esp32-elf",
        includes=[str(tmp_path / "include"), "C:/pkgs/framework/cores"],
        defines=["COMMON=1", 'STR="text with space"'],
        c_defines=["__C_ONLY__"],
        cxx_defines=["__cplusplus=201703L"],
        c_std="-std=gnu99",
        cxx_std="-std=gnu++17",
    )
    db_dir = tmp_path / ".pio/check"
    db_path = cct.write_compile_database(db_dir, tmp_path, files, build)
    assert db_dir / "compile_commands.json" == db_path
    entries = json.loads(db_path.read_text(encoding="utf-8"))
    assert 3 == len(entries)
    by_file = {Path(entry["file"]): entry for entry in entries}

    c_entry = by_file[tmp_path / "src/a.c"]
    assert str(tmp_path) == c_entry["directory"]
    args = c_entry["arguments"]
    assert "clang" == args[0]
    assert ["-x", "c", "--target=xtensa-esp32-elf", "-std=gnu99"] == args[1:5]
    assert "-DCOMMON=1" in args
    assert '-DSTR="text with space"' in args
    assert "-D__C_ONLY__" in args
    assert "-D__cplusplus=201703L" not in args
    assert "-IC:/pkgs/framework/cores" in args
    assert ["-c", str(tmp_path / "src/a.c")] == args[-2:]

    cpp_args = by_file[tmp_path / "src/b.cpp"]["arguments"]
    assert "clang++" == cpp_args[0]
    assert ["-x", "c++", "--target=xtensa-esp32-elf", "-std=gnu++17"] == cpp_args[1:5]
    assert "-D__cplusplus=201703L" in cpp_args
    assert "-D__C_ONLY__" not in cpp_args

    header_args = by_file[tmp_path / "include/c.h"]["arguments"]
    assert ["clang++", "-x", "c++", "--target=xtensa-esp32-elf", "-std=gnu++17"] == header_args[0:5]


def test_compile_arguments_without_target(tmp_path: Path) -> None:
    """Without a target triple clang uses the host target."""
    args = cct.compile_arguments(tmp_path / "a.cpp", cct.BuildInfo(cxx_std="-std=gnu++17"))
    assert ["clang++", "-x", "c++", "-std=gnu++17", "-c", str(tmp_path / "a.cpp")] == args


def test_filter_package_includes() -> None:
    """Includes below the packages directory are dropped on request."""
    includes = ["C:/pkgs/framework/cores", "C:/project/include", "c:/PKGS/toolchain/include"]
    assert ["C:/project/include"] == cct.filter_includes(includes, Path("C:/pkgs"), True)
    assert includes == cct.filter_includes(includes, Path("C:/pkgs"), False)
    assert includes == cct.filter_includes(includes, None, True)


def test_parse_toolchain_defines() -> None:
    """The preprocessor dump of the toolchain is converted into -D compatible defines."""
    dump = "#define __XTENSA__ 1\n#define __GNUC__ 8\n#define EMPTY\n#define __VERSION__ \"8.4.0\"\ngarbage\n\n"
    assert ["__XTENSA__=1", "__GNUC__=8", "EMPTY", '__VERSION__="8.4.0"'] == cct.parse_toolchain_defines(dump)


def test_parse_toolchain_defines_drops_gcc_has_include() -> None:
    """gcc's __has_include macros would shadow clang's built-in ones."""
    dump = "#define __has_include(STR) __has_include__(STR)\n#define __has_include_next(STR) __has_include_next__(STR)\n#define A 1\n"
    assert ["A=1"] == cct.parse_toolchain_defines(dump)


@pytest.mark.parametrize("cc_path,triple", [
    (r"C:\pkgs\toolchain-xtensa-esp32\bin\xtensa-esp32-elf-gcc.exe", "xtensa-esp32-elf"),
    ("/home/u/.platformio/packages/toolchain-xtensa-esp32s3/bin/xtensa-esp32s3-elf-gcc", "xtensa-esp32s3-elf"),
    ("/x/riscv32-esp-elf-gcc", "riscv32-esp-elf"),
    (r"C:\mingw\bin\gcc.exe", None),
    ("/usr/bin/cc", None),
    ("/usr/bin/clang", None),
    (None, None),
])
def test_target_triple_of(cc_path: str, triple: str) -> None:
    """The clang target triple is derived from a cross compiler name only."""
    assert triple == cct.target_triple_of(cc_path)


def test_toolchain_probe_flags() -> None:
    """Only machine, feature and standard flags are passed to the toolchain probe."""
    flags = ["-std=gnu++17", "-Wno-frame-address", "-fexceptions", "-Os", "-mlongcalls", "-MMD", "-ggdb"]
    assert ["-std=gnu++17", "-fexceptions", "-mlongcalls"] == cct.toolchain_probe_flags(flags)
    assert "-std=gnu++17" == cct.standard_flag(flags)
    assert cct.standard_flag(["-Os"]) is None


################################################################################
# Tests: Zig toolchain
################################################################################

# Excerpt of "python -m ziglang c++ -target arm-linux-musleabihf -mcpu=cortex_a7 -E -v -x c++ -" (Zig 0.17.1, Windows).
ZIG_CC1_LINE = (
    r' "C:/Users/u/.platformio/penv/Lib/site-packages/ziglang/zig.exe" -cc1 -triple'
    r" armv7-unknown-linux5.10.0-musleabihf -O0 -E -nostdsysteminc -nobuiltininc -isystem"
    r' "C:\\Users\\u\\zig\\lib\\libcxx\\include" -isystem "C:\\Users\\u\\zig\\lib\\include" -D'
    r" _LIBCPP_ABI_VERSION=1 -D _LIBCPP_ABI_NAMESPACE=__1 -D _LIBCPP_HAS_MONOTONIC_CLOCK -D"
    r" _LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_NONE -fdeprecated-macro -fno-signed-char -target-cpu"
    r' cortex-a7 -o - -x c++ "C:\\Users\\u\\AppData\\Local\\zig\\tmp\\stdin.cpp"'
)

ZIG_VERBOSE_OUTPUT = "\n".join([
    r"clang version 22.1.8",
    r"Target: armv7a-unknown-linux5.10.0-musleabihf",
    r"Thread model: posix",
    r"InstalledDir: C:/Users/u/.platformio/penv/Lib/site-packages/ziglang",
    r" (in-process)",
    ZIG_CC1_LINE,
    r"clang -cc1 version 22.1.8 based upon LLVM 22.1.8 default target x86_64-windows-gnu",
    r'#include "..." search starts here:',
    r"#include <...> search starts here:",
    r" C:\Users\u\zig\lib\libcxx\include",
    r" C:\Users\u\zig\lib\include",
    r" C:\Users\u\zig\lib\libc\include\arm-linux-musl",
    r" C:\Users\u\zig\lib\libc\include\any-linux-any",
    r"End of search list.",
    r'# 1 "C:\\Users\\u\\AppData\\Local\\zig\\tmp\\stdin.cpp"',
    r'# 1 "<built-in>" 1',
    "",
])


def test_extract_zig_include_dirs() -> None:
    """The system include directories are taken from the search list of the verbose output."""
    expected = [
        r"C:\Users\u\zig\lib\libcxx\include",
        r"C:\Users\u\zig\lib\include",
        r"C:\Users\u\zig\lib\libc\include\arm-linux-musl",
        r"C:\Users\u\zig\lib\libc\include\any-linux-any",
    ]
    assert expected == cct.extract_zig_include_dirs(ZIG_VERBOSE_OUTPUT)


@pytest.mark.parametrize("output", ["", "clang version 22.1.8\n", "#include <...> search starts here:\n C:/inc\n"])
def test_extract_zig_include_dirs_without_complete_search_list(output: str) -> None:
    """Without a complete search list no include directory is returned."""
    assert not cct.extract_zig_include_dirs(output)


def test_extract_zig_defines() -> None:
    """The defines Zig passes to the compiler (libc++ configuration) are taken from the -cc1 command."""
    expected = [
        "_LIBCPP_ABI_VERSION=1",
        "_LIBCPP_ABI_NAMESPACE=__1",
        "_LIBCPP_HAS_MONOTONIC_CLOCK",
        "_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_NONE",
    ]
    assert expected == cct.extract_zig_defines(ZIG_VERBOSE_OUTPUT)
    assert not cct.extract_zig_defines("clang version 22.1.8\n")


@pytest.mark.parametrize("cc_path,python", [
    (r'"C:\pio\penv\Scripts\python.exe" -m ziglang cc', r"C:\pio\penv\Scripts\python.exe"),
    ("/home/u/.platformio/penv/bin/python -m ziglang c++", "/home/u/.platformio/penv/bin/python"),
    (r"C:\pkgs\toolchain-xtensa-esp32\bin\xtensa-esp32-elf-gcc.exe", None),
    ("gcc", None),
    (None, None),
])
def test_zig_python_of(cc_path: str, python: str) -> None:
    """A Zig compiler is detected by its 'python -m ziglang' command."""
    assert python == cct.zig_python_of(cc_path)


def test_zig_target_flags() -> None:
    """The target selecting flags of the build are passed to Zig, other flags are not."""
    flags = ["-std=c++17", "-target", "arm-linux-musleabihf", "-mcpu=cortex_a7", "-pthread", "-include", "x.h"]
    assert ["-target", "arm-linux-musleabihf", "-mcpu=cortex_a7"] == cct.zig_target_flags(flags)
    assert "arm-linux-musleabihf" == cct.zig_target_of(flags)
    assert cct.zig_target_of(["-std=c++17"]) is None


def test_zig_clang_flags() -> None:
    """The CPU is translated to the clang name and forced includes are kept."""
    flags = ["-std=c++17", "-target", "arm-linux-musleabihf", "-mcpu=cortex_a7", "-pthread", "-include", r"lib\A\src\HostCompat.h"]
    assert ["-mcpu=cortex-a7", "-include", r"lib\A\src\HostCompat.h"] == cct.zig_clang_flags(flags)
    assert not cct.zig_clang_flags(["-std=c++17", "-Os"])


def test_compile_arguments_with_system_includes(tmp_path: Path) -> None:
    """Language specific system includes and extra flags are added for a Zig build."""
    build = cct.BuildInfo(
        target="arm-linux-musleabihf",
        includes=["inc"],
        cxx_std="-std=c++17",
        extra_flags=["-mcpu=cortex-a7"],
        c_system_includes=["zig/libc"],
        cxx_system_includes=["zig/libcxx", "zig/libc"],
    )
    cpp_args = cct.compile_arguments(tmp_path / "a.cpp", build)
    assert ["clang++", "-x", "c++", "--target=arm-linux-musleabihf", "-std=c++17", "-mcpu=cortex-a7", "-Iinc",
            "-isystem", "zig/libcxx", "-isystem", "zig/libc", "-c", str(tmp_path / "a.cpp")] == cpp_args
    c_args = cct.compile_arguments(tmp_path / "a.c", build)
    assert ["-isystem", "zig/libc", "-c", str(tmp_path / "a.c")] == c_args[-4:]


def test_load_build_info_of_zig_build(monkeypatch: pytest.MonkeyPatch) -> None:
    """For a Zig build the target, the Zig include directories and defines are used."""
    calls: list[list[str]] = []

    def fake_run(cmd: list[str], **_kwargs: object) -> subprocess.CompletedProcess:
        calls.append(cmd)
        return subprocess.CompletedProcess(cmd, 0, stdout="", stderr=ZIG_VERBOSE_OUTPUT)

    monkeypatch.setattr(cct.subprocess, "run", fake_run)
    metadata = {
        "includes": {"build": ["inc"]},
        "defines": ["NATIVE"],
        "cc_flags": ["-target", "arm-linux-musleabihf", "-mcpu=cortex_a7"],
        "cxx_flags": ["-std=c++17", "-target", "arm-linux-musleabihf", "-mcpu=cortex_a7", "-include", "x.h"],
        "cc_path": '"C:/penv/python.exe" -m ziglang cc',
    }
    build = cct.load_build_info(metadata, cct.CheckConfig(), None, False)
    assert "arm-linux-musleabihf" == build.target
    assert ["-mcpu=cortex-a7", "-include", "x.h"] == build.extra_flags
    assert 4 == len(build.cxx_system_includes)
    assert "_LIBCPP_ABI_VERSION=1" in build.cxx_defines
    assert [["C:/penv/python.exe", "-m", "ziglang", "cc", "-target", "arm-linux-musleabihf", "-mcpu=cortex_a7",
             "-E", "-v", "-x", "c", "-"],
            ["C:/penv/python.exe", "-m", "ziglang", "c++", "-target", "arm-linux-musleabihf", "-mcpu=cortex_a7",
             "-E", "-v", "-x", "c++", "-"]] == calls


def test_load_build_info_of_gcc_build_is_unchanged(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
    """A gcc cross toolchain build keeps the toolchain defines and gets no Zig specific flags."""
    cc_path = tmp_path / "xtensa-esp32-elf-gcc.exe"
    cc_path.write_text("", encoding="utf-8")

    def fake_run(cmd: list[str], **_kwargs: object) -> subprocess.CompletedProcess:
        return subprocess.CompletedProcess(cmd, 0, stdout="#define __XTENSA__ 1\n", stderr="")

    monkeypatch.setattr(cct.subprocess, "run", fake_run)
    metadata = {
        "includes": {"build": ["inc"]},
        "cc_flags": ["-mlongcalls"],
        "cxx_flags": ["-std=gnu++17", "-mlongcalls", "-include", "x.h"],
        "cc_path": str(cc_path),
    }
    build = cct.load_build_info(metadata, cct.CheckConfig(), None, False)
    assert "xtensa-esp32-elf" == build.target
    assert ["__XTENSA__=1"] == build.cxx_defines
    assert not build.extra_flags
    assert not build.c_system_includes
    assert not build.cxx_system_includes


################################################################################
# Tests: defects
################################################################################


def test_parse_defect() -> None:
    """A clang-tidy diagnostic line is parsed into a defect."""
    line = r"C:\p\src\Main.cpp:12:5: warning: do not use 'else' after 'return' [readability-else-after-return]"
    defect = cct.parse_defect(line)
    assert defect is not None
    assert r"C:\p\src\Main.cpp" == defect.file
    assert 12 == defect.line
    assert 5 == defect.column
    assert "warning" == defect.category
    assert "medium" == defect.severity
    assert "do not use 'else' after 'return'" == defect.message
    assert "readability-else-after-return" == defect.check


@pytest.mark.parametrize("category,severity", [("error", "high"), ("warning", "medium"), ("note", "low")])
def test_defect_severity(category: str, severity: str) -> None:
    """The severity mapping is the one of PlatformIO."""
    line = f"/a/b.cpp:1:1: {category}: text [check-id]"
    defect = cct.parse_defect(line)
    assert defect is not None
    assert severity == defect.severity


@pytest.mark.parametrize("line", [
    "1 warning generated.",
    "Error while processing C:\\p\\src\\Main.cpp.",
    "C:\\p\\src\\Main.cpp:12:5: warning: message without check id",
    "",
])
def test_parse_defect_ignores_other_lines(line: str) -> None:
    """Non diagnostic lines are ignored."""
    assert cct.parse_defect(line) is None


def test_collect_defects_filters_and_deduplicates() -> None:
    """Severity filtering and duplicate removal of the tool output."""
    output = "\n".join([
        "/a.cpp:1:1: error: e [c1]",
        "/a.cpp:2:1: warning: w [c2]",
        "/a.cpp:2:1: warning: w [c2]",
        "/a.cpp:3:1: note: n [c3]",
        "/a.cpp:4:1: error: compile [clang-diagnostic-error]",
    ])
    defects = cct.collect_defects(output.splitlines(), ["high", "medium"])
    assert [("high", 1), ("medium", 2)] == [(d.severity, d.line) for d in defects]


def test_collect_defects_keeps_compile_errors_in_verbose_mode() -> None:
    """Compilation errors are reported only when requested like in PlatformIO."""
    lines = ["/a.cpp:4:1: error: compile [clang-diagnostic-error]"]
    assert not cct.collect_defects(lines, ["high"])
    assert 1 == len(cct.collect_defects(lines, ["high"], keep_compile_errors=True))


def test_defect_format() -> None:
    """Defects are printed PlatformIO like, relative to the project directory."""
    defect = cct.Defect(str(Path("C:/p/src/Main.cpp")), 12, 5, "warning", "medium", "msg", "chk")
    assert "src/Main.cpp:12:5: [medium:warning] msg [chk]" == cct.format_defect(defect, Path("C:/p"))
    other = cct.Defect(str(Path("D:/x/y.cpp")), 1, 2, "error", "high", "m", "c")
    assert str(Path("D:/x/y.cpp")) + ":1:2: [high:error] m [c]" == cct.format_defect(other, Path("C:/p"))


def test_has_failing_defects() -> None:
    """The exit code depends on the requested fail-on-defect severities."""
    defects = [cct.Defect("f", 1, 1, "warning", "medium", "m", "c")]
    assert cct.has_failing_defects(defects, ["medium", "high"]) is True
    assert cct.has_failing_defects(defects, ["high"]) is False
    assert cct.has_failing_defects(defects, []) is False


def test_summary_counts() -> None:
    """The summary counts the defects per severity."""
    defects = [
        cct.Defect("f", 1, 1, "error", "high", "m", "c"),
        cct.Defect("f", 2, 1, "warning", "medium", "m", "c"),
        cct.Defect("f", 3, 1, "warning", "medium", "m", "c"),
    ]
    assert {"high": 1, "medium": 2, "low": 0} == cct.summary_counts(defects)


def test_find_parse_errors() -> None:
    """Compilation errors and files clang-tidy could not process are found, each only once."""
    lines = [
        "/a.cpp:4:1: error: 'stdint.h' file not found [clang-diagnostic-error]",
        "/a.cpp:2:1: warning: w [c2]",
        "/a.cpp:3:1: error: e [performance-x,-warnings-as-errors]",
        "/a.cpp:4:1: error: 'stdint.h' file not found [clang-diagnostic-error]",
        "Error while processing /a.cpp.",
        "1 warning generated.",
    ]
    assert [lines[0], lines[4]] == cct.find_parse_errors(lines)
    assert not cct.find_parse_errors(["/a.cpp:2:1: warning: w [c2]", "1 warning generated."])


@pytest.mark.parametrize("argv,environment,fails", [
    ([], "ulanzi-tc001-LED-32x8", False),
    ([], "native", False),
    ([], "ulanzi-tc002-LED-52x16", True),
    (["--fail-on-parse-errors"], "ulanzi-tc001-LED-32x8", True),
    (["--allow-parse-errors"], "ulanzi-tc002-LED-52x16", False),
    (["--allow-parse-errors"], "ulanzi-tc001-LED-32x8", False),
    (["--fail-on-parse-errors"], "ulanzi-tc002-LED-52x16", True),
])
def test_fails_on_parse_errors(argv: list[str], environment: str, fails: bool) -> None:
    """Parse errors fail the TC002 environment by default only, both options override the default."""
    args = cct.parse_arguments(argv)
    assert fails is cct.fails_on_parse_errors(environment, args.fail_on_parse_errors)


def test_parse_error_options_are_exclusive() -> None:
    """Failing on and allowing parse errors at the same time is rejected."""
    with pytest.raises(SystemExit):
        cct.parse_arguments(["--fail-on-parse-errors", "--allow-parse-errors"])
