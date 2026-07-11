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
import sys
import unittest
from pathlib import Path
from unittest import mock


PYTHON_SOURCE_ROOT = Path(__file__).resolve().parents[3] / "python"
sys.path.insert(0, str(PYTHON_SOURCE_ROOT))

with mock.patch.object(ctypes, "CDLL") as cdll_mock:
    from hccl.split import api as split_api

HCOMM_LIB_MOCK = cdll_mock.return_value


class TestSetSplitStrategyBySize(unittest.TestCase):
    """验证按数据量设置切分策略的参数诊断"""

    def test_when_group_too_long_reports_integer_limit(self):
        """验证超长 group 的错误信息直接显示整数上限

        参数:
            self: 当前测试用例实例
        返回:
            无
        """
        HCOMM_LIB_MOCK.reset_mock()

        with self.assertRaises(ValueError) as context:
            split_api.set_split_strategy_by_size([100], "x" * 128)

        self.assertEqual(str(context.exception), "group name len[128] too long, Max len[127].")
        HCOMM_LIB_MOCK.HcomSetGradFusionBySize.assert_not_called()


if __name__ == "__main__":
    unittest.main()
