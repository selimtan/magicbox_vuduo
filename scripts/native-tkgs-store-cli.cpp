#include "tkgsstore.h"
#include <cerrno>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
std::string read(const char* path) { std::ifstream file(path);return {std::istreambuf_iterator<char>(file),{}}; }
extern "C" int __real_rename(const char*,const char*);
extern "C" int __wrap_rename(const char* from,const char* to) {
	if(std::getenv("MAGICBOX_TEST_FAIL_CATALOG") && std::string(to).find("magicbox-tkgs/channels.json")!=std::string::npos) { unsetenv("MAGICBOX_TEST_FAIL_CATALOG");errno=ENOSPC;return -1; }
	return __real_rename(from,to);
}
int main(int argc,char** argv) {
	try {
		if(argc<3)return 2;
		std::string command=argv[1];
		if(command=="plan" && argc==6)std::cout<<MagicBox::TKGS::plan(read(argv[2]),read(argv[3]),read(argv[4]),read(argv[5]));
		else if(command=="commit" && argc==4)std::cout<<MagicBox::TKGS::commit(read(argv[2]),argv[3]);
		else if(command=="restore")std::cout<<MagicBox::TKGS::restore(argv[2]);
		else if(command=="recover")std::cout<<MagicBox::TKGS::recover(argv[2]);
		else return 2;
		return 0;
	} catch(const std::exception& error) { std::cerr<<error.what()<<'\n';return 1; }
}
