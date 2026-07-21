#ifndef HCCL_TIMER_H
#define HCCL_TIMER_H
#include <string>
#include <vector>
#include <sys/time.h> /* 获取时间 */
#include "log.h"

// #ifdef CCL_KERNEL_AICPU

// /*================= 性能打点 ===================*/
// struct TimerEntryAICPU {
//     uint64_t startTime;
//     uint64_t endTime;
//     uint32_t timerLevel;
//     std::string name;
 
//     TimerEntryAICPU(uint64_t startTime, uint32_t timerLevel, const std::string &name) :
//         startTime(startTime), timerLevel(timerLevel), name(name) {
//     }
 
//     void PrintLog()
//     {
//         uint64_t elapsedNano = endTime - startTime;
//         HCCL_ERROR("TIMER: Level: %lu, Timer: %s, Start: %llu, End: %llu, Duration: %zu ns",
//             timerLevel, name.c_str(), startTime, endTime, elapsedNano);
//     }
// };

// class HcclTimerEntriesAICPU {
// public:
//     std::vector<TimerEntryAICPU> timerEntries;

//     HcclTimerEntriesAICPU() {
//         timerEntries.reserve(20000);
//     };
//     ~HcclTimerEntriesAICPU() {
//         HCCL_ERROR("~HcclTimerEntriesAICPU: timerEntries.size=%d", timerEntries.size());
//         for (auto &entry : timerEntries) {
//             entry.PrintLog();
//         }
//         timerEntries.clear();
//     }

//     std::vector<TimerEntryAICPU>& GetTimerEntries() {
//         return timerEntries;
//     }

//     void DumpTimerEntries() {
//         HCCL_ERROR("DumpTimerEntries: timerEntries.size=%d", timerEntries.size());
//         for (auto &entry : timerEntries) {
//             entry.PrintLog();
//         }
//         timerEntries.clear();
//     }
// };
 
// class HcclTimerAICPU {
//   public:
//     static bool startTrack;
//     static uint64_t timerCounter;
//     static HcclTimerEntriesAICPU timerEntries;

//     uint64_t GetCurAicpuTimestamp()
//     {
//         struct timespec timestamp;
//         (void)clock_gettime(1, &timestamp);
//         return static_cast<uint64_t>((timestamp.tv_sec * 1000000000U) + (timestamp.tv_nsec));
//     }

//     explicit HcclTimerAICPU(const std::string &name)
//     {
//         if (!startTrack) {
//             return;
//         }
//         timerCounter++;
//         timerIdx = timerEntries.GetTimerEntries().size();
//         timerEntries.GetTimerEntries().emplace_back(GetCurAicpuTimestamp(), timerCounter, name);
//     }
 
//     ~HcclTimerAICPU()
//     {
//         if (startTrack && timerIdx < timerEntries.GetTimerEntries().size()) {
//             timerEntries.GetTimerEntries()[timerIdx].endTime = GetCurAicpuTimestamp();
//             timerCounter--;
//         }
//     }
 
//   private:
//     size_t timerIdx = 0;
// };

// #define CURRENT_FUNCTION_LOCATION_AICPU std::string(__FILE__) + ":" + std::string(__func__)
// #define MY_TIMER2_AICPU(name, counter) HcclTimerAICPU myTimer##counter(name)
// #define MY_TIMER1_AICPU(name, counter) MY_TIMER2_AICPU(name, counter)
// #define MY_TIMER_AICPU(name) MY_TIMER1_AICPU(name, __COUNTER__)
// #define FUNCTION_TRACE_COUNTER2_AICPU(counter) HcclTimerAICPU timer##counter(CURRENT_FUNCTION_LOCATION_AICPU)
// #define FUNCTION_TRACE_COUNTER_AICPU(counter) FUNCTION_TRACE_COUNTER2_AICPU(counter)
// #define FUNCTION_TRACE_AICPU FUNCTION_TRACE_COUNTER_AICPU(__COUNTER__)

// #endif
#endif // HCCL_TIMER_H