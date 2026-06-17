/*
 * net_adapt_stub.c — libnet_adapt.so 桩 (UB/UDMA 设备侧网络适配器驱动占位)
 *
 * 背景: 设备 PROTOCOL_UDMA 初始化时 RsCtxApiInit→RsNetApiInit 会 dlopen("libnet_adapt.so")
 * 并解析 7 个 net_adapt 符号 (dl_net_function.c)。ST 仿真环境无真实网卡适配驱动,
 * 用占位实现使 dlopen/符号解析通过; UB 数据面收发由 urma.c 桩的共享内存环形队列承载,
 * 不依赖本桩的真实网络能力。
 *
 * 实现策略:
 *  - init/uninit/free*: no-op 返回成功。
 *  - alloc_jfc_id/alloc_jetty_id: 分配单调递增占位 id (仅在非 URMA_NORMAL 模式被调用,
 *    URMA_NORMAL 走约定 jettyId=1000+phyid, 不经此分配)。
 *  - get_cqe_base_addr: 返回非零占位地址 (rs_ub_jfc.c 校验 cqeBaseAddrVa != 0)。
 */

#include <stdint.h>
#include <stddef.h>

static unsigned int g_net_adapt_id_counter = 0x7000; /* 占位 id 起点, 避开约定 jettyId 区段 */

int net_adapt_init(void)
{
    return 0;
}

void net_adapt_uninit(void)
{
}

int net_alloc_jfc_id(const char *udev_name, unsigned int jfc_mode, unsigned int *jfc_id)
{
    (void)udev_name;
    (void)jfc_mode;
    if (jfc_id == NULL) {
        return -1;
    }
    *jfc_id = ++g_net_adapt_id_counter;
    return 0;
}

int net_free_jfc_id(const char *udev_name, unsigned int jfc_mode, unsigned int jfc_id)
{
    (void)udev_name;
    (void)jfc_mode;
    (void)jfc_id;
    return 0;
}

int net_alloc_jetty_id(const char *udev_name, unsigned int jetty_mode, unsigned int *jetty_id)
{
    (void)udev_name;
    (void)jetty_mode;
    if (jetty_id == NULL) {
        return -1;
    }
    *jetty_id = ++g_net_adapt_id_counter;
    return 0;
}

int net_free_jetty_id(const char *udev_name, unsigned int jetty_mode, unsigned int jetty_id)
{
    (void)udev_name;
    (void)jetty_mode;
    (void)jetty_id;
    return 0;
}

unsigned long long net_get_cqe_base_addr(unsigned int die_id)
{
    (void)die_id;
    /* 非零占位 CQE 基址, 满足 rs_ub_jfc.c 校验 cqeBaseAddrVa != 0 */
    return 0x10000000ULL;
}
