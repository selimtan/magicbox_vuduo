#include <lib/magicbox/curltransfer.h>
#include <cassert>
#include <iostream>
#include <stdexcept>
#include <string>

struct Body { std::string text;std::atomic<bool> received{false}; };
static size_t receive(char* data,size_t count,size_t size,void* context) {
	auto& body=*static_cast<Body*>(context);body.text.append(data,count*size);body.received=true;return count*size;
}
static CURL* request(const std::string& url,Body& body) {
	CURL* easy=curl_easy_init();assert(easy);
	curl_easy_setopt(easy,CURLOPT_URL,url.c_str());curl_easy_setopt(easy,CURLOPT_PROXY,"");
	curl_easy_setopt(easy,CURLOPT_TIMEOUT_MS,3000L);curl_easy_setopt(easy,CURLOPT_NOSIGNAL,1L);
	curl_easy_setopt(easy,CURLOPT_WRITEFUNCTION,receive);curl_easy_setopt(easy,CURLOPT_WRITEDATA,&body);
	return easy;
}
int main(int argc,char** argv) {
	assert(argc==2);curl_global_init(CURL_GLOBAL_ALL);std::string base=argv[1];
	Body stalled;CURL* easy=request(base+"/stall",stalled);std::atomic<bool> stop{false};CURLcode code=CURLE_FAILED_INIT;
	std::thread worker([&] { code=MagicBox::performCancellable(easy,stop); });
	auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);
	while(!stalled.received && std::chrono::steady_clock::now()<deadline)std::this_thread::sleep_for(std::chrono::milliseconds(1));
	if(!stalled.received) { stop=true;worker.join();curl_easy_cleanup(easy);throw std::runtime_error("The local fixture did not begin a body transfer"); }
	std::this_thread::sleep_for(std::chrono::milliseconds(80));
	auto started=std::chrono::steady_clock::now();stop=true;worker.join();
	double elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
	assert(code==CURLE_ABORTED_BY_CALLBACK && elapsed<200 && stalled.text=="x");curl_easy_cleanup(easy);
	Body normal;easy=request(base+"/ok",normal);stop=false;
	assert(MagicBox::performCancellable(easy,stop)==CURLE_OK);
	long status=0;curl_easy_getinfo(easy,CURLINFO_RESPONSE_CODE,&status);assert(status==200 && normal.text=="fixture-ok");curl_easy_cleanup(easy);
	Body cancelled;easy=request(base+"/never",cancelled);stop=true;
	assert(MagicBox::performCancellable(easy,stop)==CURLE_ABORTED_BY_CALLBACK && cancelled.text.empty());curl_easy_cleanup(easy);
	curl_global_cleanup();
	std::cout<<"{\"cancel_ms\":"<<elapsed<<",\"stalled_body_cancelled\":true,\"normal_response_verified\":true,\"pre_cancelled_no_transfer\":true}"<<std::endl;
}
