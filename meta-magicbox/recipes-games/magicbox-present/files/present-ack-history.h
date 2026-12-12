/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef MAGICBOX_PRESENT_ACK_HISTORY_H
#define MAGICBOX_PRESENT_ACK_HISTORY_H

#include <linux/types.h>

enum { MB_ACK_HISTORY_CAPACITY = 256 };

/* The presenter guards this ring with the same lock as its ACK counters. */
struct mb_ack_history {
    __s64 timestamp[MB_ACK_HISTORY_CAPACITY];
    __u32 saved;
};

static inline void mb_ack_history_record(struct mb_ack_history *history, __u32 sequence, __s64 ns)
{
    history->timestamp[sequence & (MB_ACK_HISTORY_CAPACITY - 1)] = ns;
    if (history->saved < MB_ACK_HISTORY_CAPACITY)
        ++history->saved;
}

static inline int mb_ack_history_read(const struct mb_ack_history *history, __u32 last,
                                      __u32 first, __u32 count, __s64 *out)
{
    /* Subtraction and index arithmetic intentionally wrap at sequence zero. */
    __u32 i, distance = last - first;
    if (distance >= history->saved || !count || count > distance + 1)
        return 0;
    for (i = 0; i < count; ++i)
        out[i] = history->timestamp[(first + i) & (MB_ACK_HISTORY_CAPACITY - 1)];
    return 1;
}

#endif
