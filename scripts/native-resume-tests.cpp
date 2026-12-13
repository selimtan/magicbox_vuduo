#include <lib/magicbox/resume.h>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <unistd.h>
int main(){char temporary[]="/tmp/magicbox-resume-XXXXXX";assert(mkdtemp(temporary));std::string root=temporary;const auto media=root+"/private-film.mkv";
assert(MagicBox::resumePosition(media,root)==0);MagicBox::saveResume(media,123*90000LL,3600*90000LL,root);assert(MagicBox::resumePosition(media,root)==123*90000LL);
std::ifstream in(root+"/resume.json");std::string text((std::istreambuf_iterator<char>(in)),{});assert(text.find("private-film")==std::string::npos);
MagicBox::saveResume(media,3590*90000LL,3600*90000LL,root);assert(MagicBox::resumePosition(media,root)==0);
const auto other=root+"/old-film.ts";std::ofstream cuts(other+".cuts",std::ios::binary);unsigned char record[12]{};std::uint64_t value=321*90000LL;for(int i=7;i>=0;--i){record[i]=value&255;value>>=8;}record[11]=3;cuts.write(reinterpret_cast<char*>(record),12);cuts.close();assert(MagicBox::resumePosition(other,root)==321*90000LL);
assert(MagicBox::resumePosition("https://example.invalid/private",root)==0);MagicBox::saveResume("https://example.invalid/private",100*90000LL,1000*90000LL,root);std::filesystem::remove_all(root);std::cout<<"PASS native media resume, legacy cue-sheet import, completion reset and no URL/path disclosure\n";}
