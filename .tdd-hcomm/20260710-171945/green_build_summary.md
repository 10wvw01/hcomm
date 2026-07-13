# Green Build Summary

- Command: `ssh 'p_ch@1.95.171.223' 'cd '"'"'/home/p_ch'"'"' && docker exec cann-build-pch bash -lc '"'"'cd /root/hcomm && GTEST_FILTER=HcclCommAssignCcuInsTest.* bash build.sh -u -j8'"'"' > '"'"'/tmp/hcomm_tdd_HcclCommAssignCcuIns_green_20260713_104501.log'"'"' 2>&1; code=$?; echo Log: '"'"'/tmp/hcomm_tdd_HcclCommAssignCcuIns_green_20260713_104501.log'"'"'; echo Exit code: $code; exit $code'`
- Log path: `/tmp/hcomm_tdd_HcclCommAssignCcuIns_green_20260713_104501.log`
- Exit code: `0`

```text
Log: /tmp/hcomm_tdd_HcclCommAssignCcuIns_green_20260713_104501.log
Exit code: 0
```
