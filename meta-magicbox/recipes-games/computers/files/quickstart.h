#ifndef MAGICBOX_COMPUTER_QUICKSTART_H
#define MAGICBOX_COMPUTER_QUICKSTART_H
#include <openssl/evp.h>
#include <zlib.h>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <unistd.h>
namespace MagicBoxStart {
inline std::string fileHash(const std::string &path) {
    auto *file=fopen(path.c_str(),"rb");if(!file)return {};
    EVP_MD_CTX *context=EVP_MD_CTX_new();if(!context){fclose(file);return {};}
    EVP_DigestInit_ex(context,EVP_sha256(),nullptr);unsigned char block[65536],hash[32];size_t n;
    while((n=fread(block,1,sizeof(block),file)))EVP_DigestUpdate(context,block,n);
    bool okay=!ferror(file);fclose(file);if(!okay){EVP_MD_CTX_free(context);return {};}
    unsigned length=0;EVP_DigestFinal_ex(context,hash,&length);EVP_MD_CTX_free(context);
    if(length!=32)return {};
    char text[65];
    for(unsigned i=0;i<32;++i)snprintf(text+i*2,3,"%02x",hash[i]);
    return text;
}
inline std::string digestBytes(const unsigned char *data,size_t bytes) {
    unsigned char hash[32];unsigned length=0;
    if(!EVP_Digest(data,bytes,hash,&length,EVP_sha256(),nullptr)||length!=32)return {};
    char text[65];for(unsigned i=0;i<32;++i)snprintf(text+i*2,3,"%02x",hash[i]);
    return text;
}
inline std::string profileHash(const std::string &path) {
    std::ifstream file(path,std::ios::binary);unsigned char header[1024]{};
    file.read(reinterpret_cast<char*>(header),sizeof(header));
    if(file.gcount()==1024&&!memcmp(header+1000,"MBOXWHD1",8)) {
        char text[65];for(unsigned i=0;i<32;++i)snprintf(text+i*2,3,"%02x",header[960+i]);
        return text;
    }
    // D64 profiles follow the first loadable program, independent of scores.
    std::string extension=std::filesystem::path(path).extension();
    if(extension!=".d64"&&extension!=".D64")return fileHash(path);
    file.clear();file.seekg(0,std::ios::end);auto size=file.tellg();
    if(size<174848||size>200000)return fileHash(path);
    file.seekg(0);std::vector<unsigned char> disk(static_cast<size_t>(size));file.read(reinterpret_cast<char*>(disk.data()),disk.size());
    if(!file)return {};
    auto offset=[](unsigned track,unsigned sector)->size_t {
        if(track<1||track>35)return size_t(-1);
        unsigned count=track<18?21:track<25?19:track<31?18:17;if(sector>=count)return size_t(-1);
        size_t n=sector;for(unsigned t=1;t<track;++t)n+=t<18?21:t<25?19:t<31?18:17;return n*256;
    };
    unsigned track=18,sector=1;bool seen[683]{};
    for(unsigned directory=0;track&&directory<20;++directory) {
        auto at=offset(track,sector);if(at==size_t(-1)||seen[at/256])break;seen[at/256]=true;
        for(unsigned entry=0;entry<8;++entry) {
            const auto *r=disk.data()+at+entry*32;if((r[2]&7)!=2)continue;
            unsigned t=r[3],s=r[4];std::vector<unsigned char> program;bool visited[683]{};
            while(t) {
                auto p=offset(t,s);if(p==size_t(-1)||visited[p/256])return fileHash(path);visited[p/256]=true;
                const auto *block=disk.data()+p;unsigned n=block[0]?254:block[1]?block[1]-1:0;
                program.insert(program.end(),block+2,block+2+n);t=block[0];s=block[1];
            }
            if(!program.empty())return digestBytes(program.data(),program.size());
        }
        track=disk[at];sector=disk[at+1];
    }
    return fileHash(path);
}
struct Key { unsigned frame=0,mask=0; };
struct Profile {
    unsigned frames=0,port=2,startKey=32,playStartKey=32;
    unsigned slowramKiB=0,firstPad=1,playPad=1;
    std::vector<Key> keys;
};
inline Profile profile(const std::string &hash,const std::string &directory) {
    std::ifstream file(directory+"/startpoints.tsv");std::string line;
    while(std::getline(file,line)) {
        std::istringstream values(line);std::string id;Profile result;
        if(!(values>>id>>result.frames>>result.port>>result.startKey>>result.playStartKey)||id!=hash||!result.frames||result.frames>30000||result.port>2||result.startKey>319||result.playStartKey>319)continue;
        std::string token;
        while(values>>token) {
            const auto equal=token.find('=');
            std::istringstream number(equal==std::string::npos?token:token.substr(equal+1));
            unsigned value=0;char extra;
            if(!(number>>value)||(number>>extra))return {};
            if(equal!=std::string::npos) {
                const auto name=token.substr(0,equal);
                if(name=="ram"&&value<=1536&&value%512==0)result.slowramKiB=value;
                else if(name=="firstpad"&&value<=65535)result.firstPad=value;
                else if(name=="playpad"&&value<=65535)result.playPad=value;
                else return {};
                continue;
            }
            Key key;key.frame=value;
            if(!(values>>key.mask)||key.frame>result.frames||key.mask>65535||result.keys.size()>=128)return {};
            result.keys.push_back(key);
        }
        return result;
    }
    return {};
}
class Cache {
    std::string path;
    size_t bytes=0;
public:
    Cache(const std::string &save,const std::string &rom,const std::string &core,
          const std::string &firmware,size_t n,
          const std::string &profiles="/usr/share/magicbox/games"):bytes(n) {
        if(!bytes||bytes>32*1024*1024)return;
        auto a=fileHash(rom),b=fileHash(core),c=fileHash(firmware+"/kick13.rom"),d=fileHash(firmware+"/kick20.rom");
        if(a.size()!=64||b.size()!=64)return;
        std::string identity=a+b+c+d+fileHash(profiles+"/startpoints.tsv");unsigned char hash[32];
        unsigned length=0;EVP_Digest(identity.data(),identity.size(),hash,&length,EVP_sha256(),nullptr);
        if(length!=32)return;
        char key[65];
        for(unsigned i=0;i<32;++i)snprintf(key+i*2,3,"%02x",hash[i]);
        std::error_code error;auto folder=std::filesystem::path(save)/"initial";
        std::filesystem::create_directories(folder,error);if(error)return;
        path=(folder/(std::string(key)+".state.gz")).string();
    }
    template<class Load> bool load(Load apply) {
        if(path.empty())return false;
        gzFile file=gzopen(path.c_str(),"rb");if(!file)return false;
        unsigned char header[12];bool okay=gzread(file,header,12)==12;
        uint32_t size=0;if(okay)memcpy(&size,header+8,4);
        okay=okay&&!memcmp(header,"MBSTART1",8)&&size==bytes;
        std::vector<unsigned char> state;if(okay) {state.resize(bytes);okay=gzread(file,state.data(),bytes)==static_cast<int>(bytes);}
        unsigned char extra;okay=okay&&gzread(file,&extra,1)==0;okay=gzclose(file)==Z_OK&&okay;
        return okay&&apply(state.data(),state.size());
    }
    template<class Save> bool store(Save capture) {
        if(path.empty())return false;
        std::vector<unsigned char> state(bytes);if(!capture(state.data(),bytes))return false;
        std::string temporary=path+".XXXXXX";std::vector<char> name(temporary.begin(),temporary.end());name.push_back(0);
        int fd=mkstemp(name.data());if(fd<0)return false;
        gzFile file=gzdopen(fd,"wb1");if(!file){close(fd);unlink(name.data());return false;}
        unsigned char header[12];memcpy(header,"MBSTART1",8);uint32_t size=bytes;memcpy(header+8,&size,4);
        bool okay=gzwrite(file,header,12)==12&&gzwrite(file,state.data(),bytes)==static_cast<int>(bytes);
        okay=gzclose(file)==Z_OK&&okay;
        if(okay)okay=rename(name.data(),path.c_str())==0;
        if(!okay)unlink(name.data());
        return okay;
    }
};
}
#endif
