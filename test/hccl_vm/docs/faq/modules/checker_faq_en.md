# Checker Error Code FAQ

---

## Module: Checker

### Submodule: Graph Generation Phase

---

#### FAQ-CHK101

**Title:** Graph translation failed

**Error code:**
```
GRAPH_TRANSLATE_FAILED (101)
```

**Key log:**
```
[GenGraph] [ErrorCode: 101] Failed to convert one task into a graph node, taskIndex=128, ret=1, taskMeta=taskType=0, rankId=3, streamId=7, srcRankId=3, dstRankId=4, src=[0x0,0x400), dst=[0x1000,0x1400), protocol=1
```

**Symptoms:** During the graph generation phase, the input task meta cannot be translated into an internal graph node. This is commonly caused by an unsupported task type or field combinations that do not satisfy the translation conditions.

**Troubleshooting:**
```
[Possible Causes]
1. The `taskType` does not have a corresponding translation implementation.
2. Fields such as `rankId`, `streamId`, offset, or length are abnormal.
3. The upstream generated task meta itself is problematic.

[Steps]
1. For a regular task meta that cannot be translated into a graph node: first locate which task it is by `taskIndex` in the original task list; then confirm the root cause based on the specific task information.
```
---

#### FAQ-CHK102

**Title:** Graph generation deadlock

**Error code:**
```
GRAPH_DEADLOCK (102)
```

**Key log:**
```
[GenGraph] [ErrorCode: 102] Local Record/Wait matching is stuck on this rank. Some Wait tasks are still blocked, but no new local Record task can unblock them, rankId=0, firstBlockedWaitNode=[TaskWaitAICPU] node=143, rank=0, stream=3, protocol=SDMA, notify={recordRank=0, waitRank=0, notifyId=17}, blockedWaitNodeCount=5
```

**Symptoms:** The synchronization pairing advancement during graph generation is stuck. There are still Wait nodes waiting, but no new Record nodes can pair with them.

**Troubleshooting:**
```
[Possible Causes]
1. The number of Wait nodes exceeds Record nodes, or Record nodes cannot participate in pairing due to other dependencies not being executed.
2. `notifyId` is wrong; the `notifyId` of Wait and Record are inconsistent, preventing pairing.
3. The Record itself has been executed, but the predecessor dependencies of its successor Wait are not yet satisfied, so the Wait cannot enter the pairable queue.

[Steps]
1. Check the `notifyId`, `recordRank`, and `waitRank` of `firstBlockedWaitNode` in the log to determine which node should theoretically unlock this Wait.
2. Search for a matching Record on the same rank or the corresponding peer rank; if found, continue checking whether they can be correctly paired.
```

---

#### FAQ-CHK103

**Title:** Synchronization pairing residue unconsumed

**Error code:**
```
GRAPH_UNMATCHED (103)
```

**Key log:**
```
[GenGraph] [ErrorCode: 103] Found cross-rank Record tasks that were never consumed by any matching Wait task, recordRankId=0, waitRankId=3, notifyId=21, firstUnconsumedRecordNode=[TaskRecordAICPU] node=77, rank=0, stream=1, protocol=RDMA, notify={recordRank=0, waitRank=3, notifyId=21}, unconsumedRecordCount=2
```

**Symptoms:** After synchronization pairing completes, there remain unconsumed synchronization nodes, typically indicating Records without corresponding Waits.

**Troubleshooting:**
```
[Possible Causes]
1. The number of Record and Wait nodes does not match.
2. The `notifyId` used is incorrect.

[Steps]
1. Check whether `recordRankId`, `waitRankId`, and `notifyId` match expectations.
```
---

#### FAQ-CHK104

**Title:** AIV group member missing

**Error code:**
```
GRAPH_MEMBER_MISSING (104)
```

**Symptoms:** This error code mainly indicates that group members are incomplete during the graph generation phase in AIV mode.

---

#### FAQ-CHK105

