#include "quickstart.h"
#include "audioclock.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <vector>
int main() {
    namespace fs=std::filesystem;
    char pattern[]="/tmp/magicbox-start-test-XXXXXX";auto dir=mkdtemp(pattern);assert(dir);fs::path root=dir;
    for(const auto& name:{"game.adf","core.so","kick13.rom","kick20.rom"}){std::ofstream f(root/name);f<<name;}
    std::vector<unsigned char> original(65536);for(unsigned i=0;i<original.size();++i)original[i]=i*17;
    MagicBoxStart::Cache cache(dir,(root/"game.adf").string(),(root/"core.so").string(),dir,original.size());
    unsigned loads=0;
    auto load=[&](const void *p,size_t n){++loads;return n==original.size()&&!memcmp(p,original.data(),n);};
    assert(!cache.load(load)&&loads==0);
    assert(cache.store([&](void *p,size_t n){memcpy(p,original.data(),n);return true;}));assert(cache.load(load)&&loads==1);
    {std::ofstream f(root/"game.adf",std::ios::app);f<<"changed";}
    MagicBoxStart::Cache changed(dir,(root/"game.adf").string(),(root/"core.so").string(),dir,original.size());
    assert(!changed.load(load)&&loads==1);
    for(const auto& p:fs::directory_iterator(root/"initial")){std::ofstream f(p.path(),std::ios::binary|std::ios::trunc);f<<"corrupt";}
    assert(!cache.load(load)&&loads==1);
    {std::ofstream f(root/"startpoints.tsv");f<<"id 100 2 27 32 20 8 25 0\nbad 40000 2 32 32\n";}
    auto profile=MagicBoxStart::profile("id",dir);assert(profile.frames==100&&profile.keys.size()==2&&profile.startKey==27&&profile.playStartKey==32);
    assert(MagicBoxStart::profile("bad",dir).frames==0);
    {std::ofstream f(root/"startpoints.tsv",std::ios::app);f<<"giana 7200 0 0 0 ram=1536 firstpad=1 playpad=64 7000 1 7010 0\ninvalid 100 0 32 32 ram=2048\ntruncated 100 0 32 32 10\n";}
    auto giana=MagicBoxStart::profile("giana",dir);
    assert(giana.startKey==0&&giana.playStartKey==0&&giana.slowramKiB==1536&&giana.firstPad==1&&giana.playPad==64&&giana.keys.size()==2);
    assert(MagicBoxStart::profile("invalid",dir).frames==0);
    assert(MagicBoxStart::profile("truncated",dir).frames==0);
    MagicBoxStart::Cache profiled(dir,(root/"game.adf").string(),(root/"game.adf").string(),dir,original.size(),dir);
    assert(profiled.store([&](void *p,size_t n){memcpy(p,original.data(),n);return true;}));
    assert(profiled.load(load));
    {std::ofstream f(root/"startpoints.tsv",std::ios::app);f<<"another 200 2 32\n";}
    MagicBoxStart::Cache revised(dir,(root/"game.adf").string(),(root/"game.adf").string(),dir,original.size(),dir);
    assert(!revised.load(load));
    std::vector<unsigned char> disk(174848);const size_t directory=357*256+256;
    disk[directory+2]=0x82;disk[directory+3]=1;disk[1]=6;
    const unsigned char program[]={1,8,65,66,67};memcpy(disk.data()+2,program,sizeof(program));
    auto media=root/"test.d64";
    {std::ofstream f(media,std::ios::binary);f.write(reinterpret_cast<const char*>(disk.data()),disk.size());}
    const auto identity=MagicBoxStart::profileHash(media.string()),whole=MagicBoxStart::fileHash(media.string());
    assert(identity==MagicBoxStart::digestBytes(program,sizeof(program)));
    disk[256*3+10]=99;
    {std::ofstream f(media,std::ios::binary);f.write(reinterpret_cast<const char*>(disk.data()),disk.size());}
    assert(MagicBoxStart::profileHash(media.string())==identity&&MagicBoxStart::fileHash(media.string())!=whole);
    std::vector<unsigned char> adf(1024);memcpy(adf.data()+1000,"MBOXWHD1",8);
    for(unsigned i=0;i<32;++i)adf[960+i]=i;
    auto prepared=root/"prepared.adf";
    {std::ofstream f(prepared,std::ios::binary);f.write(reinterpret_cast<const char*>(adf.data()),adf.size());}
    assert(MagicBoxStart::profileHash(prepared.string())=="000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f");
    MagicBoxAudio::Clock clock;clock.configure(22050,50);
    double rate=0;for(unsigned i=0;i<20;++i)rate=clock.frame(441,.01,6144,6144);
    assert(std::abs(rate-22050)<.01);
    for(unsigned i=0;i<20;++i)rate=clock.frame(439,.025,6144,6144);
    assert(std::abs(rate-17560)<.01);
    for(unsigned i=0;i<20;++i)rate=clock.frame(439,.01,6144,6144);
    assert(std::abs(rate-21950)<.01); // Recover full speed without following ALSA blocking.
    for(unsigned i=0;i<20;++i)rate=clock.frame(441,.01,0,6144);
    assert(rate<22050); // A depleted queue produces more output samples.
    for(unsigned i=0;i<20;++i)rate=clock.frame(441,.01,12288,6144);
    assert(rate>22050); // A full queue produces fewer output samples.
    clock.reset();assert(clock.frame(0,.01,0,6144)==0);
    fs::remove_all(root);
}
