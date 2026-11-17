#ifndef MAGICBOX_PRESENT_PROTOCOL_H
#define MAGICBOX_PRESENT_PROTOCOL_H
#include <linux/types.h>
#include <linux/ioctl.h>
#define MB_PRESENT_VERSION 2
struct mb_present_start {
 __u32 version,width,height,target_format;
 __u32 offset[2],pitch,span,output_width,output_height,lease_offset,lease_bytes;
};
struct mb_present_frame { __u32 slot,sequence,reserved[2]; };
struct mb_present_input { __u32 offset,pitch,palette_offset,width,height,reserved[3]; };
struct mb_present_blit { __u32 slot,sequence,width,height,format,reserved[3]; };
struct mb_present_status {
 __u32 version,active,submitted,presented,last_sequence,front,pending;
 __u32 unexpected_acks,bad_context,vsync_events;
 __u32 first_sec,first_nsec,last_sec,last_nsec,min_interval_us,max_interval_us;
 __u32 original_format,target_format,width,height;
};
#define MB_PRESENT_START _IOWR('M',0x40,struct mb_present_start)
#define MB_PRESENT_FRAME _IOW('M',0x41,struct mb_present_frame)
#define MB_PRESENT_STATUS _IOR('M',0x42,struct mb_present_status)
#define MB_PRESENT_STOP _IO('M',0x43)
#define MB_PRESENT_INPUT _IOR('M',0x44,struct mb_present_input)
#define MB_PRESENT_BLIT _IOW('M',0x45,struct mb_present_blit)
#define MB_PRESENT_CONFIG _IOR('M',0x46,struct mb_present_start)
#define MB_PRESENT_INVALIDATE _IO('M',0x47)
#endif