**Title:** Graph structure invalid

**Error code:**
```
GRAPH_STRUCTURE_INVALID (105)
```

**Key log:**
```
[GenGraph] [ErrorCode: 105] Failed to remove one graph edge because the parent or child node does not exist, parentNodeId=91, childNodeId=123, parentNode=[TaskTransMem] node=91, rank=2, stream=0, protocol=SDMA, src=rank 2 INPUT [0x0,0x400), dst=rank 2 CCL [0x1000,0x1400), childNode=null
```

**Symptoms:** The graph edge relationship does not satisfy the graph construction prerequisites, such as the parent or child node not existing when deleting or reconnecting edges.

**Troubleshooting:**
```
[Possible Causes]
1. This issue is typically not an algorithm scheduling problem.

[Steps]
1. First confirm whether task nodes have been generated in the `Checker`.
2. Contact tool support personnel for assistance.
```
---

#### FAQ-CHK106

**Title:** AIV snapshot mismatch

**Error code:**
```
GRAPH_SNAPSHOT_MISMATCH (106)
```

**Symptoms:** This error code mainly indicates that the snapshot or environment information loaded during the graph generation phase in AIV mode is inconsistent.

---

#### FAQ-CHK107

**Title:** Graph resource not found

**Error code:**
```
GRAPH_RESOURCE_NOT_FOUND (107)
```

**Symptoms:** This error code mainly indicates that resources, mappings, or data files required during the graph generation phase in AIV mode are missing.

---

#### FAQ-CHK108

**Title:** Register or HBM not initialized

**Error code:**
```
GRAPH_REGISTER_UNINITIALIZED (108)
```

**Key log:**
```
[GenGraphCCU] [ErrorCode: 108] Failed to read XN register before it was initialized, rankId=2, dieId=0, instrId=73, xnId=11

[GenGraphCCU] [ErrorCode: 108] Failed to read HBM content before it was initialized, rankId=2, dieId=0, instrId=73, hbmAddr=0x1000
```

**Symptoms:** When the current instruction reads a register or HBM content, no corresponding initialized data is found. This usually indicates that the preceding write chain was not properly established.

**Troubleshooting:**
```
[Possible Causes]
1. The preceding Load / Set / Store instructions were not executed.
2. The queue responsible for initialization is blocked by dependencies such as Wait and cannot advance.
3. Address or register parsing is misaligned, reading from an unintended location.

[Steps]
1. If the log provides `xnId`, look back at the most recent legal write to that register in the same queue.
2. If the log provides `hbmAddr`, check whether the corresponding address range has a legal write in an earlier task.
```
---

#### FAQ-CHK109

**Title:** ID or index out of range

**Error code:**
```
GRAPH_OUT_OF_RANGE (109)
```

**Key log:**
```
[GenGraphCCU] [ErrorCode: 109] dieId is out of range when converting address to MS id, dieId=4, maxDieId=1

[GenGraphCCU] [ErrorCode: 109] Xn register id is out of the valid range, xnId=37, validMin=0, validMax=31
```

**Symptoms:** The ID, index, or address attribution field exceeds the current resource or instruction constraint range. Commonly seen with `dieId`, register numbers, or address parsing intermediate results going out of bounds.

**Troubleshooting:**
```
[Possible Causes]
1. The resource library size does not match the task data, e.g., only part of the dies were loaded.
2. Address attribution parsing error, mapping a local address to a non-existent resource ID.
3. Instruction field parsing misalignment, causing abnormal register numbers or index values.
4. The current data comes from a different version or branch of the instruction set.

[Steps]
1. If the log provides `dieId/maxDieId`, first check whether the number of dies in the current resource file matches the task data.
2. If the log provides `xnId/validMin/validMax`, look back at the original instruction field to confirm whether the register number was incorrectly parsed or calculated.
```
---

#### FAQ-CHK110

**Title:** Address invalid or alignment constraint not satisfied

