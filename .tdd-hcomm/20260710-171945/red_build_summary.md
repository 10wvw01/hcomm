# Red Build Summary

- Command: `ssh 'p_ch@1.95.171.223' 'cd '"'"'/root'"'"' && docker exec cann-build-pch bash -lc '"'"'cd /root/hcomm && bash build.sh -u -j8'"'"' > '"'"'/tmp/hcomm_tdd_HcclCommAssignCcuIns_red_20260710_173017.log'"'"' 2>&1; code=$?; echo Log: '"'"'/tmp/hcomm_tdd_HcclCommAssignCcuIns_red_20260710_173017.log'"'"'; echo Exit code: $code; exit $code'`
- Log path: `/tmp/hcomm_tdd_HcclCommAssignCcuIns_red_20260710_173017.log`
- Exit code: `1`

```text
Log: /tmp/hcomm_tdd_HcclCommAssignCcuIns_red_20260710_173017.log
Exit code: 1
bash: line 1: cd: /root: Permission denied
```
