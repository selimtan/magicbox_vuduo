/* Original Vu+ Duo NEXUS two-buffer presenter, GPL-2.0-only. */
#include <linux/module.h>
#include <linux/init.h>
#include <linux/fb.h>
#include <linux/fs.h>
#include <linux/err.h>
#include <linux/kallsyms.h>
#include <linux/string.h>
#include <linux/delay.h>
#include <linux/ktime.h>
#include <linux/rcupdate.h>
#include <linux/atomic.h>
#include <linux/completion.h>
#include <linux/miscdevice.h>
#include <linux/uaccess.h>
#include <linux/vmalloc.h>
#include <linux/mutex.h>
#include <linux/spinlock.h>
#include <linux/wait.h>
#include <linux/math64.h>
#include <linux/sort.h>
#include <linux/workqueue.h>
#include <linux/smp.h>
#include <asm/cacheflush.h>
#include "present_protocol.h"
#include "present_sequence.h"
#include "present-ack-history.h"
#include "scanlines.h"

typedef void (*getter_t)(void *,void *);
typedef int (*setter_t)(void *,const void *);
typedef void (*default_t)(void *);
typedef void *(*create_t)(const void *);
typedef void (*destroy_t)(void *);
typedef void (*format_t)(unsigned,void *);
static getter_t get_display,get_graphics,get_memory;
static setter_t set_display,set_graphics,set_framebuffer;
#include "scart-240p.h"
static default_t default_surface;
static create_t create_surface;
static destroy_t destroy_surface;
static format_t get_format;
static int (*get_using_surface)(void *,u32 *);
static default_t default_blit;
static setter_t gpu_blit,gpu_checkpoint;
static getter_t get_gpu_settings;
static int (*bkni_wait)(void *,unsigned,const char *,int);
static void (*acquire_fb_mutex)(void *,const char *,int);
static void (*release_fb_mutex)(void *,const char *,int);
static void *gpu,*gpu_event,*fb_mutex,*input_surfaces[4];
static struct mb_present_input input_configuration;
static u32 backup_bytes;
static bool gpu_pending;
static u32 *bezel_pixels;
static unsigned bezel_strip;
static u32 game_width,game_height;
static unsigned output_left;
static bool scanlines_enabled,scanlines_gpu;
static bool scart_requested,scart_240p_requested;
static struct scart_240p scart_mode;
static unsigned scart_timing;
static DECLARE_WAIT_QUEUE_HEAD(scart_timing_wait);
static struct mb_scanline_filter scanlines;
#define MB_SCANOUT_SURFACES 3
static void *scanline_surfaces[MB_SCANOUT_SURFACES][MB_PRESENT_SCANLINE_HEIGHT];
static u32 extra_address;
static bool tried_extra;
static unsigned scanout_cursor;
static DEFINE_MUTEX(control_lock);
static DEFINE_SPINLOCK(ack_lock);
static DECLARE_COMPLETION(ack_done);
static struct file *fb_file;
static struct fb_info *fb;
static void *display,*old_surface,*surfaces[MB_SCANOUT_SURFACES],*backup;
static u32 saved_display[12],saved_graphics[16];
static struct mb_present_start configuration;
static struct mb_present_status counters;
static s64 first_ns,last_ns;
static struct mb_ack_history ack_history;
enum {
 LABEL_HEIGHT = 22, LABEL_CELL = 12, LABEL_PADDING = 8,
 METRIC_MAX = 99999, METRIC_COUNT = 3,
 METRIC_TITLE_CELLS = sizeof("INPUT LAG ")-1,
 METRIC_NAME_CELLS = sizeof("MIN ")-1,
 METRIC_VALUE_CELLS = sizeof("9999.9")-1,
 METRIC_COLUMN_CELLS = METRIC_NAME_CELLS+METRIC_VALUE_CELLS+2,
 METRIC_CHARS = METRIC_TITLE_CELLS+METRIC_COUNT*METRIC_COLUMN_CELLS+3,
 METRIC_WIDTH = METRIC_CHARS*LABEL_CELL+LABEL_PADDING,
 LAG_PENDING = 64
};
#define LAG_WINDOW_NS (20ULL * NSEC_PER_SEC)
enum {
 METRIC_BACKGROUND = 0xff101418, METRIC_TEXT = 0xfff5f7fa,
 METRIC_RED = 0xffff6269, METRIC_YELLOW = 0xffffd451, METRIC_GREEN = 0xff65e08a
};
struct metric_style {
 const char *title,*unit;
 u32 values[METRIC_COUNT];
};
static const struct metric_style fps_style = {
 "FPS", "FPS", {METRIC_RED,METRIC_YELLOW,METRIC_GREEN}
};
static const struct metric_style lag_style = {
 "INPUT LAG", "MS", {METRIC_GREEN,METRIC_YELLOW,METRIC_RED}
};
static bool fps_overlay,lag_overlay;
static struct {
 s64 window_start;
 u64 measured_ns,measured_frames;
 u32 window_frames,samples,minimum,maximum,painted_samples;
 bool paused;
 u32 pixels[LABEL_HEIGHT][METRIC_WIDTH];
} fps;
static struct {
 u64 window_start_ns,window_sum_us,remote_ns[16];
 u32 count,minimum_us,maximum_us,average_us;
 u32 window_count,painted_count,painted_average_us;
 bool have_completed_window;
 struct mb_present_lag_frame pending[LAG_PENDING];
 u32 pixels[LABEL_HEIGHT][METRIC_WIDTH];
} lag;
static unsigned overlay_margin,overlay_top,overlay_height,overlay_scale;
static int opened,active,pending_slot=-1,front_slot=-1;
static u32 pending_sequence;
static bool pending_is_frame;
/* Serialised by control_lock. A callback may complete before the next command. */
static bool awaiting_ack;
static int awaiting_slot;
static u32 awaiting_sequence;
static bool pinned,mutated;
static int callback_token;
static char report[512]="idle";
static char diagnostic[512]="none";
module_param_string(report,report,sizeof(report),0444);
static unsigned scanline_input_abi=MB_PRESENT_CPU1_INPUT;
module_param(scanline_input_abi,uint,0444);
module_param_string(diagnostic,diagnostic,sizeof(diagnostic),0444);

static u32 frame_rate(u64 frames,u64 ns)
{
 return min_t(u64,METRIC_MAX,div64_u64(frames*10*NSEC_PER_SEC+ns/2,ns));
}

/* Only complete windows contribute to the session statistics. */
static void sample_fps(s64 ns,u32 frames)
{
 u64 elapsed;
 u32 n,rate;
 if(fps.paused)return;
 if(!fps.window_start){
  fps.window_start=ns;fps.window_frames=frames;
  return;
 }
 elapsed=ns-fps.window_start;
 if(elapsed<NSEC_PER_SEC)return;
 n=frames-fps.window_frames;
 rate=frame_rate(n,elapsed);
 if(!fps.samples||rate<fps.minimum)fps.minimum=rate;
 if(rate>fps.maximum)fps.maximum=rate;
 fps.measured_ns+=elapsed;
 fps.measured_frames+=n;
 ++fps.samples;
 fps.window_start=ns;fps.window_frames=frames;
}

/* Keep the last measured average through windows with no acknowledged presses. */
static void advance_lag_window(u64 ns)
{
 u64 elapsed;

 if(!lag.window_start_ns){
  lag.window_start_ns=ns;
  return;
 }
 elapsed=ns-lag.window_start_ns;
 if(elapsed<LAG_WINDOW_NS)return;
 if(lag.window_count){
  lag.average_us=div_u64(lag.window_sum_us,lag.window_count);
  lag.have_completed_window=true;
 }
 lag.window_sum_us=0;
 lag.window_count=0;
 lag.window_start_ns+=div64_u64(elapsed,LAG_WINDOW_NS)*LAG_WINDOW_NS;
}

