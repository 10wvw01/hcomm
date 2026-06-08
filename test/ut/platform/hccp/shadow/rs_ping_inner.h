/*
 * Shadow header for rs_ping_inner.h — LLT time constant override.
 * See shadow/ra_rs_comm.h for mechanism explanation.
 */
#ifndef SHADOW_RS_PING_INNER_H
#define SHADOW_RS_PING_INNER_H

#include_next "rs_ping_inner.h"

#undef RS_PING_PERIOD_TIME_USEC
#define RS_PING_PERIOD_TIME_USEC 1000

#endif
