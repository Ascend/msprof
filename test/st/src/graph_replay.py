# -------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This file is part of the MindStudio project.
#
# MindStudio is licensed under Mulan PSL v2.
# You can use this software according to the terms and conditions of the Mulan PSL v2.
# You may obtain a copy of Mulan PSL v2 at:
#
#    http://license.coscl.org.cn/MulanPSL2
#
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
# EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
# MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
# See the Mulan PSL v2 for more details.
# -------------------------------------------------------------------------
"""通过 msprof 交互命令控制已启动的 Graph 回放进程。"""

import subprocess
import time
from contextlib import contextmanager
from pathlib import Path

from st_framework.artifacts import prof_dirs
from st_framework.collector import plog_profiling_errors
from st_framework.env import require_msprof

_REPEAT_OPTIONS = ["--runtime-api=on", "--ai-core=on", "--aic-mode=task-based", "--aic-metrics=PipeUtilization"]
_POST_OPTIONS = ["--ai-core=off", "--msproftx=on"]
REPLAYS = 64


@contextmanager
def _process(command, cwd, env, log):
    with log.open("w") as stream, subprocess.Popen(
        command, cwd=cwd, env=env, stdin=subprocess.PIPE, stdout=stream, stderr=subprocess.STDOUT, text=True
    ) as proc:
        try:
            yield proc
            status = proc.wait(timeout=180)
            assert status == 0, f"{command[0]} exited with {status}, see {log}"
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
    errors = plog_profiling_errors(str(log))
    assert not errors, f"{log}: {errors[:5]}"


def _send(proc, command):
    proc.stdin.write(command + "\n")
    proc.stdin.flush()


def _wait_response(profiler, log, pid, action):
    expected = f"dynamic profiling for pid {pid} {action} success"
    deadline = time.monotonic() + 180
    with log.open(encoding="utf-8", errors="replace") as stream:
        while time.monotonic() < deadline:
            if any(expected in line for line in stream):
                return
            assert profiler.poll() is None, f"msprof exited before {action}, see {log}"
            time.sleep(0.1)
    raise TimeoutError(f"Missing {expected}, see {log}")


def _wait_count(worker, path):
    deadline = time.monotonic() + 180
    while time.monotonic() < deadline:
        if path.is_file() and path.stat().st_size:
            return int(path.read_text(encoding="ascii"))
        assert worker.poll() is None, f"Worker exited before {path}, see {path.parent / 'worker.log'}"
        time.sleep(0.1)
    raise TimeoutError(f"Timed out waiting for {path}")


def _collect_round(collector, lease, worker, root, number, post):
    output = root / f"round{number}"
    output.mkdir()
    msprof = require_msprof(collector.env)
    command = [msprof, "--dynamic=on", f"--pid={worker.pid}", f"--output={output}", "--task-time=l1"]
    command.extend(_POST_OPTIONS if post else _REPEAT_OPTIONS)
    log = output / "msprof.log"
    with _process(command, output, collector.child_env(lease), log) as profiler:
        _send(profiler, "start")
        _wait_response(profiler, log, worker.pid, "start")
        _send(worker, "1" if post else str(REPLAYS))
        if post:
            time.sleep(3)
        else:
            assert _wait_count(worker, root / f"done{number}") == REPLAYS
        _send(profiler, "stop")
        _wait_response(profiler, log, worker.pid, "stop")
        _send(profiler, "quit")
        profiler.stdin.close()

    profiles = prof_dirs(str(output))
    assert len(profiles) == 1, f"{output}: expected one PROF directory, got {profiles}"
    return Path(profiles[0])


def collect_graph_replay(collector, lease, demo, root, *, post):
    root.mkdir()
    kernel = Path(demo).parent / "out/single_objects/blocking_kernel/blocking_kernel.o"
    assert kernel.is_file(), f"Missing AscendC object: {kernel}"
    env = collector.child_env(lease, {"PROFILING_MODE": "dynamic"})
    command = [demo, str(kernel), "post" if post else "repeat"]
    with _process(command, root, env, root / "worker.log") as worker:
        assert _wait_count(worker, root / "ready") == (24 if post else 1)
        libraries = Path(f"/proc/{worker.pid}/maps").read_text()
        assert any(name in libraries for name in ("/libruntime", "/libascendcl", "/libacl_rt"))
        rounds = (1,) if post else (1, 2)
        profiles = [_collect_round(collector, lease, worker, root, number, post) for number in rounds]
        _send(worker, "quit")
        if post:
            assert _wait_count(worker, root / "done1") > 0

    for profile in profiles:
        export = collector.run_msprof("--export=on", [], str(profile), lease, plog_name="export.log")
        assert export.exit_code == 0, f"Export failed: {export.plog}"
        errors = plog_profiling_errors(export.plog)
        assert not errors, f"{export.plog}: {errors[:5]}"
    return profiles
