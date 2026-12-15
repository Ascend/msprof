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
import os
import sqlite3
import tempfile
import unittest
from contextlib import closing
from unittest import mock

from common_func.db_name_constant import DBNameConstant
from common_func.info_conf_reader import InfoConfReader
from msmodel.msproftx.msproftx_model import MsprofTxModel, MsprofTxExModel, MstxResourceNameModel
from profiling_bean.db_dto.step_trace_dto import MsproftxMarkDto

NAMESPACE = 'msmodel.msproftx.msproftx_model'


class TestMsprofTxModel(unittest.TestCase):

    def test_flush(self):
        with mock.patch(NAMESPACE + '.MsprofTxModel.insert_data_to_db'):
            check = MsprofTxModel('test', 'msproftx.db', ['MsprofTx'])
            check.flush([])

    def test_get_timeline_data(self):
        with mock.patch(NAMESPACE + '.DBManager.fetch_all_data'):
            check = MsprofTxModel('test', 'msproftx.db', ['MsprofTx'])
            check.get_timeline_data()

    def test_get_summary_data_should_return_empty_list_when_no_table(self):
        with mock.patch(NAMESPACE + '.DBManager.judge_table_exist', return_value=False):
            check = MsprofTxModel('test', 'msproftx.db', ['MsprofTx'])
            ret = check.get_summary_data()
            self.assertEqual([], ret)


