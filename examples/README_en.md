# HCCL Code Examples

This directory provides example code for implementing collective communication using HCCL interfaces in different scenarios.

## Communicator Management

- [One NPU Device per Process (Initialize Communicator Based on Root Node Information)](./01_communicators/01_one_device_per_process)
- [One NPU Device per Process (Initialize Communicator Based on Rank Table)](./01_communicators/02_one_device_per_process_rank_table)
- [One NPU Device per Thread (Initialize Communicator Based on Root Node Information)](./01_communicators/03_one_device_per_pthread)

## HCOMM Resource Management

- [Query Device EndpointDesc on a physical NPU](./02_hcomm_resources/01_endpoint_desc_query)