**Error code:**
```
GRAPH_ADDRESS_INVALID (110)
```

**Key log:**
```
[GenGraphCCU] [ErrorCode: 110] Address does not fall into any known MS address range, localMsAddr=0x27f0000, rawAddr=0x82ff000

[GenGraphCCU] [ErrorCode: 110] Load source address must be 8-byte aligned, sourceAddress=0x1003
```

**Symptoms:** The address cannot be mapped to a resource range known by Checker, or the Load/Store related address or length does not satisfy the alignment constraint of the current instruction.

**Troubleshooting:**
```
[Possible Causes]
1. The base address table does not match.
2. The original address was incorrectly written by upstream, resulting in an abnormal value.
3. The upstream address calculation is off.
4. The address or length of a certain instruction is not aligned as required.

[Steps]
1. If the log provides `rawAddr/localMsAddr` or `addr/dieBaseAddr`, first determine which type of resource range the address should theoretically fall into.
2. If the log provides `sourceAddress`, `hbmAddr`, or `dataLengthBytes`, check whether the 8-byte or 64-byte granularity constraint is satisfied.
```
---

#### FAQ-CHK111

**Title:** Current task or instruction not supported

**Error code:**
```
GRAPH_UNSUPPORTED (111)
```

**Key log:**
```
[GenGraph] [ErrorCode: 111] This task type is not supported for CheckerV3 graph generation, taskIndex=128, taskMeta=taskType=9, rankId=3, streamId=7

[GenGraphCCU] [ErrorCode: 111] This CCU instruction type is not supported by CheckerV3 graph expansion, rankId=2, queueId=1, instructionHeader=0xf431
```

**Symptoms:** A feature that is not yet supported by Checker was used.

**Troubleshooting:**
```
[Possible Causes]
1. Checker does not yet support this feature.

[Steps]
1. Check the corresponding fields in the log to confirm whether they meet expectations.
2. Contact tool support personnel for assistance.
```
---

#### FAQ-CHK112

**Title:** Remote rank derivation mismatch

**Error code:**
```
GRAPH_REMOTE_RANK_MISMATCH (112)
```

**Key log:**
```
[GenGraphCCU] [ErrorCode: 112] Remote address resolves to a different rank than the selected channel, instruction=TransLocMemToRmtMem, rankId=2, dieId=0, queueId=1, instrId=73, channelId=7, expectedRemoteRankId=5, actualRemoteRankId=6, remoteAddr=140737488363520
```

**Symptoms:** The remote rank derived from the channel or remote address is inconsistent.

**Troubleshooting:**
```
[Possible Causes]
1. The channel table is wrong.
2. The remote address was incorrectly encoded.

[Steps]
1. Check the rank to which `channelId` and `remoteAddr` belong, and confirm whether they match expectations.
```
---

#### FAQ-CHK113

**Title:** Merged Loop emission failed

**Error code:**
```
GRAPH_LOOP_MERGE_ERROR (113)
```

**Key log:**
```
[GenGraphCCU] [ErrorCode: 113] Failed to emit one merged loop instruction because the merged instruction entry is null, rankId=2, queueId=1

[GenGraphCCU] [ErrorCode: 113] Failed to emit one merged loop transfer task, rankId=2, queueId=1, mergedLoopInstr={rankId=2, dieId=0, instrId=73, srcs=4, dsts=4, waitOps=1, setOps=1}
```

**Symptoms:** Loop merge failed in CCU mode.

**Troubleshooting:**
```
[Possible Causes]
1. Resource conflicts (memory addresses, CKE, etc.) occurred during serial or parallel Loop expansion.
Note: If Loop merge fails, it will attempt normal expansion, which may affect performance.

[Steps]
1. Confirm that the Loop body instruction template design meets expectations.
```
---

### Submodule: Single Task and Slave Stream Check

---

#### FAQ-CHK201

**Title:** Memory Slice invalid

**Error code:**
```
SINGLETASK_SLICE_INVALID (201)
```

