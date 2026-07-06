# V2 rank graph sources live under src/coll_communicator_mgr/rank_graphs.
# hcomm owns the host implementation; hccl_v2 keeps only the bridge used by legacy callers.
# Keep this legacy directory for device-side and compatibility source history.

if(TARGET ccl_kernel)
    target_sources(ccl_kernel PRIVATE
        conn_interface.cc
    )
endif()
