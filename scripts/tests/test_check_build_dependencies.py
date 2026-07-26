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


SCRIPT_PATH = Path(__file__).resolve().parents[1] / "check_build_dependencies.py"
SPEC = importlib.util.spec_from_file_location("check_build_dependencies", SCRIPT_PATH)
CHECK_BUILD_DEPENDENCIES = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(CHECK_BUILD_DEPENDENCIES)


class TestExactVersionComparison(unittest.TestCase):
    def test_nonzero_trailing_component_is_not_equal(self):
        self.assertFalse(
            CHECK_BUILD_DEPENDENCIES.check_build_dep_item("1.2", "==1.2.1")
        )
        self.assertFalse(
            CHECK_BUILD_DEPENDENCIES.check_build_dep_item("1.2.1", "==1.2")
        )

    def test_zero_trailing_component_is_equal(self):
        self.assertTrue(
            CHECK_BUILD_DEPENDENCIES.check_build_dep_item("1.2", "==1.2.0")
        )


if __name__ == "__main__":
    unittest.main()