**Error function:**
```
task_graph_single_task_check_v3.cc::CheckMemorySlice()
task_graph_single_task_check_v3.cc::CheckBatchTrans()
task_graph_mem_conflict_v3.cc
task_graph_semantic_check_v3.cc
```

**Key log:**
```
[MemConflict] [ErrorCode: 201] One memory slice is missing a valid rank or memory type, task=[TaskTransMem] node=42, rank=0, stream=2, protocol=SDMA, src=rank 0 INPUT [0x0,0x400), dst=rank 0 CCL [0x1000,0x1400), rankId=invalid, memType=invalid, offset=0x0, length=0x400
    
[SingleTaskCheck] [ErrorCode: 201] One memory slice is invalid because its end address overflows while total coverage is being calculated, task=[TaskBatchTransMem] node=108, rank=1, stream=5, protocol=CCU, pairCount=2, mergedPairCount=2, src0=rank 1 CCL [0xfffffffffffffff0,0xffffffffffffff30), dst0=rank 1 OUTPUT [0x0,0x40), memorySlice={rankId=1, memType=CCL, offset=0xfffffffffffffff0, length=0x40}
    
[SingleTaskCheck] [ErrorCode: 201] Batch trans slice length mismatch, node=[TaskBatchTransMem] node=108, rank=1, stream=5, protocol=CCU, label=src, index=2, expectedLen=0x400, actualLen=0x200

[SingleTaskCheck] [ErrorCode: 201] Batch trans pair size mismatch, node=[TaskBatchTransMem] node=108, rank=1, stream=5, protocol=CCU, label=src, srcCount=4, dstCount=3

[SingleTaskCheck] [ErrorCode: 201] Batch reduce has different counts of source groups and target memory slices, task=[TaskBatchReduce] node=176, rank=2, stream=4, protocol=CCU, group=src, sourceGroupCount=3, targetMemorySliceCount=2

[SingleTaskCheck] [ErrorCode: 201] Source data size is not an integer multiple of target data size, task=[TaskBatchReduce] node=176, rank=2, stream=4, protocol=CCU, srcDataSize=0xc00, dstDataSize=0x800, group=src
```

**Symptoms:** The memory slice itself is invalid, or slices within the same group overlap. The issue may occur during single task check, memory conflict check, or semantic simulation phases.

**Troubleshooting:**
```
[Possible Causes]
1. Incomplete slice fields.
2. Memory type conversion failed.
3. Length or offset does not match expectations.
4. During CCU Loop merge, slice overlap between loops was found.

[Steps]
1. Check whether the `rankId/memType/offset/length` fields of the slice output in the log match expectations.
```
---

#### FAQ-CHK202

**Title:** Slice conflict within a single task

**Error code:**
```
SINGLETASK_SLICE_CONFLICT (202)
```

**Key log:**
```
[SingleTaskCheck] [ErrorCode: 202] Multiple source mem slices overlap with each other in one batch trans task, node=[TaskBatchTransMem] node=108, rank=1, stream=5, protocol=CCU, label=src, pairIndex=0, memRange0={rankId=1, memType=CCL, offset=0x1000, length=0x400}, pairIndex=1, memRange1={rankId=1, memType=CCL, offset=0x1200, length=0x400}
```

**Symptoms:** Multiple source or destination memory slices within a single task overlap with each other, which conflicts with the Checker constraint that "slices of the same type within one task must not overlap."

**Troubleshooting:**
```
[Possible Causes]
1. The downstream task planned for this batch contains overlapping memory ranges.
2. During CCU Loop merge, slice overlap between loops was produced.

[Steps]
1. Check the memory slice fields in the log and confirm whether the overlap is expected.
```

---

#### FAQ-CHK203

**Title:** Slave stream structure invalid

**Error code:**
```
SINGLETASK_SLAVESTREAM_INVALID (203)
```

