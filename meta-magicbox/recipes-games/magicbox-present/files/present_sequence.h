/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef MAGICBOX_PRESENT_SEQUENCE_H
#define MAGICBOX_PRESENT_SEQUENCE_H
#include "present_protocol.h"
/* Sequence zero is a valid game frame after uint32 wrap. Control surface
 * changes are identified explicitly, never by stealing a sequence value. */
static inline int mb_present_count_frame(struct mb_present_status *status,
                                        __u32 sequence,int is_frame)
{
 if(!is_frame)return 0;
 ++status->presented;status->last_sequence=sequence;return 1;
}
#endif
