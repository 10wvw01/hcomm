#include <sys/epoll.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <dlfcn.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <ifaddrs.h>
#include "securec.h"
#include "dl_hal_function.h"
#include "hccp.h"
#include "ra_client_host.h"
#include "ra.h"
#include "ra_init.h"
#include "ra_rdma.h"
#include "ra_hdc.h"
#include "ra_hdc_rdma_notify.h"
#include "ra_hdc_rdma.h"
#include "ra_hdc_socket.h"
#include "ra_peer.h"
#include "ra_peer_socket.h"
#include "ra_rs_comm.h"
#include "ra_rs_err.h"

__attribute__((constructor))
static void mock_init(void) {
    // printf("\n");
    // printf(" ====================================== \n");
    // printf("  MOCK LIBRARY LOADED SUCCESSFULLY!       \n");
    // printf("  PID: %d                                    \n", getpid());
    // printf(" ====================================== \n");
    // printf("\n");
    // fflush(stdout);
}

int RsGetIfaddrsV2(struct InterfaceInfo interfaceInfos[], unsigned int *num,unsigned int phyId, bool isAll)
{
    /* ★host_id_ip (3D 纠正 a1 旧改 127.{phyId}.0.1): 按 (host_id=0, hostphyid=phyId, iface) 派生
     * 127.{host_id=0}.{hostphyid=phyId}.{iface} = 127.0.{phyId}.{iface}, 返回该 (host,device) 全部
     * iface 条目 (iface 0/1/2, num=3) 最稳 — RaRdevInitCheckIp(OFFLINE) 校验 localIp∈列表, 无论用例
     * 取哪个 iface 均命中。interface_id 固定序号: RaSocket 控制面=0, h2d PCIe=1, RoCE-RDMA=2。
     * 127/8 整段走 lo 默认路由, 任意 127.x.y.z 可 bind/connect/accept, 无需 ip addr add/特权/加接口。
     * 原焊死 16777343(=htonl(127.0.0.1)) 致所有 phyid 同 IP="只能环回"+端口冲突根因。
     * 缓冲安全: 调用方 RaRsGetIfaddrsV2 传 txData.interfaceInfos[MAX_INTERFACE_NUM=8]; host 端因
     * 设备未注册 RA_RS_GET_IFNUM → RaRdevInitCheckIp 走 goto get_addrs num=MAX_INTERFACE_NUM=8 calloc。
     * 此函数仅服务 OFFLINE(nicPosition=1) RaRdevInitCheckIp 校验; PEER_ONLINE(host-RoCE) 走
     * RsPeerGetIfaddrs mock (见下)。phyId=0 → 127.0.0.{iface} 网段地址不可绑边界 (本工程 hostphyid∈{1,5} 安全)。 */
    *num = 3;
    for (unsigned int iface = 0; iface < 3; iface++) {
        interfaceInfos[iface].family = AF_INET;
        /* 127.0.{phyId}.{iface} = (127<<24)|(0<<16)|(phyId<<8)|(iface) */
        interfaceInfos[iface].ifaddr.ip.addr.s_addr = htonl((127u << 24) | ((uint32_t)phyId << 8) | iface);
        char ifname[MAX_INTERFACE_NAME_LEN] = {0};
        snprintf(ifname, sizeof(ifname), "eth%u", iface);
        strcpy(interfaceInfos[iface].ifname, ifname);
        interfaceInfos[iface].scopeId = 0;
        interfaceInfos[iface].ifaddr.mask.s_addr = 0x000000FF;
    }
    return 0;
}

/* ★host_id_ip (A5 可行变体): getifaddrs mock — LD_PRELOAD 拦截 libc getifaddrs。
 * RsPeerGetIfaddrs(RaPeerGetIfaddrs 同 DSO 直接调用, intra-DSO 不可 interpose, 实测返回真实 172.18.0.1),
 * 故改拦更底层的 libc getifaddrs (cross-DSO 经 PLT 可 interpose)。gRsCb->ifaddrList(rs.c:430 由
 * getifaddrs 填)是 PEER_ONLINE(host-RoCE) RaRdevInitCheckIp 的数据源; 真实 getifaddrs 只枚举 lo/eth0
 * (127.0.0.1/172.18.0.1), 不含 3D 127.0.{phyid}.2 → localIp 校验 -EINVALIDIP(328008) 回归。
 * 解法: 调真实 getifaddrs 取真实接口 (保留, 不影响 device type 检测), 链表尾追加 ST 3D 环回条目
 * 127.0.{1,5}.{0,1,2} (当前 RunTests{1,5} 两卡 × iface 0/1/2), 使 ifaddrList 含 127.0.{phyid}.2。
 * OFFLINE 不读 ifaddrList (RaRdevInitCheckIp 走 goto num=MAX_INTERFACE_NUM + gSocketOps.getIfaddrsV2 mock),
 * 故追加条目不影响 OFFLINE 用例。freeifaddrs(glibc free)对 calloc 节点同样有效。 */
int getifaddrs(struct ifaddrs **ifap)
{
    static int (*real_getifaddrs)(struct ifaddrs **) = NULL;
    if (!real_getifaddrs) {
        real_getifaddrs = (int (*)(struct ifaddrs **))dlsym(RTLD_NEXT, "getifaddrs");
    }
    int ret = real_getifaddrs ? real_getifaddrs(ifap) : -1;
    if (ret != 0 || ifap == NULL || *ifap == NULL) {
        return ret;
    }
    /* 走到链表尾 */
    struct ifaddrs *tail = *ifap;
    while (tail->ifa_next != NULL) {
        tail = tail->ifa_next;
    }
    /* 追加 2 卡 × 3 iface = 6 个 ST 3D 环回条目 (127.0.{phyid}.{iface}) */
    static const unsigned int stPhyIds[2] = {1, 5};   /* 当前 RunTests({1,5}) */
    for (int p = 0; p < 2; p++) {
        for (unsigned int iface = 0; iface < 3; iface++) {
            struct ifaddrs *node = (struct ifaddrs *)calloc(1, sizeof(struct ifaddrs));
            struct sockaddr_in *sa = (struct sockaddr_in *)calloc(1, sizeof(struct sockaddr_in));
            struct sockaddr_in *mask = (struct sockaddr_in *)calloc(1, sizeof(struct sockaddr_in));
            char *name = (char *)calloc(1, 16);
            if (node == NULL || sa == NULL || mask == NULL || name == NULL) {
                return ret;   /* OOM: 保留真实列表, 不追加 */
            }
            sa->sin_family = AF_INET;
            sa->sin_addr.s_addr = htonl((127u << 24) | ((uint32_t)stPhyIds[p] << 8) | iface);
            mask->sin_family = AF_INET;
            mask->sin_addr.s_addr = htonl(0xFF000000u);   /* /8 */
            snprintf(name, 16, "st%u_%u", stPhyIds[p], iface);
            node->ifa_name = name;
            node->ifa_addr = (struct sockaddr *)sa;
            node->ifa_netmask = (struct sockaddr *)mask;
            node->ifa_flags = (unsigned int)(IFF_UP | IFF_RUNNING);
            node->ifa_next = NULL;
            tail->ifa_next = node;
            tail = node;
        }
    }
    return ret;
}
