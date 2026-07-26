#ifndef __MOCKCPP_JMP_CODE_AARCH64_FIXED_H__
#define __MOCKCPP_JMP_CODE_AARCH64_FIXED_H__
#include <stdint.h>
#include <sys/ioctl.h>
#define JMP_CODE_SIZE 16
const unsigned char jmpCodeTemplate[] = { 0x50, 0x00, 0x00, 0x58, 0x00, 0x02, 0x1f, 0xd6, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
#define SET_JMP_CODE(base, from, to) do { \
  *(unsigned int*)((base)+0) = 0x58000050u; \
  *(unsigned int*)((base)+4) = 0xd61f0200u; \
  *(uintptr_t*)((base)+8) = (uintptr_t)(to); \
} while(0)
struct l2cache_addr_range { uintptr_t start; uintptr_t end; };
#define ADDR_ALIGN_UP(addr) ((((addr)+((4096)-1))&(~((4096)-1)))&0x00000000ffffffff)
#define ADDR_ALIGN_DOWN(addr) (((addr)&(~((4096)-1)))&0x00000000ffffffff)
#define FLUSH_CACHE(from, length) do { \
  struct l2cache_addr_range usr_data; \
  usr_data.start = ADDR_ALIGN_DOWN((unsigned long long)from); \
  usr_data.end = ADDR_ALIGN_UP((unsigned long long)from) + length; \
  __clear_cache((void*)usr_data.start, (void*)usr_data.end); \
} while(0)
#endif