/* The submitting emulator names the first emulated frame to see the press. */
static void acknowledge_input_lag(u32 sequence,u64 ns)
{
 struct mb_present_lag_frame *sample=&lag.pending[sequence&(LAG_PENDING-1)];
 u32 minimum,maximum;

 advance_lag_window(ns);
 if(!sample->count||sample->sequence!=sequence)return;
 if(ns>=sample->last_ns){
  minimum=div_u64(ns-sample->last_ns,1000);
  maximum=div_u64(ns-sample->first_ns,1000);
  if(!lag.count||minimum<lag.minimum_us)lag.minimum_us=minimum;
  if(maximum>lag.maximum_us)lag.maximum_us=maximum;
  lag.window_sum_us+=div_u64(ns*sample->count-sample->sum_ns,1000);
  lag.window_count+=sample->count;
  if(!lag.have_completed_window)
   lag.average_us=div_u64(lag.window_sum_us,lag.window_count);
  lag.count+=sample->count;
 }
 sample->count=0;
}

static void ack(void *context,int parameter)
{
 unsigned long flags;s64 ns=ktime_to_ns(ktime_get());
 spin_lock_irqsave(&ack_lock,flags);
 if(context!=&callback_token||parameter!=0x4d50){++counters.bad_context;goto done;}
 if(pending_slot<0){++counters.unexpected_acks;goto done;}
 front_slot=pending_slot;pending_slot=-1;
 if(mb_present_count_frame(&counters,pending_sequence,pending_is_frame)){
  u32 us=last_ns?(u32)div_s64(ns-last_ns,1000):0;
  if(!first_ns)first_ns=ns;
  if(us){
   if(!counters.min_interval_us||us<counters.min_interval_us)counters.min_interval_us=us;
   if(us>counters.max_interval_us)counters.max_interval_us=us;
  }
  last_ns=ns;
  mb_ack_history_record(&ack_history,pending_sequence,ns);
  if(fps_overlay)sample_fps(ns,counters.presented);
  if(lag_overlay)acknowledge_input_lag(pending_sequence,ns);
 }
 complete(&ack_done);
 done:spin_unlock_irqrestore(&ack_lock,flags);
}
static void vsync(void *context,int parameter)
{
 unsigned long flags;spin_lock_irqsave(&ack_lock,flags);
 if(context!=&callback_token||parameter!=0x4d51)++counters.bad_context;
 else ++counters.vsync_events;
 spin_unlock_irqrestore(&ack_lock,flags);
}
static int finish_surface(void)
{
 const int slot=awaiting_slot;
 const u32 sequence=awaiting_sequence;
 if(!awaiting_ack)return 0;
 if(!wait_for_completion_timeout(&ack_done,msecs_to_jiffies(600))){
  u32 *nexus=(u32 *)display,using=0;int q=-1;
  if(nexus[0x728/4])q=get_using_surface((void *)nexus[0x728/4],&using);
  snprintf(diagnostic,sizeof(diagnostic),
   "slot=%d sequence=%u vsyncs=%u unexpected=%u bad=%u source=%08x window=%08x pending=%08x framebuffer=%08x using=%08x query=%d callback_object=%08x",
   slot,sequence,counters.vsync_events,counters.unexpected_acks,counters.bad_context,
   nexus[0x728/4],nexus[0x72c/4],nexus[0x730/4],nexus[0x734/4],using,q,nexus[0x740/4]);
  return -ETIMEDOUT;
 }
 awaiting_ack=false;
 return 0;
}
static int show_surface(void *surface,int slot,u32 sequence,bool is_frame,bool defer_ack)
{
 unsigned long flags;int r;
 INIT_COMPLETION(ack_done);
 spin_lock_irqsave(&ack_lock,flags);
 pending_slot=slot;pending_sequence=sequence;pending_is_frame=is_frame;
 spin_unlock_irqrestore(&ack_lock,flags);
 r=set_framebuffer(display,surface);
 if(r)return -EIO;
 awaiting_ack=true;awaiting_slot=slot;awaiting_sequence=sequence;
 if(defer_ack)return 0;
 r=finish_surface();
 /* Keep the synchronous path's existing best-effort restore on failure. */
 awaiting_ack=false;
 return r;
}
static int wait_gpu(void)
{
 int r,event_result;
 if(!gpu_pending)return 0;
 r=gpu_checkpoint(gpu,NULL);
 if(!r){gpu_pending=false;return 0;}
 if(r!=0x01010002)return -EIO;
 // The BCM7335 context reports PENDING even for a successfully queued fence.
 // Its configured driver callback signals this event when all commands finish.
 event_result=bkni_wait(gpu_event,1500,"magicbox_present",5);
 if(!event_result){gpu_pending=false;return 0;}
 return -ETIMEDOUT;
}
static int viewport_mode;
static unsigned scanline_rows(unsigned y)
{
 return DIV_ROUND_UP(configuration.height-y,MB_PRESENT_SCANLINE_HEIGHT);
}
static int blit_scanlines(unsigned slot,unsigned left,unsigned width)
{
 unsigned y;int r;
 for(y=0;y<MB_PRESENT_SCANLINE_HEIGHT;++y){
  u32 settings[94];
  void *surface=scanline_surfaces[slot][y];
  if(!surface)continue;
  default_blit(settings);
  settings[0]=settings[6]=(u32)surface;
  settings[1]=settings[7]=left;
  settings[2]=settings[8]=(scanline_rows(y)<<16)|width;
  /* Enable the source 4x5 color matrix in the NEXUS blit settings.
   * The input and output alias the same rows, with a 1:1 rectangle. */
  settings[38]=1;settings[39]=MB_SCANLINE_MATRIX_SHIFT;
  settings[40]=settings[46]=settings[52]=MB_SCANLINE_MATRIX_GREY_191;
  settings[58]=1U<<MB_SCANLINE_MATRIX_SHIFT;
  r=gpu_blit(gpu,settings);
  if(r)return r;
 }
 return 0;
}
static void flush_game_input(void *data)
{
 const struct mb_present_blit *frame=data;
 dma_cache_wback_inv((unsigned long)fb->screen_base+input_configuration.offset,
   (frame->height-1)*2048+frame->width*(frame->format==3?1:frame->format==1?4:2));
 if(frame->format==3)dma_cache_wback_inv((unsigned long)fb->screen_base+input_configuration.palette_offset,1024);
}
static int flush_input_on_writer(const struct mb_present_blit *frame,unsigned cpu)
{
 if(cpu==raw_smp_processor_id()){
  flush_game_input((void *)frame);
  return 0;
 }
 return smp_call_function_single(cpu,flush_game_input,(void *)frame,1);
}
static bool prepare_extra_surface(void);

