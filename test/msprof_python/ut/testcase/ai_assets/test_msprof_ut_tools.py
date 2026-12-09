# -------------------------------------------------------------------------
# This file is part of the MindStudio project.
# Copyright (c) 2026 Huawei Technologies Co.,Ltd.
#
# MindStudio is licensed under Mulan PSL v2.
# You can use this software according to the terms and conditions of the Mulan PSL v2.
# You may obtain a copy of Mulan PSL v2 at:
#
#          http://license.coscl.org.cn/MulanPSL2
#
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
# EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
# MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
# See the Mulan PSL v2 for more details.
# -------------------------------------------------------------------------

import importlib.util
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest import mock


ROOT = next(parent for parent in Path(__file__).resolve().parents if (parent / ".agents").is_dir())
SKILL_SCRIPTS = ROOT / ".agents" / "skills" / "msprof-ut" / "scripts"


class MsprofUtToolsTest(unittest.TestCase):
    def check_build_log(self, contents):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "build.log"
            path.write_text(contents, encoding="utf-8")
            result = subprocess.run(
                [sys.executable, str(SKILL_SCRIPTS / "check_ut_build_log.py"), str(path), "--json"],
                capture_output=True,
                encoding="utf-8",
                env={**os.environ, "PYTHONIOENCODING": "utf-8"},
                check=False,
            )
        return result.returncode, json.loads(result.stdout)

    def test_product_path_is_independent_of_workspace(self):
        paths = [
            "analysis/csrc/application/sample.cpp.o",
            "workspace/code/msprof/analysis/csrc/application/sample.cpp.o",
            r"D:\work space\msprof\analysis\csrc\application\sample.cpp.obj",
        ]
        log = "".join(f"Building CXX object CMakeFiles/utobj_x.dir/{path}\n" for path in paths)
        log += "Building CXX object CMakeFiles/example_utest.dir/workspace/msprof/test/msprof_cpp/test.cpp.o\n"
        log += "Building CXX object CMakeFiles/third_party.dir/vendor/otheranalysis/csrc/sample.cpp.o\n"
        code, report = self.check_build_log(log)
        self.assertEqual(code, 1)
        self.assertEqual(report["unique_product_files"], 1)
        self.assertEqual(report["max_file_compiles"], 3)
        self.assertEqual(report["test_source_compiles"], 1)
        self.assertEqual(report["third_party_compiles"], 1)

        code, report = self.check_build_log(f"Building CXX object CMakeFiles/utobj_x.dir/{paths[0]}\n")
        self.assertEqual(code, 0)
        self.assertEqual(report["max_file_compiles"], 1)

    def test_log_without_product_sources_is_invalid_json_result(self):
        for log in ("", "Building CXX object CMakeFiles/gtest.dir/gtest.cpp.o\n"):
            with self.subTest(log=log):
                code, report = self.check_build_log(log)
                self.assertEqual(code, 2)
                self.assertFalse(report["ok"])
                self.assertTrue(report["problems"])

    def test_cmake_diagnostic_handles_quoted_multiline_call(self):
        spec = importlib.util.spec_from_file_location("check_ut_cmake", SKILL_SCRIPTS / "check_ut_cmake.py")
        checker = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(checker)
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "notes.txt").write_text('aux_source_directory(${TOP_DIR}/analysis/csrc SOURCES)\n', encoding="utf-8")
            (root / "CMakeLists.txt").write_text(
                'add_library(utobj_example OBJECT example.cpp)\n'
                '# aux_source_directory(${TOP_DIR}/analysis/csrc SOURCES)\n'
                'AUX_SOURCE_DIRECTORY(\n    "${TOP_DIR}/analysis/csrc/application" SOURCES\n)\n',
                encoding="utf-8",
            )
            with mock.patch.multiple(checker, REPO_ROOT=root, UT_DIR=root):
                result = checker.scan()
        self.assertTrue(result["baseline_present"])
        self.assertEqual(len(result["violations"]), 1)
        finding = result["violations"][0]
        self.assertEqual(finding["line"], 3)
        self.assertEqual(finding["target"], "analysis/csrc/application")
        self.assertIn("$<TARGET_OBJECTS:...>", finding["fix"])
        self.assertNotIn("ut_use_sources", finding["fix"])

    def test_object_library_generator_rejects_missing_sources(self):
        spec = importlib.util.spec_from_file_location("print_ut_object_lib", SKILL_SCRIPTS / "print_ut_object_lib.py")
        generator = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(generator)
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            relative = "analysis/csrc/sample"
            source_dir = root / relative
            source_dir.mkdir(parents=True)
            (source_dir / "sample.h").touch()
            with mock.patch.object(generator, "REPO_ROOT", root), mock.patch("builtins.print") as printer:
                self.assertEqual(generator.main([relative]), 2)
                printer.assert_called_once_with("目录不存在或不含 .cpp 文件: %s" % relative)
                self.assertEqual(generator.main(["analysis/../missing"]), 2)
                (source_dir / "sample.cpp").touch()
                self.assertEqual(generator.main([relative]), 0)
                printer.assert_any_call("list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_sample>)")

    @unittest.skipUnless(sys.platform.startswith("linux"), "coverage entry point requires Linux tools")
    def test_coverage_selects_object_libraries_and_legacy_targets(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            scripts = root / "scripts"
            scripts.mkdir()
            coverage_script = (ROOT / "scripts" / "generate_coverage_cpp.sh").read_text(encoding="utf-8")
            (scripts / "generate_coverage_cpp.sh").write_text(coverage_script, encoding="utf-8")
            (root / "test").mkdir()
            (scripts / "execute_cpp_test_case.sh").write_text(
                'set -e\n'
                'for target in utobj_example utfile_example legacy_utest; do\n'
                '    dir="test/build_llt/CMakeFiles/$target.dir/source work/analysis/csrc"\n'
                '    mkdir -p "$dir"\n'
                '    touch "$dir/sample.gcda"\n'
                'done\n'
                'dir=test/build_llt/CMakeFiles/utobj_test_stubs.dir/test\n'
                'mkdir -p "$dir"\n'
                'touch "$dir/stub.gcda"\n',
                encoding="utf-8",
            )
            lcov = scripts / "lcov"
            lcov.write_text(
                '#!/bin/bash\n'
                'case "$1" in\n'
                '    --version) echo "LCOV version 2.2" ;;\n'
                '    -c)\n'
                '        printf "%s\\n" "$@" > capture_args\n'
                '        while [ "$1" != -o ]; do shift; done\n'
                '        printf "SF:analysis/csrc/sample.cpp\\n" > "$2" ;;\n'
                '    -r) test -s "$2" ;;\n'
                'esac\n',
                encoding="utf-8",
            )
            genhtml = scripts / "genhtml"
            genhtml.write_text('#!/bin/bash\ntest -s "$1"\n', encoding="utf-8")
            for tool in (lcov, genhtml):
                tool.chmod(0o755)
            result = subprocess.run(
                ["bash", str(scripts / "generate_coverage_cpp.sh"), "analysis"],
                cwd=root,
                env={**os.environ, "PATH": f"{scripts}{os.pathsep}{os.environ['PATH']}"},
                capture_output=True,
                encoding="utf-8",
                check=False,
            )
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            args = (root / "capture_args").read_text(encoding="utf-8").splitlines()
            targets = [Path(args[i + 1]).parents[2].name for i, arg in enumerate(args) if arg == "-d"]
            self.assertCountEqual(targets, ["utobj_example.dir", "utfile_example.dir", "legacy_utest.dir"])


if __name__ == "__main__":
    unittest.main()
