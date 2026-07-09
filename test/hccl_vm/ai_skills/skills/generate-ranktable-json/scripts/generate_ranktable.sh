#!/bin/bash
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.

# 根据集群拓扑组网目录和可选的算子通信域配置，生成Ranktable文件
# 功能：
#   a. 读取集群组网目录下所有server的hccl_rootinfo.json文件
#   b. 支持两种模式：
#      - 算子Ranktable：通过-topo_meta参数指定算子通信域YAML，仅包含指定device
#      - 集群全局Ranktable：不指定-topo_meta，包含集群内所有device
#   c. 从rootinfo.json提取device的层级链路信息，转换为ranktable格式
#   d. 层级转换规则：
#      - netlayer0：根据topo.json过滤通信域内设备互连的portGroup，net_instance_id改为superPod{sp_id}_rack{srv_id}，plane_id改为planeA
#        （全局模式：保留所有portGroup，即汇总所有rootinfo）
#      - netlayer1：net_type改为CLOS，net_instance_id改为az0，plane_id改为plane0
#      - netlayer2/3：不解析，ranktable中只包含netlayer0和netlayer1
#   e. 输出文件命名：有-topo_meta时加yaml文件名后缀，无-topo_meta时为ranktable.json

set -e

RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m'

error_exit() {
    echo -e "${RED}[错误] $1${NC}" >&2
    exit 1
}

success_msg() {
    echo -e "${GREEN}[成功] $1${NC}"
}

info_msg() {
    echo -e "${BLUE}[信息] $1${NC}"
}

warn_msg() {
    echo -e "${YELLOW}[警告] $1${NC}"
}

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="/home/teamserver/workspace/code/CheckerL2_2460"

show_usage() {
    cat << EOF
用法: $(basename "$0") <集群组网目录> [OPTIONS]

参数:
    集群组网目录       集群拓扑组网目录路径 (包含superpod*/server*/结构)

选项:
    -t, --topo_meta YAML   指定算子通信域配置YAML文件
    -o, --output DIR       指定输出目录 (默认: 集群组网目录自身)
    -h, --help             显示帮助信息

示例:
    $(basename "$0") asset/cluster_model/network/cluster/ascend950_cluster_4_server_normal
    $(basename "$0") asset/cluster_model/network/cluster/ascend950_cluster_4_server_normal -t asset/cluster_model/112.yaml
    $(basename "$0") /path/to/cluster_dir -t 112.yaml -o /tmp/output

说明:
    1. 读取集群组网目录下所有server的hccl_rootinfo.json文件
    2. 若指定-topo_meta，仅包含YAML中描述的device，生成算子Ranktable
    3. 若不指定-topo_meta，包含集群内所有device，生成全局Ranktable
    4. 输出文件命名规则：
       - 有-topo_meta: ranktable_{yaml文件名去掉扩展名}.json
       - 无-topo_meta: ranktable.json
    5. 输出路径默认为集群组网目录自身

EOF
}

CLUSTER_DIR=""
TOPO_META_YAML=""
OUTPUT_DIR=""

while [[ $# -gt 0 ]]; do
    case $1 in
        -h|--help)
            show_usage
            exit 0
            ;;
        -t|--topo_meta)
            TOPO_META_YAML="$2"
            shift 2
            ;;
        -o|--output)
            OUTPUT_DIR="$2"
            shift 2
            ;;
        -*)
            error_exit "未知选项: $1\n$(show_usage)"
            ;;
        *)
            CLUSTER_DIR="$1"
            shift
            ;;
    esac
done

if [[ -z "$CLUSTER_DIR" ]]; then
    error_exit "请指定集群组网目录\n$(show_usage)"
fi

if [[ ! -d "$CLUSTER_DIR" ]]; then
    error_exit "集群组网目录不存在: $CLUSTER_DIR"
fi

CLUSTER_DIR="$(realpath "$CLUSTER_DIR")"

if [[ -z "$OUTPUT_DIR" ]]; then
    OUTPUT_DIR="$CLUSTER_DIR"
else
    mkdir -p "$OUTPUT_DIR"
    OUTPUT_DIR="$(realpath "$OUTPUT_DIR")"
fi

if [[ -n "$TOPO_META_YAML" ]]; then
    if [[ -f "$TOPO_META_YAML" ]]; then
        TOPO_META_YAML="$(realpath "$TOPO_META_YAML")"
    else
        error_exit "算子通信域配置文件不存在: $TOPO_META_YAML"
    fi
