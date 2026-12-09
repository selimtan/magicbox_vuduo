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
#include <linux/math64.h>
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
static u32 game_width;
static unsigned output_left;
static bool scanlines_enabled,scanlines_gpu;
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
static int blit_frame(const struct mb_present_blit *frame,bool defer_ack)
{
 u32 settings[94],width=game_width,left;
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
  width=configuration.height*3/4;
  if(width>configuration.width)return -EINVAL;
 }
 left=(configuration.width-width)/2;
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
 settings[7]=left;settings[8]=(configuration.height<<16)|width;
 gpu_pending=true;
 r=gpu_blit(gpu,settings);
 // Reads and writes in the same graphics queue run in submission order.
 if(!r&&scanlines_gpu)r=blit_scanlines(slot,left,width);
 {int operation=r,completion=wait_gpu();r=operation?-EIO:completion;}
 release_fb_mutex(fb_mutex,"magicbox_present",2);
 if(r)return r;
 if(gpu_overlap){r=finish_surface();if(r)return r;}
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
 if(!active)return 0;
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
   settings[7]=0;settings[8]=(configuration.height<<16)|configuration.width;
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
 if(bezel_pixels&&(request->width!=960||request->height!=MB_PRESENT_BEZEL_ROWS||
                  request->lease_bytes<MB_PRESENT_BEZEL_LEASE_BYTES))return -EINVAL;
 get_format(request->target_format,format);
 if(format[0]!=1280||format[1]!=720||format[9]!=6000||format[11])return -EINVAL;
 /* The normal Games canvases map 1:1 into the final HDMI output. */
 if(scanlines_enabled&&(request->height!=format[1]||
    (request->width!=format[0]&&request->width!=format[1]*4/3)))return -EINVAL;
 fb_file=filp_open("/dev/fb0",O_RDWR,0);if(IS_ERR(fb_file)){r=PTR_ERR(fb_file);fb_file=NULL;return r;}
 fb=fb_file->private_data;
 if(!fb||strcmp(fb->fix.id,"bcmfb")||fb->fix.smem_len!=22118400||
    fb->fix.line_length!=7680||fb->var.xres!=1280||fb->var.yres!=720||
    fb->var.bits_per_pixel!=32||!fb->par||!fb->screen_base){r=-EINVAL;goto fail;}
 par=fb->par;
 if(par[0]!=fb||!par[9]||!par[10]||!par[13]||!par[15]){r=-EINVAL;goto fail;}
 gpu=par[9];fb_mutex=par[15];
 {
  u32 gpu_settings[6]={0};get_gpu_settings(gpu,gpu_settings);
  if(gpu_settings[3]!=kallsyms_lookup_name("brcm_gfx_complete")||!gpu_settings[4]){r=-EINVAL;goto fail;}
  gpu_event=(void *)gpu_settings[4];
 }
 display=par[13];old_surface=par[10];
 get_display(display,saved_display);get_graphics(display,saved_graphics);
 if(saved_display[9]||saved_display[10]||saved_display[11]||
    saved_graphics[9]||saved_graphics[10]||saved_graphics[11]||!(saved_graphics[0]&0xff)){r=-EBUSY;goto fail;}
 /* All CPU/GPU addresses must belong to the parent's gAccel lease. */
 if(request->lease_offset < fb->fix.line_length*fb->var.yres_virtual ||
    request->lease_offset > fb->fix.smem_len || !request->lease_bytes ||
    request->lease_bytes > fb->fix.smem_len-request->lease_offset){r=-ERANGE;goto fail;}
 lease_end=request->lease_offset+request->lease_bytes;
 offset=ALIGN(request->lease_offset,65536);
 configuration=*request;
 game_width=request->width;
 if(bezel_pixels)configuration.width=request->width+2*MB_PRESENT_BEZEL_STRIP;
 bytes=configuration.width*configuration.height*4;span=ALIGN(bytes,65536);
 if(offset>lease_end||span*2>lease_end-offset){r=-ERANGE;goto fail;}
 configuration.offset[0]=offset;configuration.offset[1]=offset+span;
 configuration.pitch=configuration.width*4;configuration.span=span;
 output_width=format[0];output_height=format[1];
 configuration.output_width=output_width;configuration.output_height=output_height;
 input_configuration.offset=ALIGN(offset+span*2,65536)+65536;
 input_configuration.pitch=2048;input_configuration.width=input_configuration.height=512;
 input_configuration.reserved[0]=MB_PRESENT_PORTRAIT_VIEWPORT;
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
 memset(&counters,0,sizeof(counters));counters.version=MB_PRESENT_VERSION;
 counters.original_format=saved_display[2];counters.target_format=request->target_format;
 counters.width=configuration.width;counters.height=configuration.height;first_ns=last_ns=0;ack_history.saved=0;
 front_slot=pending_slot=-1;
 active=1;__module_get(THIS_MODULE);pinned=true;mutated=true;
 memcpy(settings,saved_display,sizeof(saved_display));settings[2]=request->target_format;
 settings[9]=(u32)vsync;settings[10]=(u32)&callback_token;settings[11]=0x4d51;
 r=set_display(display,settings);if(r){r=-EIO;goto fail_active;}
 memcpy(settings,saved_graphics,sizeof(settings));
 output_left=(configuration.width==1280&&configuration.height==720)?0:(output_width-output_height*4/3)/2;
 settings[5]=output_left;
 settings[6]=(output_height<<16)|((configuration.width==1280&&configuration.height==720)?output_width:output_height*4/3);
 settings[7]=0;settings[8]=(configuration.height<<16)|configuration.width;
 settings[9]=(u32)ack;settings[10]=(u32)&callback_token;settings[11]=0x4d50;
 r=set_graphics(display,settings);if(r){r=-EIO;goto fail_active;}
 r=show_surface(surfaces[0],0,0,false,false);if(r)goto fail_active;
 *request=configuration;strlcpy(report,"active=1",sizeof(report));return 0;
 fail_active:
 if(stop_presenter())return -EIO;
 return r;
 fail:
 release_allocations();gpu_pending=false;return r;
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
  if(r&&!active)scanlines_enabled=false;
  break;
 case MB_PRESENT_FRAME:{
  struct mb_present_frame *request=&call->data.frame;unsigned long flags;
  if(!active||!surfaces[0]){r=-ENODEV;break;}
  r=finish_surface();if(r)break;
  if(request->slot>1||request->slot==front_slot||pending_slot>=0||request->sequence!=counters.last_sequence+1){r=-EINVAL;break;}
  dma_cache_wback_inv((unsigned long)fb->screen_base+configuration.offset[request->slot],configuration.pitch*configuration.height);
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
static long bridge_ioctl(struct file *file,unsigned cmd,unsigned long arg)
{
 union mb_command_data data;unsigned input=0,output=0;int r;
 void __user *user=(void __user *)arg;
 if(cmd==MB_PRESENT_ACK_TIMES)return read_ack_times(user);
 if(cmd==MB_PRESENT_SNAPSHOT)return snapshot_scanout(user);
 if(!(file->f_mode&FMODE_WRITE)&&cmd!=MB_PRESENT_STATUS&&cmd!=MB_PRESENT_INPUT&&cmd!=MB_PRESENT_CONFIG&&cmd!=MB_PRESENT_INVALIDATE)return -EACCES;
 if(cmd==MB_PRESENT_STATUS)return read_status(user);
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
 if(opened||active)r=-EBUSY;else opened=1;
 mutex_unlock(&control_lock);return r;
}
static int bridge_release(struct inode *inode,struct file *file)
{
 int r;
 if(!(file->f_mode&FMODE_WRITE))return 0;
 r=run_command(MB_PRESENT_STOP,NULL);mutex_lock(&control_lock);opened=0;mutex_unlock(&control_lock);return r;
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
