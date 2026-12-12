#include "tkgs.h"
#include <fstream>
#include <iostream>
#include <iterator>
int main(int argc,char** argv) {
	if(argc!=2 && argc!=3)return 2;
	try {
		std::ifstream file(argv[1],std::ios::binary);
		if(argc==3 && std::string(argv[2])=="--stream") { std::cout<<MagicBox::TKGS::capture(file)<<'\n';return 0; }
		MagicBox::TKGS::Bytes bytes(std::istreambuf_iterator<char>(file),{});
		std::cout<<MagicBox::TKGS::capture(bytes)<<'\n';return 0;
	} catch(const std::exception& e) { std::cerr<<e.what()<<'\n';return 1; }
}
