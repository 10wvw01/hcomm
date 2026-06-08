/*
 * Shadow header for rs_inner.h — LLT time constant override.
 * See shadow/ra_rs_comm.h for mechanism explanation.
 */
#ifndef SHADOW_RS_INNER_H
#define SHADOW_RS_INNER_H

#include_next "rs_inner.h"

#undef RS_USLEEP_TIME
#define RS_USLEEP_TIME 1000

#undef RS_TRY_TIME
#define RS_TRY_TIME 5000

#endif
