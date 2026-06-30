#include "timer.h"
#ifdef CCL_KERNEL_AICPU
    static HcclTimerDumperAICPU g_TimerDumper_aicpu;
#endif