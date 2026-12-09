# -------------------------------------------------------------------------
# This file is part of the MindStudio project.
# Copyright (c) 2026 Huawei Technologies Co.,Ltd.
#
# MindStudio is licensed under Mulan PSL v2.
# You may obtain a copy at http://license.coscl.org.cn/MulanPSL2
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND.
# -------------------------------------------------------------------------

import importlib.util
import sys
import threading
import types
import unittest
from pathlib import Path
from unittest.mock import Mock, patch


class TestFunctionMonitorLifecycle(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        path = Path(__file__).resolve().parents[5] / 'misc/function_monitor/function_monitor.py'
        spec = importlib.util.spec_from_file_location('function_monitor_lifecycle', path)
        module = importlib.util.module_from_spec(spec)
        fake_torch = types.ModuleType('torch')
        fake_torch.multiprocessing = types.SimpleNamespace(_get_thread_name=lambda: 'worker')
        fake_file_manager = types.ModuleType('file_manager')
        fake_file_manager.FileManager = Mock()
        with patch.dict(sys.modules, {'torch': fake_torch, 'file_manager': fake_file_manager, 'kperf': types.ModuleType('kperf')}), \
                patch('logging.FileHandler'):
            spec.loader.exec_module(module)
        cls.module = module

    def test_short_interval_stops_counter_without_logging(self):
        module = self.module
        monitor = Mock()
        logger = Mock()
        with patch.object(module, 'ENABLE_FUNCTION_MONITOR', True), \
                patch.object(module, 'ENABLE_LIBKPERF', True), \
                patch.object(module, 'perf_monitor', monitor), \
                patch.object(module.MonitorLogger, 'get_logger', return_value=logger), \
                patch.object(module, 'get_rank_id', return_value=0), \
                patch.object(module, 'get_current_time_us', side_effect=[1000, 1100]):
            with module.FunctionMonitorContext('work', threshold_ms=1):
                pass
        monitor.start.assert_called_once_with()
        monitor.stop_and_get_perf_info.assert_called_once_with(collect=False)
        logger.info.assert_not_called()

    def test_long_interval_records_counter(self):
        module = self.module
        monitor = Mock()
        monitor.stop_and_get_perf_info.return_value = 'event-cycles:10'
        logger = Mock()
        with patch.object(module, 'ENABLE_FUNCTION_MONITOR', True), \
                patch.object(module, 'ENABLE_LIBKPERF', True), \
                patch.object(module, 'perf_monitor', monitor), \
                patch.object(module.MonitorLogger, 'get_logger', return_value=logger), \
                patch.object(module, 'get_rank_id', return_value=0), \
                patch.object(module, 'get_current_time_us', side_effect=[1000, 3000]):
            with module.FunctionMonitorContext('work', threshold_ms=1):
                pass
        monitor.stop_and_get_perf_info.assert_called_once_with(collect=True)
        self.assertIn('event-cycles:10', logger.info.call_args.args[0])

    def test_exception_stops_collection_and_propagates(self):
        module = self.module
        monitor = Mock()
        with patch.object(module, 'ENABLE_FUNCTION_MONITOR', True), \
                patch.object(module, 'ENABLE_LIBKPERF', True), \
                patch.object(module, 'perf_monitor', monitor), \
                patch.object(module.MonitorLogger, 'get_logger', return_value=Mock()), \
                patch.object(module, 'get_rank_id', return_value=0), \
                patch.object(module, 'get_current_time_us', side_effect=[1000, 1100]):
            with self.assertRaisesRegex(ValueError, 'failure'):
                with module.FunctionMonitorContext('work'):
                    raise ValueError('failure')
        monitor.stop_and_get_perf_info.assert_called_once_with(collect=False)

    def test_nested_context_keeps_outer_counter_running(self):
        module = self.module
        kperf = Mock()
        kperf.open.return_value = 7
        kperf.read.side_effect = [[], [types.SimpleNamespace(evt='cycles', count=42)]]
        logger = Mock()
        with patch.object(module.MonitorLogger, 'get_logger', return_value=logger), \
                patch.object(module.importlib, 'import_module', return_value=kperf), \
                patch.object(module.PerformanceMonitor, 'THREAD_MAP', {}), \
                patch.object(module, 'ENABLE_FUNCTION_MONITOR', True), \
                patch.object(module, 'ENABLE_LIBKPERF', True), \
                patch.object(module, 'get_rank_id', return_value=0), \
                patch.object(module, 'get_current_time_us', side_effect=[0, 100, 200, 2000]):
            monitor = module.PerformanceMonitor()
            with patch.object(module, 'perf_monitor', monitor):
                with module.FunctionMonitorContext('outer'):
                    with module.FunctionMonitorContext('inner'):
                        pass
                    kperf.disable.assert_not_called()
        kperf.enable.assert_called_once_with(7)
        kperf.disable.assert_called_once_with(7)
        self.assertEqual(kperf.read.call_count, 2)
        self.assertIn('event-cycles:42', logger.info.call_args.args[0])

    def test_read_failure_still_disables_counter(self):
        module = self.module
        kperf = Mock()
        kperf.open.return_value = 7
        kperf.read.side_effect = [[], RuntimeError('read failed')]
        with patch.object(module.MonitorLogger, 'get_logger', return_value=Mock()), \
                patch.object(module.importlib, 'import_module', return_value=kperf), \
                patch.object(module.PerformanceMonitor, 'THREAD_MAP', {}):
            monitor = module.PerformanceMonitor()
            self.assertTrue(monitor.start())
            monitor.stop_and_get_perf_info()
        kperf.disable.assert_called_once_with(7)

    def test_independent_threads_use_distinct_descriptors(self):
        module = self.module
        kperf = Mock()
        kperf.open.side_effect = [7, 8]
        kperf.read.return_value = []
        barrier = threading.Barrier(2)
        with patch.object(module.MonitorLogger, 'get_logger', return_value=Mock()), \
                patch.object(module.importlib, 'import_module', return_value=kperf), \
                patch.object(module.PerformanceMonitor, 'THREAD_MAP', {}):
            monitor = module.PerformanceMonitor()
            def worker():
                self.assertTrue(monitor.start())
                barrier.wait(timeout=5)
                monitor.stop_and_get_perf_info(collect=False)
            threads = [threading.Thread(target=worker) for _ in range(2)]
            for thread in threads:
                thread.start()
            for thread in threads:
                thread.join(timeout=10)
                self.assertFalse(thread.is_alive())
        self.assertEqual(kperf.open.call_count, 2)
        self.assertCountEqual([call.args[0] for call in kperf.disable.call_args_list], [7, 8])


if __name__ == '__main__':
    unittest.main()