fi

echo "=========================================="
echo "  昇腾Ranktable文件生成工具"
echo "=========================================="
echo ""
echo "集群组网目录: $CLUSTER_DIR"
echo "输出目录: $OUTPUT_DIR"
if [[ -n "$TOPO_META_YAML" ]]; then
    echo "算子通信域: $TOPO_META_YAML"
else
    echo "算子通信域: 未指定 (生成全局Ranktable)"
fi
echo ""

export CLUSTER_DIR
export OUTPUT_DIR
export TOPO_META_YAML

python3 << 'PYTHON_SCRIPT'
import json
import os
import re
import sys

try:
    import yaml
except ImportError:
    print("[错误] 需要PyYAML库，请安装: pip install pyyaml")
    sys.exit(1)

CLUSTER_DIR = os.environ.get('CLUSTER_DIR', '')
OUTPUT_DIR = os.environ.get('OUTPUT_DIR', '')
TOPO_META_YAML = os.environ.get('TOPO_META_YAML', '')


def find_rootinfo(server_dir):
    for f in os.listdir(server_dir):
        if 'rootinfo' in f and f.endswith('.json'):
            return os.path.join(server_dir, f)
    return None


def find_topo_json(server_dir):
    for f in os.listdir(server_dir):
        if f == 'topo.json':
            return os.path.join(server_dir, f)
    return None


def scan_cluster_dirs(cluster_dir):
    sp_dirs = {}
    for entry in sorted(os.listdir(cluster_dir)):
        sp_match = re.match(r'superpod(\d+)', entry)
        if not sp_match:
            continue
        sp_id = int(sp_match.group(1))
        sp_path = os.path.join(cluster_dir, entry)
        if not os.path.isdir(sp_path):
            continue
        srv_dirs = {}
        for srv_entry in sorted(os.listdir(sp_path)):
            srv_match = re.match(r'server(\d+)', srv_entry)
            if not srv_match:
                continue
            srv_id = int(srv_match.group(1))
            srv_path = os.path.join(sp_path, srv_entry)
            if not os.path.isdir(srv_path):
                continue
            rootinfo_path = find_rootinfo(srv_path)
            if rootinfo_path:
                srv_dirs[srv_id] = {
                    'rootinfo': rootinfo_path,
                    'server_dir': srv_path
                }
            else:
                print(f"  [警告] superpod{sp_id}/server{srv_id} 未找到rootinfo文件")
        sp_dirs[sp_id] = srv_dirs
    return sp_dirs


def parse_topo_meta(yaml_path):
    with open(yaml_path, 'r') as f:
        meta = yaml.safe_load(f)

    soc_version = meta.get('soc_version', 'unknown')
    meta_info = meta.get('meta', {})
    topology = meta.get('topology', [])

    device_specs = []
    for pod_entry in topology:
        pod_id = pod_entry.get('podId', 0)
        for srv_entry in pod_entry.get('servers', []):
            ser_id = srv_entry.get('serId', 0)
            ranks = srv_entry.get('ranks', [])
            for local_id in ranks:
                device_specs.append({
                    'pod_id': pod_id,
                    'server_id': ser_id,
                    'local_id': int(local_id)
                })

    return soc_version, meta_info, device_specs


def read_topo_json(server_dir):
    topo_path = find_topo_json(server_dir)
    if not topo_path:
        return {}

    with open(topo_path, 'r') as f:
        topo_data = json.load(f)

    port_conn_map = {}
    for edge in topo_data.get('edge_list', []):
        if edge.get('link_type') == 'PEER2PEER' and edge.get('net_layer') == 0:
            local_a = edge.get('local_a')
            local_b = edge.get('local_b')
            for port in edge.get('local_a_ports', []):
                port_conn_map[(local_a, port)] = local_b
            for port in edge.get('local_b_ports', []):
                port_conn_map[(local_b, port)] = local_a

    return port_conn_map


def transform_addr(addr_str):
    if addr_str.startswith('0x') or addr_str.startswith('0X'):
        return addr_str[2:]
    return addr_str


