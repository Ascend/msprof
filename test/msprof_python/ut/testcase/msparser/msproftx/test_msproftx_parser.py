#!/usr/bin/env python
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
"""
function: test msproftx_parser
Copyright Huawei Technologies Co., Ltd. 2020-2024. All rights reserved.
"""
import os
import shutil
import sqlite3
import tempfile
import struct
import unittest
from unittest import mock
from contextlib import closing

from common_func.db_name_constant import DBNameConstant
from common_func.file_manager import FdOpen
from common_func.hash_dict_constant import HashDictData
from common_func.info_conf_reader import InfoConfReader
from msparser.data_struct_size_constant import StructFmt
from profiling_bean.struct_info.msproftx_decoder import MsprofTxDecoder
from msparser.msproftx.msproftx_parser import MsprofTxParser
from profiling_bean.prof_enum.data_tag import DataTag

NAMESPACE = 'msparser.msproftx.msproftx_parser'


class TestMsprofTxParser(unittest.TestCase):
    file_list = {
        DataTag.MSPROFTX: [
            'aging.additional.msproftx.slice_0'
        ]
    }
    DIR_PATH = os.path.join(os.path.dirname(__file__), "msproftx")
    DATA_PATH = os.path.join(DIR_PATH, "data")
    SQLITE_PATH = os.path.join(DIR_PATH, "sqlite")
    CONFIG = {
        'result_dir': DIR_PATH, 'device_id': '0',
        'job_id': 'job_default', 'model_id': -1
    }

    @classmethod
    def setUpClass(cls):
        if not os.path.exists(cls.DATA_PATH):
            os.makedirs(cls.DATA_PATH)
            os.makedirs(cls.SQLITE_PATH)
            cls.make_msproftx_data()

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.DIR_PATH)

    @classmethod
    def make_msproftx_data(cls):
        tx_data = [23130] + [0] * 5 + \
                  [0, 0, 0, 0, 0, 153729, 153789, 0, 1, 0, 0, 8675044945407, 8675044945407, 3, 1, 0] + \
                  [b's' * 155 + b'\0']
        tx_ex_data = [23130] + [0] * 5 + \
                     [1, 0, 0, 0, 0, 153729, 153789, 0, 1, 0, 0, 8675044945407, 8675044945407, 3, 1, 0] + \
                     [b's' * 155 + b'\0']
        msproftx_data = [tx_data, tx_ex_data]
        with FdOpen(os.path.join(cls.DATA_PATH, "aging.additional.msproftx.slice_0"), operate="wb") as f:
            for data in msproftx_data:
                bytes_data = struct.pack(StructFmt.MSPROFTX_FMT, *data)
                f.write(bytes_data)

    def test_ms_run_should_return_when_bin_data_is_lost(self):
        with mock.patch(NAMESPACE + '.MsprofTxParser.parse'), \
                mock.patch(NAMESPACE + '.MsprofTxParser.save'):
            file_list = {DataTag.STATIC_OP_MEM: []}
            MsprofTxParser(file_list, self.CONFIG).ms_run()

    def test_parse_should_raise_OSError_when_open_file_failed(self):
        with mock.patch('builtins.open', side_effect=OSError), \
                mock.patch(NAMESPACE + '.logging.error'):
            InfoConfReader()._info_json = {'devices': '0'}
            check = MsprofTxParser(self.file_list, self.CONFIG)
            check.parse()
            self.assertFalse(check._msproftx_data)
            self.assertFalse(check._msproftx_ex_data_dict)

    def test_parse_should_run_success_when_open_file_success(self):
        with mock.patch(NAMESPACE + '.logging.error'):
            InfoConfReader()._info_json = {'devices': '0'}
            check = MsprofTxParser(self.file_list, self.CONFIG)
            check.parse()
            self.assertTrue(check._msproftx_data)
            self.assertTrue(check._msproftx_ex_data_dict)
            check.save()
            check.save()

    def test_ms_run(self):
        with mock.patch(NAMESPACE + '.MsprofTxParser.parse'), \
                mock.patch(NAMESPACE + '.MsprofTxParser.save', side_effect=OSError), \
                mock.patch(NAMESPACE + '.logging.error'):
            InfoConfReader()._info_json = {'devices': '0'}
            MsprofTxParser(self.file_list, self.CONFIG).ms_run()


