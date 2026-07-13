# Build Failure Diagnosis

- Log path: `/home/devcontainers/agent-playground/260710-ccu-res-api/hcomm_tdd_HcclCommAssignCcuIns_red_20260710_173132.log`
- Category: `Compile Error`
- Owner: `src/`
- Source blocker: `yes`

## First Effective Error

```text
In file included from /root/hcomm/src/base_comm/resources/endpoint_pairs/channels/aicpu/aicpu_ts_ubg_channel.cc:11:
/root/hcomm/src/base_comm/resources/endpoint_pairs/channels/aicpu/aicpu_ts_ubg_channel.h: In member function 'virtual hcomm::HcommChannelKind hcomm::AicpuTsUbgChannel::GetChannelKind() const':
/root/hcomm/src/base_comm/resources/endpoint_pairs/channels/aicpu/aicpu_ts_ubg_channel.h:28:34: error: 'AICPU_TS_UBG' is not a member of 'hcomm::HcommChannelKind'; did you mean 'AICPU_TS_UBOE'?
   28 |         return HcommChannelKind::AICPU_TS_UBG;
      |                                  ^~~~~~~~~~~~
      |                                  AICPU_TS_UBOE
/root/hcomm/src/base_comm/resources/endpoint_pairs/channels/aicpu/aicpu_ts_ubg_channel.cc: In member function 'virtual HcclResult hcomm::AicpuTsUbgChannel::BuildConnection()':
/root/hcomm/src/base_comm/resources/endpoint_pairs/channels/aicpu/aicpu_ts_ubg_channel.cc:63:76: error: 'DevUbUbgConnection' is not a member of 'Hccl'; did you mean 'DevUbUboeConnection'?
   63 |     std::unique_ptr<Hccl::DevUbConnection> ubConn = std::make_unique<Hccl::DevUbUbgConnection>(rdmaHandle_,
      |                                                                            ^~~~~~~~~~~~~~~~~~
```