def build_rank_entry(sp_id, srv_id, local_id, rootinfo_data, device_id, rank_id,
                     comm_domain_local_ids, port_conn_map):
    rank_entry = None
    for rank in rootinfo_data.get('rank_list', []):
        if rank.get('local_id') == local_id:
            rank_entry = rank
            break

    if rank_entry is None:
        return None

    level_list = []

    levels_by_layer = {}
    for level in rank_entry.get('level_list', []):
        net_layer = level.get('net_layer', -1)
        levels_by_layer[net_layer] = level

    for net_layer in sorted(levels_by_layer.keys()):
        if net_layer > 1:
            continue

        level_data = levels_by_layer[net_layer]
        rank_addr_list = level_data.get('rank_addr_list', [])

        if net_layer == 0:
            filtered_addrs = []
            for addr_entry in rank_addr_list:
                ports = addr_entry.get('ports', [])
                should_include = False
                if comm_domain_local_ids is None:
                    should_include = True
                else:
                    for port in ports:
                        connected_device = port_conn_map.get((local_id, port))
                        if connected_device is not None and connected_device in comm_domain_local_ids:
                            should_include = True
                            break

                if should_include:
                    filtered_addrs.append(addr_entry)

            if not filtered_addrs:
                continue

            new_rank_addr_list = []
            for addr_entry in filtered_addrs:
                new_addr = {
                    'addr': transform_addr(addr_entry.get('addr', '')),
                    'addr_type': 'EID',
                    'plane_id': 'planeA',
                    'ports': addr_entry.get('ports', [])
                }
                new_rank_addr_list.append(new_addr)

            new_level = {
                'net_addr': '',
                'net_instance_id': f'superPod{sp_id}_rack{srv_id}',
                'net_layer': net_layer,
                'net_type': 'TOPO_FILE_DESC',
                'rank_addr_list': new_rank_addr_list
            }
            level_list.append(new_level)
        else:
            new_rank_addr_list = []
            for addr_entry in rank_addr_list:
                new_addr = {
                    'addr': transform_addr(addr_entry.get('addr', '')),
                    'addr_type': 'EID',
                    'plane_id': 'plane0',
                    'ports': addr_entry.get('ports', [])
                }
                new_rank_addr_list.append(new_addr)

            new_level = {
                'net_addr': '',
                'net_instance_id': 'az0',
                'net_layer': net_layer,
                'net_type': 'CLOS',
                'rank_addr_list': new_rank_addr_list
            }
            level_list.append(new_level)

    return {
        'device_id': device_id,
        'level_list': level_list,
        'local_id': local_id,
        'rank_id': rank_id
    }


# ============================================================
# Step A: 扫描集群组网目录
# ============================================================
print("[信息] Step A: 扫描集群组网目录...")

sp_dirs = scan_cluster_dirs(CLUSTER_DIR)

total_servers = sum(len(srvs) for srvs in sp_dirs.values())
print(f"  发现 {len(sp_dirs)} 个超节点, {total_servers} 个server")

for sp_id in sorted(sp_dirs.keys()):
    srv_ids = sorted(sp_dirs[sp_id].keys())
    print(f"  superpod{sp_id}: server {srv_ids}")

print("")

# ============================================================
# Step B: 确定device列表
# ============================================================
print("[信息] Step B: 确定device列表...")

is_operator_mode = bool(TOPO_META_YAML)

if is_operator_mode:
    soc_version, meta_info, device_specs = parse_topo_meta(TOPO_META_YAML)
    print(f"  模式: 算子Ranktable")
    print(f"  soc_version: {soc_version}")
    print(f"  meta: podNum={meta_info.get('podNum', 0)}, serNum={meta_info.get('serNum', 0)}, rankNum={meta_info.get('rankNum', 0)}")
    print(f"  指定device数: {len(device_specs)}")
    for spec in device_specs:
        print(f"    pod{spec['pod_id']}/server{spec['server_id']}/local{spec['local_id']}")
else:
    device_specs = []
    for sp_id in sorted(sp_dirs.keys()):
        for srv_id in sorted(sp_dirs[sp_id].keys()):
            rootinfo_path = sp_dirs[sp_id][srv_id]['rootinfo']
            with open(rootinfo_path, 'r') as f:
                rootinfo_data = json.load(f)
            for rank in rootinfo_data.get('rank_list', []):
                device_specs.append({
                    'pod_id': sp_id,
                    'server_id': srv_id,
                    'local_id': rank.get('local_id', 0)
                })
    print(f"  模式: 集群全局Ranktable")
    print(f"  全部device数: {len(device_specs)}")

print("")

# ============================================================
# Step C: 构建通信域local_id集合和端口连接映射
# ============================================================
print("[信息] Step C: 构建通信域映射...")