**Symptoms:** The slave stream structure does not satisfy the head/tail constraint (first task should be WAIT, last task should be RECORD), or there are abnormal node types in between.

---

### Submodule: Memory Conflict Check

---

#### FAQ-CHK301

**Title:** Memory conflict detected

**Error code:**
```
MEMCONFLICT_DETECTED (301)
```

**Key log:**
```
[MemConflict] [ErrorCode: 301] Two tasks may access the same memory range in parallel, and at least one access is a write.
  Conflict memory : rank 8 OUTPUT
  Overlap range    : [0x1000,0x1400)
  Conflict task 1:
    node 17, action=write
    access range : [0x1000,0x1400)
    task         : [TaskTransMem] node=17, rank=1, stream=0, protocol=SDMA, src=rank 1 CCL [0x1000,0x1400), dst=rank 8 OUTPUT [0x1000,0x1400)
  Conflict task 2:
    node 23, action=write
    access range : [0x1000,0x1400)
    task         : [TaskTransMem] node=23, rank=2, stream=0, protocol=SDMA, src=rank 2 CCL [0x1000,0x1400), dst=rank 8 OUTPUT [0x1000,0x1400)
```

**Symptoms:** Two concurrently executable tasks have overlapping memory access ranges, and at least one is a write operation. This may lead to random accuracy issues in actual hardware environments.

**Troubleshooting:**
```
[Possible Causes]
1. Missing synchronization (RECORD/WAIT) between two concurrent data copy steps.
2. Multiple ranks write to the same OUTPUT area without built-in hardware ordering guarantees like Reduce.
3. Incorrect notifyId in RECORD/WAIT settings, causing the expected synchronization relationship to fail.

[Steps]
1. Use Checker's task print function to export the task graph (EnableTaskPrint) and check whether there are RECORD/WAIT pairs between conflicting tasks.
2. If RECORD/WAIT exists, check whether the notifyId matches.
3. For the Mesh + Reduce scenario, confirm whether it is a false positive (hardware can guarantee atomicity of Reduce).
```

---

#### FAQ-CHK302

**Title:** Memory access crosses known buffer boundary

**Error code:**
```
MEMCONFLICT_OUT_OF_BOUNDS (302)
```

---

### Submodule: Semantic Check

---

#### FAQ-CHK401

**Title:** Output data missing

**Error code:**
```
SEMANTICS_OUTPUT_MISSING (401)
```

**Key log:**
```
[SemanticCheck] [ErrorCode: 401] The total output data size is insufficient, operator=AllReduce, rankID=0, expectedSize=0x1000, actualSize=0x800

[SemanticCheck] [ErrorCode: 401] Output range [0x0,0x100) for rank 0 is missing

[SemanticCheck] [ErrorCode: 401] Output is fragmented, expectedOutputRange=[0x0,0x1000), actualRanges={[0x0,0x400), [0x800,0xc00)}
```

**Symptoms:** Part or all of the OUTPUT range of a certain rank lacks data source information, or the output is fragmented (missing middle or end parts).

**Troubleshooting:**
```
[Possible Causes]
1. The algorithm schedule did not write to part of the output buffer.
2. During scheduling, Output was passed as Input or CCL Buffer, which was overwritten by other tasks.
3. The address offset calculation is wrong, causing data to be written to the wrong location.

[Steps]
1. Check the log for which rank and which offset range is missing or fragmented.
2. Locate whether the relevant TRANS_MEM task was correctly executed in the task sequence, and check the correctness of src/dst addresses and sizes.
```

---

#### FAQ-CHK402

**Title:** Output data source mismatch

**Error code:**
```
SEMANTICS_SOURCE_MISMATCH (402)
```

**Key log:**
```
[SemanticCheck] [ErrorCode: 402] AllGather output range [0x0,0x1000) for rank 0 should come from rank 0,1,2,3, but it actually comes from rank 0,1,2.

[SemanticCheck] [ErrorCode: 402] AllReduce output range [0x0,0x400) for rank 1 should be a reduce of sources from all ranks, but it actually comes from a single source.
```

