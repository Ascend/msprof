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

import json
import os
import shutil
import sys
import tempfile
import unittest
from dataclasses import replace
from types import SimpleNamespace
from unittest import mock

from common_func.cpp_pipeline_decision import CollectionFacts
from common_func.cpp_pipeline_decision import CollectionFactsCollector
from common_func.cpp_pipeline_decision import CppPipelineDecider
from common_func.cpp_pipeline_decision import CppPipelineDecisionRequest
from common_func.cpp_pipeline_decision import ResultPathFacts
from common_func.cpp_pipeline_decision import RuntimeProbe
from common_func.profiling_scene import ExportMode
from msconfig.cpp_pipeline_capability_config import DEFAULT_CAPABILITY_REGISTRY
from msconfig.cpp_pipeline_capability_config import DataPosition
from msconfig.cpp_pipeline_capability_config import PipelineCommand
from profiling_bean.prof_enum.chip_model import ChipModel
from profiling_bean.prof_enum.data_tag import DataTag


class StubCollector:
    def __init__(self, facts):
        self.facts = facts

    def collect(self, _request):
        return self.facts


class StubRuntimeProbe:
    def __init__(self, issue=None):
        self.issue = issue

    def probe(self):
        return self.issue


class TestCppPipelineDecider(unittest.TestCase):
    def setUp(self):
        self.path_facts = ResultPathFacts(
            path="/collection/device_0",
            position=DataPosition.DEVICE,
            chip_model=ChipModel.CHIP_V4_1_0,
            collection_version="1.0",
            driver_version=0x072211,
            all_data_export_supported=True,
            ai_core_mode="task-based",
            aiv_mode="task-based",
            custom_pmu_fields=(),
            raw_tags=frozenset({DataTag.STARS_LOG.name}),
            unknown_raw_files=(),
        )
        self.facts = CollectionFacts((self.path_facts,))
        self.request = CppPipelineDecisionRequest(
            command=PipelineCommand.EXPORT,
            command_type="timeline",
            collection_path="/collection",
            device_paths=("/collection/device_0",),
        )

    def decide(self, request=None, facts=None, runtime_issue=None):
        return CppPipelineDecider(
            collector=StubCollector(facts or self.facts),
            runtime_probe=StubRuntimeProbe(runtime_issue),
        ).decide(request or self.request)

    @staticmethod
    def reason_codes(result):
        return {issue.reason_code for issue in result.issues}

    def test_supported_timeline_can_run_in_cpp(self):
        result = self.decide()
        self.assertTrue(result.can_run_in_cpp)
        self.assertEqual(result.issues, ())

    def test_all_capability_matches_timeline_except_format(self):
        # all = timeline + summary，而 summary 的适用特征是 timeline 的子集、
        # 实际支持特征为空集，因此合并后与 timeline 一致，唯一差异是 summary 恒为 csv。
        # 该断言用于防止能力表各自改动后两者漂移。
        timeline = DEFAULT_CAPABILITY_REGISTRY.command_capabilities[(PipelineCommand.EXPORT, "timeline")]
        all_capability = DEFAULT_CAPABILITY_REGISTRY.command_capabilities[(PipelineCommand.EXPORT, "all")]
        self.assertEqual(all_capability.applicable_features, timeline.applicable_features)
        self.assertEqual(all_capability.supported_features, timeline.supported_features)
        self.assertEqual(all_capability.supported_formats, frozenset({"csv"}))
        self.assertTrue(all_capability.supported_formats != timeline.supported_formats)

    def test_pcie_is_supported_by_native_pipeline_for_all_commands(self):
        for chip in (ChipModel.CHIP_V4_1_0, ChipModel.CHIP_V6_1_0):
            for command, command_type, export_format in (
                    (PipelineCommand.IMPORT, None, None),
                    (PipelineCommand.EXPORT, "timeline", None),
                    (PipelineCommand.EXPORT, "summary", "csv"),
                    (PipelineCommand.EXPORT, "all", "csv"),
                    (PipelineCommand.EXPORT, "db", None)):
                with self.subTest(chip=chip, command=command, command_type=command_type):
                    path_facts = replace(self.path_facts, chip_model=chip, raw_tags=frozenset({DataTag.PCIE.name}))
                    request = replace(self.request, command=command, command_type=command_type,
                                      export_format=export_format)
                    result = self.decide(request, facts=replace(self.facts, result_paths=(path_facts,)))
                    self.assertTrue(result.can_run_in_cpp, result.issues)
                    self.assertEqual(result.issues, ())

    def test_pcie_summary_csv_keeps_fallback_for_unsupported_data_tags(self):
        tags = frozenset({DataTag.PCIE.name, DataTag.MEMORY_OP.name})
        request = replace(self.request, command_type="summary", export_format="csv")
        for chip in (ChipModel.CHIP_V4_1_0, ChipModel.CHIP_V6_1_0):
            with self.subTest(chip=chip):
                path_facts = replace(self.path_facts, chip_model=chip, raw_tags=tags)
                result = self.decide(request, facts=replace(self.facts, result_paths=(path_facts,)))
                self.assertFalse(result.can_run_in_cpp)
                self.assertIn("DATA_TAG_UNSUPPORTED", self.reason_codes(result))

    def test_llc_is_supported_by_native_pipeline_for_all_commands(self):
        for chip in (ChipModel.CHIP_V4_1_0, ChipModel.CHIP_V6_1_0):
            for command, command_type, export_format in (
                    (PipelineCommand.IMPORT, None, None),
                    (PipelineCommand.EXPORT, "timeline", None),
                    (PipelineCommand.EXPORT, "db", None),
                    (PipelineCommand.EXPORT, "all", "csv"),
                    (PipelineCommand.EXPORT, "summary", "csv")):
                with self.subTest(chip=chip, command=command, command_type=command_type):
                    path_facts = replace(self.path_facts, chip_model=chip, raw_tags=frozenset({DataTag.LLC.name}))
                    request = replace(self.request, command=command, command_type=command_type,
                                      export_format=export_format)
                    result = self.decide(request, facts=replace(self.facts, result_paths=(path_facts,)))
                    self.assertTrue(result.can_run_in_cpp, result.issues)

    def test_hbm_summary_is_supported_by_native_pipeline(self):
        for chip in (ChipModel.CHIP_V4_1_0, ChipModel.CHIP_V6_1_0):
            path_facts = replace(self.path_facts, chip_model=chip, raw_tags=frozenset({DataTag.HBM.name}))
            request = replace(self.request, command=PipelineCommand.EXPORT, command_type="summary",
                              export_format="csv")
            with self.subTest(chip=chip):
                result = self.decide(request, facts=replace(self.facts, result_paths=(path_facts,)))
                self.assertTrue(result.can_run_in_cpp, result.issues)

    def test_hbm_json_summary_keeps_python_fallback(self):
        path_facts = replace(self.path_facts, chip_model=ChipModel.CHIP_V6_1_0,
                             raw_tags=frozenset({DataTag.HBM.name}))
        request = replace(self.request, command=PipelineCommand.EXPORT, command_type="summary",
                          export_format="json")
        result = self.decide(request, facts=replace(self.facts, result_paths=(path_facts,)))
        self.assertFalse(result.can_run_in_cpp)
        self.assertIn("EXPORT_FORMAT_UNSUPPORTED", self.reason_codes(result))

    def test_netdev_is_supported_by_native_pipeline_on_v4(self):
        path_facts = replace(self.path_facts, chip_model=ChipModel.CHIP_V4_1_0,
                             raw_tags=frozenset({DataTag.NETDEV_STATS.name}))
        result = self.decide(facts=replace(self.facts, result_paths=(path_facts,)))
        self.assertTrue(result.can_run_in_cpp, result.issues)

    def test_netdev_does_not_enable_full_cpp_pipeline_on_v6(self):
        path_facts = replace(self.path_facts, chip_model=ChipModel.CHIP_V6_1_0,
                             raw_tags=frozenset({DataTag.NETDEV_STATS.name}))
        result = self.decide(facts=replace(self.facts, result_paths=(path_facts,)))
        self.assertFalse(result.can_run_in_cpp)
        self.assertIn("DATA_TAG_UNSUPPORTED", self.reason_codes(result))

    def test_llc_and_pcie_do_not_enable_unsupported_chips(self):
        for chip in (ChipModel.CHIP_V3_3_0, ChipModel.CHIP_V6_1_1, ChipModel.CHIP_V6_2_0):
            with self.subTest(chip=chip):
                path_facts = replace(self.path_facts, chip_model=chip,
                                     raw_tags=frozenset({DataTag.LLC.name, DataTag.PCIE.name}))
                result = self.decide(facts=replace(self.facts, result_paths=(path_facts,)))
                self.assertFalse(result.can_run_in_cpp)
                self.assertIn("CHIP_UNSUPPORTED", self.reason_codes(result))

    def test_command_and_feature_boundaries(self):
        cases = (
            ({"command": PipelineCommand.IMPORT, "command_type": None}, set()),
            ({"command_type": "summary", "export_format": "csv"}, set()),
            ({"command_type": "summary", "export_format": "json"}, {"EXPORT_FORMAT_UNSUPPORTED"}),
            ({"clear_mode": True}, {"CLEAR_UNSUPPORTED"}),
            ({"model_id": 0}, {"EXPORT_SELECTION_UNSUPPORTED"}),
            # all 的格式能力由 timeline 与 summary 共同决定，恒为 csv。
            ({"command_type": "all", "export_format": "csv"}, set()),
            ({"command_type": "all", "export_format": "json"}, {"EXPORT_FORMAT_UNSUPPORTED"}),
            # all 未归一格式时不支持：调用方必须在判定前把格式落定为 csv。
            ({"command_type": "all", "export_format": None}, {"EXPORT_FORMAT_UNSUPPORTED"}),
            ({"command_type": "all", "export_format": "csv", "clear_mode": True}, {"CLEAR_UNSUPPORTED"}),
            ({"command_type": "all", "export_format": "csv", "iteration_id": 1}, {"EXPORT_SELECTION_UNSUPPORTED"}),
        )
        for options, expected in cases:
            with self.subTest(options=options):
                result = self.decide(replace(self.request, **options))
                self.assertEqual(self.reason_codes(result), expected)
                self.assertEqual(result.can_run_in_cpp, not expected)

    def test_timeline_reports_filter_is_supported(self):
        with tempfile.NamedTemporaryFile() as reports_file:
            request = replace(self.request, reports_path=reports_file.name)
            result = self.decide(request)
            self.assertEqual(self.reason_codes(result), set())
            self.assertTrue(result.can_run_in_cpp)

    def test_invalid_reports_path_falls_back(self):
        result = self.decide(replace(self.request, reports_path="/not/exist/reports.json"))
        self.assertFalse(result.can_run_in_cpp)
        self.assertEqual(self.reason_codes(result), {"REPORTS_PATH_INVALID"})

    def test_reports_path_is_ignored_for_commands_without_reports_filter(self):
        cases = (
            (PipelineCommand.IMPORT, None, None),
            (PipelineCommand.EXPORT, "summary", "csv"),
            (PipelineCommand.EXPORT, "db", None),
        )
        for command, command_type, export_format in cases:
            with self.subTest(command=command, command_type=command_type):
                request = replace(
                    self.request,
                    command=command,
                    command_type=command_type,
                    export_format=export_format,
                    reports_path="/not/exist/reports.json",
                )
                result = self.decide(request)
                self.assertTrue(result.can_run_in_cpp)
                self.assertEqual(result.issues, ())

    def test_unsupported_command_does_not_load_runtime(self):
        runtime_probe = mock.Mock(spec=RuntimeProbe)
        request = replace(self.request, command="unknown", command_type=None)
        result = CppPipelineDecider(collector=StubCollector(self.facts), runtime_probe=runtime_probe).decide(request)
        runtime_probe.probe.assert_not_called()
        self.assertFalse(result.can_run_in_cpp)
        self.assertEqual(self.reason_codes(result), {"COMMAND_UNSUPPORTED"})

    def test_unknown_chip_does_not_report_all_export_capability(self):
        facts = replace(
            self.facts,
            result_paths=(replace(self.path_facts, chip_model=None, all_data_export_supported=False),),
        )
        result = self.decide(facts=facts)
        self.assertFalse(result.can_run_in_cpp)
        self.assertEqual(self.reason_codes(result), {"CHIP_UNSUPPORTED"})

    def test_v6_device_ccu_tags_are_supported(self):
        path_facts = replace(
            self.path_facts,
            chip_model=ChipModel.CHIP_V6_1_0,
            raw_tags=frozenset({DataTag.CCU_MISSION.name, DataTag.CCU_CHANNEL.name}),
        )
        facts = replace(self.facts, result_paths=(path_facts,))
        result = self.decide(facts=facts)
        self.assertTrue(result.can_run_in_cpp, result.issues)
        self.assertNotIn("DATA_TAG_UNSUPPORTED", self.reason_codes(result))

    def test_v610_device_tstrack_tag_is_supported(self):
        path_facts = replace(
            self.path_facts,
            chip_model=ChipModel.CHIP_V6_1_0,
            raw_tags=frozenset({DataTag.TS_TRACK.name}),
        )
        result = self.decide(facts=replace(self.facts, result_paths=(path_facts,)))
        self.assertTrue(result.can_run_in_cpp, result.issues)

    def test_task_based_custom_pmu_is_supported_on_v4_and_v610(self):
        for chip in (ChipModel.CHIP_V4_1_0, ChipModel.CHIP_V6_1_0):
            with self.subTest(chip=chip):
                path_facts = replace(
                    self.path_facts,
                    chip_model=chip,
                    ai_core_mode="task-based",
                    aiv_mode="task-based",
                    custom_pmu_fields=("ai_core_metrics", "aiv_metrics"),
                )
                result = self.decide(facts=replace(self.facts, result_paths=(path_facts,)))
                self.assertTrue(result.can_run_in_cpp, result.issues)
                self.assertNotIn("CUSTOM_PMU_UNSUPPORTED", self.reason_codes(result))

    def test_sample_based_custom_pmu_remains_unsupported(self):
        path_facts = replace(
            self.path_facts,
            ai_core_mode="task-based",
            aiv_mode="sample-based",
            custom_pmu_fields=("ai_core_metrics", "aiv_metrics", "unknown_metrics"),
        )
        result = self.decide(facts=replace(self.facts, result_paths=(path_facts,)))
        self.assertFalse(result.can_run_in_cpp)
        self.assertTrue({"SAMPLE_BASED_UNSUPPORTED", "CUSTOM_PMU_UNSUPPORTED"}.issubset(self.reason_codes(result)))
        custom_issues = [issue for issue in result.issues if issue.reason_code == "CUSTOM_PMU_UNSUPPORTED"]
        self.assertEqual(custom_issues[0].details["fields"], ["aiv_metrics", "unknown_metrics"])

    def test_collection_facts_are_accumulated(self):
        facts = replace(
            self.facts,
            result_paths=(
                replace(
                    self.path_facts,
                    collection_version="bad",
                    driver_version=None,
                    all_data_export_supported=False,
                    ai_core_mode="sample-based",
                    custom_pmu_fields=("ai_core_metrics",),
                    raw_tags=frozenset({DataTag.AI_CORE.name}),
                    unknown_raw_files=("future.data",),
                ),
                replace(
                    self.path_facts,
                    path="/collection/device_1",
                    chip_model=ChipModel.CHIP_V6_2_0,
                ),
            ),
        )
        result = self.decide(facts=facts)
        self.assertFalse(result.can_run_in_cpp)
        self.assertTrue(
            {
                "COLLECTION_VERSION_MISMATCH",
                "DRIVER_VERSION_UNSUPPORTED",
                "ALL_DATA_EXPORT_UNSUPPORTED",
                "SAMPLE_BASED_UNSUPPORTED",
                "CUSTOM_PMU_UNSUPPORTED",
                "DATA_TAG_UNSUPPORTED",
                "MIXED_CHIP_MODELS",
                "CHIP_UNSUPPORTED",
            }.issubset(self.reason_codes(result))
        )

    def test_runtime_issue_does_not_skip_collection_checks(self):
        runtime_issue = RuntimeProbe("/not/exist/msprof_analysis.so").probe()
        facts = replace(self.facts, result_paths=(replace(self.path_facts, chip_model=None),))
        result = self.decide(facts=facts, runtime_issue=runtime_issue)
        self.assertEqual(result.issues[0], runtime_issue)
        self.assertIn("CHIP_UNSUPPORTED", self.reason_codes(result))

    def test_exception_falls_back_and_request_is_built_from_path_table(self):
        request = CppPipelineDecisionRequest.from_path_table(
            PipelineCommand.EXPORT,
            "db",
            {
                "collection_path": "/prof",
                "host": "/prof/host",
                "device": ["/prof/device_0"],
            },
            export_mode=ExportMode.ALL_EXPORT,
        )
        self.assertEqual(
            (request.collection_path, request.host_path, request.device_paths),
            ("/prof", "/prof/host", ("/prof/device_0",)),
        )
        collector = mock.Mock()
        collector.collect.side_effect = RuntimeError("collector failed")
        with self.assertLogs(level="WARNING"):
            result = CppPipelineDecider(collector=collector, runtime_probe=StubRuntimeProbe()).decide(request)
        self.assertEqual(self.reason_codes(result), {"DECISION_EXCEPTION"})


