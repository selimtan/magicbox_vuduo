/* Original Duo native game scheduling; all changes belong to this process. */
#ifndef MAGICBOX_GAME_SCHEDULE_H
#define MAGICBOX_GAME_SCHEDULE_H
#include <sched.h>
#include <sys/resource.h>
#include <unistd.h>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <stdexcept>
static inline void mbGamePinCPU(unsigned cpu){
#if defined(__mips__)
 cpu_set_t mask;CPU_ZERO(&mask);CPU_SET(cpu,&mask);
 if(sysconf(_SC_NPROCESSORS_ONLN)<2||sched_setaffinity(0,sizeof(mask),&mask)||setpriority(PRIO_PROCESS,0,-10)){
  fprintf(stderr,"GAME_SCHEDULING_ERROR cpu=%u errno=%d %s\n",cpu,errno,strerror(errno));
  throw std::runtime_error("Oyun motoru için işlemci kaynağı ayrılamadı.");
 }
#else
 (void)cpu;
#endif
}
#endif