/* The chosen slot cannot become the front when the earlier callback runs. */
static int available_scanout(void)
{
 unsigned long flags;
 unsigned candidate;
 spin_lock_irqsave(&ack_lock,flags);
 do{
  candidate=scanout_cursor;
  scanout_cursor=(scanout_cursor+1)%MB_SCANOUT_SURFACES;
 }while(candidate==front_slot||candidate==pending_slot);
 spin_unlock_irqrestore(&ack_lock,flags);
 return candidate;
}
static void render_label(u32 *pixels,const char *label,const u32 *values)
{
 static const char symbols[]="0123456789.-FPSMINAVGXUTL";
 static const u8 glyphs[][7]={
  {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14}, {14,17,1,2,4,8,31},
  {30,1,1,14,1,1,30}, {2,6,10,18,31,2,2}, {31,16,16,30,1,1,30},
  {14,16,16,30,17,17,14}, {31,1,2,4,8,8,8}, {14,17,17,14,17,17,14},
  {14,17,17,15,1,1,14}, {0,0,0,0,0,0,4}, {0,0,0,14,0,0,0},
  {31,16,16,30,16,16,16}, {30,17,17,30,16,16,16}, {15,16,16,14,1,1,30},
  {17,27,21,21,17,17,17}, {14,4,4,4,4,4,14}, {17,25,21,19,17,17,17},
  {14,17,17,31,17,17,17}, {17,17,17,17,17,10,4}, {14,17,16,23,17,17,15},
  {17,17,10,4,10,17,17}, {17,17,17,17,17,17,14},
  {31,4,4,4,4,4,4}, {16,16,16,16,16,16,31},
 };
 unsigned row,column,i;

 for(row=0;row<overlay_height;++row)
  for(column=0;column<METRIC_WIDTH;++column)pixels[row*METRIC_WIDTH+column]=METRIC_BACKGROUND;
 for(i=0;label[i]&&15+LABEL_CELL*i<=METRIC_WIDTH;++i){
  const char *symbol=strchr(symbols,label[i]);
  u32 ink=METRIC_TEXT;
  if(!symbol)continue;
  if(values&&i>=METRIC_TITLE_CELLS){
   const unsigned cell=i-METRIC_TITLE_CELLS;
   const unsigned field=cell/METRIC_COLUMN_CELLS;
   const unsigned offset=cell%METRIC_COLUMN_CELLS;
   if(field<METRIC_COUNT&&offset>=METRIC_NAME_CELLS&&offset<METRIC_NAME_CELLS+METRIC_VALUE_CELLS)
    ink=values[field];
  }
  for(row=0;row<7*overlay_scale;++row){
   const u8 bits=glyphs[symbol-symbols][row/overlay_scale];
   u32 *pixel=pixels+(2*overlay_scale+row)*METRIC_WIDTH+5+LABEL_CELL*i;
   for(column=0;column<5;++column)
    if(bits&(16U>>column))pixel[2*column]=pixel[2*column+1]=ink;
  }
 }
}
static void render_metrics(u32 *pixels,const struct metric_style *style,
                           bool measured,u32 low,u32 mean,u32 high)
{
 char label[METRIC_CHARS+1];
 char minimum[METRIC_VALUE_CELLS+1]="--.-";
 char average[METRIC_VALUE_CELLS+1]="--.-";
 char maximum[METRIC_VALUE_CELLS+1]="--.-";
 if(measured){
  snprintf(minimum,sizeof(minimum),"%u.%u",low/10,low%10);
  snprintf(average,sizeof(average),"%u.%u",mean/10,mean%10);
  snprintf(maximum,sizeof(maximum),"%u.%u",high/10,high%10);
 }
 snprintf(label,sizeof(label),"%-*sMIN %-*s  AVG %-*s  MAX %-*s  %3s",
          (int)METRIC_TITLE_CELLS,style->title,(int)METRIC_VALUE_CELLS,minimum,
          (int)METRIC_VALUE_CELLS,average,(int)METRIC_VALUE_CELLS,maximum,style->unit);
 render_label(pixels,label,measured?style->values:NULL);
}
static void paint_label(unsigned slot,unsigned top,const u32 *pixels)
{
 unsigned long address;
 unsigned row,left;
 if(overlay_margin+METRIC_WIDTH>configuration.width||top+overlay_height>configuration.height)return;
 left=configuration.width-overlay_margin-METRIC_WIDTH;
 address=slot==2?extra_address:(unsigned long)fb->screen_base+configuration.offset[slot];
 address+=top*configuration.pitch+left*sizeof(u32);
 /* The GPU fence is complete. Preserve neighbouring pixels in shared cache lines. */
 for(row=0;row<overlay_height;++row,address+=configuration.pitch,pixels+=METRIC_WIDTH){
  dma_cache_wback_inv(address,METRIC_WIDTH*sizeof(u32));
  memcpy((void *)address,pixels,METRIC_WIDTH*sizeof(u32));
  dma_cache_wback_inv(address,METRIC_WIDTH*sizeof(u32));
 }
}
static void paint_fps(unsigned slot)
{
 unsigned long flags;
 u64 ns,frames;
 u32 samples,low,high;

 if(!fps_overlay)return;
 spin_lock_irqsave(&ack_lock,flags);
 samples=fps.samples;low=fps.minimum;high=fps.maximum;
 ns=fps.measured_ns;frames=fps.measured_frames;
 spin_unlock_irqrestore(&ack_lock,flags);
 if(samples!=fps.painted_samples){
  render_metrics(&fps.pixels[0][0],&fps_style,true,low,frame_rate(frames,ns),high);
  fps.painted_samples=samples;
 }
 paint_label(slot,overlay_top,&fps.pixels[0][0]);
}
/* Call under ack_lock. The same numbers feed the badge and read-only diagnostics. */
static struct mb_present_lag_stats input_lag_stats(void)
{
 struct mb_present_lag_stats stats={};
 stats.count=lag.count;
 if(stats.count){
  stats.minimum_us=lag.minimum_us;
  stats.average_us=lag.average_us;
  stats.maximum_us=lag.maximum_us;
 }
 return stats;
}
static void paint_input_lag(unsigned slot)
{
 struct mb_present_lag_stats stats;
 unsigned long flags;

 if(!lag_overlay)return;
 spin_lock_irqsave(&ack_lock,flags);
 stats=input_lag_stats();
 spin_unlock_irqrestore(&ack_lock,flags);
 if(stats.count!=lag.painted_count||stats.average_us!=lag.painted_average_us){
  const u32 low=min((u32)METRIC_MAX,(stats.minimum_us+50)/100);
  const u32 mean=min((u32)METRIC_MAX,(stats.average_us+50)/100);
  const u32 high=min((u32)METRIC_MAX,(stats.maximum_us+50)/100);
  render_metrics(&lag.pixels[0][0],&lag_style,true,low,mean,high);
  lag.painted_count=stats.count;
  lag.painted_average_us=stats.average_us;
 }
 paint_label(slot,overlay_top+overlay_height,&lag.pixels[0][0]);
}
static int blit_frame(const struct mb_present_blit *frame,bool defer_ack)
{
 u32 settings[94],width=game_width,left,top;
 unsigned slot=frame->slot;
 bool gpu_overlap=false;
 const u32 portrait=frame->reserved[0],input_mode=frame->reserved[1];
 const unsigned input_cpu=input_mode==MB_PRESENT_CPU1_INPUT?1:0;
 int r;
 if(defer_ack&&scanlines_enabled&&!scanlines_gpu)return -EINVAL;
 if(frame->format>3||frame->width<1||frame->width>512||frame->height<1||frame->height>512)return -EINVAL;
 if(portrait>MB_PRESENT_PORTRAIT_VIEWPORT||frame->reserved[2]||
    (input_mode&&(!scanlines_enabled||input_mode!=MB_PRESENT_CPU1_INPUT||!cpu_online(1))))return -EINVAL;
 if(viewport_mode>=0&&viewport_mode!=portrait)return -EINVAL;
 if(portrait){
  width=scart_requested?(game_width*9/16)&~1u:game_height*3/4;
  if(width>configuration.width)return -EINVAL;
 }
 left=(configuration.width-width)/2;
 top=(configuration.height-game_height)/2;
 /* The previous GPU fence has released the input arena. Flush this upload
  * while the display is still waiting to select the previous surface. */
 if(defer_ack){
  r=flush_input_on_writer(frame,input_cpu);
  if(r)return r;
 }
 if(slot>1)return -EINVAL;
 if(defer_ack){
  if(!tried_extra){tried_extra=true;prepare_extra_surface();}
  gpu_overlap=surfaces[2]!=NULL;
 }
 if(gpu_overlap){
  unsigned long flags;
  u32 previous;
  spin_lock_irqsave(&ack_lock,flags);
  previous=awaiting_ack?awaiting_sequence:counters.last_sequence;
  spin_unlock_irqrestore(&ack_lock,flags);
  if(frame->sequence!=previous+1)return -EINVAL;
  slot=available_scanout();
 }else{
  r=finish_surface();if(r)return r;
  if(slot==front_slot||pending_slot>=0||frame->sequence!=counters.last_sequence+1)return -EINVAL;
 }
 acquire_fb_mutex(fb_mutex,"magicbox_present",1);
 bkni_wait(gpu_event,0,"magicbox_present",6);
 // Flush on the CPU that wrote the shared input arena.
 if(!defer_ack){
  r=flush_input_on_writer(frame,input_cpu);
  if(r){release_fb_mutex(fb_mutex,"magicbox_present",2);return r;}
 }
 memset(settings,0,sizeof(settings));default_blit(settings);
 settings[0]=(u32)input_surfaces[frame->format];
 settings[1]=0;settings[2]=(frame->height<<16)|frame->width;
 settings[6]=(u32)surfaces[slot];
 settings[7]=(top<<16)|left;settings[8]=(game_height<<16)|width;
 gpu_pending=true;
 r=gpu_blit(gpu,settings);
 // Reads and writes in the same graphics queue run in submission order.
 if(!r&&scanlines_gpu)r=blit_scanlines(slot,left,width);
 {int operation=r,completion=wait_gpu();r=operation?-EIO:completion;}
 release_fb_mutex(fb_mutex,"magicbox_present",2);
 if(r)return r;
 if(scanlines_enabled&&!scanlines_gpu){
  unsigned long pixels=(unsigned long)fb->screen_base+configuration.offset[frame->slot];
  unsigned bytes=configuration.pitch*configuration.height;
  /* The previous use left no dirty CPU lines. Use the exported writeback
   * and invalidate operation to read the completed XRGB blit. */
  dma_cache_wback_inv(pixels,bytes);
  mb_apply_scanlines(&scanlines,(u32 *)pixels+left,configuration.pitch/4,
                     width,configuration.height,output_left+left,0);
  dma_cache_wback_inv(pixels,bytes);
 }
 paint_fps(slot);
 paint_input_lag(slot);
 if(gpu_overlap){r=finish_surface();if(r)return r;}
 viewport_mode=portrait;
 // With Scanlines off, scanout still uses the GPU surface directly.
 {unsigned long flags;spin_lock_irqsave(&ack_lock,flags);++counters.submitted;spin_unlock_irqrestore(&ack_lock,flags);}
 return show_surface(surfaces[slot],slot,frame->sequence,true,defer_ack);
}
static void release_scanline_surfaces(void)
{
 unsigned slot,y;
 for(slot=0;slot<MB_SCANOUT_SURFACES;++slot)
  for(y=0;y<MB_PRESENT_SCANLINE_HEIGHT;++y)
   if(scanline_surfaces[slot][y]){
    destroy_surface(scanline_surfaces[slot][y]);
    scanline_surfaces[slot][y]=NULL;
   }
 scanlines_gpu=false;
}
static bool prepare_scanline_slot(unsigned slot,u32 base)
{
 unsigned y;
 const unsigned pitch=configuration.pitch*MB_PRESENT_SCANLINE_HEIGHT;
 for(y=0;y<MB_PRESENT_SCANLINE_HEIGHT;++y){
  u32 settings[16],memory[4],address;
  if(scanlines.rows[y]!=MB_SCANLINE_GREY_191)continue;
  address=base+y*configuration.pitch;
  default_surface(settings);
  settings[0]=10;
  settings[2]=(scanline_rows(y)<<16)|configuration.width;
  settings[4]=pitch;settings[5]=address;
  scanline_surfaces[slot][y]=create_surface(settings);
  if(!scanline_surfaces[slot][y])goto fail;
  get_memory(scanline_surfaces[slot][y],memory);
  if(memory[0]!=address||memory[1]!=pitch)goto fail;
 }
 return true;
 fail:
 for(y=0;y<MB_PRESENT_SCANLINE_HEIGHT;++y){
  if(scanline_surfaces[slot][y])destroy_surface(scanline_surfaces[slot][y]);
  scanline_surfaces[slot][y]=NULL;
 }
 return false;
}
static bool prepare_scanline_surfaces(void)
{
 unsigned slot,y;
 for(y=0;y<MB_PRESENT_SCANLINE_HEIGHT;++y)
  if(scanlines.rows[y]==MB_SCANLINE_RGB)return false;
 for(slot=0;slot<2;++slot)
  if(!prepare_scanline_slot(slot,(u32)fb->screen_base+configuration.offset[slot])){
   release_scanline_surfaces();return false;
  }
 return true;
}
static bool prepare_extra_surface(void)
{
 u32 settings[16],memory[4]={0},first,last;
 const unsigned bytes=configuration.pitch*configuration.height;
 memset(settings,0,sizeof(settings));default_surface(settings);
 settings[0]=10;
 settings[2]=(configuration.height<<16)|configuration.width;
 /* A null backing address requests memory owned by NEXUS. Userspace still
  * writes only the validated input inside its existing framebuffer lease. */
 settings[5]=0;
 surfaces[2]=create_surface(settings);
 if(!surfaces[2])return false;
 get_memory(surfaces[2],memory);
 if(memory[0]<PAGE_OFFSET||memory[0]+bytes<memory[0]||memory[1]!=configuration.pitch||
    probe_kernel_read(&first,(const void *)memory[0],sizeof(first))||
    probe_kernel_read(&last,(const void *)(memory[0]+bytes-sizeof(last)),sizeof(last))||
    probe_kernel_write((void *)memory[0],&first,sizeof(first))||
    (scanlines_enabled&&!prepare_scanline_slot(2,memory[0]))){
  destroy_surface(surfaces[2]);surfaces[2]=NULL;return false;
 }
 extra_address=memory[0];
 /* The initial framebuffer already has the static bezel and opaque black
  * background. The game rectangle will be overwritten by the first blit. */
 memcpy((void *)extra_address,(void *)fb->screen_base+configuration.offset[0],bytes);
 dma_cache_wback_inv(extra_address,bytes);
 input_configuration.reserved[0]|=MB_PRESENT_TRIPLE_ACTIVE;
 return true;
}
static void release_allocations(void)
{
 int i;
 release_scanline_surfaces();
 for(i=0;i<4;++i)if(input_surfaces[i]){destroy_surface(input_surfaces[i]);input_surfaces[i]=NULL;}
 for(i=0;i<MB_SCANOUT_SURFACES;++i)
  if(surfaces[i]){destroy_surface(surfaces[i]);surfaces[i]=NULL;}
 extra_address=0;tried_extra=false;scanout_cursor=0;
 if(backup){
  memcpy((void *)fb->screen_base+configuration.offset[0],backup,backup_bytes);
  dma_cache_wback_inv((unsigned long)fb->screen_base+configuration.offset[0],backup_bytes);
  vfree(backup);backup=NULL;
 }
 if(fb_file){filp_close(fb_file,NULL);fb_file=NULL;fb=NULL;}
}
static int stop_presenter(void)
{
 u32 settings[16],check_graphics[16],check_display[12];int r,attempt;
 vfree(bezel_pixels);bezel_pixels=NULL;
 scanlines_enabled=false;
 fps_overlay=false;
 lag_overlay=false;
 if(!active){
  if(!scart_mode.pending)return 0;
  goto restore_scart;
 }
 r=finish_surface();
 if(r){strlcpy(report,"restore_failed ack_pending=1 pinned=1",sizeof(report));return r;}
 if(gpu_pending){
  acquire_fb_mutex(fb_mutex,"magicbox_present",3);r=wait_gpu();release_fb_mutex(fb_mutex,"magicbox_present",4);
  if(r){strlcpy(report,"restore_failed gpu_pending=1 pinned=1",sizeof(report));return r;}
 }
 if(mutated){
  for(attempt=0;attempt<3;++attempt){
   // Restore the real output mode first, then return to the original surface.
   r=set_display(display,saved_display);if(r)continue;
   // Keep the active graphics source; its current small clip is also valid
   // on the larger original surface. Restore geometry after its acknowledgment.
   get_graphics(display,settings);
   settings[7]=scart_requested?saved_graphics[7]:0;
   settings[8]=scart_requested?saved_graphics[8]:(configuration.height<<16)|configuration.width;
   settings[9]=(u32)ack;settings[10]=(u32)&callback_token;settings[11]=0x4d50;
   r=set_graphics(display,settings);if(r)continue;
   r=show_surface(old_surface,MB_SCANOUT_SURFACES,0,false,false);if(r)continue;
   r=set_graphics(display,saved_graphics);if(r)continue;
   get_graphics(display,check_graphics);get_display(display,check_display);
   if(memcmp(check_graphics,saved_graphics,sizeof(saved_graphics))||
      memcmp(check_display,saved_display,sizeof(saved_display)))continue;
   synchronize_sched();mutated=false;break;
  }
  if(mutated){strlcpy(report,"restore_failed pinned=1",sizeof(report));return -EIO;}
 }
 restore_scart:
 r=scart_restore_sd(&scart_mode);
 if(r){strlcpy(report,"restore_failed scart_240p=1 pinned=1",sizeof(report));return r;}
 release_allocations();active=0;
 if(pinned){pinned=false;module_put(THIS_MODULE);}
 strlcpy(report,"restored=1",sizeof(report));return 0;
}
static int start_presenter(struct mb_present_start *request)
{
 u32 format[16]={0},settings[16],surface_settings[16],memory[4];
 u32 output_width,output_height,offset,span,bytes,lease_end;void **par;int r,i;
 if(active)return -EBUSY;
 if(request->version!=MB_PRESENT_VERSION||request->width<16||request->width>1280||
    request->height<16||request->height>720||request->width%16||request->target_format!=34)return -EINVAL;
 if(scart_requested){
  vfree(bezel_pixels);bezel_pixels=NULL;
  scanlines_enabled=false;
 }
 if(bezel_pixels&&(request->width!=960||request->height!=MB_PRESENT_BEZEL_ROWS||
                  request->lease_bytes<MB_PRESENT_BEZEL_LEASE_BYTES))return -EINVAL;
 fb_file=filp_open("/dev/fb0",O_RDWR,0);if(IS_ERR(fb_file)){r=PTR_ERR(fb_file);fb_file=NULL;return r;}
 fb=fb_file->private_data;
 if(!fb||strcmp(fb->fix.id,"bcmfb")||fb->fix.smem_len!=22118400||
    fb->fix.line_length!=7680||fb->var.xres!=1280||fb->var.yres!=720||
    fb->var.bits_per_pixel!=32||!fb->par||!fb->screen_base){r=-EINVAL;goto fail;}
 par=fb->par;
 if(par[0]!=fb||!par[9]||!par[15]){r=-EINVAL;goto fail;}
 gpu=par[9];fb_mutex=par[15];
 {
  u32 gpu_settings[6]={0};get_gpu_settings(gpu,gpu_settings);
  if(gpu_settings[3]!=kallsyms_lookup_name("brcm_gfx_complete")||!gpu_settings[4]){r=-EINVAL;goto fail;}
  gpu_event=(void *)gpu_settings[4];
 }
 /* The BCM7335 framebuffer driver keeps distinct HDMI and SD graphics
  * displays and original framebuffers. SCART is wired to the SD display. */
 display=scart_requested?par[14]:par[13];
 old_surface=scart_requested?par[11]:par[10];
 if(!display||!old_surface){r=-EINVAL;goto fail;}
 get_display(display,saved_display);get_graphics(display,saved_graphics);
 if(scart_requested)request->target_format=saved_display[2];
 get_format(request->target_format,format);
 if(scart_requested){
  /* BCM7335 NTSC uses a 482-line graphics surface for 480 active lines. */
  const bool ntsc=format[1]==480||(format[1]==482&&format[3]==480);
  if(format[0]!=720||(format[1]!=576&&!ntsc)||!format[11]){r=-EINVAL;goto fail;}
 }else if(format[0]!=1280||format[1]!=720||format[9]!=6000||format[11]){r=-EINVAL;goto fail;}
 /* The HDMI scanline filter depends on a one-to-one output grid. */
 if(scanlines_enabled&&(request->height!=format[1]||
    (request->width!=format[0]&&request->width!=format[1]*4/3))){r=-EINVAL;goto fail;}
 if(saved_display[9]||saved_display[10]||saved_display[11]||
    saved_graphics[9]||saved_graphics[10]||saved_graphics[11]||!(saved_graphics[0]&0xff)){r=-EBUSY;goto fail;}
 /* All CPU/GPU addresses must belong to the parent's gAccel lease. */
 if(request->lease_offset < fb->fix.line_length*fb->var.yres_virtual ||
    request->lease_offset > fb->fix.smem_len || !request->lease_bytes ||
    request->lease_bytes > fb->fix.smem_len-request->lease_offset){r=-ERANGE;goto fail;}
 lease_end=request->lease_offset+request->lease_bytes;
 offset=ALIGN(request->lease_offset,65536);
 configuration=*request;
 output_width=format[0];output_height=format[1];
 if(scart_240p_requested){
  if(saved_display[2]!=SCART_PAL_NEXUS&&saved_display[2]!=SCART_NTSC_NEXUS){r=-EINVAL;goto fail;}
  output_width=SCART_240P_WIDTH;output_height=SCART_240P_HEIGHT;
 }
 if(scart_requested){
  /* Give the interlaced plane a native-sized framebuffer and a one-to-one
   * source clip. The GPU, not the analog plane, scales the game image. */
  configuration.width=output_width;
  configuration.height=output_height;
 }
 game_width=scart_240p_requested?600:scart_requested?output_width-64:request->width;
 game_height=scart_240p_requested?SCART_240P_HEIGHT:
   scart_requested?output_height-(output_height==576?48:40):request->height;
 if(bezel_pixels)configuration.width=request->width+2*MB_PRESENT_BEZEL_STRIP;
 bytes=configuration.width*configuration.height*4;span=ALIGN(bytes,65536);
 if(offset>lease_end||span*2>lease_end-offset){r=-ERANGE;goto fail;}
 configuration.offset[0]=offset;configuration.offset[1]=offset+span;
 configuration.pitch=configuration.width*4;configuration.span=span;
 configuration.output_width=output_width;configuration.output_height=output_height;
 overlay_margin=scart_requested?48:24;
 overlay_top=scart_requested?(output_height/16)&~1U:24;
 overlay_scale=scart_240p_requested?1:2;
 overlay_height=11*overlay_scale;
 if(fps_overlay){
  memset(&fps,0,sizeof(fps));
  render_metrics(&fps.pixels[0][0],&fps_style,false,0,0,0);
 }
 if(lag_overlay){
  memset(&lag,0,sizeof(lag));
  render_metrics(&lag.pixels[0][0],&lag_style,false,0,0,0);
 }
 input_configuration.offset=ALIGN(offset+span*2,65536)+65536;
 input_configuration.pitch=2048;input_configuration.width=input_configuration.height=512;
 input_configuration.reserved[0]=MB_PRESENT_PORTRAIT_VIEWPORT;
 if(lag_overlay)input_configuration.reserved[0]|=MB_PRESENT_INPUT_LAG_ACTIVE;
 if(scanlines_enabled){
  input_configuration.reserved[0]|=MB_PRESENT_SCANLINES_ACTIVE;
  if(cpu_online(1))input_configuration.reserved[0]|=MB_PRESENT_CPU1_INPUT;
 }
 viewport_mode=-1;
 input_configuration.palette_offset=input_configuration.offset+2048*512;
 if(lease_end<1024||input_configuration.palette_offset>lease_end-1024){r=-ERANGE;goto fail;}
 /* The GUI queue has drained. Fence its final hardware submission too. */
 acquire_fb_mutex(fb_mutex,"magicbox_present",7);
 bkni_wait(gpu_event,0,"magicbox_present",9);gpu_pending=true;
 r=wait_gpu();release_fb_mutex(fb_mutex,"magicbox_present",8);
 if(r)goto fail;
 backup_bytes=input_configuration.palette_offset+1024-offset;
 backup=vmalloc(backup_bytes);if(!backup){r=-ENOMEM;goto fail;}
 memcpy(backup,(void *)fb->screen_base+offset,backup_bytes);
 for(i=0;i<2;++i){
  u32 *pixels=(u32 *)((void *)fb->screen_base+configuration.offset[i]);unsigned n;
  for(n=0;n<bytes/4;++n)pixels[n]=0xff000000;
  if(bezel_pixels){
   for(n=0;n<configuration.height;++n){
    const u32 *sides=bezel_pixels+n*2*bezel_strip;
    u32 *row=pixels+n*configuration.width;
    unsigned x;
    for(x=0;x<bezel_strip;++x){
     row[x]=sides[x]|0xff000000;
     row[configuration.width-bezel_strip+x]=sides[bezel_strip+x]|0xff000000;
    }
   }
  }
  dma_cache_wback_inv((unsigned long)pixels,bytes);
  memset(surface_settings,0,sizeof(surface_settings));default_surface(surface_settings);
  surface_settings[0]=10;surface_settings[2]=(configuration.height<<16)|configuration.width;
  surface_settings[5]=(u32)pixels;
  surfaces[i]=create_surface(surface_settings);if(!surfaces[i]){r=-ENOMEM;goto fail;}
  memset(memory,0,sizeof(memory));get_memory(surfaces[i],memory);
  if(memory[0]!=(u32)pixels||memory[1]!=configuration.pitch){r=-EINVAL;goto fail;}
 }
 if(scanlines_enabled)scanlines_gpu=prepare_scanline_surfaces();
 if(!scanlines_enabled||scanlines_gpu)input_configuration.reserved[0]|=MB_PRESENT_UPLOAD_AHEAD;
 for(i=0;i<4;++i){
  // libretro 0RGB1555, XRGB8888, RGB565, then native indexed8.
  static const unsigned formats[4]={3,11,1,13};
  memset(surface_settings,0,sizeof(surface_settings));default_surface(surface_settings);
  surface_settings[0]=formats[i];surface_settings[2]=(512<<16)|512;surface_settings[4]=2048;
  surface_settings[5]=(u32)((void *)fb->screen_base+input_configuration.offset);
  if(i==3)surface_settings[6]=(u32)((void *)fb->screen_base+input_configuration.palette_offset);
  input_surfaces[i]=create_surface(surface_settings);if(!input_surfaces[i]){r=-ENOMEM;goto fail;}
 }
 if(scart_240p_requested){
  r=scart_prepare_240p(&scart_mode,display);
  if(scart_mode.pending){__module_get(THIS_MODULE);pinned=true;}
  if(r){
   snprintf(diagnostic,sizeof(diagnostic),"SCART 240p prepare: %d",r);
   goto fail;
  }
  get_display(display,saved_display);get_graphics(display,saved_graphics);
  old_surface=scart_mode.framebuffer;
  configuration.target_format=SCART_240P_NEXUS;
 }
 memset(&counters,0,sizeof(counters));counters.version=MB_PRESENT_VERSION;
 counters.original_format=scart_mode.pending?scart_mode.profile->nexus:saved_display[2];
 counters.target_format=configuration.target_format;
 counters.width=configuration.width;counters.height=configuration.height;first_ns=last_ns=0;ack_history.saved=0;
 front_slot=pending_slot=-1;
 active=1;if(!pinned){__module_get(THIS_MODULE);pinned=true;}mutated=true;
 memcpy(settings,saved_display,sizeof(saved_display));settings[2]=configuration.target_format;
 settings[9]=(u32)vsync;settings[10]=(u32)&callback_token;settings[11]=0x4d51;
 r=set_display(display,settings);if(r){r=-EIO;goto fail_active;}
 memcpy(settings,saved_graphics,sizeof(settings));
 {
  const bool full_width=scart_requested||(configuration.width==1280&&configuration.height==720);
  const unsigned viewport_width=full_width?output_width:output_height*4/3;
  output_left=(output_width-viewport_width)/2;
  settings[5]=output_left;
  settings[6]=(output_height<<16)|viewport_width;
 }
 settings[7]=0;settings[8]=(configuration.height<<16)|configuration.width;
 settings[9]=(u32)ack;settings[10]=(u32)&callback_token;settings[11]=0x4d50;
 r=set_graphics(display,settings);if(r){r=-EIO;goto fail_active;}
 r=show_surface(surfaces[0],0,0,false,false);if(r)goto fail_active;
 if(scart_mode.pending&&!scart_mode_matches(&scart_mode,true)){r=-EIO;goto fail_active;}
 *request=configuration;
 if(scart_mode.pending)
  snprintf(report,sizeof(report),"active=1 scart_240p=1 total_lines=%u",scart_mode.profile->lines);
 else strlcpy(report,"active=1",sizeof(report));
 return 0;
 fail_active:
 if(stop_presenter())return -EIO;
 return r;
 fail:
 if(scart_mode.pending){
  if(stop_presenter())return -EIO;
 }else release_allocations();
 gpu_pending=false;return r;
}
static long read_status(void __user *user)
{
  struct mb_present_status status;unsigned long flags;
  spin_lock_irqsave(&ack_lock,flags);status=counters;
  status.active=active;status.front=front_slot;status.pending=pending_slot;
  if(first_ns){status.first_sec=div_s64(first_ns,1000000000);status.first_nsec=first_ns-(s64)status.first_sec*1000000000;}
  if(last_ns){status.last_sec=div_s64(last_ns,1000000000);status.last_nsec=last_ns-(s64)status.last_sec*1000000000;}
  spin_unlock_irqrestore(&ack_lock,flags);
  return copy_to_user(user,&status,sizeof(status))?-EFAULT:0;
}
/* Vendor waits are interruptible. Run them on our kernel worker so user
 * signals, including a killed frontend, cannot interrupt a display transaction. */
