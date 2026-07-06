# V2 rank graph sources live under src/coll_communicator_mgr/rank_graphs.
# hcomm owns the host implementation; hccl_v2 keeps only the bridge used by legacy callers.

if(TARGET ccl_kernel)
    target_sources(ccl_kernel PRIVATE
        rank_level_info.cc
        rank_table_info.cc
        new_rank_info.cc
        control_plane.cc
        address_info.cc
    )
endif()
