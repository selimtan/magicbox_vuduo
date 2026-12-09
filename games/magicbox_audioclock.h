/* Continuous audio follows the computer core's actual processing capacity. */
#ifndef MAGICBOX_COMPUTER_AUDIOCLOCK_H
#define MAGICBOX_COMPUTER_AUDIOCLOCK_H
#include <algorithm>
#include <cmath>
namespace MagicBoxAudio {
class Clock {
    double nominalRate=44100, fps=50, work=0, samples=0;
    unsigned frames=0;
public:
    void configure(double rate,double frequency){nominalRate=rate;fps=frequency;reset();}
    void reset(){work=samples=0;frames=0;}
    double frame(unsigned count,double seconds,unsigned queued,unsigned target){
        if(!count||!std::isfinite(seconds)||seconds<0)return 0;
        samples+=count;work+=seconds;
        if(++frames<5)return 0;
        const double duration=std::max(work,frames/fps);
        const double error=target?std::clamp((double(queued)-target)/target,-1.0,1.0):0;
        const double rate=std::clamp(samples/duration*(1+error*.15),nominalRate*.35,nominalRate*1.05);
        reset();return rate;
    }
};
}
#endif