class TestCollectionFactsCollector(unittest.TestCase):
    def setUp(self):
        self.temp_dir = tempfile.TemporaryDirectory()
        self.collection_path = self.temp_dir.name
        self.result_path = os.path.join(self.collection_path, "device_0")
        self.data_path = os.path.join(self.result_path, "data")
        os.makedirs(self.data_path)
        self._write_json(
            os.path.join(self.result_path, "info.json"),
            {"platform_version": "5", "version": "1.0", "drvVersion": 0x072211},
        )
        self._write_json(
            os.path.join(self.result_path, "sample.json"),
            {
                "ai_core_profiling_mode": "task-based",
                "aiv_profiling_mode": "task-based",
            },
        )
        self.collector = CollectionFactsCollector()

    def tearDown(self):
        self.temp_dir.cleanup()

    @staticmethod
    def _write_json(path, data):
        with open(path, "w", encoding="utf-8") as output_file:
            json.dump(data, output_file)

    def _write_raw(self, name, content=b"raw"):
        with open(os.path.join(self.data_path, name), "wb") as output_file:
            output_file.write(content)

    def _request(self, result_path=None, command_type="timeline"):
        return CppPipelineDecisionRequest(
            PipelineCommand.EXPORT,
            command_type,
            self.collection_path,
            device_paths=(result_path or self.result_path,),
        )

    def test_collects_supported_and_independent_raw_tags(self):
        self._write_raw("ffts_profile.data.0.slice_0")
        self._write_raw("aicore.data.0.slice_0")
        facts = self.collector.collect(self._request())
        self.assertEqual(facts.issues, ())
        self.assertEqual(
            facts.result_paths[0].raw_tags,
            frozenset({DataTag.FFTS_PMU.name, DataTag.AI_CORE.name}),
        )

    def test_control_files_do_not_add_raw_tags_or_unknown_files(self):
        self._write_raw("stars_soc.data.0.slice_0")
        for name in (
            "aicore.data.0.slice_0.done",
            "aicore.data.0.slice_0.complete",
            "aicore.data.0.slice_0.zip",
            "unknown.raw.done",
            "unknown.raw.complete",
            "unknown.raw.zip",
        ):
            self._write_raw(name)
        facts = self.collector.collect(self._request())
        self.assertEqual(facts.issues, ())
        self.assertEqual(facts.result_paths[0].raw_tags, frozenset({DataTag.STARS_LOG.name}))
        self.assertEqual(facts.result_paths[0].unknown_raw_files, ())

    def test_stream_sq_info_is_ignored_but_unsupported_tags_still_reject(self):
        self._write_raw("stars_soc.data.0.slice_0")
        self._write_raw("unaging.additional.stream_sq_info.slice_0")
        facts = self.collector.collect(self._request())
        self.assertEqual(facts.result_paths[0].raw_tags, frozenset({DataTag.STARS_LOG.name}))
        decider = CppPipelineDecider(collector=self.collector, runtime_probe=StubRuntimeProbe())
        result = decider.decide(self._request())
        self.assertTrue(result.can_run_in_cpp, result.issues)

        self._write_raw("aicore.data.0.slice_0")
        result = decider.decide(self._request())
        self.assertFalse(result.can_run_in_cpp)
        self.assertEqual([issue.reason_code for issue in result.issues], ["DATA_TAG_UNSUPPORTED"])
        self.assertEqual(result.issues[0].details["tags"], [DataTag.AI_CORE.name])
        self.assertEqual(result.issues[0].details["path"], self.result_path)

    def test_memmng_info_is_ignored_as_untagged_data(self):
        self._write_raw("stars_soc.data.0.slice_0")
        self._write_raw("unaging.compact.memmng_info.slice_0")
        self._write_raw("aging.compact.memmng_info.slice_1")
        facts = self.collector.collect(self._request())
        self.assertEqual(facts.result_paths[0].raw_tags, frozenset({DataTag.STARS_LOG.name}))
        self.assertEqual(
            facts.result_paths[0].unknown_raw_files,
            ("aging.compact.memmng_info.slice_1", "unaging.compact.memmng_info.slice_0"),
        )
        decider = CppPipelineDecider(collector=self.collector, runtime_probe=StubRuntimeProbe())
        result = decider.decide(self._request())
        self.assertTrue(result.can_run_in_cpp, result.issues)

    def test_enabled_host_tags_pass_but_disabled_static_op_mem_rejects(self):
        cases = (
            ("compact.expand_stream_spec", DataTag.STREAM_EXPAND),
            ("compact.capture_stream_info", DataTag.CAPTURE_STREAM_INFO),
            ("compact.capture_stream_info_v2", DataTag.CAPTURE_STREAM_INFO),
            ("additional.mc2_comm_info", DataTag.MC2_COMM_INFO),
            ("additional.dpu_hccl_info", DataTag.DPU_HCCL_TRACK),
            ("additional.logic_stream_info", DataTag.GE_LOGIC_STREAM_INFO),
            ("additional.capture_op_info", DataTag.RUNTIME_OP_INFO),
            ("variable.capture_op_info", DataTag.RUNTIME_OP_INFO),
            ("additional.ccu_task_info", DataTag.CCU_TASK),
            ("additional.ccu_wait_signal_info", DataTag.CCU_WAIT_SIGNAL),
            ("additional.ccu_group_info", DataTag.CCU_GROUP),
        )
        request = replace(self._request(), host_path=self.result_path, device_paths=())
        decider = CppPipelineDecider(collector=self.collector, runtime_probe=StubRuntimeProbe())
        expected_tags = set()
        self._write_raw("unaging.additional.stream_sq_info.slice_0")
        for file_type, tag in cases:
            with self.subTest(file_type=file_type):
                self._write_raw("unaging.%s.slice_0" % file_type)
                expected_tags.add(tag.name)
                facts = self.collector.collect(request)
                self.assertEqual(facts.result_paths[0].raw_tags, frozenset(expected_tags))
                result = decider.decide(request)
                self.assertTrue(result.can_run_in_cpp, result.issues)
        self._write_raw("unaging.additional.static_op_mem.slice_0")
        result = decider.decide(request)
        self.assertFalse(result.can_run_in_cpp)
        self.assertEqual(result.issues[0].details["tags"], [DataTag.STATIC_OP_MEM.name])

    def test_nonempty_host_ftrace_directory_is_admitted_for_db_export(self):
        os.mkdir(os.path.join(self.data_path, "ftrace"))
        self._write_raw("ftrace/trace.cpu0.bin")
        request = replace(self._request(command_type="db"), host_path=self.result_path, device_paths=())
        decider = CppPipelineDecider(collector=self.collector, runtime_probe=StubRuntimeProbe())
        facts = self.collector.collect(request)
        self.assertEqual(facts.result_paths[0].raw_tags, frozenset({"HOST_FTRACE"}))
        result = decider.decide(request)
        self.assertTrue(result.can_run_in_cpp, result.issues)

        os.mkdir(os.path.join(self.data_path, "other_ftrace"))
        self._write_raw("other_ftrace/raw.bin")
        facts = self.collector.collect(request)
        self.assertEqual(facts.result_paths[0].raw_tags, frozenset({"HOST_FTRACE"}))
        self.assertEqual(facts.result_paths[0].unknown_raw_files, ("other_ftrace",))
        result = decider.decide(request)
        self.assertTrue(result.can_run_in_cpp, result.issues)

    def test_nonempty_host_pmu_directory_is_admitted_for_db_export(self):
        os.mkdir(os.path.join(self.data_path, "pmu"))
        self._write_raw("pmu/host_pmu_all.data")
        self._write_raw("pmu/host_pmu_all.data.timing")
        request = replace(self._request(command_type="db"), host_path=self.result_path, device_paths=())
        facts = self.collector.collect(request)
        self.assertEqual(facts.result_paths[0].raw_tags, frozenset({"HOST_PMU"}))
        self.assertEqual(facts.result_paths[0].unknown_raw_files, ())
        for chip in (ChipModel.CHIP_V4_1_0, ChipModel.CHIP_V6_1_0):
            with self.subTest(chip=chip):
                path_facts = replace(facts.result_paths[0], chip_model=chip)
                decider = CppPipelineDecider(
                    collector=StubCollector(replace(facts, result_paths=(path_facts,))),
                    runtime_probe=StubRuntimeProbe(),
                )
                result = decider.decide(request)
                self.assertTrue(result.can_run_in_cpp, result.issues)

    def test_empty_host_pmu_directory_does_not_add_raw_tags(self):
        os.mkdir(os.path.join(self.data_path, "pmu"))
        request = replace(self._request(command_type="db"), host_path=self.result_path, device_paths=())
        facts = self.collector.collect(request)
        self.assertEqual(facts.result_paths[0].raw_tags, frozenset())
        self.assertEqual(facts.result_paths[0].unknown_raw_files, ())

    def test_pmu_directory_is_not_tagged_as_host_pmu_for_device_data(self):
        os.mkdir(os.path.join(self.data_path, "pmu"))
        self._write_raw("pmu/host_pmu_all.data")
        request = self._request(command_type="db")
        facts = self.collector.collect(request)
        self.assertEqual(facts.result_paths[0].raw_tags, frozenset())
        self.assertEqual(facts.result_paths[0].unknown_raw_files, ("pmu",))
        result = CppPipelineDecider(collector=self.collector, runtime_probe=StubRuntimeProbe()).decide(request)
        self.assertTrue(result.can_run_in_cpp, result.issues)

    def test_untagged_raw_files_are_logged_and_ignored_without_blocking_cpp(self):
        self._write_raw("stars_soc.data.0.slice_0")
        self._write_raw("aging.compact.memcpy_ext_info.slice_0")
        decider = CppPipelineDecider(collector=self.collector, runtime_probe=StubRuntimeProbe())
        with self.assertLogs(level="WARNING") as logs:
            result = decider.decide(self._request())
        self.assertTrue(result.can_run_in_cpp, result.issues)
        self.assertTrue(any("aging.compact.memcpy_ext_info.slice_0" in msg for msg in logs.output))

        self._write_raw("aicore.data.0.slice_0")
        result = decider.decide(self._request())
        self.assertFalse(result.can_run_in_cpp)
        self.assertEqual([issue.reason_code for issue in result.issues], ["DATA_TAG_UNSUPPORTED"])

    def test_unknown_data_and_invalid_metadata_are_reported(self):
        self._write_raw("unknown.raw")
        self._write_raw("empty.raw", b"")
        os.remove(os.path.join(self.result_path, "sample.json"))
        facts = self.collector.collect(self._request())
        self.assertEqual(facts.result_paths[0].unknown_raw_files, ("unknown.raw",))
        result = CppPipelineDecider(collector=self.collector, runtime_probe=StubRuntimeProbe()).decide(self._request())
        self.assertNotIn("UNKNOWN_RAW_DATA", {issue.reason_code for issue in result.issues})
        self.assertIn("METADATA_MISSING", {issue.reason_code for issue in facts.issues})
        invalid_facts = self.collector.collect(self._request("/missing"))
        self.assertIn("RESULT_PATH_INVALID", {issue.reason_code for issue in invalid_facts.issues})

    def test_path_read_and_metadata_errors_fall_back_without_decision_exception(self):
        self._write_raw("stars_soc.data.0.slice_0")
        next_path = os.path.join(self.collection_path, "device_1")
        shutil.copytree(self.result_path, next_path)
        with mock.patch.object(
            self.collector,
            "_collect_raw_data",
            side_effect=[
                PermissionError("denied"),
                (frozenset({DataTag.STARS_LOG.name}), ()),
            ],
        ):
            facts = self.collector.collect(replace(self._request(), device_paths=(self.result_path, next_path)))
        self.assertEqual([issue.reason_code for issue in facts.issues], ["RESULT_PATH_READ_FAILED"])
        with mock.patch(
            "common_func.cpp_pipeline_decision.FileOpen",
            side_effect=PermissionError("denied"),
        ):
            result = CppPipelineDecider(collector=self.collector, runtime_probe=StubRuntimeProbe()).decide(
                self._request()
            )
        reason_codes = {issue.reason_code for issue in result.issues}
        self.assertIn("METADATA_INVALID", reason_codes)
        self.assertNotIn("DECISION_EXCEPTION", reason_codes)

    def test_unwritable_directories_are_reported(self):
        self._write_raw("stars_soc.data.0.slice_0")
        with (
            mock.patch("common_func.file_manager.is_root_user", return_value=False),
            mock.patch("common_func.file_manager.os.access", side_effect=lambda _path, mode: mode == os.R_OK),
        ):
            facts = self.collector.collect(self._request())
        self.assertTrue(
            {
                "COLLECTION_PATH_NOT_WRITABLE",
                "RESULT_PATH_NOT_WRITABLE",
                "DATA_DIR_NOT_WRITABLE",
            }
            <= {issue.reason_code for issue in facts.issues}
        )


