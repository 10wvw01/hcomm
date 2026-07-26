# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# -----------------------------------------------------------------------------------------------------------
import ctypes
import importlib
import sys
import unittest
from unittest import mock


def import_api(module_name):
    sys.modules.pop(module_name, None)
    library = mock.MagicMock()
    with mock.patch("ctypes.CDLL", return_value=library), \
            mock.patch.object(ctypes.cdll, "LoadLibrary", return_value=library):
        return importlib.import_module(module_name)


class ApiValidationTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.manage_api = import_api("hccl.manage.api")
        cls.split_api = import_api("hccl.split.api")

    def test_create_group_rejects_boolean_rank_num(self):
        for value in (True, False):
            with self.subTest(value=value):
                with self.assertRaises(ValueError):
                    self.manage_api.create_group("test_group", value, [0])

    def test_create_group_rejects_boolean_rank_id(self):
        for value in (True, False):
            with self.subTest(value=value):
                with self.assertRaises(ValueError):
                    self.manage_api.create_group("test_group", 1, [value])

    def test_split_by_idx_rejects_boolean_index(self):
        for value in (True, False):
            with self.subTest(value=value):
                with self.assertRaises(ValueError):
                    self.split_api.set_split_strategy_by_idx([value])

    def test_split_by_size_rejects_boolean_percentage(self):
        for value in (True, False):
            with self.subTest(value=value):
                with self.assertRaises(ValueError):
                    self.split_api.set_split_strategy_by_size([value])


if __name__ == "__main__":
    unittest.main()
