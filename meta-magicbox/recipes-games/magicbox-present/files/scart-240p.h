/* SPDX-License-Identifier: GPL-2.0-only */
/* SCART 240p mode switch adapted from OpenCRT's vu_lowres for the BCM7335.
 * The presenter owns the scanout and calls this code under control_lock.
 */
#ifndef MAGICBOX_SCART_240P_H
#define MAGICBOX_SCART_240P_H

#include "scart-240p-profile.h"

#define SCART_PAL_NEXUS 13
#define SCART_NTSC_NEXUS 1
#define SCART_240P_NEXUS 39
#define SCART_PAL_BFMT 7
#define SCART_NTSC_BFMT 0
#define SCART_240P_BFMT 36
#define SCART_240P_WIDTH 720
#define SCART_240P_HEIGHT 240

#define SCART_FORMAT_TABLE 0x4cd0
#define SCART_PAL_PROGRAM 0x5dc6c
#define SCART_NTSC_PROGRAM 0x5d860
#define SCART_CAPS_TABLE 0x5a7a0
#define SCART_SUPPORT_TABLE 0x5b158

struct scart_format { u32 words[18]; };
struct scart_encoder_patch {
 unsigned index;
 u32 original,progressive;
};
struct scart_scan_profile {
 unsigned nexus,bfmt,sd_height,horizontal,sd_lines,lines,program,patch_count;
 const struct scart_encoder_patch *patches;
};
struct scart_240p {
 struct module *driver;
 const struct scart_scan_profile *profile;
 unsigned long text,rodata;
 void *display,*bvdc,*registers,*framebuffer;
 u32 encoder_ram;
 u32 display_settings[12],graphics[16],windows[2][23];
 struct scart_format old_format;
 u32 old_support[6],old_caps[5],dacs[4];
 int output_count;
 bool pending;
};

#define SCART_FN(mode,type,name) ((type)((mode)->text+OFF_##name))
typedef void (*scart_lock_t)(void);
typedef const struct scart_format *(*scart_get_format_t)(void *);
typedef u32 (*scart_read_t)(void *,u32);
typedef void (*scart_write_t)(void *,u32,u32);

static const struct scart_encoder_patch scart_pal_patches[]={
 {26,0x00454022,0x00454052},
 {28,0x0041c23c,0x0041c1dc},
 {29,0x0040c002,0x0040c034},
 {31,0x004c2005,0x00814000},
};
/* Scan 240 active lines and repeat the first NTSC field at a full-line
 * boundary. The existing PAL profile has its own encoder instructions.
 */
static const struct scart_encoder_patch scart_ntsc_patches[]={
 {29,0x0041c1e2,0x0041c1e0},
 {32,0x0082d001,0x00814000},
};
static const struct scart_scan_profile scart_profiles[]={
 {SCART_PAL_NEXUS,SCART_PAL_BFMT,576,864,625,313,SCART_PAL_PROGRAM,
  ARRAY_SIZE(scart_pal_patches),scart_pal_patches},
 {SCART_NTSC_NEXUS,SCART_NTSC_BFMT,482,858,525,263,SCART_NTSC_PROGRAM,
  ARRAY_SIZE(scart_ntsc_patches),scart_ntsc_patches},
};
/* Validate the live VEC line counter before the presenter takes scanout.
 * NTSC 263 lines at 858 samples and 13.5 MHz take about 16.72 ms.
 */
static unsigned scart_ntsc_line_peak,scart_ntsc_frame_us,scart_ntsc_wraps;
module_param(scart_ntsc_line_peak,uint,0444);
module_param(scart_ntsc_frame_us,uint,0444);
module_param(scart_ntsc_wraps,uint,0444);

static int scart_compare_periods(const void *lhs,const void *rhs)
{
 const u32 a=*(const u32 *)lhs,b=*(const u32 *)rhs;
 return (a>b)-(a<b);
}