**Symptoms:** The OUTPUT is fully written, but the source rank ID of the data does not match the operator's expectation.

**Troubleshooting:**
```
[Possible Causes]
1. A certain rank's data was not successfully copied to the target rank, resulting in the target rank's output missing that rank's data.
2. Multiple copies of the same rank's data were written to the target rank's output.
3. The order of data concatenation in the AllGather schedule is wrong.

[Steps]
1. Check whether the source list of the conflicting semantic block is missing a particular rank.
2. Trace the relevant TRANS_MEM path: confirm which task is responsible for the data copy, and check the correctness of src/dst rankId, offset, and length.
3. If data was copied from CCL to OUTPUT during the write-back phase, check whether the write-back task covered the correct range.
```

---

#### FAQ-CHK403

**Title:** Reduce within semantic block expected but not found

**Error code:**
```
SEMANTICS_REDUCE_EXPECTED (403)
```

**Key log:**
```
[SemanticCheck] [ErrorCode: 403] AllReduce reduce for output range [0x0,0x400) for rank 0 is expected, but the output data is from a single source without reduce.
```

**Symptoms:** The final OUTPUT semantic block should have isReduce=true and contain multiple source ranks, but the actual semantic block has isReduce=false and only a single source.

**Troubleshooting:**
```
[Possible Causes]
1. The algorithm schedule used overwrite (TRANS_MEM) on the final output instead of reduce (REDUCE).
2. The REDUCE task was scheduled to write to the wrong address, so the correct OUTPUT location was overwritten by a subsequent TRANS_MEM.

[Steps]
1. Locate the last task writing to the output range in the task sequence and check its type (REDUCE or TRANS_MEM).
2. If the type is REDUCE, check whether the src offset, dst offset, and reduce parameters are correct.
```

---

#### FAQ-CHK404

**Title:** Reduce not expected but reduce found in semantic block

**Error code:**
```
SEMANTICS_REDUCE_UNEXPECTED (404)
```

**Key log:**
```
[SemanticCheck] [ErrorCode: 404] AllGather output range [0x0,0x400) for rank 0 should not contain a reduce operation, but the output data is from multiple sources with isReduce=true.
```

**Symptoms:** The final OUTPUT semantic block unexpectedly has isReduce=true, while the operator expects overwrite semantics (e.g., AllGather, Scatter).

---

#### FAQ-CHK405

**Title:** Data offset mismatch

**Error code:**
```
SEMANTICS_OFFSET_MISMATCH (405)
```

---

#### FAQ-CHK406

**Title:** Data count mismatch

**Error code:**
```
SEMANTICS_DATA_COUNT_MISMATCH (406)
```

---

#### FAQ-CHK407

**Title:** Output source attribute error

**Error code:**
```
SEMANTICS_SOURCE_ATTRIBUTE_ERROR (407)
```

**Key log:**
```
[SemanticCheck] [ErrorCode: 407] AllGather output range [0x0,0x400) for rank 0 should come from rank 3, but it actually comes from rank 4.
```

**Symptoms:** The final output source rank is correct, but the specific source buffer type (e.g., INPUT vs CCL) or source offset is wrong.

---

#### FAQ-CHK408

**Title:** Send/Recv size mismatch

**Error code:**
```
SEMANTICS_SEND_RECV_SIZE_MISMATCH (408)
```

**Key log:**
```
[SemanticCheck] [ErrorCode: 408] Send/Recv data size mismatch: send rank (0) sends 1024 bytes, but recv rank (1) receives 512 bytes.
```

**Symptoms:** In a Send/Recv operator pair, the total data size sent by the source rank does not match the total data size received by the target rank.

---

#### FAQ-CHK409

**Title:** All2All send/recv count mismatch

**Error code:**
```
SEMANTICS_ALL2ALL_COUNT_MISMATCH (409)
```
