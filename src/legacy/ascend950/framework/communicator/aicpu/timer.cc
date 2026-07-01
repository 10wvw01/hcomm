#include "timer.h"
#ifdef CCL_KERNEL_AICPU
HcclTimerAICPU::startTrack = false;
HcclTimerAICPU::timerCounter = 0;
HcclTimerAICPU::timerEntries;
#endif