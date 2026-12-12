/* Compare the patched CZ80 decoder with exact zero-counter batching disabled
 * and enabled. Covers every budget from 1 to 1200 cycles, IRQ/EI/HALT,
 * writable code, handler-backed RAM and three QSound driver layouts.
 * Link with the patched CPS2 src/cpu/cz80/cz80.o and include its directory. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef uint32_t UINT32;
#include "cz80.h"
extern int MBZ80CounterWaitEnabled;extern unsigned long long MBZ80CounterWaitCycles;
static unsigned char rom[65536],mirror[65536],ram[65536],before[4096],expected[4096];
static unsigned char readByte(unsigned short a){return ram[a];}
static void writeByte(unsigned short a,unsigned char v){ram[a]=v;}
static unsigned char inPort(unsigned short a){return a&255;}
static void outPort(unsigned short a,unsigned char v){(void)a;(void)v;}
static void init(cz80_struc *c,unsigned pc,unsigned budget,unsigned scenario){
 Cz80_Init(c);for(unsigned i=0;i<CZ80_FETCH_BANK;++i){c->Fetch[i]=rom;c->FetchData[i]=rom;c->Read[i]=ram;c->Write[i]=ram;}c->Write[1]=0;
 if(scenario==11)c->Write[1]=rom;if(scenario==12)c->FetchData[1]=mirror;if(scenario==13)c->Read[0xf0]=0;if(scenario==14)c->Write[0xf0]=0;
 c->Read_Byte=readByte;c->Write_Byte=writeByte;c->IN_Port=inPort;c->OUT_Port=outPort;
 c->AF.W=scenario==1?0x8f01:0x0044;c->HL.W=scenario==1?0xf001:0xf002;c->SP.W=0xfffc;c->R.W=0x8019;c->IFF.W=0x0404;c->IM=1;
 c->nCyclesTotal=12345;c->nCyclesSegment=c->nCyclesLeft=budget;c->nInterruptLatch=CZ80_IRQSTATUS_NONE;
 if(scenario>=5&&scenario<=7)c->nEI=scenario==5?2:scenario==6?4:8;
 if(scenario==8){c->nInterruptLatch=CZ80_IRQSTATUS_ACK;c->IFF.W=0;}
 if(scenario==9)c->nInterruptLatch=CZ80_IRQSTATUS_AUTO;
 if(scenario==10)c->Halted=1;
 Cz80_Set_PC(c,pc);
}
int main(void){Cz80_InitFlags();unsigned cases=0;unsigned long long batched=0;
 for(unsigned variant=0;variant<3;++variant)for(unsigned scenario=0;scenario<16;++scenario){
  memset(rom,0,sizeof(rom));memset(ram,0,sizeof(ram));unsigned blocks=variant?3:2,start=variant?0x17d:0x19b,at=start;
  for(unsigned b=0;b+1<blocks;++b){unsigned char code[]={0x21,b?3:1,0xf0,0x7e,0xb7,0x28,4,0x35,0xcd,0x71,2};if(b){code[9]=variant==1?0x39:0x29;code[10]=variant==1?0x32:0x31;}memcpy(rom+at,code,sizeof(code));at+=sizeof(code);}
  unsigned char last[]={0x21,2,0xf0,0x7e,0xb7,0x28,(unsigned char)(-(int)((blocks-1)*11+7)),0x76};memcpy(rom+at,last,sizeof(last));
  if(scenario==15)rom[start+4]=0xaf;
  memcpy(mirror,rom,sizeof(rom));if(scenario==2)ram[0xf001]=1;if(scenario==3)ram[0xf002]=1;if(scenario==4)ram[0xf003]=1;
  memcpy(before,ram+0xf000,4096);
  for(unsigned budget=1;budget<=1200;++budget){cz80_struc a,b,normalized;init(&a,start,budget,scenario);init(&b,start,budget,scenario);memcpy(ram+0xf000,before,4096);MBZ80CounterWaitEnabled=0;int ra=Cz80_Exec(&a);memcpy(expected,ram+0xf000,4096);memcpy(ram+0xf000,before,4096);
   MBZ80CounterWaitEnabled=1;unsigned long long old=MBZ80CounterWaitCycles;int rb=Cz80_Exec(&b);unsigned long long delta=MBZ80CounterWaitCycles-old;batched+=delta;normalized=b;for(unsigned i=0;i<8;++i)normalized.pzR8[i]=a.pzR8[i];for(unsigned i=0;i<4;++i)normalized.pzR16[i]=a.pzR16[i];
   if(ra!=rb||memcmp(&a,&normalized,sizeof(a))||memcmp(expected,ram+0xf000,4096)||(scenario>=11&&delta)){fprintf(stderr,"DIFF variant=%u scenario=%u budget=%u ret=%d/%d pc=%x/%x left=%d/%d AF=%x/%x HL=%x/%x batch=%llu\n",variant,scenario,budget,ra,rb,Cz80_Get_PC(&a),Cz80_Get_PC(&b),a.nCyclesLeft,b.nCyclesLeft,a.AF.W,b.AF.W,a.HL.W,b.HL.W,delta);return 1;}++cases;
  }
 }
 if(!batched){fprintf(stderr,"Wait path never ran\n");return 2;}printf("EXACT_Z80_COUNTER_CYCLES_RAM_IRQ cases=%u batched_cycles=%llu\n",cases,batched);return 0;
}
