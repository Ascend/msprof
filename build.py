#!/usr/bin/python3
# -------------------------------------------------------------------------
# This file is part of the MindStudio project.
# Copyright (c) 2025 Huawei Technologies Co.,Ltd.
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
import argparse
import configparser
import logging
import os
import shutil
import subprocess
import sys
import traceback
from pathlib import Path

logging.basicConfig(level=logging.INFO, format='%(asctime)s - %(levelname)s - %(message)s')


class BuildManager:
    """
    统一构建管理：依赖拉取 → 编译 → 安装 / 测试。

    用法:
        python build.py                             完整构建（拉取依赖 + Release 编译）
        python build.py local                       本地构建（跳过依赖拉取, Release 编译）
        python build.py test                        单元测试（拉取依赖 + Debug 编译 + 执行测试）
        python build.py test local                  单元测试（跳过依赖拉取, Debug 编译 + 执行测试）
        python build.py --version/-v <version>      指定构建版本号（用于 run/exe/dmg 包）
        python build.py --extra/-e KEY=VALUE        指定额外构建选项，可多次使用

    参数说明:
        - 参数: command    : 构建动作: 为空时为全构建, local 为跳过依赖下载, test 为运行单元测试。
        - 参数: --version  : 构建版本号，不传时读取 version.info，且不修改该文件。
        - 参数: --extra    : 额外构建选项，格式为 KEY=VALUE，可多次指定。
    """

    def __init__(self):
        self.project_root = Path(__file__).resolve().parent
        ap = argparse.ArgumentParser(description='Build the project and optionally run tests.')
        ap.add_argument(
            'command',
            nargs='*',
            default=[],
            choices=[[], 'local', 'test'],
            help='Build action: omit for full build, "local" to skip dependency download, "test" to run unit tests',
        )
        ap.add_argument(
            '-v', '--version', type=str, help='Build version for run/exe/dmg packages (default: read version.info)'
        )
        ap.add_argument(
            '-e',
            '--extra',
            metavar='KEY=VALUE',
            action='append',
            default=[],
            help='Extra build options in KEY=VALUE format, can be specified multiple times',
        )
        self.args = ap.parse_args()

    def _execute_command(self, cmd, timeout_seconds=36000, cwd=None, env=None):
        logging.info("Running: %s", " ".join(cmd))
        subprocess.run(cmd, timeout=timeout_seconds, check=True, cwd=cwd, env=env)

    def _get_build_version(self):
        if self.args.version is not None:
            return self.args.version
        config = configparser.ConfigParser()
        with (self.project_root / 'version.info').open(encoding='utf-8') as version_file:
            config.read_file(version_file)
        version = config.get('PACKAGE', 'Version').strip()
        if not version:
            raise ValueError('Version in version.info must not be empty')
        return version

    def _get_artifact_snapshot(self):
        sources = list((self.project_root / "output").glob("*.run")) + list(
            (self.project_root / "build" / "analysis" / "dist").glob("*.whl")
        )
        snapshot = {}
        for src in sources:
            if src.is_file():
                stat = src.stat()
                snapshot[src] = (stat.st_mtime_ns, stat.st_ctime_ns, stat.st_size, stat.st_ino)
        return snapshot

    def _archive_artifacts(self, previous_artifacts):
        # build/build.sh 通过 create_run_package.sh 生成 .run 包至 output/，
        # 并在 BUILD_MODE=all/analysis 时额外产出 whl 至 build/analysis/dist/。
        artifacts_dir = self.project_root / "artifacts"
        artifacts_dir.mkdir(exist_ok=True)

        current_artifacts = self._get_artifact_snapshot()
        sources = [src for src, state in current_artifacts.items() if previous_artifacts.get(src) != state]

        if not sources:
            logging.warning("No new or updated build artifacts found to copy to %s", artifacts_dir)
            return

        for src in sources:
            shutil.copy2(src, artifacts_dir / src.name)
            logging.info("Copied artifact: %s -> %s", src, artifacts_dir / src.name)

    def run(self):
        os.chdir(self.project_root)

        if 'test' in self.args.command:
            # -------------------- 单元测试 --------------------
            if 'local' not in self.args.command:
                self._execute_command(["bash", "scripts/download_thirdparty.sh", "ut"])
        else:
            # -------------------- 产品构建 --------------------
            if 'local' not in self.args.command:
                self._execute_command(["bash", "scripts/download_thirdparty.sh"])

        # only_down_deps 在依赖下载后、编译/测试前统一检查，test 和产品构建分支均生效
        extra_options = {}
        for opt in self.args.extra:
            key, _, val = opt.partition('=')
            extra_options[key] = val
        if extra_options.get('only_down_deps') == 'true':
            logging.info("only_down_deps=true, exiting after dependency download.")
            return

        if 'test' in self.args.command:
            self._execute_command(["bash", "scripts/execute_cpp_test_case.sh"])
            self._execute_command(["bash", "scripts/execute_py_test_case.sh"])
            # self._execute_command(["bash", "scripts/generate_coverage_py.sh"])
            # self._execute_command(["bash", "scripts/generate_coverage_cpp.sh"])
        else:
            # -------------------- 产品构建 --------------------
            build_version = self._get_build_version()
            logging.info("--version: %s", build_version)
            for opt in self.args.extra:
                key, _, val = opt.partition('=')
                logging.info("--extra: %s = %s", key, val)

            previous_artifacts = self._get_artifact_snapshot()
            self._execute_command(
                [
                    "bash",
                    "build/build.sh",
                    f"--version={self.args.version if self.args.version is not None else 'none'}",
                    f"--whl_version={build_version}",
                ]
            )
            self._archive_artifacts(previous_artifacts)


if __name__ == "__main__":
    try:
        BuildManager().run()
    except Exception:
        logging.error("Unexpected error: %s", traceback.format_exc())
        sys.exit(1)
