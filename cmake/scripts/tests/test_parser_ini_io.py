# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This file is a part of the CANN Open Software.
# Licensed under CANN Open Software License Agreement Version 1.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR
# PURPOSE. See LICENSE in the root of the software repository for the full text of the License.

import importlib.util
from pathlib import Path
import unittest


SCRIPT_PATH = Path(__file__).resolve().parents[1] / "parser_ini.py"
SPEC = importlib.util.spec_from_file_location("parser_ini", SCRIPT_PATH)
PARSER_INI = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(PARSER_INI)


class TestIniIoWarning(unittest.TestCase):
    def test_valid_input_is_not_reported_as_missing(self):
        parser = PARSER_INI.IniParser()
        parser.aicpu_ops_info = {
            "Add": {
                "opInfo": {"opKernelLib": "AICPUKernel"},
                "input0": {"name": "x"},
            }
        }
        parser.custom_ops_info = {}

        parser.check_op_info_setting()

        self.assertNotIn("Add", parser.warning_ops["io"])


if __name__ == "__main__":
    unittest.main()