union mb_command_data {
 struct mb_present_start start;
 struct mb_present_frame frame;
 struct mb_present_input input;
 struct mb_present_blit blit;
};
struct mb_command {
 struct work_struct work;
 struct completion done;
 unsigned cmd;
 int result;
 union mb_command_data data;
};
static struct workqueue_struct *hardware_queue,*scanline_queue;
static void perform_command(struct work_struct *work)
{
 struct mb_command *call=container_of(work,struct mb_command,work);
 int r=0;mutex_lock(&control_lock);
 switch(call->cmd){
 case MB_PRESENT_START:
  r=start_presenter(&call->data.start);
  vfree(bezel_pixels);bezel_pixels=NULL;
  if(r&&!active)scanlines_enabled=fps_overlay=lag_overlay=false;
  break;
 case MB_PRESENT_FRAME:{
  struct mb_present_frame *request=&call->data.frame;unsigned long flags;
  if(!active||!surfaces[0]){r=-ENODEV;break;}
  r=finish_surface();if(r)break;
  if(request->slot>1||request->slot==front_slot||pending_slot>=0||request->sequence!=counters.last_sequence+1){r=-EINVAL;break;}
  dma_cache_wback_inv((unsigned long)fb->screen_base+configuration.offset[request->slot],configuration.pitch*configuration.height);
  paint_fps(request->slot);
  paint_input_lag(request->slot);
  spin_lock_irqsave(&ack_lock,flags);++counters.submitted;spin_unlock_irqrestore(&ack_lock,flags);
  r=show_surface(surfaces[request->slot],request->slot,request->sequence,true,false);break;
 }
 case MB_PRESENT_STOP:r=stop_presenter();break;
 case MB_PRESENT_INVALIDATE:
  if(!active||front_slot<0||front_slot>1)r=-ENODEV;
  else dma_cache_wback_inv((unsigned long)fb->screen_base+configuration.offset[front_slot],configuration.pitch*configuration.height);
  break;
 case MB_PRESENT_INPUT:if(!active)r=-ENODEV;else call->data.input=input_configuration;break;
 case MB_PRESENT_CONFIG:if(!active)r=-ENODEV;else call->data.start=configuration;break;
 case MB_PRESENT_DRAIN:r=active?finish_surface():-ENODEV;break;
 case MB_PRESENT_BLIT:case MB_PRESENT_BLIT_AHEAD:
  if(!active||!surfaces[0]){r=-ENODEV;break;}
  r=blit_frame(&call->data.blit,call->cmd==MB_PRESENT_BLIT_AHEAD);break;
 default:r=-ENOTTY;
 }
 call->result=r;mutex_unlock(&control_lock);complete(&call->done);
}
static int run_command(unsigned cmd,union mb_command_data *data)
{
 struct mb_command call;int result;
 const bool filter=ACCESS_ONCE(scanlines_enabled);
 struct workqueue_struct *queue=filter?scanline_queue:hardware_queue;
 // Keep the extra GPU submissions off the core that also services game audio.
 const unsigned cpu=filter&&(cmd==MB_PRESENT_BLIT||cmd==MB_PRESENT_BLIT_AHEAD)&&ACCESS_ONCE(scanlines_gpu)&&cpu_online(1)?1:0;
 memset(&call,0,sizeof(call));call.cmd=cmd;if(data)call.data=*data;
 init_completion(&call.done);INIT_WORK_ONSTACK(&call.work,perform_command);
 queue_work_on(cpu,queue,&call.work);wait_for_completion(&call.done);
 flush_work(&call.work);destroy_work_on_stack(&call.work);
 result=call.result;if(data)*data=call.data;return result;
}
static int stage_bezel(void __user *user,unsigned strip,unsigned bytes)
{
 struct mb_present_bezel request;
 u32 *pixels;
 int r=0;
 if(copy_from_user(&request,user,sizeof(request)))return -EFAULT;
 if(request.pixels!=(unsigned long)request.pixels)return -EINVAL;
 pixels=vmalloc(bytes);
 if(!pixels)return -ENOMEM;
 if(copy_from_user(pixels,(void __user *)(unsigned long)request.pixels,bytes)){
  vfree(pixels);return -EFAULT;
 }
 mutex_lock(&control_lock);
 if(active||bezel_pixels)r=-EBUSY;
 else{bezel_pixels=pixels;bezel_strip=strip;pixels=NULL;}
 mutex_unlock(&control_lock);
 vfree(pixels);
 return r;
}
static long read_ack_times(void __user *user)
{
 struct mb_present_ack_times request={};
 s64 samples[MB_PRESENT_ACK_BATCH];
 unsigned long flags;
 unsigned i;
 int result=0;

 if(copy_from_user(&request,user,sizeof(request.first_sequence)+sizeof(request.count)))return -EFAULT;
 if(!request.count||request.count>MB_PRESENT_ACK_BATCH)return -EINVAL;
 spin_lock_irqsave(&ack_lock,flags);
 if(!active)result=-ENODEV;
 else if(!mb_ack_history_read(&ack_history,counters.last_sequence,request.first_sequence,request.count,samples))result=-ERANGE;
 spin_unlock_irqrestore(&ack_lock,flags);
 if(result)return result;

 for(i=0;i<request.count;++i){
  request.timestamp[i].sec=div_s64(samples[i],1000000000);
  request.timestamp[i].nsec=samples[i]-(s64)request.timestamp[i].sec*1000000000;
 }
 return copy_to_user(user,&request,sizeof(request))?-EFAULT:0;
}