static bool scart_verify_ntsc_timing(const struct scart_240p *mode)
{
 const s64 end=ktime_to_ns(ktime_get())+160000000;
 s64 last_wrap=0;
 u32 periods[12];
 unsigned previous=0,intervals=0;
 scart_ntsc_line_peak=scart_ntsc_frame_us=scart_ntsc_wraps=0;
 while(ktime_to_ns(ktime_get())<end){
  const unsigned line=SCART_FN(mode,scart_read_t,READ_REGISTER)
   (mode->registers,mode->encoder_ram-0x18);
  const s64 now=ktime_to_ns(ktime_get());
  if(line>scart_ntsc_line_peak)scart_ntsc_line_peak=line;
  if(previous>line+120){
   if(last_wrap&&intervals<ARRAY_SIZE(periods))
    periods[intervals++]=div_s64(now-last_wrap,1000);
   last_wrap=now;
   ++scart_ntsc_wraps;
  }
  previous=line;
  usleep_range(35,55);
 }
 /* Polling can observe a wrap late while the game is loading. Use the
  * median cadence and the independently sampled line bound.
  */
 if(intervals<4)return false;
 sort(periods,intervals,sizeof(periods[0]),scart_compare_periods,NULL);
 scart_ntsc_frame_us=periods[intervals/2];
 return scart_ntsc_line_peak>=mode->profile->lines-5&&
  scart_ntsc_line_peak<=mode->profile->lines&&
  scart_ntsc_frame_us>=15800&&scart_ntsc_frame_us<=17700;
}

static bool scart_pointer(const void *pointer)
{
 unsigned long address=(unsigned long)pointer;
 return address>=0x80000000UL&&address<0xff000000UL&&!(address&3);
}

static void *scart_table(const struct scart_240p *mode,unsigned offset)
{
 return (void *)(mode->rodata+offset);
}

static void *scart_window(const struct scart_240p *mode,unsigned index)
{
 return (char *)mode->display+0xc8+index*0x330;
}

static int scart_output_count(const struct scart_240p *mode)
{
 void *link=*(void **)((char *)mode->display+0x7c4);
 int count=0;
 while(link){
  if(!scart_pointer(link)||++count>8||*(void **)((char *)link+8)!=mode->display)
   return -EPROTO;
  link=*(void **)link;
 }
 return count;
}

static bool scart_dacs_unchanged(const struct scart_240p *mode)
{
 return !memcmp((char *)mode->bvdc+0x18,mode->dacs,sizeof(mode->dacs))&&
        !memcmp((char *)mode->bvdc+0x310,mode->dacs,sizeof(mode->dacs))&&
        scart_output_count(mode)==mode->output_count;
}

static int scart_apply(const struct scart_240p *mode,const u32 *settings)
{
 void *links[8],*link;
 u8 sd_only[8];
 unsigned count=0,i;
 int r=-EPROTO;

 /* Use the vendor's full mode transition with the existing SD DAC route.
  * The SDK normally removes SD-only connections for progressive modes.
  */
 SCART_FN(mode,scart_lock_t,LOCK_DISPLAY)();
 for(link=*(void **)((char *)mode->display+0x7c4);link;link=*(void **)link){
  if(!scart_pointer(link)||count==ARRAY_SIZE(links))goto unlock;
  links[count]=link;
  sd_only[count++]=*(u8 *)((char *)link+0x1c);
 }
 for(i=0;i<count;++i)*(u8 *)((char *)links[i]+0x1c)=0;
 r=SCART_FN(mode,setter_t,SET_SETTINGS_IMPL)(mode->display,settings);
 for(i=0;i<count;++i)*(u8 *)((char *)links[i]+0x1c)=sd_only[i];
 unlock:
 SCART_FN(mode,scart_lock_t,UNLOCK_DISPLAY)();
 msleep(60);
 return r?-EIO:0;
}

static bool scart_mode_matches(const struct scart_240p *mode,bool progressive)
{
 const struct scart_scan_profile *profile=mode->profile;
 const struct scart_format *format=SCART_FN(mode,scart_get_format_t,GET_BVDC_FORMAT)(mode->bvdc);
 u32 state[12];
 unsigned i;
 if(!scart_pointer(format))return false;
 get_display(mode->display,state);
 if(progressive){
  if(state[2]!=SCART_240P_NEXUS||format->words[0]!=SCART_240P_BFMT||
     format->words[1]!=SCART_240P_WIDTH||format->words[2]!=SCART_240P_HEIGHT||
     format->words[5]!=profile->horizontal||format->words[6]!=profile->lines||
     (format->words[13]&0xff))return false;
 }else if(state[2]!=profile->nexus||format->words[0]!=profile->bfmt||
           format->words[2]!=profile->sd_height||format->words[5]!=profile->horizontal||
           format->words[6]!=profile->sd_lines||
           !(format->words[13]&0xff))return false;

 for(i=0;i<profile->patch_count;++i){
  const struct scart_encoder_patch *patch=&profile->patches[i];
  if(SCART_FN(mode,scart_read_t,READ_REGISTER)(mode->registers,
      mode->encoder_ram+patch->index*4)!=(progressive?patch->progressive:patch->original))
   return false;
 }
 return scart_dacs_unchanged(mode);
}