comm_domain_by_server = {}
if is_operator_mode:
    for spec in device_specs:
        key = (spec['pod_id'], spec['server_id'])
        if key not in comm_domain_by_server:
            comm_domain_by_server[key] = set()
        comm_domain_by_server[key].add(spec['local_id'])
    for key in sorted(comm_domain_by_server.keys()):
        sp_id, srv_id = key
        print(f"  pod{sp_id}/server{srv_id} 通信域local_ids: {sorted(comm_domain_by_server[key])}")
else:
    print(f"  全局模式: 保留所有portGroup")

topo_cache = {}
port_conn_map_cache = {}
for sp_id in sorted(sp_dirs.keys()):
    for srv_id in sorted(sp_dirs[sp_id].keys()):
        srv_info = sp_dirs[sp_id][srv_id]
        server_dir = srv_info['server_dir']
        if server_dir not in port_conn_map_cache:
            port_conn_map_cache[server_dir] = read_topo_json(server_dir)

print("")

# ============================================================
# Step D: 读取rootinfo，构建rank_list
# ============================================================
print("[信息] Step D: 读取rootinfo，构建rank_list...")

rootinfo_cache = {}

rank_list = []
global_device_id = 0
global_rank_id = 0

for spec in device_specs:
    sp_id = spec['pod_id']
    srv_id = spec['server_id']
    local_id = spec['local_id']

    if sp_id not in sp_dirs or srv_id not in sp_dirs[sp_id]:
        print(f"  [警告] superpod{sp_id}/server{srv_id} 不存在，跳过 local_id={local_id}")
        continue

    srv_info = sp_dirs[sp_id][srv_id]
    rootinfo_path = srv_info['rootinfo']
    server_dir = srv_info['server_dir']

    if rootinfo_path not in rootinfo_cache:
        with open(rootinfo_path, 'r') as f:
            rootinfo_cache[rootinfo_path] = json.load(f)

    rootinfo_data = rootinfo_cache[rootinfo_path]
    port_conn_map = port_conn_map_cache.get(server_dir, {})

    if is_operator_mode:
        comm_domain_local_ids = comm_domain_by_server.get((sp_id, srv_id), set())
    else:
        comm_domain_local_ids = None

    rank_entry = build_rank_entry(sp_id, srv_id, local_id, rootinfo_data,
                                  global_device_id, global_rank_id,
                                  comm_domain_local_ids, port_conn_map)
    if rank_entry is None:
        print(f"  [警告] superpod{sp_id}/server{srv_id} 中未找到 local_id={local_id}")
        continue

    rank_list.append(rank_entry)
    global_device_id += 1
    global_rank_id += 1

print(f"  成功构建 {len(rank_list)} 个rank条目")

print("")

# ============================================================
# Step E: 生成ranktable.json
# ============================================================
print("[信息] Step E: 生成ranktable.json...")

ranktable = {
    'rank_count': len(rank_list),
    'rank_list': rank_list,
    'version': '2.0'
}

if TOPO_META_YAML:
    yaml_basename = os.path.basename(TOPO_META_YAML)
    yaml_name_no_ext = os.path.splitext(yaml_basename)[0]
    output_filename = f'ranktable_{yaml_name_no_ext}.json'
else:
    output_filename = 'ranktable.json'

output_path = os.path.join(OUTPUT_DIR, output_filename)

with open(output_path, 'w') as f:
    json.dump(ranktable, f, indent=4, ensure_ascii=False)

print(f"  [成功] 生成: {output_path}")
print(f"         rank_count: {len(rank_list)}")
print(f"         version: 2.0")

for i, rank in enumerate(rank_list):
    levels_info = []
    for level in rank['level_list']:
        addr_count = len(level['rank_addr_list'])
        levels_info.append(f"L{level['net_layer']}({level['net_type']},{addr_count}addr)")
    print(f"         [{i}] device_id={rank['device_id']}, local_id={rank['local_id']}, rank_id={rank['rank_id']}, levels=[{', '.join(levels_info)}]")

PYTHON_SCRIPT

echo ""
success_msg "Ranktable文件生成完成！"

if [[ -n "$TOPO_META_YAML" ]]; then
    yaml_basename=$(basename "$TOPO_META_YAML")
    yaml_name_no_ext="${yaml_basename%.*}"
    echo "输出文件: ${OUTPUT_DIR}/ranktable_${yaml_name_no_ext}.json"
else
    echo "输出文件: ${OUTPUT_DIR}/ranktable.json"
fi
