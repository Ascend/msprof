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
"""驱动动态配置和 msmonitor。子进程继承 Collector 的进程组及日志。"""

import json
import os
import socket
import subprocess
import sys
import time
from contextlib import ExitStack, contextmanager
from pathlib import Path


def _dynamic_profile(root):
    from torch_npu import npu
    from torch_npu.profiler import dynamic_profile

    from src.pta_workload import make_train_step

    npu.set_compile_mode(jit_compile=False)
    train_step = make_train_step()
    dynamic_profile.init(str(root))
    config = root / "profiler_config.json"
    starts = (3, 8)
    for step in range(1, 11):
        train_step()
        # 配置监控进程按秒比较 mtime，默认每两秒读取一次。
        time.sleep(3 if step in starts else 2)
        dynamic_profile.step()
        if step + 1 in starts:
            data = json.loads(config.read_text(encoding="utf-8"))
            data.update(
                prof_dir=str(root),
                analyse=True,
                record_shapes=True,
                profile_memory=True,
                with_stack=True,
                start_step=step + 1,
                stop_step=step + 2,
                active=2,
            )
            data["experimental_config"].update(
                profiler_level="Level2",
                aic_metrics="ACL_AICORE_ARITHMETIC_UTILIZATION",
                l2_cache=True,
                export_type=["text", "db"],
                host_sys=["cpu", "mem"],
                sys_io=True,
                sys_interconnection=True,
            )
            pending = config.with_suffix(".tmp")
            pending.write_text(json.dumps(data), encoding="utf-8")
            pending.chmod(0o600)
            pending.replace(config)


def _dyno_args(case_id, root):
    if case_id == "msmonitor_npu_monitor":
        return [
            "npu-monitor",
            "--npu-monitor-start",
            "--duration",
            "7",
            "--report-interval-s",
            "8",
            "--mspti-activity-kind",
            "Marker,Kernel,API,Communication",
            "--log-file",
            str(root / "npu_monitor"),
        ]
    return [
        "nputrace",
        "--iterations",
        "2",
        "--start-step",
        "10",
        "--record-shapes",
        "--profile-memory",
        "--with-stack" if case_id == "complete_process" else "--with-modules",
        "--analyse",
        "--l2-cache",
        "--data-simplification",
        "false",
        "--activities",
        "CPU,NPU",
        "--profiler-level",
        "Level2",
        "--aic-metrics",
        "ArithmeticUtilization",
        "--export-type",
        "Text",
        "--host-sys",
        "cpu,mem",
        "--sys-io",
        "--sys-interconnection",
        "--log-file",
        str(root / "npu_trace"),
    ]


def _training_env(case_id, root):
    env = dict(os.environ, MSMONITOR_USE_DAEMON="1", MSMONITOR_LOG_PATH=str(root), WORLD_SIZE="2")
    if case_id == "msmonitor_npu_monitor":
        paths = [Path(env[key]) / "lib64" for key in ("ASCEND_HOME_PATH", "ASCEND_TOOLKIT_HOME") if env.get(key)]
        paths.extend(Path(path) for path in env.get("LD_LIBRARY_PATH", "").split(os.pathsep) if path)
        for path in paths:
            library = path / "libmspti.so"
            if library.is_file():
                env["LD_PRELOAD"] = f"{library} {env.get('LD_PRELOAD', '')}".strip()
                break
        else:
            raise FileNotFoundError("libmspti.so missing from CANN lib64 and LD_LIBRARY_PATH")
    return env


@contextmanager
def _child(command, env=None):
    process = subprocess.Popen(command, env=env)
    try:
        yield process
    finally:
        if process.poll() is None:
            process.terminate()
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()


def _check_daemon():
    # RPC 端口独立，但同一网络命名空间的旧监控进程会自动向 dynolog 注册并接收请求。
    namespace = Path("/proc/self/ns/net")
    for command in Path("/proc").glob("[0-9]*/comm"):
        try:
            if command.stat().st_uid != os.getuid():
                continue
            name = command.read_text(errors="replace").strip()
            if name in ("dynolog", "DynMonitorProc") and namespace.samefile(command.parent / "ns/net"):
                raise RuntimeError(f"{name} already running as pid {command.parent.name} in this network namespace")
        except (FileNotFoundError, ProcessLookupError, PermissionError):
            continue


def _msmonitor(case_id, root):
    _check_daemon()
    env = _training_env(case_id, root)
    with socket.socket() as probe:
        probe.bind(("", 0))
        port = str(probe.getsockname()[1])
    rpc = ["--port", port, "--certs-dir", "NO_CERTS"]
    train = [sys.executable, "-u", str(Path(__file__).with_name("pta_dynamic_train.py")), str(root)]
    deadline = time.monotonic() + 600
    with ExitStack() as stack:
        daemon = stack.enter_context(_child(["dynolog", "--enable-ipc-monitor", *rpc, "--use_JSON"]))
        workers = []
        ready = []
        for rank in range(2):
            workers.append(stack.enter_context(_child(train, dict(env, RANK=str(rank), LOCAL_RANK=str(rank)))))
            ready.append(root / f"step0_rank{rank}")

        client = None
        while time.monotonic() < deadline:
            if daemon.poll() is not None:
                raise RuntimeError(f"dynolog exited early with status {daemon.returncode}")
            for rank, worker in enumerate(workers):
                if worker.poll() not in (None, 0):
                    raise RuntimeError(f"rank {rank} exited with status {worker.returncode}")
                if worker.returncode == 0 and client is None:
                    raise RuntimeError(f"rank {rank} exited before dyno started")
            if client is None and all(path.exists() for path in ready):
                client = stack.enter_context(_child(["dyno", *rpc, *_dyno_args(case_id, root)]))
            if client is not None and client.poll() is not None:
                if client.returncode:
                    raise subprocess.CalledProcessError(client.returncode, client.args)
                if all(worker.returncode == 0 for worker in workers):
                    return
            time.sleep(0.1)
        raise TimeoutError(f"{case_id}: timed out waiting for training and dyno")


def main(case_id, root):
    # PTA 按本地小时共享配置，避免接入其他任务已创建的共享内存。
    shared = Path("/dev/shm") / time.strftime("DynamicProfileNpuShm%Y%m%d%H")
    if shared.exists():
        raise RuntimeError(f"Dynamic profiler IPC already exists: {shared}")
    if case_id == "dynamic_all_params":
        os.environ.pop("MSMONITOR_USE_DAEMON", None)
        _dynamic_profile(root)
    else:
        _msmonitor(case_id, root)


if __name__ == "__main__":
    main(sys.argv[1], Path(sys.argv[2]))