static int scart_restore_sd(struct scart_240p *mode)
{
 const struct scart_scan_profile *profile=mode->profile;
 unsigned i;
 int r;
 u32 graphics[16];
 if(!mode->pending)return 0;
 for(i=0;i<profile->patch_count;++i){
  const struct scart_encoder_patch *patch=&profile->patches[i];
  *(u32 *)scart_table(mode,profile->program+patch->index*4)=patch->original;
 }
 wmb();
 for(i=profile->patch_count;i;--i){
  const struct scart_encoder_patch *patch=&profile->patches[i-1];
  SCART_FN(mode,scart_write_t,WRITE_REGISTER)(mode->registers,
   mode->encoder_ram+patch->index*4,patch->original);
 }
 r=scart_apply(mode,mode->display_settings);
 for(i=0;!r&&i<ARRAY_SIZE(mode->windows);++i)
  r=SCART_FN(mode,setter_t,SET_WINDOW_SETTINGS)(scart_window(mode,i),mode->windows[i]);
 if(!r)r=set_graphics(mode->display,mode->graphics);
 if(!r)r=set_framebuffer(mode->display,mode->framebuffer);
 if(r)return -EIO;
 msleep(40);
 get_graphics(mode->display,graphics);
 if(memcmp(graphics,mode->graphics,sizeof(graphics))||
    *(void **)((char *)mode->display+0x734)!=mode->framebuffer||
    !scart_mode_matches(mode,false))return -EIO;

 memcpy(scart_table(mode,SCART_FORMAT_TABLE+SCART_240P_BFMT*72),&mode->old_format,sizeof(mode->old_format));
 memcpy(scart_table(mode,SCART_CAPS_TABLE+SCART_240P_BFMT*20),mode->old_caps,sizeof(mode->old_caps));
 memcpy(scart_table(mode,SCART_SUPPORT_TABLE+SCART_240P_BFMT*24),mode->old_support,sizeof(mode->old_support));
 wmb();
 mode->pending=false;
 module_put(mode->driver);
 return 0;
}

