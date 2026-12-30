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
import copy
import json
import logging
import os
import sqlite3
import tempfile
import unittest
from argparse import Namespace
from unittest import mock

from analyzer import communication_dataset_loader
from analyzer.base_communication_analyzer import BaseCommunicationAnalyzer
from common_func.db_name_constant import DBNameConstant
from common_func.info_conf_reader import InfoConfReader
from common_func.msprof_exception import ProfException
from common_func.platform.chip_manager import ChipManager
from common_func.profiling_scene import ProfilingScene
from msinterface.msprof_analyze import AnalyzeCommand

NAMESPACE = 'msinterface.msprof_analyze'


def _create_device_dir(
    prof_dir: str,
    dev_name: str,
    op_name: str,
    group_name: str,
    prof_level: str = 'l1',
    transport_type: str = 'SDMA',
    link_type: str = 'HCCS',
    local_rank: int = 0,
    remote_rank: int = 1,
    create_db: bool = True,
) -> str:
    dev_dir = os.path.join(prof_dir, dev_name)
    sql_dir = os.path.join(dev_dir, 'sqlite')
    os.makedirs(sql_dir, exist_ok=True)
    dev_id = dev_name.split('_')[-1]

    with open(os.path.join(dev_dir, f'info.json.{dev_id}'), 'w', encoding='utf-8') as f:
        json.dump(
            {
                'devices': dev_id,
                'DeviceInfo': [{'id': int(dev_id), 'hwts_frequency': '100', 'aic_frequency': '1800', 'aiv_frequency': '1800'}],
                'chip_model': '5',
                'platform_version': '5',
            },
            f,
        )
    with open(os.path.join(dev_dir, f'start_info.{dev_id}'), 'w', encoding='utf-8') as f:
        json.dump({'collectionTimeBegin': '1000', 'collectionDateBegin': '2026-01-01 00:00:00', 'clockMonotonicRaw': '0'}, f)
    with open(os.path.join(dev_dir, f'end_info.{dev_id}'), 'w', encoding='utf-8') as f:
        json.dump({'collectionTimeEnd': '999999999', 'clockMonotonicRaw': '999999999000'}, f)
    with open(os.path.join(dev_dir, 'sample.json'), 'w', encoding='utf-8') as f:
        json.dump({'profLevel': prof_level}, f)

    if not create_db:
        return dev_dir

    db_path = os.path.join(sql_dir, DBNameConstant.DB_HCCL_SINGLE_DEVICE)
    conn = sqlite3.connect(db_path)
    try:
        conn.execute(
            'CREATE TABLE HCCLOpSingleDevice (connection_id INTEGER, op_name TEXT, relay INTEGER, '
            'retry INTEGER, data_type TEXT, alg_type TEXT, count INTEGER, group_name TEXT, op_type TEXT, '
            'model_id INTEGER, rank_size INTEGER, start INTEGER, end INTEGER, iter_id INTEGER, source INTEGER)'
        )
        conn.execute(
            'CREATE TABLE HCCLTaskSingleDevice (model_id INTEGER, index_id INTEGER, hccl_name TEXT, '
            'group_name TEXT, plane_id INTEGER, timestamp INTEGER, duration INTEGER, is_dynamic TEXT, '
            'task_type TEXT, op_id INTEGER, stream_id INTEGER, task_id INTEGER, local_rank INTEGER, '
            'remote_rank INTEGER, transport_type TEXT, size INTEGER, data_type TEXT, link_type TEXT, '
            'notify_id TEXT, context_id INTEGER, batch_id INTEGER, rdma_type TEXT, bandwidth REAL, '
            'is_master INTEGER, iter_id INTEGER, source INTEGER)'
        )
        conn.execute(
            "INSERT INTO HCCLOpSingleDevice VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)",
            (1, op_name, 0, 0, 'FP16', 'RING', 1024, group_name, 'allReduce', 0, 2, 1000000, 3000000, 1, 0),
        )
        if prof_level != 'l0':
            conn.execute(
                "INSERT INTO HCCLTaskSingleDevice VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)",
                (
                    0, 1, 'Memcpy', group_name, 0, 1000000, 1000000, '0',
                    'Memcpy', 1, 1, 1, local_rank, remote_rank, transport_type, 2000000,
                    'FP16', link_type, '0', 0, 0, 'INVALID_TYPE', 2.0, 1, 1, 0,
                ),
            )
            conn.execute(
                "INSERT INTO HCCLTaskSingleDevice VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)",
                (
                    0, 1, 'Notify_Wait', group_name, 0, 2000000, 1000000, '0',
                    'Notify_Wait', 1, 1, 2, local_rank, remote_rank, 'LOCAL', 0,
                    'INVALID_TYPE', 'ON_CHIP', '0', 0, 0, 'INVALID_TYPE', 0.0, 1, 1, 0,
                ),
            )
        conn.commit()
    finally:
        conn.close()
    return dev_dir


