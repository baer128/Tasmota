// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef TMOTOR_STREAM_REPORT_H
#define TMOTOR_STREAM_REPORT_H
#include <stdint.h>
namespace tmotor {
// Latched only after RMT and producer are stopped. Never a live ISR snapshot.
struct StreamReport {
  bool valid=false, produced=false;
  uint32_t cause=0, planned=0, prepared=0, queued=0, calls=0, yields=0;
  uint32_t max_encode_us=0,max_fill_us=0,prefill_us=0,evaluations=0,min_queue=0,copy_state=0,copy_count=0;
};
inline const char* streamCause(uint32_t cause) {
  switch(cause) {
    case 0:return "None";
    case 1:return "ProducerEmpty";
    case 2:return "RefillDeadline";
    case 3:return "CopyNoProgress";
    case 4:return "PlanCountMismatch";
    default:return "Unknown";
  }
}
}
#endif
