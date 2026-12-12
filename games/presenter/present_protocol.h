#ifndef MAGICBOX_PRESENT_PROTOCOL_H
#define MAGICBOX_PRESENT_PROTOCOL_H
#include <linux/types.h>
#include <linux/ioctl.h>
#define MB_PRESENT_VERSION 2
/* Advertised in input.reserved[0]; source-writer CPU in blit.reserved[1]. */
#define MB_PRESENT_CPU1_INPUT 4u
/* The client may prepare the next source after the previous GPU fence. */
#define MB_PRESENT_UPLOAD_AHEAD 8u
/* Set after the first overlapped upload creates a third scanout surface. */
#define MB_PRESENT_TRIPLE_ACTIVE 16u
/* Advertised in input.reserved[0], requested in blit.reserved[0]. */
#define MB_PRESENT_PORTRAIT_VIEWPORT 1u
/* Session flag returned in mb_present_input.reserved[0]. */
#define MB_PRESENT_SCANLINES_ACTIVE 2u
/* Packed rows of 160 left and 160 right opaque XRGB8888 pixels. */
#define MB_PRESENT_BEZEL_STRIP 160u
#define MB_PRESENT_PORTRAIT_BEZEL_STRIP 370u
#define MB_PRESENT_BEZEL_ROWS 720u
#define MB_PRESENT_BEZEL_BYTES (2u * MB_PRESENT_BEZEL_STRIP * MB_PRESENT_BEZEL_ROWS * 4u)
#define MB_PRESENT_PORTRAIT_BEZEL_BYTES (2u * MB_PRESENT_PORTRAIT_BEZEL_STRIP * MB_PRESENT_BEZEL_ROWS * 4u)
#define MB_PRESENT_BEZEL_LEASE_BYTES (133u * 65536u)
struct mb_present_bezel { __u64 pixels; };
#define MB_PRESENT_SCANLINE_WIDTH 15
#define MB_PRESENT_SCANLINE_HEIGHT 4
struct mb_present_scanlines {
 __u8 rgb[MB_PRESENT_SCANLINE_HEIGHT][MB_PRESENT_SCANLINE_WIDTH][3];
};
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
#define MB_PRESENT_ACK_BATCH 32u
struct mb_present_ack_times {
 __u32 first_sequence,count;
 struct { __u32 sec,nsec; } timestamp[MB_PRESENT_ACK_BATCH];
};
#define MB_PRESENT_START _IOWR('M',0x40,struct mb_present_start)
#define MB_PRESENT_FRAME _IOW('M',0x41,struct mb_present_frame)
#define MB_PRESENT_STATUS _IOR('M',0x42,struct mb_present_status)
#define MB_PRESENT_STOP _IO('M',0x43)
#define MB_PRESENT_INPUT _IOR('M',0x44,struct mb_present_input)
#define MB_PRESENT_BLIT _IOW('M',0x45,struct mb_present_blit)
#define MB_PRESENT_CONFIG _IOR('M',0x46,struct mb_present_start)
#define MB_PRESENT_INVALIDATE _IO('M',0x47)
#define MB_PRESENT_BEZEL _IOW('M',0x48,struct mb_present_bezel)
#define MB_PRESENT_BLIT_AHEAD _IOW('M',0x4c,struct mb_present_blit)
#define MB_PRESENT_DRAIN _IO('M',0x4d)
struct mb_present_snapshot { __u64 address; __u32 bytes,sequence; };
#define MB_PRESENT_SNAPSHOT _IOW('M',0x4e,struct mb_present_snapshot)
#define MB_PRESENT_ACK_TIMES _IOWR('M',0x4b,struct mb_present_ack_times)
#define MB_PRESENT_SCANLINES _IOW('M',0x49,struct mb_present_scanlines)
#define MB_PRESENT_PORTRAIT_BEZEL _IOW('M',0x4a,struct mb_present_bezel)
#define MB_PRESENT_SCART _IO('M',0x4f)
/* Wait before sampling the SD mode and acquiring the vendor surface. */
#define MB_PRESENT_SCART_TIMING _IO('M',0x50)
#define MB_PRESENT_TIMING_READY 0u
#define MB_PRESENT_TIMING_WAIT 1u
#define MB_PRESENT_TIMING_CANCEL 2u
/* Use PAL progressive timing for this SCART session. */
#define MB_PRESENT_SCART_240P _IO('M',0x51)
/* Draw the hardware-acknowledged frame rate for this game session. */
#define MB_PRESENT_FPS_OVERLAY _IO('M',0x52)
#define MB_PRESENT_INPUT_LAG_ACTIVE 32u
struct mb_present_lag_frame {
 __u64 first_ns,last_ns,sum_ns;
 __u32 sequence,count,remote_mask,reserved;
};
struct mb_present_lag_stats { __u32 count,minimum_us,average_us,maximum_us; };
#define MB_PRESENT_INPUT_LAG_OVERLAY _IO('M',0x53)
#define MB_PRESENT_INPUT_LAG_PRESS _IOW('M',0x54,__u32)
#define MB_PRESENT_INPUT_LAG_FRAME _IOW('M',0x55,struct mb_present_lag_frame)
#define MB_PRESENT_INPUT_LAG_STATS _IOR('M',0x56,struct mb_present_lag_stats)
/* Scalar pause state. Preserve completed samples and resume with a fresh FPS window. */
#define MB_PRESENT_FPS_PAUSE _IO('M',0x57)
#endif