class TestMstxResourceNameParser(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.project = os.path.join(directory.name, 'host')
        self.data_path = os.path.join(self.project, 'data')
        os.makedirs(self.data_path)
        os.makedirs(os.path.join(self.project, 'sqlite'))
        self.db_path = os.path.join(self.project, 'sqlite', DBNameConstant.DB_MSPROFTX)

    @staticmethod
    def record(resource_type=7, identifier_kind=1, resource_id=1, domain=0,
               name=b'context', timestamp=100, pid=123, info_type=2, stream_metadata=0):
        fields = [0] * 22 + [name + b'\0']
        fields[0] = 23130
        fields[6] = info_type
        fields[11:15] = [pid, 456, resource_type, identifier_kind]
        fields[17:19] = [timestamp, stream_metadata]
        fields[19:21] = [resource_id, domain]
        return struct.pack(StructFmt.BYTE_ORDER_CHAR + StructFmt.MSPROFTX_FMT, *fields)

    def parse_slices(self, slices):
        files = []
        for index, payload in enumerate(slices):
            filename = 'aging.additional.msproftx.slice_{}'.format(index)
            with open(os.path.join(self.data_path, filename), 'wb') as output:
                output.write(payload)
            files.append(filename)
        parser = MsprofTxParser({DataTag.MSPROFTX: list(reversed(files))}, {'result_dir': self.project})
        parser.ms_run()
        return parser

    def rows(self, table):
        with closing(sqlite3.connect(self.db_path)) as database:
            return database.execute('select * from ' + table + ' order by rowid').fetchall()

    def test_seven_naming_calls_preserve_identifiers_domains_and_renames(self):
        calls = [
            (1, 0, 456, 0, b'thread'),
            (2, 0, 0, 0, b'device'),
            (3, 1, 2 ** 32 + 1, 0, b'stream'),
            (4, 1, 2 ** 63, 0, b'event'),
            (5, 0, 42, 0, b'category'),
            (5, 0, 42, 2 ** 64 - 1, b'domain category'),
            (7, 1, 2 ** 64 - 1, 0, b'context'),
            (7, 1, 2 ** 64 - 1, 0, b'context renamed'),
            (6, 1, 2 ** 63 + 1, 0, b'generic pointer'),
        ]
        records = [self.record(*call, timestamp=100 + index) for index, call in enumerate(calls)]
        records.append(self.record(5, 0, 42, name=b'other process', timestamp=110, pid=124))
        self.parse_slices([b''.join(records)])
        expected = [
            (123, 456, kind, identifier_kind, str(identifier), str(domain), name.decode(), 100 + index, None, None)
            for index, (kind, identifier_kind, identifier, domain, name) in enumerate(calls)
        ]
        expected.append((124, 456, 5, 0, '42', '0', 'other process', 110, None, None))
        self.assertEqual(expected, self.rows('MstxResourceName'))

    def test_stream_metadata_keeps_pointer_and_distinguishes_zero_from_missing_ids(self):
        valid_bit = 1 << 63
        raw_handle = (1 << 64) - 1
        records = [
            self.record(3, 1, raw_handle, name=b'legacy stream'),
            self.record(3, 1, raw_handle, name=b'default stream', stream_metadata=valid_bit),
            self.record(3, 1, raw_handle, name=b'copy stream', stream_metadata=valid_bit | (2 << 32) | 9),
            self.record(7, 1, raw_handle, name=b'context', stream_metadata=valid_bit | (2 << 32) | 9),
        ]
        self.parse_slices([b''.join(records)])
        self.assertEqual([
            (123, 456, 3, 1, str(raw_handle), '0', 'legacy stream', 100, None, None),
            (123, 456, 3, 1, str(raw_handle), '0', 'default stream', 100, 0, 0),
            (123, 456, 3, 1, str(raw_handle), '0', 'copy stream', 100, 2, 9),
            (123, 456, 7, 1, str(raw_handle), '0', 'context', 100, None, None),
        ], self.rows('MstxResourceName'))

    def test_mixed_records_keep_legacy_fields_separate(self):
        records = [
            self.record(2, 0, 17, name=b'old mark', timestamp=5, info_type=0),
            self.record(7, 1, 2 ** 64 - 1, name=b'naming', timestamp=6),
            self.record(0, 3, 18, name=b'extended mark', timestamp=7, info_type=1),
        ]
        with mock.patch.object(HashDictData(self.project), 'get_ge_hash_dict', return_value={}):
            self.parse_slices([b''.join(records)])
        self.assertEqual([(123, 456, 2, 'marker', 0, 0, 5, 0, 0, 'old mark')], self.rows('MsprofTx'))
        self.assertEqual([(123, 456, 'marker_ex', 7, 0, 18, 'invalid', 'extended mark')],
                         self.rows('MsprofTxEx'))
        self.assertEqual([(123, 456, 7, 1, str(2 ** 64 - 1), '0', 'naming', 6, None, None)],
                         self.rows('MstxResourceName'))

    def test_invalid_naming_fields_do_not_discard_following_valid_records(self):
        records = [self.record(resource_type=value) for value in (0, 8)]
        records.extend([self.record(identifier_kind=2), self.record(info_type=9), self.record(name=b'valid')])
        with mock.patch(NAMESPACE + '.logging.warning') as warning, mock.patch(NAMESPACE + '.logging.error'):
            self.parse_slices([b''.join(records)])
        warning.assert_has_calls([
            mock.call('Invalid resource naming type %d or identifier kind %d', 0, 1),
            mock.call('Invalid resource naming type %d or identifier kind %d', 8, 1),
            mock.call('Invalid resource naming type %d or identifier kind %d', 7, 2),
        ])
        self.assertEqual([(123, 456, 7, 1, '1', '0', 'valid', 100, None, None)], self.rows('MstxResourceName'))

    def test_truncated_utf8_name_keeps_following_record_and_legacy_decoding_strict(self):
        name = ('名' * 22).encode()[:64]
        self.parse_slices([self.record(name=name) + self.record(name=b'following', timestamp=101)])
        names = [row[6] for row in self.rows('MstxResourceName')]
        self.assertEqual(['名' * 21 + '\ufffd', 'following'], names)
        for info_type in (0, 1, 9):
            with self.subTest(info_type=info_type), self.assertRaises(UnicodeDecodeError):
                MsprofTxDecoder.decode(self.record(name=name, info_type=info_type))

    def test_full_name_without_nul_keeps_the_last_byte(self):
        # Fill the entire 156-byte wire field so struct.pack cannot append a NUL.
        names = ['a' * 156, 'b' * 153 + '名']
        self.parse_slices([b''.join(self.record(name=name.encode()) for name in names)])
        self.assertEqual(names, [row[6] for row in self.rows('MstxResourceName')])

    def test_legacy_messages_without_nul_keep_the_last_byte(self):
        message = 'a' * 153 + '名'
        for info_type in (0, 1):
            with self.subTest(info_type=info_type):
                raw = self.record(name=message.encode(), info_type=info_type)
                self.assertEqual(message, MsprofTxDecoder.decode(raw).message)

    def test_complete_records_in_multiple_slices_ignore_incomplete_tail(self):
        self.parse_slices([
            self.record(name=b'first'),
            self.record(name=b'second') + self.record(name=b'incomplete')[:31],
        ])
        self.assertEqual(['first', 'second'], [row[6] for row in self.rows('MstxResourceName')])

    def test_empty_input_does_not_create_naming_table(self):
        self.parse_slices([b''])
        self.assertFalse(os.path.exists(self.db_path))

    def test_legacy_only_input_does_not_create_naming_table(self):
        self.parse_slices([self.record(0, 0, name=b'old mark', info_type=0)])
        with closing(sqlite3.connect(self.db_path)) as database:
            tables = database.execute("select name from sqlite_master where type='table'").fetchall()
        self.assertEqual([('MsprofTx',)], tables)