static long snapshot_scanout(void __user *user)
{
 struct mb_present_snapshot request;
 unsigned bytes;
 int result=0;
 if(copy_from_user(&request,user,sizeof(request)))return -EFAULT;
 if(request.address!=(unsigned long)request.address)return -EFAULT;
 mutex_lock(&control_lock);
 bytes=configuration.pitch*configuration.height;
 if(!active||!extra_address||front_slot!=2||awaiting_ack||request.sequence!=counters.last_sequence)
  result=-EAGAIN;
 else if(request.bytes!=bytes)result=-EINVAL;
 else{
  dma_cache_wback_inv(extra_address,bytes);
  if(copy_to_user((void __user *)(unsigned long)request.address,(const void *)extra_address,bytes))result=-EFAULT;
 }
 mutex_unlock(&control_lock);
 return result;
}
static long latch_remote_lag_input(void __user *user)
{
 u32 mask;
 unsigned bit;
 unsigned long flags;
 u64 now;
 if(copy_from_user(&mask,user,sizeof(mask)))return -EFAULT;
 if(!mask||mask>>16)return -EINVAL;
 now=ktime_to_ns(ktime_get());
 spin_lock_irqsave(&ack_lock,flags);
 if(lag_overlay)
  for(bit=0;bit<16;++bit)if(mask&(1u<<bit))lag.remote_ns[bit]=now;
 spin_unlock_irqrestore(&ack_lock,flags);
 return 0;
}
static long record_lag_frame(void __user *user)
{
 struct mb_present_lag_frame sample,*pending;
 unsigned bit;
 unsigned long flags;
 u64 now;
 long result=0;
 if(copy_from_user(&sample,user,sizeof(sample)))return -EFAULT;
 now=ktime_to_ns(ktime_get());
 if(sample.count>32||sample.remote_mask>>16||sample.reserved||
    (sample.count&&(sample.last_ns>now||sample.first_ns>sample.last_ns||
     now-sample.first_ns>10ULL*NSEC_PER_SEC||
     sample.sum_ns<sample.count*sample.first_ns||sample.sum_ns>sample.count*sample.last_ns)))
  return -EINVAL;
 if(!sample.count)sample.first_ns=sample.last_ns=sample.sum_ns=0;
 spin_lock_irqsave(&ack_lock,flags);
 if(!lag_overlay||!active)goto done;
 if(sample.sequence==counters.last_sequence||sample.sequence-counters.last_sequence>=LAG_PENDING){
  result=-ERANGE;goto done;
 }
 for(bit=0;bit<16;++bit)if(sample.remote_mask&(1u<<bit)){
  const u64 stamp=lag.remote_ns[bit];
  lag.remote_ns[bit]=0;
  if(!stamp||stamp>now||now-stamp>10ULL*NSEC_PER_SEC)continue;
  if(!sample.count||stamp<sample.first_ns)sample.first_ns=stamp;
  if(stamp>sample.last_ns)sample.last_ns=stamp;
  sample.sum_ns+=stamp;++sample.count;
 }
 if(!sample.count)goto done;
 pending=&lag.pending[sample.sequence&(LAG_PENDING-1)];
 if(pending->count&&pending->sequence==sample.sequence){
  if(sample.count+pending->count>64){result=-ERANGE;goto done;}
  pending->first_ns=min(pending->first_ns,sample.first_ns);
  pending->last_ns=max(pending->last_ns,sample.last_ns);
  pending->sum_ns+=sample.sum_ns;
  pending->count+=sample.count;
 }else *pending=sample;
 done:spin_unlock_irqrestore(&ack_lock,flags);return result;
}
static long read_lag_stats(void __user *user)
{
 struct mb_present_lag_stats stats;
 unsigned long flags;
 spin_lock_irqsave(&ack_lock,flags);
 stats=input_lag_stats();
 spin_unlock_irqrestore(&ack_lock,flags);
 return copy_to_user(user,&stats,sizeof(stats))?-EFAULT:0;
}
static long bridge_ioctl(struct file *file,unsigned cmd,unsigned long arg)
{
 union mb_command_data data;unsigned input=0,output=0;int r;
 void __user *user=(void __user *)arg;
 if(cmd==MB_PRESENT_ACK_TIMES)return read_ack_times(user);
 if(cmd==MB_PRESENT_SNAPSHOT)return snapshot_scanout(user);
 if(cmd==MB_PRESENT_INPUT_LAG_STATS)return read_lag_stats(user);
 if(!(file->f_mode&FMODE_WRITE)&&cmd!=MB_PRESENT_STATUS&&cmd!=MB_PRESENT_INPUT&&cmd!=MB_PRESENT_CONFIG&&cmd!=MB_PRESENT_INVALIDATE)return -EACCES;
 if(cmd==MB_PRESENT_STATUS)return read_status(user);
 if(cmd==MB_PRESENT_INPUT_LAG_PRESS)return latch_remote_lag_input(user);
 if(cmd==MB_PRESENT_INPUT_LAG_FRAME)return record_lag_frame(user);
 if(cmd==MB_PRESENT_FPS_PAUSE){
  unsigned long flags;
  if(arg>1)return -EINVAL;
  mutex_lock(&control_lock);
  spin_lock_irqsave(&ack_lock,flags);
  fps.paused=arg;
  fps.window_start=0;
  spin_unlock_irqrestore(&ack_lock,flags);
  mutex_unlock(&control_lock);
  return 0;
 }
 if(cmd==MB_PRESENT_FPS_OVERLAY||cmd==MB_PRESENT_INPUT_LAG_OVERLAY){
  mutex_lock(&control_lock);
  r=active?-EBUSY:0;
  if(!r){
   if(cmd==MB_PRESENT_FPS_OVERLAY)fps_overlay=true;
   else lag_overlay=true;
  }
  mutex_unlock(&control_lock);
  return r;
 }
 if(cmd==MB_PRESENT_SCART){
  mutex_lock(&control_lock);
  r=active?-EBUSY:0;
  if(!r)scart_requested=true;
  mutex_unlock(&control_lock);
  return r;
 }
 if(cmd==MB_PRESENT_SCART_240P){
  if(arg)return -EINVAL;
  mutex_lock(&control_lock);
  r=active||scart_mode.pending?-EBUSY:scart_requested?0:-EINVAL;
  if(!r)scart_240p_requested=true;
  mutex_unlock(&control_lock);
  return r;
 }
 if(cmd==MB_PRESENT_SCART_TIMING){
  unsigned expected=arg==MB_PRESENT_TIMING_WAIT?MB_PRESENT_TIMING_READY:MB_PRESENT_TIMING_WAIT;
  if(arg>MB_PRESENT_TIMING_CANCEL)return -EINVAL;
  mutex_lock(&control_lock);
  r=scart_requested&&!active&&scart_timing==expected?0:-EINVAL;
  if(!r)ACCESS_ONCE(scart_timing)=arg;
  mutex_unlock(&control_lock);
  if(!r&&arg!=MB_PRESENT_TIMING_WAIT)wake_up_all(&scart_timing_wait);
  return r;
 }
 if(cmd==MB_PRESENT_BEZEL)return stage_bezel(user,MB_PRESENT_BEZEL_STRIP,MB_PRESENT_BEZEL_BYTES);
 if(cmd==MB_PRESENT_PORTRAIT_BEZEL)
  return stage_bezel(user,MB_PRESENT_PORTRAIT_BEZEL_STRIP,MB_PRESENT_PORTRAIT_BEZEL_BYTES);
 if(cmd==MB_PRESENT_SCANLINES){
  struct mb_present_scanlines mask;
  unsigned row;
  if(copy_from_user(&mask,user,sizeof(mask)))return -EFAULT;
  mutex_lock(&control_lock);
  if(active)r=-EBUSY;
  else{
   scanlines.mask=mask;
   mb_scanline_prepare(&scanlines);
   scanlines_enabled=false;
   for(row=0;row<MB_PRESENT_SCANLINE_HEIGHT;++row)
    scanlines_enabled|=scanlines.rows[row]!=MB_SCANLINE_WHITE;
   r=0;
  }
  mutex_unlock(&control_lock);
  return r;
 }
 switch(cmd){
 case MB_PRESENT_START:input=output=sizeof(data.start);break;
 case MB_PRESENT_FRAME:input=sizeof(data.frame);break;
 case MB_PRESENT_BLIT:case MB_PRESENT_BLIT_AHEAD:input=sizeof(data.blit);break;
 case MB_PRESENT_INPUT:output=sizeof(data.input);break;
 case MB_PRESENT_CONFIG:output=sizeof(data.start);break;
 case MB_PRESENT_STOP:case MB_PRESENT_INVALIDATE:case MB_PRESENT_DRAIN:break;
 default:return -ENOTTY;
 }
 memset(&data,0,sizeof(data));if(input&&copy_from_user(&data,user,input))return -EFAULT;
 if(cmd==MB_PRESENT_START){
  /* Only the client waits here. The hardware queue remains available. */
  if(ACCESS_ONCE(scart_timing)==MB_PRESENT_TIMING_WAIT){
   long ready=wait_event_interruptible_timeout(scart_timing_wait,
      ACCESS_ONCE(scart_timing)!=MB_PRESENT_TIMING_WAIT,msecs_to_jiffies(5000));
   if(ready<=0)return ready?ready:-ETIMEDOUT;
  }
  if(ACCESS_ONCE(scart_timing)==MB_PRESENT_TIMING_CANCEL)return -ECANCELED;
 }
 r=run_command(cmd,&data);
 if(!r&&output&&copy_to_user(user,&data,output)){
  if(cmd==MB_PRESENT_START)run_command(MB_PRESENT_STOP,NULL);
  r=-EFAULT;
 }
 return r;
}
static int bridge_open(struct inode *inode,struct file *file)
{
 int r=0;
 if(!(file->f_mode&FMODE_WRITE))return 0;
 mutex_lock(&control_lock);
 if(opened||active||scart_mode.pending)r=-EBUSY;else opened=1;
 mutex_unlock(&control_lock);return r;
}
static int bridge_release(struct inode *inode,struct file *file)
{
 int r;
 if(!(file->f_mode&FMODE_WRITE))return 0;
 r=run_command(MB_PRESENT_STOP,NULL);
 mutex_lock(&control_lock);
 if(!active&&!scart_mode.pending)scart_requested=scart_240p_requested=false;
 ACCESS_ONCE(scart_timing)=MB_PRESENT_TIMING_READY;
 opened=0;
 mutex_unlock(&control_lock);
 return r;
}
static int repair(const char *value,struct kernel_param *kp)
{
 return run_command(MB_PRESENT_STOP,NULL);
}
module_param_call(repair,repair,NULL,NULL,0200);
static const struct file_operations operations={.owner=THIS_MODULE,.open=bridge_open,
 .release=bridge_release,.unlocked_ioctl=bridge_ioctl};
