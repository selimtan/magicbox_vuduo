// Host-only provider contract probe. Account JSON enters stdin, never stdout.
#include "model.h"
#include <curl/curl.h>
#include <json-c/json.h>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <future>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <unistd.h>

namespace {
std::string field(json_object* object,const char* name) {
	json_object* value=nullptr;
	return json_object_object_get_ex(object,name,&value)&&value ? json_object_get_string(value) : "";
}
template<typename F> std::shared_ptr<MagicBox::Page> wait(F action) {
	auto promise=std::make_shared<std::promise<std::shared_ptr<MagicBox::Page>>>();auto future=promise->get_future();
	action([promise](auto page){promise->set_value(page);});
	if(future.wait_for(std::chrono::seconds(20))!=std::future_status::ready)throw std::runtime_error("timeout");
	return future.get();
}
std::string nameKey(std::string text) {
	for(const auto& letter:{std::string("İ"),std::string("ı")})
		for(size_t at=0;(at=text.find(letter,at))!=std::string::npos;++at)text.replace(at,letter.size(),"i");
	std::string result;for(unsigned char c:text)if(c<128 && std::isalnum(c))result+=std::tolower(c);
	return result;
}
std::string get(const std::string& url) {
	auto curl=curl_easy_init();if(!curl)throw std::runtime_error("curl");std::string data;
	curl_easy_setopt(curl,CURLOPT_URL,url.c_str());curl_easy_setopt(curl,CURLOPT_TIMEOUT,15L);
	curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,+[](char* bytes,size_t a,size_t b,void* context)->size_t {
		auto& body=*static_cast<std::string*>(context);if(body.size()+a*b>2*1024*1024)return 0;
		body.append(bytes,a*b);return a*b;
	});
	curl_easy_setopt(curl,CURLOPT_WRITEDATA,&data);auto result=curl_easy_perform(curl);long status=0;
	curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&status);curl_easy_cleanup(curl);
	if(result!=CURLE_OK || status!=200)throw std::runtime_error("playlist");
	return data;
}
}
int main() {
	std::string phase="input";char pattern[]="/tmp/magicbox-provider-probe.XXXXXX";
	const char* directory=mkdtemp(pattern);if(!directory)return 2;
	int status=1;
	try {
		std::string input{std::istreambuf_iterator<char>(std::cin),{}};
		auto root=json_tokener_parse(input.c_str());if(!root)throw std::runtime_error("json");
		MagicBox::Account account{field(root,"url"),field(root,"username"),field(root,"password"),field(root,"output")};
		json_object_put(root);account=MagicBox::Model::normalize(account);
		MagicBox::Paths paths;std::string base=directory;
		paths.account=base+"/normal/account.json";paths.nostaljiAccount=base+"/nostalji/account.json";
		paths.favorites=base+"/favorites.json";paths.cache=base+"/cache";
		{
			MagicBox::Model model(paths);phase="native-account-auth";
			auto login=wait([&](auto callback){model.saveAccount(account,callback,true);});
			if(!login->error.empty())throw std::runtime_error("auth");
			phase="native-name-resolution";
			auto page=wait([&](auto callback){model.request("nostalji",callback,true);});
			if(!page->error.empty() || page->rows.size()!=1 || page->rows[0].name!="Nostalji TV")throw std::runtime_error("channel");
			auto reference=model.service(page->rows[0]);size_t first=0;
			for(int i=0;i<10;++i)first=reference.find(':',first)+1;
			auto expected=reference.substr(first,reference.find(':',first)-first);
			for(size_t at=0;(at=expected.find("%3a",at))!=std::string::npos;)expected.replace(at,3,":");
			phase="provider-playlist-match";
			auto list=get(account.url+"/get.php?username="+MagicBox::Model::quote(account.username)+"&password="+MagicBox::Model::quote(account.password)+"&type=m3u_plus&output="+MagicBox::Model::quote(account.output));
			std::istringstream lines(list);std::string line;bool selected=false,matched=false;unsigned count=0;
			while(std::getline(lines,line)) {
				if(!line.empty() && line.back()=='\r')line.pop_back();
				if(line.rfind("#EXTINF:",0)==0)selected=nameKey(line.substr(line.rfind(',')+1))=="nostaljitv";
				else if(!line.empty() && line[0]!='#') {
					if(selected){++count;matched=line==expected;}selected=false;
				}
			}
			if(count!=1 || !matched)throw std::runtime_error("route");
			std::cout<<"{\"passed\":true,\"native_cpp_model_auth\":true,\"unique_channel_name\":true,\"service_url_matches_provider_playlist\":true,\"receiver_playback_verified\":false}\n";
			status=0;
		}
	} catch(...) {
		std::cout<<"{\"passed\":false,\"phase\":\""<<phase<<"\",\"receiver_playback_verified\":false}\n";
	}
	std::filesystem::remove_all(directory);return status;
}