class TestRuntimeProbe(unittest.TestCase):
    def setUp(self):
        self.cached_module = sys.modules.pop(RuntimeProbe.MODULE_NAME, None)

    def tearDown(self):
        sys.modules.pop(RuntimeProbe.MODULE_NAME, None)
        if self.cached_module is not None:
            sys.modules[RuntimeProbe.MODULE_NAME] = self.cached_module

    def test_missing_or_unloadable_so_is_rejected(self):
        self.assertEqual(
            RuntimeProbe("/not/exist/msprof_analysis.so").probe().reason_code,
            "SO_NOT_FOUND",
        )
        loader = mock.Mock()
        loader.exec_module.side_effect = RuntimeError("initialization failed")
        with (
            mock.patch("common_func.cpp_pipeline_decision.check_so_valid", return_value=True),
            mock.patch(
                "common_func.cpp_pipeline_decision.importlib.util.spec_from_file_location",
                return_value=SimpleNamespace(loader=loader),
            ),
            mock.patch(
                "common_func.cpp_pipeline_decision.importlib.util.module_from_spec",
                return_value=SimpleNamespace(__file__="/tmp/msprof_analysis.so"),
            ),
        ):
            self.assertEqual(
                RuntimeProbe("/tmp/msprof_analysis.so").probe().reason_code,
                "SO_LOAD_FAILED",
            )
        self.assertNotIn(RuntimeProbe.MODULE_NAME, sys.modules)

    def test_loaded_module_is_validated_and_reused(self):
        module = SimpleNamespace(
            __file__="/tmp/msprof_analysis.so",
            parser=SimpleNamespace(run_pipeline=mock.Mock()),
        )
        loader = mock.Mock()
        with (
            mock.patch("common_func.cpp_pipeline_decision.check_so_valid", return_value=True),
            mock.patch(
                "common_func.cpp_pipeline_decision.importlib.util.spec_from_file_location",
                return_value=SimpleNamespace(loader=loader),
            ),
            mock.patch(
                "common_func.cpp_pipeline_decision.importlib.util.module_from_spec",
                return_value=module,
            ),
        ):
            probe = RuntimeProbe("/tmp/msprof_analysis.so")
            self.assertIsNone(probe.probe())
            self.assertIsNone(probe.probe())
        loader.exec_module.assert_called_once_with(module)
        sys.modules[RuntimeProbe.MODULE_NAME] = SimpleNamespace(__file__="/tmp/other.so")
        with mock.patch("common_func.cpp_pipeline_decision.check_so_valid", return_value=True):
            self.assertEqual(
                RuntimeProbe("/tmp/msprof_analysis.so").probe().reason_code,
                "SO_WRONG_MODULE",
            )

    def test_old_or_incomplete_parser_is_rejected(self):
        for parser in (None, SimpleNamespace(), SimpleNamespace(run_pipeline=0)):
            with self.subTest(parser=parser):
                sys.modules[RuntimeProbe.MODULE_NAME] = SimpleNamespace(
                    __file__="/tmp/msprof_analysis.so", parser=parser
                )
                with mock.patch("common_func.cpp_pipeline_decision.check_so_valid", return_value=True):
                    self.assertEqual(
                        RuntimeProbe("/tmp/msprof_analysis.so").probe().reason_code,
                        "PIPELINE_INTERFACE_MISSING",
                    )


if __name__ == "__main__":
    unittest.main()