class TestMsprofTxExModel(unittest.TestCase):

    def test_flush(self):
        with mock.patch(NAMESPACE + '.DBManager.fetch_all_data'):
            check = MsprofTxExModel('test', 'msproftx.db', ['MsprofTxEx'])
            check.flush([])

    def test_get_timeline_data_should_return_true_when_get_data(self):
        with mock.patch(NAMESPACE + '.DBManager.judge_table_exist', return_value=True):
            with mock.patch(NAMESPACE + '.DBManager.fetch_all_data', return_value=[1]):
                check = MsprofTxExModel('test1', 'msproftx.db', ['MsprofTxEx'])
                res = check.get_timeline_data()
        self.assertEqual(res, [1])

    def test_get_timeline_data_should_return_false_when_get_no_data(self):
        with mock.patch(NAMESPACE + '.DBManager.fetch_all_data', return_value=[]):
            check = MsprofTxExModel('test2', 'msproftx.db', ['MsprofTxEx'])
            res = check.get_timeline_data()
        self.assertEqual(res, [])

    def test_get_summary_data_should_return_true_when_get_data(self):
        with mock.patch(NAMESPACE + '.DBManager.judge_table_exist', return_value=True):
            with mock.patch(NAMESPACE + '.DBManager.fetch_all_data', return_value=[1]):
                check = MsprofTxExModel('test3', 'msproftx.db', ['MsprofTxEx'])
                res = check.get_summary_data()
        self.assertEqual(res, [1])

    def test_get_summary_data_should_return_false_when_get_no_data(self):
        with mock.patch(NAMESPACE + '.DBManager.fetch_all_data', return_value=[]):
            check = MsprofTxExModel('test4', 'msproftx.db', ['MsprofTxEx'])
            res = check.get_summary_data()
        self.assertEqual(res, [])

    def test_get_device_summary_data_should_return_false_when_get_no_data(self):
        with mock.patch(NAMESPACE + '.DBManager.fetch_all_data', return_value=[]):
            check = MsprofTxExModel('test5', 'step_trace.db', ['StepTrace'])
            res = check.get_device_data()
        self.assertEqual(res, [])

    def test_get_device_summary_data_should_return_true_when_last_data_is_range_and_cann_version_before_910(self):
        with mock.patch(NAMESPACE + '.DBManager.judge_table_exist', return_value=True), \
                mock.patch(NAMESPACE + '.DBManager.fetch_all_data', return_value=[
                    MsproftxMarkDto(index_id=0, timestamp=10, stream_id=0, task_id=0, tag_id=11),
                    MsproftxMarkDto(index_id=1, timestamp=11, stream_id=0, task_id=1, tag_id=11),
                    MsproftxMarkDto(index_id=1, timestamp=12, stream_id=0, task_id=2, tag_id=11)]):
            InfoConfReader()._info_json = {'cannVersion': '9.0.0'}
            check = MsprofTxExModel('test6', 'step_trace.db', ['StepTrace'])
            res = check.get_device_data()
        self.assertEqual(res, [[0, 10, 0, 0, 0], [1, 11, 0, 1, 1]])

    def test_get_device_summary_data_should_return_true_when_last_data_is_mark_and_cann_version_before_910(self):
        with mock.patch(NAMESPACE + '.DBManager.judge_table_exist', return_value=True), \
                mock.patch(NAMESPACE + '.DBManager.fetch_all_data', return_value=[
                    MsproftxMarkDto(index_id=0, timestamp=10, stream_id=0, task_id=0, tag_id=11),
                    MsproftxMarkDto(index_id=0, timestamp=11, stream_id=0, task_id=1, tag_id=11),
                    MsproftxMarkDto(index_id=1, timestamp=12, stream_id=0, task_id=2, tag_id=11)]):
            InfoConfReader()._info_json = {'cannVersion': '9.0.0'}
            check = MsprofTxExModel('test7', 'step_trace.db', ['StepTrace'])
            res = check.get_device_data()
        self.assertEqual(res, [[0, 10, 0, 0, 1], [1, 12, 0, 2, 0]])

    def test_get_device_summary_data_should_return_true_when_last_data_is_range_and_cann_version_after_910(self):
        with mock.patch(NAMESPACE + '.DBManager.judge_table_exist', return_value=True), \
                mock.patch(NAMESPACE + '.DBManager.fetch_all_data', return_value=[
                     MsproftxMarkDto(index_id=0, timestamp=10, stream_id=0, task_id=0, tag_id=11),
                     MsproftxMarkDto(index_id=1, timestamp=11, stream_id=0, task_id=1, tag_id=12),
                     MsproftxMarkDto(index_id=1, timestamp=12, stream_id=0, task_id=2, tag_id=12)]):
            InfoConfReader()._info_json = {'cannVersion': '9.1.0'}
            check = MsprofTxExModel('test8', 'step_trace.db', ['StepTrace'])
            res = check.get_device_data()
        self.assertEqual(res, [[0, 10, 0, 0, 0], [1, 11, 0, 1, 1]])

    def test_get_device_summary_data_should_return_true_when_last_data_is_mark_and_cann_version_after_910(self):
        with mock.patch(NAMESPACE + '.DBManager.judge_table_exist', return_value=True), \
                mock.patch(NAMESPACE + '.DBManager.fetch_all_data', return_value=[
                    MsproftxMarkDto(index_id=0, timestamp=10, stream_id=0, task_id=0, tag_id=12),
                    MsproftxMarkDto(index_id=0, timestamp=11, stream_id=0, task_id=1, tag_id=12),
                    MsproftxMarkDto(index_id=1, timestamp=12, stream_id=0, task_id=2, tag_id=11)]):
            InfoConfReader()._info_json = {'cannVersion': '9.1.0'}
            check = MsprofTxExModel('test9', 'step_trace.db', ['StepTrace'])
            res = check.get_device_data()
        self.assertEqual(res, [[1, 12, 0, 2, 0], [0, 10, 0, 0, 1]])

    def test_get_device_summary_data_should_return_true_when_multiple_data_in_same_id_and_cann_version_after_910(self):
        with mock.patch(NAMESPACE + '.DBManager.judge_table_exist', return_value=True), \
            mock.patch(NAMESPACE + '.DBManager.fetch_all_data', return_value=[
                    MsproftxMarkDto(index_id=0, timestamp=10, stream_id=0, task_id=0, tag_id=12),
                    MsproftxMarkDto(index_id=0, timestamp=11, stream_id=0, task_id=1, tag_id=12),
                    MsproftxMarkDto(index_id=0, timestamp=12, stream_id=0, task_id=2, tag_id=12),
                    MsproftxMarkDto(index_id=0, timestamp=13, stream_id=0, task_id=3, tag_id=12),
                    MsproftxMarkDto(index_id=1, timestamp=14, stream_id=0, task_id=2, tag_id=11)]):
            InfoConfReader()._info_json = {'cannVersion': '9.1.0'}
            check = MsprofTxExModel('test10', 'step_trace.db', ['StepTrace'])
            res = check.get_device_data()
        self.assertEqual(res, [[1, 14, 0, 2, 0], [0, 10, 0, 0, 1], [0, 12, 0, 2, 1]])


