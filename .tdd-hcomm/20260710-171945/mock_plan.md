# Mock And Stub Plan: HcclCommAssignCcuIns

## Default Strategy

- Ordinary/global functions: `MOCKER(...)`.
- Virtual or override methods: `MOCKER_CPP_VIRTUAL(obj, &Derived::Method)`.
- Heavy dependency classes: prefer link-level `llt_stub_*.cc` baseline stubs.
- Non-virtual member methods: use `MOCKER_CPP(&Class::Method)` only when direct branch control is necessary.

## hcomm/AArch64 Guardrails

- Avoid mocking `CcuInstanceMgr::Get` with `MOCKER_CPP` on AArch64; prior hcomm runs hit `SIGILL`.
- Prefer lightweight real object state over driver-heavy initialization when possible.
- Clear global manager/mock state in `TearDown()` and call `GlobalMockObject::verify()`.

## Target Notes

- Source under test: `src/coll_communicator_mgr/api_c_adpt/coll_comm_ccu_c_adpt.cc`
- UT path: `test/ut/framework/next/coll_comms/api_c_adpt/ut_coll_comm_ccu_c_adpt.cc`
- Additional notes: `{'remote_repo_in_container': '/root/hcomm', 'remote_container': 'cann-build-pch', 'artifact_project_dir': '/home/devcontainers/agent-playground/260710-ccu-res-api'}`