static struct miscdevice endpoint={.minor=MISC_DYNAMIC_MINOR,.name="magicbox-present",.fops=&operations,.mode=0600};
static int __init bridge_init(void)
{
 BUILD_BUG_ON(offsetof(struct fb_info,par)!=596);
 BUILD_BUG_ON(sizeof(struct mb_present_start)!=48);
 BUILD_BUG_ON(sizeof(struct mb_present_status)!=80);
 BUILD_BUG_ON(sizeof(struct mb_present_ack_times)!=264);
 #define RESOLVE(variable,name,type) variable=(type)kallsyms_lookup_name(name);if(!variable)return -ENOSYS
 RESOLVE(get_display,"NEXUS_Display_GetSettings",getter_t);
 RESOLVE(set_display,"NEXUS_Display_SetSettings",setter_t);
 RESOLVE(get_graphics,"NEXUS_Display_GetGraphicsSettings",getter_t);
 RESOLVE(set_graphics,"NEXUS_Display_SetGraphicsSettings",setter_t);
 RESOLVE(set_framebuffer,"NEXUS_Display_SetGraphicsFramebuffer",setter_t);
 RESOLVE(get_memory,"NEXUS_Surface_GetMemory",getter_t);
 RESOLVE(default_surface,"NEXUS_Surface_GetDefaultCreateSettings",default_t);
 RESOLVE(create_surface,"NEXUS_Surface_Create",create_t);
 RESOLVE(destroy_surface,"NEXUS_Surface_Destroy",destroy_t);
 RESOLVE(get_format,"NEXUS_VideoFormat_GetInfo",format_t);
 RESOLVE(default_blit,"NEXUS_Graphics2D_GetDefaultBlitSettings",default_t);
 RESOLVE(gpu_blit,"NEXUS_Graphics2D_Blit",setter_t);
 RESOLVE(gpu_checkpoint,"NEXUS_Graphics2D_Checkpoint",setter_t);
 RESOLVE(get_gpu_settings,"NEXUS_Graphics2D_GetSettings",getter_t);
 bkni_wait=(int (*)(void *,unsigned,const char *,int))kallsyms_lookup_name("BKNI_WaitForEvent_tagged");
 if(!bkni_wait)return -ENOSYS;
 acquire_fb_mutex=(void (*)(void *,const char *,int))kallsyms_lookup_name("BKNI_AcquireMutex_tagged");
 release_fb_mutex=(void (*)(void *,const char *,int))kallsyms_lookup_name("BKNI_ReleaseMutex_tagged");
 if(!acquire_fb_mutex||!release_fb_mutex)return -ENOSYS;
 get_using_surface=(int (*)(void *,u32 *))kallsyms_lookup_name("BVDC_Source_GetSurface_isr");
 if(!get_using_surface)return -ENOSYS;
 hardware_queue=alloc_workqueue("magicbox-present",WQ_MEM_RECLAIM,1);
 if(!hardware_queue)return -ENOMEM;
 scanline_queue=alloc_workqueue("magicbox-scanlines",WQ_MEM_RECLAIM|WQ_HIGHPRI,1);
 if(!scanline_queue){destroy_workqueue(hardware_queue);return -ENOMEM;}
 counters.version=MB_PRESENT_VERSION;
 {int r=misc_register(&endpoint);
  if(r){destroy_workqueue(scanline_queue);destroy_workqueue(hardware_queue);}
  return r;
 }
}
static void __exit bridge_exit(void)
{
 WARN_ON(active||pinned||opened);
 misc_deregister(&endpoint);
 destroy_workqueue(scanline_queue);destroy_workqueue(hardware_queue);
}
module_init(bridge_init);
module_exit(bridge_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Original Vu Duo native VSync presenter bridge with VRAM lease");
