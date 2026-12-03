#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# -------------------------------------------------------------------------
# This file is part of the MindStudio project.
# Copyright (c) 2025 Huawei Technologies Co., Ltd.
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
import os
import shutil
from setuptools import setup
from setuptools import find_packages
from setuptools.command.build_py import build_py


class BuildPyWithBuildInfo(build_py):
    def run(self):
        super().run()
        build_info_path = os.environ.get("MSPROF_BUILD_INFO")
        if not build_info_path:
            return
        if not os.path.isfile(build_info_path):
            raise FileNotFoundError(f"Build info file does not exist: {build_info_path}")
        target_path = os.path.join(self.build_lib, "build_info.json")
        os.makedirs(os.path.dirname(target_path), exist_ok=True)
        shutil.copy2(build_info_path, target_path)

    def get_outputs(self, include_bytecode=1):
        outputs = super().get_outputs(include_bytecode)
        if os.environ.get("MSPROF_BUILD_INFO"):
            outputs.append(os.path.join(self.build_lib, "build_info.json"))
        return outputs


try:
    from packaging.version import Version, InvalidVersion

    __version__ = os.environ.get("WHL_VERSION", "0.0.1")
    try:
        # Verify whether the version number complies with PEP 440
        Version(__version__)
        print(f"Using version: {__version__}")
    except InvalidVersion as e:
        print(f"Warning: Version '{__version__}' is invalid: {e}. Using default '0.0.1'")
        __version__ = "0.0.1"
except ImportError:
    # If there is no packaging library, use the simplified verification method
    print("Warning: packaging module not available, using version as-is")
    __version__ = os.environ.get("WHL_VERSION", "0.0.1")
except Exception as e:
    print(f"Error: Failed to process version, using default '0.0.1'. Error: {e}")
    __version__ = "0.0.1"

cur_path = os.path.abspath(os.path.dirname(__file__))
root_path = os.path.join(cur_path, "../")

setup(
    name="msprof",
    version=__version__,
    description="msprof desc",
    url="msprof",
    author="msprof",
    author_email="",
    license="",
    package_dir={"": root_path},
    packages=find_packages(root_path),
    include_package_data=False,
    package_data={"": ["*.json"], "analysis": ["lib64/*"]},
    cmdclass={"build_py": BuildPyWithBuildInfo},
    python_requires=">=3.7",
)