def _create_prof_dir(root: str, prof_name: str, op_name: str, group_name: str, **kwargs) -> str:
    prof_dir = os.path.join(root, prof_name)
    os.makedirs(os.path.join(prof_dir, 'host', 'sqlite'), exist_ok=True)
    _create_device_dir(prof_dir, 'device_0', op_name, group_name, **kwargs)
    return prof_dir


def _create_unified_msprof_db(
    prof_dir: str,
    op_name: str,
    group_name: str,
    start_ns: int = 1797856448542620525,
    end_ns: int = 1797856448544620525,
    device_id: int = 0,
    include_tasks: bool = True,
    db_name: str = 'msprof_20261221000000.db',
) -> str:
    db_path = os.path.join(prof_dir, db_name)
    conn = sqlite3.connect(db_path)
    try:
        conn.execute('CREATE TABLE STRING_IDS (id INTEGER, value TEXT)')
        conn.execute(
            'CREATE TABLE COMMUNICATION_OP (opName INTEGER, startNs INTEGER, endNs INTEGER, '
            'connectionId INTEGER, groupName INTEGER, opId INTEGER PRIMARY KEY, relay INTEGER, '
            'retry INTEGER, dataType INTEGER, algType INTEGER, count INTEGER, opType INTEGER, '
            'deviceId INTEGER, rankSize INTEGER)'
        )
        conn.executemany('INSERT INTO STRING_IDS VALUES (?, ?)', [(1, op_name), (2, group_name), (3, 'Memcpy')])
        conn.execute(
            'INSERT INTO COMMUNICATION_OP VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?)',
            (1, start_ns, end_ns, 1, 2, 1, 0, 0, 0, 0, 1, 0, device_id, 2),
        )
        if include_tasks:
            for tbl, name in (
                ('ENUM_HCCL_TRANSPORT_TYPE', 'SDMA'),
                ('ENUM_HCCL_LINK_TYPE', 'HCCS'),
                ('ENUM_HCCL_RDMA_TYPE', 'INVALID_TYPE'),
                ('ENUM_HCCL_DATA_TYPE', 'FP16'),
            ):
                conn.execute(f'CREATE TABLE {tbl} (id INTEGER, name TEXT)')
                conn.execute(f'INSERT INTO {tbl} VALUES (?, ?)', (1 if tbl == 'ENUM_HCCL_LINK_TYPE' else 0, name))
            conn.execute(
                'CREATE TABLE COMMUNICATION_TASK_INFO (timestampNs INTEGER, name INTEGER, globalTaskId INTEGER, '
                'taskType INTEGER, planeId INTEGER, groupName INTEGER, notifyId INTEGER, rdmaType INTEGER, '
                'srcRank INTEGER, dstRank INTEGER, transportType INTEGER, size INTEGER, dataType INTEGER, '
                'linkType INTEGER, opId INTEGER, isMaster INTEGER, bandwidth REAL)'
            )
            conn.execute(
                'CREATE TABLE TASK (startNs INTEGER, endNs INTEGER, deviceId INTEGER, connectionId INTEGER, '
                'globalTaskId INTEGER, globalPid INTEGER, taskType INTEGER, contextId INTEGER, '
                'streamId INTEGER, taskId INTEGER, modelId INTEGER)'
            )
            conn.execute(
                'INSERT INTO COMMUNICATION_TASK_INFO VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)',
                (start_ns, 3, 101, 3, 0, 2, 1, 0, 0, 1, 0, 1048576, 0, 1, 1, 1, 10e9),
            )
            conn.execute(
                'INSERT INTO TASK VALUES (?,?,?,?,?,?,?,?,?,?,?)',
                (start_ns, start_ns + 1000000, device_id, 1, 101, 1, 0, 1, 2, 3, 4),
            )
        conn.commit()
    finally:
        conn.close()
    return db_path


