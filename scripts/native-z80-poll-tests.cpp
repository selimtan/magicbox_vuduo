// MIPS/o32 differential test: exact CPU state at every cycle cut.
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cstddef>
#include <initializer_list>
typedef unsigned UINT32;
#include "cz80.h"
extern "C" int MagicBoxZ80StableYMPort;
static unsigned char memory[65536];static cz80_struc *current;
static unsigned status,expire;static bool busy;
static unsigned char in(unsigned short){unsigned elapsed=current->nCyclesSegment-current->nCyclesLeft;if(busy&&elapsed>=expire)busy=false;return status|(busy?0x80:0);}
static void out(unsigned short,unsigned char){}
static unsigned char read(unsigned short at){return memory[at];}
static void write(unsigned short at,unsigned char value){memory[at]=value;}
struct Result {unsigned char registers[offsetof(cz80_struc,Fetch)];bool busy;int done;};
static Result run(unsigned cycles,unsigned pc,unsigned af,unsigned irq,bool accelerated){
 memset(memory,0,sizeof(memory));const unsigned char code[]={0xdb,0x80,0x1f,0x30,0xfb,0x76};memcpy(memory+0x100,code,sizeof(code));
 cz80_struc cpu;Cz80_Init(&cpu);cpu.AF.W=af;cpu.SP.W=0xf000;cpu.BasePC=(unsigned)memory;cpu.PC=(unsigned)memory+pc;cpu.nEI=1;cpu.nInterruptLatch=irq?CZ80_IRQSTATUS_ACK:CZ80_IRQSTATUS_NONE;cpu.IFF.W=irq==2?0x0101:0;cpu.IM=1;
 for(unsigned i=0;i<CZ80_FETCH_BANK;++i){cpu.Fetch[i]=memory;cpu.FetchData[i]=memory;cpu.Read[i]=memory;cpu.Write[i]=memory;}
 cpu.Read_Byte=read;cpu.Write_Byte=write;cpu.IN_Port=in;cpu.OUT_Port=out;cpu.nCyclesSegment=cpu.nCyclesLeft=cycles;current=&cpu;busy=true;MagicBoxZ80StableYMPort=accelerated;const int done=Cz80_Exec(&cpu);Result result{};memcpy(result.registers,&cpu,sizeof(result.registers));result.busy=busy;result.done=done;return result;
}
int main(){Cz80_InitFlags();unsigned cases=0;for(unsigned cycles=1;cycles<=180;++cycles)for(unsigned pc: {0x100U,0x102U,0x103U})for(unsigned af: {0U,0xffU,0xff00U,0xffffU})for(unsigned irq=0;irq<3;++irq)for(unsigned st: {0U,1U,2U,0x38U})for(unsigned ex: {0U,20U,100U,799U,10000U}){status=st;expire=ex;auto a=run(cycles,pc,af,irq,false),b=run(cycles,pc,af,irq,true);if(memcmp(a.registers,b.registers,sizeof(a.registers))||a.busy!=b.busy||a.done!=b.done){fprintf(stderr,"POLL_MISMATCH cycles=%u pc=%x af=%x irq=%u status=%x expiry=%u done=%d/%d\n",cycles,pc,af,irq,st,ex,a.done,b.done);for(unsigned i=0;i<sizeof(a.registers);++i)if(a.registers[i]!=b.registers[i])fprintf(stderr,"byte %u %02x/%02x\n",i,a.registers[i],b.registers[i]);return 1;}++cases;}printf("PASS exact Z80 polling state: %u cycle/status/IRQ/busy-expiry cases\n",cases);}