static int scart_prepare_240p(struct scart_240p *mode,void *sd_display)
{
 unsigned long anchor=kallsyms_lookup_name("bcm7335_get_conf_data");
 const struct scart_format *standard;
 const struct scart_scan_profile *profile;
 struct scart_format format;
 u32 support[6],caps[5],settings[12],window[23];
 void *config,*vdc;
 unsigned i;
 int r=-ENODEV;

 if(mode->pending)return -EBUSY;
 if(!anchor)return -ENODEV;
 memset(mode,0,sizeof(*mode));
 mode->text=anchor-OFF_GET_CONF;
 preempt_disable();
 mode->driver=__module_address(anchor);
 if(!mode->driver||strcmp(module_name(mode->driver),"dvb_bcm7335")||
    mode->driver->module_core!=(void *)mode->text||!try_module_get(mode->driver)){
  preempt_enable();
  return -ENODEV;
 }
 preempt_enable();
 for(i=0;i<ARRAY_SIZE(abi_checks);++i)
  if(abi_checks[i].offset>=mode->driver->core_text_size||
     *(const u32 *)(mode->text+abi_checks[i].offset)!=abi_checks[i].word)goto unsupported;
 config=SCART_FN(mode,void *(*)(void),GET_CONF)();
 if(!scart_pointer(config)||*(void **)((char *)config+0xe3c)!=sd_display)goto unsupported;
 mode->display=sd_display;
 mode->bvdc=*(void **)((char *)sd_display+4);
 if(!scart_pointer(mode->bvdc))goto unsupported;
 vdc=*(void **)((char *)mode->bvdc+0x5fc);
 if(!scart_pointer(vdc))goto unsupported;
 mode->registers=*(void **)((char *)vdc+0x74);
 if(!scart_pointer(mode->registers)||*(u32 *)mode->registers!=0xb0000000||
    *(u32 *)((char *)mode->bvdc+0x658)!=0xffffe800)goto unsupported;
 mode->encoder_ram=0x181880+*(u32 *)((char *)mode->bvdc+0x658);
 get_display(sd_display,mode->display_settings);
 for(i=0;i<ARRAY_SIZE(scart_profiles);++i)
  if(mode->display_settings[2]==scart_profiles[i].nexus)break;
 if(i==ARRAY_SIZE(scart_profiles))goto unsupported;
 profile=mode->profile=&scart_profiles[i];
 mode->output_count=scart_output_count(mode);
 memcpy(mode->dacs,(char *)mode->bvdc+0x310,sizeof(mode->dacs));
 if(mode->output_count<=0||!scart_mode_matches(mode,false))goto unsupported;
 standard=SCART_FN(mode,scart_get_format_t,GET_BVDC_FORMAT)(mode->bvdc);
 mode->rodata=(unsigned long)standard-SCART_FORMAT_TABLE-profile->bfmt*72;
 /* The progressive slot is unused and the selected SD program is original. */
 memcpy(mode->old_support,scart_table(mode,SCART_SUPPORT_TABLE+SCART_240P_BFMT*24),sizeof(support));
 if(mode->old_support[0]!=SCART_240P_BFMT)goto unsupported;
 for(i=1;i<ARRAY_SIZE(support);++i)if(mode->old_support[i])goto unsupported;
 for(i=0;i<profile->patch_count;++i){
  const struct scart_encoder_patch *patch=&profile->patches[i];
  if(*(u32 *)scart_table(mode,profile->program+patch->index*4)!=patch->original)goto unsupported;
 }
 memcpy(mode->old_caps,scart_table(mode,SCART_CAPS_TABLE+SCART_240P_BFMT*20),sizeof(caps));
 memcpy(&mode->old_format,scart_table(mode,SCART_FORMAT_TABLE+SCART_240P_BFMT*72),sizeof(mode->old_format));
 get_graphics(sd_display,mode->graphics);
 mode->framebuffer=*(void **)((char *)sd_display+0x734);
 if(!scart_pointer(mode->framebuffer)||mode->display_settings[9]||mode->display_settings[10]||
    mode->display_settings[11]||mode->graphics[9]||mode->graphics[10]||mode->graphics[11])goto unsupported;
 for(i=0;i<ARRAY_SIZE(mode->windows);++i)
  SCART_FN(mode,getter_t,GET_WINDOW_SETTINGS)(scart_window(mode,i),mode->windows[i]);

 memcpy(support,scart_table(mode,SCART_SUPPORT_TABLE+profile->bfmt*24),sizeof(support));
 support[0]=SCART_240P_BFMT;
 memcpy(caps,scart_table(mode,SCART_CAPS_TABLE+profile->bfmt*20),sizeof(caps));
 caps[0]=SCART_240P_BFMT;
 format=*standard;
 format.words[0]=SCART_240P_BFMT;
 format.words[2]=format.words[4]=SCART_240P_HEIGHT;
 format.words[6]=profile->lines;
 format.words[9]=format.words[8];
 format.words[13]&=~0xffU;
 mode->pending=true;
 memcpy(scart_table(mode,SCART_FORMAT_TABLE+SCART_240P_BFMT*72),&format,sizeof(format));
 memcpy(scart_table(mode,SCART_CAPS_TABLE+SCART_240P_BFMT*20),caps,sizeof(caps));
 memcpy(scart_table(mode,SCART_SUPPORT_TABLE+SCART_240P_BFMT*24),support,sizeof(support));
 for(i=0;i<profile->patch_count;++i){
  const struct scart_encoder_patch *patch=&profile->patches[i];
  *(u32 *)scart_table(mode,profile->program+patch->index*4)=patch->progressive;
 }
 wmb();

 memcpy(settings,mode->display_settings,sizeof(settings));
 settings[2]=SCART_240P_NEXUS;
 r=scart_apply(mode,settings);
 for(i=0;!r&&i<ARRAY_SIZE(mode->windows);++i){
  memcpy(window,mode->windows[i],sizeof(window));
  window[0]=60;
  window[1]=(SCART_240P_HEIGHT<<16)|600;
  r=SCART_FN(mode,setter_t,SET_WINDOW_SETTINGS)(scart_window(mode,i),window);
 }
 if(!r&&!scart_mode_matches(mode,true))r=-EIO;
 if(!r&&profile->nexus==SCART_NTSC_NEXUS&&!scart_verify_ntsc_timing(mode))r=-ERANGE;
 /* The presenter now installs its own native-sized graphics surface. */
 return r;

 unsupported:
 module_put(mode->driver);
 return r;
}

#endif
