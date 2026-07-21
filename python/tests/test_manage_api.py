# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.

import importlib.util
import unittest
from pathlib import Path
from unittest.mock import patch


MODULE_PATH = Path(__file__).parents[1] / "hccl" / "manage" / "api.py"


class FakeFunction:
    def __init__(self):
        self.calls = []

    def __call__(self, *args):
        self.calls.append(args)
        return 0


class FakeHcomm:
    def __init__(self):
        self.HcomCreateGroup = FakeFunction()


def _load_manage_api():
    fake_hcomm = FakeHcomm()
    with patch("ctypes.CDLL", return_value=fake_hcomm):
        spec = importlib.util.spec_from_file_location("manage_api_under_test", MODULE_PATH)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
    return module, fake_hcomm


class ManageApiValidationTest(unittest.TestCase):
    def setUp(self):
        self.module, self.fake_hcomm = _load_manage_api()

    def test_rank_num_boundaries_are_valid(self):
        self.module.check_rank_num(1)
        self.module.check_rank_num(32768)

    def test_invalid_rank_num_is_rejected_before_native_call(self):
        for rank_num, rank_ids in ((0, []), (32769, [0] * 32769), (True, [0])):
            with self.subTest(rank_num=rank_num):
                self.fake_hcomm.HcomCreateGroup.calls.clear()
                with self.assertRaises(ValueError):
                    self.module.create_group("group", rank_num, rank_ids)
                self.assertEqual(self.fake_hcomm.HcomCreateGroup.calls, [])

    def test_rank_id_boundaries_reach_native_call_unchanged(self):
        for rank_id in (0, 4294967295):
            with self.subTest(rank_id=rank_id):
                self.fake_hcomm.HcomCreateGroup.calls.clear()
                self.module.create_group("group", 1, [rank_id])
                native_rank_ids = self.fake_hcomm.HcomCreateGroup.calls[0][2]
                self.assertEqual(native_rank_ids[0], rank_id)

    def test_invalid_rank_id_is_rejected_before_native_call(self):
        for rank_id in (-1, 4294967296, True):
            with self.subTest(rank_id=rank_id):
                self.fake_hcomm.HcomCreateGroup.calls.clear()
                with self.assertRaises(ValueError):
                    self.module.create_group("group", 1, [rank_id])
                self.assertEqual(self.fake_hcomm.HcomCreateGroup.calls, [])

    def test_rank_num_must_match_rank_ids_length(self):
        with self.assertRaises(ValueError):
            self.module.create_group("group", 2, [0])
        self.assertEqual(self.fake_hcomm.HcomCreateGroup.calls, [])


if __name__ == "__main__":
    unittest.main()