class TestAnalyzeCommand(unittest.TestCase):
    def setUp(self):
        root = logging.getLogger()
        self._orig_handlers = list(root.handlers)
        self._orig_level = root.level
        info = InfoConfReader()
        self._orig_info_dict = copy.deepcopy(info.__dict__)
        self._orig_chip_id = ChipManager().chip_id
        scene = ProfilingScene()
        self._orig_scene = scene._scene
        self._orig_project_path = scene.project_path

    def tearDown(self):
        self._restore_new_log_handlers(self._orig_handlers, self._orig_level)
        info = InfoConfReader()
        info.__dict__.clear()
        info.__dict__.update(self._orig_info_dict)
        ChipManager().chip_id = self._orig_chip_id
        scene = ProfilingScene()
        scene._scene = self._orig_scene
        scene.project_path = self._orig_project_path

    @staticmethod
    def _restore_new_log_handlers(saved_handlers: list, saved_level: int) -> None:
        root = logging.getLogger()
        for handler in list(root.handlers):
            if handler not in saved_handlers and isinstance(handler, logging.FileHandler):
                handler.close()
        root.handlers = saved_handlers
        root.setLevel(saved_level)

    def _run_analyze(self, args: Namespace) -> None:
        root = logging.getLogger()
        saved_handlers = list(root.handlers)
        saved_level = root.level
        try:
            AnalyzeCommand(args).process()
        finally:
            self._restore_new_log_handlers(saved_handlers, saved_level)

    def test_clear_dir_preserves_sqlite_when_unset_or_false(self):
        with tempfile.TemporaryDirectory() as tmp:
            prof = _create_prof_dir(tmp, 'PROF_001', 'hcom_opA__1', 'grpA')
            dev_sql = os.path.join(prof, 'device_0', 'sqlite')
            for args in (
                Namespace(collection_path=tmp, rule='communication'),
                Namespace(collection_path=tmp, rule='communication', clear_mode=False),
            ):
                AnalyzeCommand(args)._clear_dir([prof])
                self.assertTrue(os.path.exists(dev_sql))

    def test_clear_dir_removes_sqlite_in_multi_prof_parent(self):
        with tempfile.TemporaryDirectory() as tmp:
            prof_a = _create_prof_dir(tmp, 'PROF_001', 'hcom_opA__1', 'grpA')
            prof_b = _create_prof_dir(tmp, 'PROF_002', 'hcom_opB__1', 'grpB')
            os.makedirs(os.path.join(prof_a, 'analyze'), exist_ok=True)
            AnalyzeCommand(Namespace(collection_path=tmp, rule='communication', clear_mode=True))._clear_dir(
                [prof_a, prof_b]
            )

            for prof in (prof_a, prof_b):
                self.assertFalse(os.path.exists(os.path.join(prof, 'device_0', 'sqlite')))
                self.assertFalse(os.path.exists(os.path.join(prof, 'host', 'sqlite')))
            self.assertTrue(os.path.exists(os.path.join(prof_a, 'analyze')))

    def test_clear_dir_removes_sqlite_in_single_prof_dir_and_handles_empty(self):
        with tempfile.TemporaryDirectory() as tmp:
            prof = _create_prof_dir(tmp, 'PROF_001', 'hcom_opA__1', 'grpA')
            AnalyzeCommand(Namespace(collection_path=prof, rule='communication', clear_mode=True))._clear_dir([prof])
            self.assertFalse(os.path.exists(os.path.join(prof, 'device_0', 'sqlite')))
            self.assertFalse(os.path.exists(os.path.join(prof, 'host', 'sqlite')))

        with tempfile.TemporaryDirectory() as empty_tmp:
            AnalyzeCommand(
                Namespace(collection_path=empty_tmp, rule='communication', clear_mode=True)
            )._clear_dir([])

    def test_process_multi_prof_isolates_outputs_and_loads_once_per_device(self):
        with tempfile.TemporaryDirectory() as tmp:
            prof_a = _create_prof_dir(tmp, 'PROF_001', 'hcom_opA__1', 'grpA')
            prof_b = _create_prof_dir(
                tmp, 'PROF_002', 'hcom_opB__1', 'grpB', transport_type='LOCAL', link_type='ON_CHIP', remote_rank=0
            )
            args = Namespace(collection_path=tmp, rule='communication_matrix,communication', export_type='text')
            load_calls = []
            orig_load = communication_dataset_loader.load_device_dataset

            def spy_load(device_path, is_level0, prof_dir=None):
                load_calls.append(device_path)
                return orig_load(device_path, is_level0, prof_dir=prof_dir)

            with mock.patch.object(communication_dataset_loader, 'load_device_dataset', side_effect=spy_load):
                self._run_analyze(args)

            self.assertEqual(len(load_calls), 2)
            self.assertFalse(os.path.exists(os.path.join(tmp, 'analyze')))

            cases = (
                (prof_a, 'hcom_opA__1', 'grpA', 'hcom_opB__1@grpB', '0-1', 'HCCS', 1.0, 0.0, 'HCCS'),
                (prof_b, 'hcom_opB__1', 'grpB', 'hcom_opA__1@grpA', '0-0', 'LOCAL', 0.0, 1.0, None),
            )
            for (
                prof_dir, op_name, grp, unexpected_key, expected_link,
                expected_type, expected_transit_ms, expected_idle_ms, expected_bw_type,
            ) in cases:
                expected_key = f'{op_name}@{grp}'
                analyze_dir = os.path.join(prof_dir, 'analyze')
                with open(os.path.join(analyze_dir, 'communication.json'), 'r', encoding='utf-8') as f:
                    comm = json.load(f)
                self.assertIn(expected_key, comm)
                self.assertNotIn(unexpected_key, comm)
                t_info = comm[expected_key]['Communication Time Info']
                self.assertAlmostEqual(t_info['Elapse Time(ms)'], 2.0)
                self.assertAlmostEqual(t_info['Transit Time(ms)'], expected_transit_ms)
                self.assertAlmostEqual(t_info['Wait Time(ms)'], 1.0)
                self.assertAlmostEqual(t_info['Idle Time(ms)'], expected_idle_ms)

                with open(os.path.join(analyze_dir, 'communication_matrix.json'), 'r', encoding='utf-8') as f:
                    matrix = json.load(f)
                self.assertIn(expected_key, matrix)
                self.assertNotIn(unexpected_key, matrix)
                link = matrix[expected_key][expected_link]
                self.assertEqual(link['Transport Type'], expected_type)
                self.assertAlmostEqual(link['Transit Size(MB)'], 2.0)
                self.assertAlmostEqual(link['Transit Time(ms)'], 1.0)
                self.assertAlmostEqual(link['Bandwidth(GB/s)'], 2.0)

                conn = sqlite3.connect(os.path.join(analyze_dir, DBNameConstant.DB_COMMUNICATION_ANALYZER))
                try:
                    time_rows = conn.execute(
                        'SELECT hccl_op_name, group_name, start_timestamp, elapse_time, transit_time, '
                        'wait_time, synchronization_time, idle_time FROM CommAnalyzerTime'
                    ).fetchall()
                    self.assertEqual(len(time_rows), 1)
                    self.assertIsNotNone(time_rows[0][2])
                    expected_sync = 0.0 if expected_transit_ms > 0 else 1.0
                    self.assertEqual(time_rows[0][:2], (op_name, grp))
                    self.assertEqual(time_rows[0][3:], (2.0, expected_transit_ms, 1.0, expected_sync, expected_idle_ms))

                    bw_rows = conn.execute(
                        'SELECT transport_type, transit_size, transit_time, bandwidth, package_size, count, '
                        'total_duration FROM CommAnalyzerBandwidth'
                    ).fetchall()
                    if expected_bw_type:
                        hccs_rows = [r for r in bw_rows if r[0] == expected_bw_type]
                        self.assertEqual(hccs_rows, [(expected_bw_type, 2.0, 1.0, 2.0, 2.0, 1, 1.0)])
                    else:
                        self.assertEqual(bw_rows, [])

                    src_str, dst_str = expected_link.split('-')
                    mat_rows = conn.execute(
                        'SELECT hccl_op_name, group_name, src_rank, dst_rank, transport_type, '
                        'transit_size, transit_time, bandwidth FROM CommAnalyzerMatrix'
                    ).fetchall()
                    self.assertEqual(mat_rows, [(op_name, grp, src_str, dst_str, expected_type, 2.0, 1.0, 2.0)])
                finally:
                    conn.close()

    def test_process_mixed_l0_and_l1_multi_prof(self):
        with tempfile.TemporaryDirectory() as tmp:
            prof_l0 = _create_prof_dir(tmp, 'PROF_001', 'hcom_l0__1', 'grpL0', prof_level='l0')
            prof_l1 = _create_prof_dir(tmp, 'PROF_002', 'hcom_l1__1', 'grpL1', prof_level='l1')
            args = Namespace(collection_path=tmp, rule='communication,communication_matrix', export_type='text')
            with mock.patch('analyzer.base_communication_analyzer.warn') as warning:
                self._run_analyze(args)

            warning.assert_any_call(
                'msprof_analyze.py', 'Analyze rule "communication_matrix" will do nothing in prof level 0.'
            )
            self.assertTrue(os.path.exists(os.path.join(prof_l0, 'analyze', 'communication.json')))
            self.assertFalse(os.path.exists(os.path.join(prof_l0, 'analyze', 'communication_matrix.json')))
            self.assertTrue(os.path.exists(os.path.join(prof_l1, 'analyze', 'communication.json')))
            self.assertTrue(os.path.exists(os.path.join(prof_l1, 'analyze', 'communication_matrix.json')))

    def test_process_level0_matrix_only_does_not_create_analyze_dir(self):
        with tempfile.TemporaryDirectory() as tmp:
            prof_l0 = _create_prof_dir(tmp, 'PROF_001', 'hcom_l0__1', 'grpL0', prof_level='l0')
            args = Namespace(collection_path=prof_l0, rule='communication_matrix', export_type='text')
            with mock.patch('analyzer.base_communication_analyzer.warn') as warning:
                self._run_analyze(args)

            warning.assert_any_call(
                'msprof_analyze.py', 'Analyze rule "communication_matrix" will do nothing in prof level 0.'
            )
            self.assertFalse(os.path.exists(os.path.join(prof_l0, 'analyze')))

    def test_process_multi_device_warns_and_overwrites_without_mixing(self):
        with tempfile.TemporaryDirectory() as tmp:
            prof = _create_prof_dir(tmp, 'PROF_001', 'hcom_d0__1', 'grpD0')
            _create_device_dir(prof, 'device_1', 'hcom_d1__1', 'grpD1', create_db=True)
            args = Namespace(
                collection_path=prof, rule='communication,communication_matrix', export_type='text'
            )
            dump_calls = []
            orig_dump = BaseCommunicationAnalyzer.dump_result

            def spy_dump(self_obj, prof_dir, output_result, op_group_map=None):
                dump_calls.append(self_obj.OUTPUT_FILE_NAME)
                return orig_dump(self_obj, prof_dir, output_result, op_group_map=op_group_map)

            with mock.patch('analyzer.base_communication_analyzer.warn') as warning, \
                    mock.patch.object(BaseCommunicationAnalyzer, 'dump_result', spy_dump):
                self._run_analyze(args)
            self.assertTrue(any('Multiple device directories' in call.args[1] for call in warning.call_args_list))
            self.assertEqual(
                dump_calls,
                ['communication.json', 'communication_matrix.json', 'communication.json', 'communication_matrix.json'],
            )
            with open(os.path.join(prof, 'analyze', 'communication.json'), 'r', encoding='utf-8') as f:
                comm_data = json.load(f)
            self.assertIn('hcom_d0__1@grpD0', comm_data)
            self.assertNotIn('hcom_d1__1@grpD1', comm_data)
            self.assertIn('Total HCCL Operators', comm_data)
            with open(os.path.join(prof, 'analyze', 'communication_matrix.json'), 'r', encoding='utf-8') as f:
                matrix_data = json.load(f)
            self.assertIn('hcom_d0__1@grpD0', matrix_data)
            self.assertNotIn('hcom_d1__1@grpD1', matrix_data)
            self.assertIn('Total HCCL Operators', matrix_data)

        with tempfile.TemporaryDirectory() as tmp:
            prof = _create_prof_dir(tmp, 'PROF_001', 'hcom_d0__1', 'grpD0')
            _create_device_dir(prof, 'device_1', 'hcom_d1__1', 'grpD1', create_db=False)
            args = Namespace(collection_path=prof, rule='communication', export_type='text')
            with mock.patch('analyzer.base_communication_analyzer.warn') as warning:
                self._run_analyze(args)
            self.assertFalse(any('Multiple device directories' in call.args[1] for call in warning.call_args_list))

    def test_process_multi_device_mixed_l0_and_l1_avoids_cross_device_mismatch(self):
        with tempfile.TemporaryDirectory() as tmp:
            prof = _create_prof_dir(tmp, 'PROF_001', 'hcom_l0__1', 'grpL0', prof_level='l0')
            _create_device_dir(prof, 'device_1', 'hcom_l1__1', 'grpL1', prof_level='l1', create_db=True)
            args = Namespace(
                collection_path=prof, rule='communication,communication_matrix', export_type='text'
            )
            self._run_analyze(args)
            with open(os.path.join(prof, 'analyze', 'communication.json'), 'r', encoding='utf-8') as f:
                comm_data = json.load(f)
            with open(os.path.join(prof, 'analyze', 'communication_matrix.json'), 'r', encoding='utf-8') as f:
                matrix_data = json.load(f)
            self.assertIn('hcom_l0__1@grpL0', comm_data)
            self.assertNotIn('hcom_l1__1@grpL1', comm_data)
            self.assertIn('Total HCCL Operators', comm_data)
            self.assertEqual(list(matrix_data.keys()), ['hcom_l1__1@grpL1', 'Total HCCL Operators'])

    def test_process_empty_and_unknown_rules(self):
        with tempfile.TemporaryDirectory() as tmp:
            prof = _create_prof_dir(tmp, 'PROF_001', 'hcom_op__1', 'grp')
            with mock.patch(NAMESPACE + '.warn') as warning:
                for rule in ('', 'unknown_rule'):
                    AnalyzeCommand(
                        Namespace(collection_path=prof, rule=rule, export_type='text', clear_mode=True)
                    ).process()
            self.assertEqual(warning.call_count, 2)
            self.assertFalse(os.path.exists(os.path.join(prof, 'analyze')))
            self.assertTrue(os.path.exists(os.path.join(prof, 'device_0', 'sqlite')))

            with mock.patch(NAMESPACE + '.warn') as warning:
                self._run_analyze(
                    Namespace(collection_path=prof, rule='communication,unknown_rule', export_type='text')
                )
            self.assertTrue(os.path.exists(os.path.join(prof, 'analyze', 'communication.json')))
            self.assertTrue(any('unknown_rule' in c.args[1] for c in warning.call_args_list))

    def test_process_invalid_prof_dir_warns_cleanly_and_preserves_host_sqlite(self):
        with tempfile.TemporaryDirectory() as tmp:
            os.makedirs(os.path.join(tmp, 'PROF_EMPTY'))
            with mock.patch('analyzer.base_communication_analyzer.warn') as warning:
                AnalyzeCommand(Namespace(collection_path=tmp, rule='communication', export_type='text')).process()
            self.assertTrue(any('does not contain valid profiling data' in c.args[1] for c in warning.call_args_list))

        with tempfile.TemporaryDirectory() as tmp:
            host_dir = os.path.join(tmp, 'PROF_HOST_ONLY', 'host')
            os.makedirs(os.path.join(host_dir, 'sqlite'))
            with open(os.path.join(host_dir, 'info.json'), 'w', encoding='utf-8') as f:
                json.dump({}, f)
            with mock.patch('analyzer.base_communication_analyzer.warn') as warning:
                AnalyzeCommand(
                    Namespace(collection_path=tmp, rule='communication', export_type='text', clear_mode=True)
                ).process()
            self.assertTrue(any('does not contain valid profiling data' in c.args[1] for c in warning.call_args_list))
            self.assertTrue(os.path.exists(os.path.join(host_dir, 'sqlite')))

        with tempfile.TemporaryDirectory() as empty_tmp:
            with self.assertRaises(ProfException) as ctx:
                AnalyzeCommand(Namespace(collection_path=empty_tmp, rule='communication', export_type='text')).process()
            self.assertEqual(ctx.exception.code, ProfException.PROF_INVALID_PATH_ERROR)

    def test_process_should_support_db_export_type_without_json(self):
        with tempfile.TemporaryDirectory() as tmp:
            prof_dir = _create_prof_dir(tmp, 'PROF_001', 'hcom_db__1', 'grpDb')
            args = Namespace(collection_path=prof_dir, rule='communication', export_type='db')
            self._run_analyze(args)

            analyze_dir = os.path.join(prof_dir, 'analyze')
            self.assertFalse(os.path.exists(os.path.join(analyze_dir, 'communication.json')))
            conn = sqlite3.connect(os.path.join(analyze_dir, DBNameConstant.DB_COMMUNICATION_ANALYZER))
            try:
                time_rows = conn.execute('SELECT hccl_op_name, group_name FROM CommAnalyzerTime').fetchall()
                bw_rows = conn.execute('SELECT hccl_op_name, transport_type FROM CommAnalyzerBandwidth').fetchall()
                self.assertEqual(time_rows, [('hcom_db__1', 'grpDb')])
                self.assertIn(('hcom_db__1', 'HCCS'), bw_rows)
            finally:
                conn.close()

    def test_clear_mode_cleans_all_discovered_prof_dirs_even_when_skipped_or_missing_db(self):
        with tempfile.TemporaryDirectory() as tmp:
            prof_l0 = _create_prof_dir(tmp, 'PROF_001', 'hcom_l0__1', 'grpL0', prof_level='l0')
            prof_missing = _create_prof_dir(tmp, 'PROF_002', 'hcom_m__1', 'grpM', create_db=False)
            prof_l1 = _create_prof_dir(tmp, 'PROF_003', 'hcom_l1__1', 'grpL1', prof_level='l1')
            args = Namespace(
                collection_path=tmp, rule='communication_matrix', export_type='text', clear_mode=True
            )
            self._run_analyze(args)
            for prof in (prof_l0, prof_missing, prof_l1):
                self.assertFalse(os.path.exists(os.path.join(prof, 'device_0', 'sqlite')))
                self.assertFalse(os.path.exists(os.path.join(prof, 'host', 'sqlite')))
            self.assertTrue(os.path.exists(os.path.join(prof_l1, 'analyze', 'communication_matrix.json')))


    def test_process_prioritizes_msprof_db_and_reanalyzes_after_clear_mode(self):
        with tempfile.TemporaryDirectory() as tmp:
            prof_dir = _create_prof_dir(tmp, 'PROF_001', 'hcom_legacy__1', 'legacy_hash_grp')
            msprof_db = _create_unified_msprof_db(prof_dir, 'hcom_unified__1', 'group_name_0')

            args_clear = Namespace(
                collection_path=prof_dir, rule='communication,communication_matrix', export_type='text', clear_mode=True
            )
            self._run_analyze(args_clear)

            self.assertFalse(os.path.exists(os.path.join(prof_dir, 'device_0', 'sqlite')))
            self.assertTrue(os.path.exists(msprof_db))

            comm_path = os.path.join(prof_dir, 'analyze', 'communication.json')
            matrix_path = os.path.join(prof_dir, 'analyze', 'communication_matrix.json')
            with open(comm_path, 'r', encoding='utf-8') as f:
                comm_first = json.load(f)
            with open(matrix_path, 'r', encoding='utf-8') as f:
                matrix_first = json.load(f)

            self.assertIn('hcom_unified__1@group_name_0', comm_first)
            self.assertNotIn('hcom_legacy__1@legacy_hash_grp', comm_first)
            self.assertAlmostEqual(
                comm_first['hcom_unified__1@group_name_0']['Communication Time Info']['Start Timestamp(us)'],
                float(1797856448542620.525),  # IEEE-754 float64 matches legacy JSON contract
                places=3,
            )
            self.assertIn('hcom_unified__1@group_name_0', matrix_first)

            conn = sqlite3.connect(os.path.join(prof_dir, 'analyze', DBNameConstant.DB_COMMUNICATION_ANALYZER))
            try:
                rows = conn.execute('SELECT hccl_op_name, group_name FROM CommAnalyzerTime').fetchall()
                self.assertEqual(rows, [('hcom_unified__1', 'group_name_0')])
            finally:
                conn.close()

            # Re-run after sqlite/ has been deleted by --clear=on.
            self._run_analyze(
                Namespace(
                    collection_path=prof_dir, rule='communication,communication_matrix', export_type='text'
                )
            )
            with open(comm_path, 'r', encoding='utf-8') as f:
                comm_second = json.load(f)
            self.assertEqual(comm_first, comm_second)

    def test_process_mixed_msprof_db_and_legacy_db_and_corrupt_fallback(self):
        with tempfile.TemporaryDirectory() as tmp:
            prof_unified = _create_prof_dir(tmp, 'PROF_001', 'hcom_u__1', 'group_name_0', create_db=False)
            _create_unified_msprof_db(prof_unified, 'hcom_u__1', 'group_name_0')
            prof_legacy = _create_prof_dir(tmp, 'PROF_002', 'hcom_l__1', 'legacy_grp')
            prof_corrupt = _create_prof_dir(tmp, 'PROF_003', 'hcom_c__1', 'fallback_grp')
            with open(os.path.join(prof_corrupt, 'msprof_20261221000000.db'), 'wb') as f:
                f.write(b'corrupt bytes')

            self._run_analyze(Namespace(collection_path=tmp, rule='communication', export_type='text'))

            with open(os.path.join(prof_unified, 'analyze', 'communication.json'), 'r', encoding='utf-8') as f:
                self.assertIn('hcom_u__1@group_name_0', json.load(f))
            with open(os.path.join(prof_legacy, 'analyze', 'communication.json'), 'r', encoding='utf-8') as f:
                self.assertIn('hcom_l__1@legacy_grp', json.load(f))
            with open(os.path.join(prof_corrupt, 'analyze', 'communication.json'), 'r', encoding='utf-8') as f:
                self.assertIn('hcom_c__1@fallback_grp', json.load(f))
            from common_func.path_manager import PathManager
            corrupt_log_path = PathManager.get_collection_log_path(PathManager.get_analyze_dir(prof_corrupt))
            with open(corrupt_log_path, 'r', encoding='utf-8') as lf:
                log_contents = lf.read()
            self.assertIn('Falling back to hccl_single_device.db', log_contents)

    def test_process_skips_zero_byte_unified_db_without_legacy_db(self):
        with tempfile.TemporaryDirectory() as tmp:
            prof_zero = _create_prof_dir(tmp, 'PROF_001', 'hcom_z__1', 'zero_grp', create_db=False)
            with open(os.path.join(prof_zero, 'msprof_20261221000000.db'), 'wb'):
                pass
            prof_ok = _create_prof_dir(tmp, 'PROF_002', 'hcom_ok__1', 'ok_grp', create_db=False)
            _create_unified_msprof_db(prof_ok, 'hcom_ok__1', 'ok_grp')

            self._run_analyze(Namespace(collection_path=tmp, rule='communication', export_type='text'))

            self.assertFalse(os.path.exists(os.path.join(prof_zero, 'analyze', 'communication.json')))
            with open(os.path.join(prof_ok, 'analyze', 'communication.json'), 'r', encoding='utf-8') as f:
                self.assertIn('hcom_ok__1@ok_grp', json.load(f))

    def test_process_skips_corrupt_unified_db_without_legacy_db(self):
        with tempfile.TemporaryDirectory() as tmp:
            prof_bad = _create_prof_dir(tmp, 'PROF_001', 'hcom_b__1', 'bad_grp', create_db=False)
            with open(os.path.join(prof_bad, 'msprof_20261221000000.db'), 'wb') as f:
                f.write(b'not a sqlite database')
            prof_ok = _create_prof_dir(tmp, 'PROF_002', 'hcom_ok__1', 'ok_grp', create_db=False)
            _create_unified_msprof_db(prof_ok, 'hcom_ok__1', 'ok_grp')

            self._run_analyze(Namespace(collection_path=tmp, rule='communication', export_type='text'))

            self.assertFalse(os.path.exists(os.path.join(prof_bad, 'analyze', 'communication.json')))
            with open(os.path.join(prof_ok, 'analyze', 'communication.json'), 'r', encoding='utf-8') as f:
                self.assertIn('hcom_ok__1@ok_grp', json.load(f))

    def test_process_batch_skips_empty_prof_dir_and_continues(self):
        with tempfile.TemporaryDirectory() as tmp:
            prof_empty = _create_prof_dir(tmp, 'PROF_001', 'hcom_e__1', 'empty_grp', create_db=False)
            _create_unified_msprof_db(prof_empty, 'hcom_e__1', 'empty_grp')
            prof_ok = _create_prof_dir(tmp, 'PROF_002', 'hcom_ok__1', 'ok_grp')

            orig_exec = AnalyzeCommand._execute_prof_dir

            def fake_exec(cmd_self, prof_dir, device_paths, analyzers):
                if prof_dir == prof_empty:
                    raise ProfException(ProfException.PROF_INVALID_DATA_ERROR)
                return orig_exec(cmd_self, prof_dir, device_paths, analyzers)

            with mock.patch.object(AnalyzeCommand, '_execute_prof_dir', autospec=True, side_effect=fake_exec), \
                    mock.patch('analyzer.base_communication_analyzer.warn') as warning:
                self._run_analyze(
                    Namespace(collection_path=tmp, rule='communication', export_type='text', clear_mode=True)
                )
            self.assertTrue(any('PROF_001' in c.args[1] for c in warning.call_args_list))
            self.assertTrue(os.path.exists(os.path.join(prof_ok, 'analyze', 'communication.json')))
            self.assertFalse(os.path.exists(os.path.join(prof_ok, 'device_0', 'sqlite')))

    def test_supported_rules_matches_entrance_validator(self):
        from msinterface.msprof_entrance import MsprofEntrance
        combined = ','.join(AnalyzeCommand.SUPPORTED_RULES)
        self.assertEqual(MsprofEntrance()._validate_analyze_rule(combined), combined)

if __name__ == '__main__':
    unittest.main()
