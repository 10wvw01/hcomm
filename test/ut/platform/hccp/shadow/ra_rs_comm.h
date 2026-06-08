/*
 * Shadow header for ra_rs_comm.h — LLT time constant override.
 *
 * Mechanism: #include_next loads the original header first (production values),
 * then we #undef + #define to inject accelerated test values.
 * This ensures the override takes effect AFTER the source header's #define,
 * unlike -include which runs BEFORE and gets overwritten.
 *
 * Only affects UT builds (shadow/ is in UT include path only).
 * Production code never sees this file.
 */
#ifndef SHADOW_RA_RS_COMM_H
#define SHADOW_RA_RS_COMM_H

#include_next "ra_rs_comm.h"

#undef RA_THREAD_TRY_TIME
#define RA_THREAD_TRY_TIME 5000

#undef RA_THREAD_SLEEP_TIME
#define RA_THREAD_SLEEP_TIME 100

#undef HDC_USLEEP_TIME
#define HDC_USLEEP_TIME 1000

#endif