class TestMstxResourceNameModel(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.project = os.path.join(directory.name, 'host')
        os.makedirs(os.path.join(self.project, 'sqlite'))
        self.db_path = os.path.join(self.project, 'sqlite', DBNameConstant.DB_MSPROFTX)

    def test_real_database_preserves_uint64_values_and_stable_record_order(self):
        rows = [
            (1, 10, 7, 1, str(2 ** 64 - 1), str(2 ** 63), 'later', 101, None, None),
            (1, 10, 5, 0, '42', '0', 'default category', 100, None, None),
            (1, 10, 5, 0, '42', str(2 ** 64 - 1), 'domain category', 100, None, None),
            (2, 20, 5, 0, '42', '0', 'another process', 100, None, None),
            (1, 10, 7, 1, str(2 ** 64 - 1), str(2 ** 63), 'renamed', 102, None, None),
            (1, 10, 3, 1, '1234', '0', 'stream', 103, 0, 23),
        ]
        with MstxResourceNameModel(self.project, DBNameConstant.DB_MSPROFTX,
                                   [DBNameConstant.TABLE_MSTX_RESOURCE_NAME]) as model:
            model.flush(rows)
            self.assertEqual(rows[1:4] + rows[:1] + rows[4:], model.get_timeline_data())
        with closing(sqlite3.connect(self.db_path)) as database:
            columns = [(row[1], row[2]) for row in database.execute('pragma table_info(MstxResourceName)')]
            value_types = database.execute(
                'select distinct typeof(resource_id), typeof(domain_hash), typeof(timestamp) from MstxResourceName'
            ).fetchall()
        self.assertEqual([
            ('pid', 'INTEGER'), ('tid', 'INTEGER'), ('resource_type', 'INTEGER'), ('identifier_kind', 'INTEGER'),
            ('resource_id', 'TEXT'), ('domain_hash', 'TEXT'), ('name', 'TEXT'), ('timestamp', 'INTEGER'),
            ('device_id', 'INTEGER'), ('stream_id', 'INTEGER'),
        ], columns)
        self.assertEqual([('text', 'text', 'integer')], value_types)

    def test_query_of_old_database_does_not_create_naming_table_or_change_old_records(self):
        legacy_row = (1, 2, 0, 'marker', 0, 0, 100, 100, 0, 'old mark')
        with MsprofTxModel(self.project, DBNameConstant.DB_MSPROFTX, [DBNameConstant.TABLE_MSPROFTX]) as model:
            model.flush([legacy_row])
        naming_model = MstxResourceNameModel(self.project, DBNameConstant.DB_MSPROFTX,
                                             [DBNameConstant.TABLE_MSTX_RESOURCE_NAME])
        try:
            self.assertTrue(naming_model.check_db())
            self.assertEqual([], naming_model.get_timeline_data())
        finally:
            naming_model.finalize()
        with closing(sqlite3.connect(self.db_path)) as database:
            self.assertEqual([legacy_row], database.execute('select * from MsprofTx').fetchall())
            self.assertEqual([('MsprofTx',)], database.execute(
                "select name from sqlite_master where type='table'"
            ).fetchall())

    def test_load_selects_timeline_columns_and_distinguishes_zero_from_missing_stream_ids(self):
        rows = [
            (1, 10, 3, 1, '1234', '0', 'unknown stream', 100, None, None),
            (1, 10, 3, 1, '5678', '0', 'default stream', 101, 0, 0),
        ]
        with closing(sqlite3.connect(self.db_path)) as database, database:
            # The timeline tuple has a fixed order independent of the physical column order.
            database.execute(
                'create table MstxResourceName (device_id INTEGER, stream_id INTEGER, pid INTEGER, tid INTEGER, '
                'resource_type INTEGER, identifier_kind INTEGER, resource_id TEXT, domain_hash TEXT, '
                'name TEXT, timestamp INTEGER)'
            )
            database.executemany(
                'insert into MstxResourceName (pid, tid, resource_type, identifier_kind, resource_id, '
                'domain_hash, name, timestamp, device_id, stream_id) values (?,?,?,?,?,?,?,?,?,?)', rows
            )
        self.assertEqual(rows, MstxResourceNameModel.load(self.project))
