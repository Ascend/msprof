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
import decimal
import json
import unittest
from unittest import mock

from common_func.empty_class import EmptyClass
from common_func.info_conf_reader import InfoConfReader
from common_func.trace_view_header_constant import TraceViewHeaderConstant
from common_func.trace_view_manager import TraceViewManager
from constant.constant import ITER_RANGE
from msinterface.msprof_timeline import MsprofTimeline
from common_func.profiling_scene import ProfilingScene
from common_func.profiling_scene import ExportMode

NAMESPACE = 'msinterface.msprof_timeline'


class TestMsprofTimeline(unittest.TestCase):
    def test_add_export_data(self):
        key = MsprofTimeline()

        self.assertEqual(key.add_export_data("", 'acl'), None)

        data1 = json.dumps(
            [{'name': 'process_name', 'pid': 0, 'tid': 0, 'args': {'name': 'Task Scheduler'}, 'ph': 'M'},
             {'name': 'trans_TransData_7', 'pid': 0, 'tid': '0', 'ts': 1210122,
              'args': {'Stream Id': 1, 'Task Id': 1}, 'ph': 'X'}])

        with mock.patch(
                'common_func.ai_stack_data_check_manager.AiStackDataCheckManager.contain_core_cpu_reduce_data',
                return_value=True):
            key.add_export_data(data1, 'task_time')
            with mock.patch('common_func.db_manager.DBManager.fetch_all_data',
                            return_value=(
                                    (4294967295, 'Add', 1, 1, 32, 0, 'AI_CORE', 'Add', 0, 10621, 620199010400, 0),)):
                data2 = json.dumps(
                    [{'name': 'process_name', 'pid': 0, 'tid': 0, 'args': {'name': 'AscendCL'}, 'ph': 'M'},
                     {'name': 'aclopExecuteV2', 'pid': 0, 'tid': 0, 'ts': 620199010.277, 'dur': 569.359,
                      'args': {'Mode': 'ACL_OP'}, 'ph': 'X'}])
                key = MsprofTimeline()
                key.add_export_data(data2, 'acl')

                ProfilingScene().set_mode(ExportMode.GRAPH_EXPORT)
                data = [
                    {
                        'name': 'process_name', 'pid': 1, 'tid': 1,
                        'args': {'name': 'AscendCL'}, 'ph': 'M'
                    },
                    {
                        'name': 'aclopExecuteV2', 'pid': 1, 'tid': 1,
                        'ts': 545235234.236, 'dur': 652.544, 'args': {'Mode': 'ACL_OP'}, 'ph': 'X'
                    }
                ]
                key.add_export_data(data, 'acl')
                ProfilingScene().set_mode(ExportMode.ALL_EXPORT)


    def test_export_all_data(self):
        with mock.patch(NAMESPACE + '.StepTraceViewer.get_one_iter_timeline_data',
                        return_value=EmptyClass()):
            key = MsprofTimeline()
            key.export_all_data()

    def test_export_all_data_1(self):
        data = json.dumps([
            {'name': 'process_name', 'pid': 0, 'tid': 0, 'args': {'name': 'Step Trace'}, 'ph': 'M'},
            {'name': 'Reduce', 'pid': 0, 'ph': 'X', 'ts': 1210122}])
        InfoConfReader()._info_json = {"devices": '0'}
        with mock.patch(NAMESPACE + '.StepTraceViewer.get_one_iter_timeline_data',
                        return_value=data):
            key = MsprofTimeline()
            key.export_all_data()

    def test_is_in_iteration_1(self):
        from msinterface.msprof_timeline import MsprofTimeline
        time_stamp = {'ts': 111, 'dur': 2}
        key = MsprofTimeline()
        key._iteration_time = [1, 4]
        result = key.is_in_iteration(time_stamp, decimal.Decimal(1), decimal.Decimal(4))
        self.assertEqual(result, False)

    def test_is_in_iteration_2(self):
        from msinterface.msprof_timeline import MsprofTimeline
        InfoConfReader()._local_time_offset = 10.0
        time_stamp = {'ts': 11, 'dur': 1}
        key = MsprofTimeline()
        key._iteration_time = [1, 13]
        result = key.is_in_iteration(time_stamp, decimal.Decimal(1), decimal.Decimal(13))
        self.assertEqual(result, True)

    def test_set_iteration_info(self):
        profiling_scene_mock = mock.Mock()
        profiling_scene_mock.is_all_export.return_value = True
        info_conf_reader_mock = mock.Mock()
        info_conf_reader_mock.get_collect_time.return_value = (0, 0)
        with mock.patch(NAMESPACE + '.MsprofIteration.get_iteration_time', return_value=0), \
                mock.patch(NAMESPACE + '.ProfilingScene', return_value=profiling_scene_mock), \
                mock.patch(NAMESPACE + '.InfoConfReader', return_value=info_conf_reader_mock):
            key = MsprofTimeline()
            key._iteration_time = [[1, 2], [1, 2]]
            key.set_iteration_info('test', ITER_RANGE)

    def test_init_export_data(self):
        MsprofTimeline().init_export_data()
        self.assertEqual(MsprofTimeline()._export_data_list, [])

    def test_name_indexes_follow_capture_while_track_state_is_per_directory(self):
        timeline = MsprofTimeline()
        self.addCleanup(timeline.init_export_data)
        rows = [
            (123, 99, 1, 0, '12', '0', 'worker', 10, None, None),
            (123, 99, 3, 1, '77', '0', 'copy', 20, 1, 9),
            (123, 99, 4, 1, '42', '0', 'ready', 30, None, None),
        ]
        with mock.patch(NAMESPACE + '.MstxResourceNameModel.load', side_effect=[rows, []]) as load:
            timeline.init_export_data('capture/host')
            thread_names, marks = timeline.get_host_tx_names()
            self.assertEqual({(123, 12): 'worker'}, thread_names)
            self.assertEqual(1, len(marks))
            for device in ('capture/device_0', 'capture/device_1'):
                timeline.init_export_data(device)
                self.assertEqual((thread_names, []), timeline.get_host_tx_names())
                self.assertEqual(('77', 'copy'), timeline._stream_names[123, 1, 9])
                self.assertFalse(timeline._stream_owners)
                timeline._stream_owners[123] = (123, 1)
            load.assert_called_once()
            timeline.init_export_data('other/host')
            self.assertEqual(({}, []), timeline.get_host_tx_names())
            self.assertFalse(timeline._stream_names)
            timeline.init_export_data('other/device_0')
            self.assertEqual(2, load.call_count)

    def test_export_all_data_renames_existing_host_thread_by_target_pid_and_tid(self):
        timeline = MsprofTimeline()
        self.addCleanup(timeline.init_export_data)
        events = TraceViewManager.metadata_event([
            ['process_name', 123, 0, TraceViewHeaderConstant.PROCESS_API],
            ['thread_name', 123, 12, 'Thread 12'],
            ['thread_name', 123, 99, 'Thread 99'],
            ['thread_sort_index', 123, 12, 12],
            ['process_name', 124, 0, TraceViewHeaderConstant.PROCESS_API],
            ['thread_name', 124, 12, 'Thread 12'],
        ])
        events.append({'name': 'aclrtMemcpy', 'ph': 'X', 'pid': 123, 'tid': 12, 'ts': 1, 'dur': 2})
        timeline.init_export_data()
        timeline._index_resource_names([
            (123, 99, 1, 0, '12', '0', 'earlier name', 10, None, None),
            (123, 99, 1, 0, '12', '0', 'first name at same time', 20, None, None),
            (123, 99, 1, 0, '12', '0', '数据加载线程', 20, None, None),
            (123, 99, 1, 0, '987', '0', 'thread absent from trace', 30, None, None),
        ])
        timeline.add_export_data(events, 'api')
        with mock.patch.object(ProfilingScene(), 'is_all_export', return_value=True):
            report = timeline.export_all_data()
        self.assertEqual(['数据加载线程', 'Thread 99', 'Thread 12'],
                         [event['args']['name'] for event in report if event['name'] == 'thread_name'])
        self.assertEqual([12], [event['tid'] for event in report if event['name'] == 'thread_sort_index'])

    def test_stream_names_follow_task_ids_instead_of_lane_ids_and_skip_ambiguous_lanes(self):
        timeline = MsprofTimeline()
        self.addCleanup(timeline.init_export_data)

        def export_tasks(device, source, *tracks):
            events = TraceViewManager.metadata_event([['process_name', 123, 0, source]] + [
                ['thread_name', 123, tid, f'Stream {tid}'] for tid in dict.fromkeys(tid for tid, _ in tracks)
            ])
            for tid, stream in tracks:
                events.append({'name': 'task', 'ph': 'X', 'pid': 123, 'tid': tid, 'ts': 1, 'dur': 2,
                               'args': {'Physic Stream Id': stream}})
            with mock.patch.object(InfoConfReader(), 'get_device_id', return_value=str(device)), \
                    mock.patch.object(timeline, '_iteration_time', (0, float('inf'))):
                timeline.add_export_data(events, 'task_time')

        timeline.init_export_data()
        timeline._index_resource_names([
            (123, 99, 3, 1, '4321', '0', 'device zero stream', 10, 0, 9),
            (123, 99, 3, 1, '1234', '0', 'device one stream', 10, 1, 9),
            (124, 99, 3, 1, '4321', '0', 'another process stream', 99, 0, 9),
            (123, 99, 3, 1, '11', '0', 'legacy handle only', 11, None, None),
            (123, 99, 3, 1, '1001', '0', 'earlier stream instance', 12, 0, 12),
            (123, 99, 3, 1, '1002', '0', 'later stream instance', 13, 0, 12),
        ])
        export_tasks(0, TraceViewHeaderConstant.PROCESS_TASK, (77, 9), (88, 9), (88, 10), (99, 11), (100, 12))
        export_tasks(1, TraceViewHeaderConstant.PROCESS_TASK, (77, 9))
        export_tasks(0, TraceViewHeaderConstant.PROCESS_SUBTASK, (77, 9))
        export_tasks(0, TraceViewHeaderConstant.PROCESS_THREAD_TASK, (77, 9))
        with mock.patch.object(ProfilingScene(), 'is_all_export', return_value=True):
            report = timeline.export_all_data()
        self.assertEqual(['device zero stream', 'Stream 88', 'Stream 99', 'Stream 100', 'device one stream',
                          'Stream 77', 'Stream 77'],
                         [event['args']['name'] for event in report if event['name'] == 'thread_name'])
        self.assertEqual([9, 9, 10, 11, 12, 9, 9, 9],
                         [event['args']['Physic Stream Id'] for event in report if event['ph'] == 'X'])

        timeline.init_export_data()
        export_tasks(0, TraceViewHeaderConstant.PROCESS_TASK, (77, 9))
        with mock.patch.object(ProfilingScene(), 'is_all_export', return_value=True):
            report = timeline.export_all_data()
        self.assertEqual(['Stream 77'], [event['args']['name'] for event in report if event['name'] == 'thread_name'])

    def test_named_stream_without_a_default_title_gets_one_header_for_the_observed_lane(self):
        timeline = MsprofTimeline()
        self.addCleanup(timeline.init_export_data)
        timeline.init_export_data()
        timeline._index_resource_names([
            (123, 99, 3, 1, '77', '0', 'copy', 20, 0, 9),
            (123, 99, 3, 1, '77', '0', '', 21, 0, 9),
            (123, 99, 3, 1, '88', '0', 'unobserved', 22, 0, 10),
        ])
        events = TraceViewManager.metadata_event([['process_name', 123, 0, TraceViewHeaderConstant.PROCESS_TASK]])
        events.append({'name': 'task', 'ph': 'X', 'pid': 123, 'tid': 42, 'ts': 1, 'dur': 2,
                       'args': {'Physic Stream Id': 9}})
        with mock.patch.object(InfoConfReader(), 'get_device_id', return_value='0'), \
                mock.patch.object(ProfilingScene(), 'is_all_export', return_value=True), \
                mock.patch.object(timeline, '_iteration_time', (0, float('inf'))):
            timeline.add_export_data(events, 'task_time')
            report = timeline.export_all_data()
        self.assertEqual([(42, 'copy')], [(e['tid'], e['args']['name']) for e in report if e['name'] == 'thread_name'])

    def test_stream_names_require_a_device_id_that_fits_the_timeline_pid(self):
        timeline = MsprofTimeline()
        self.addCleanup(timeline.init_export_data)
        for device, expected in [('31', 'device 31'), ('32', 'Stream 9'), ('N/A', 'Stream 9')]:
            with self.subTest(device=device), \
                    mock.patch.object(InfoConfReader(), 'get_device_id', return_value=device), \
                    mock.patch.object(ProfilingScene(), 'is_all_export', return_value=True), \
                    mock.patch.object(timeline, '_iteration_time', (0, float('inf'))):
                timeline.init_export_data()
                timeline._index_resource_names([
                    (123, 99, 3, 1, '1000', '0', 'device 0', 10, 0, 9),
                    (123, 99, 3, 1, '1001', '0', 'device 31', 10, 31, 9),
                ])
                events = TraceViewManager.metadata_event([
                    ['process_name', 123, 0, TraceViewHeaderConstant.PROCESS_TASK],
                    ['thread_name', 123, 9, 'Stream 9'],
                ])
                events.append({'name': 'task', 'ph': 'X', 'pid': 123, 'tid': 9, 'ts': 1, 'dur': 2,
                               'args': {'Physic Stream Id': 9}})
                timeline.add_export_data(events, 'task_time')
                labels = [e['args']['name'] for e in timeline.export_all_data() if e['name'] == 'thread_name']
                self.assertEqual([expected], labels)

    def tearDown(self) -> None:
        info_reader = InfoConfReader()
        info_reader._info_json = {}
        info_reader._host_freq = None

    def test_get_start_end_time(self):
        key = MsprofTimeline()
        key._iteration_time = (1, 13)
        res = key.get_start_end_time()
        self.assertEqual(len(res), 2)
        self.assertEqual(res, key._iteration_time)

if __name__ == '__main__':
    unittest.main()
