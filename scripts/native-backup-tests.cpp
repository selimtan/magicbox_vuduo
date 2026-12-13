// Exercise the real encrypted backup/restore and refusal paths on temporary files.
#include <lib/magicbox/backup.h>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <unistd.h>
namespace fs=std::filesystem;
std::string read(const fs::path& path){std::ifstream in(path,std::ios::binary);return {std::istreambuf_iterator<char>(in),{}};}
void write(const fs::path& path,const std::string& value){std::ofstream out(path,std::ios::binary);out<<value;}
int main(){
 char temporary[]="/tmp/magicbox-backup-XXXXXX";assert(mkdtemp(temporary));fs::path base(temporary),root=base/"config",disk=base/"disk";fs::create_directories(root/"magicbox-nostalji");fs::create_directory(disk);
 write(root/"settings","config.keep=original\n");write(root/"magicbox-nostalji/account.json","fake-test-credential");write(root/"unrelated","not-backed-up");
 const auto backup=MagicBox::createBackup(disk.string(),"test-password",root.string());const auto encrypted=read(backup);assert(encrypted.find("fake-test-credential")==std::string::npos&&encrypted.find("original")==std::string::npos);
 write(root/"settings","changed\n");bool refused=false;try{MagicBox::restoreBackup(backup,"wrong-password",root.string());}catch(...){refused=true;}assert(refused&&read(root/"settings")=="changed\n");
 auto broken=encrypted;broken.back()^=1;write(base/"broken.mbx",broken);refused=false;try{MagicBox::restoreBackup((base/"broken.mbx").string(),"test-password",root.string());}catch(...){refused=true;}assert(refused&&read(root/"settings")=="changed\n");
 MagicBox::restoreBackup(backup,"test-password",root.string());assert(read(root/"settings")=="config.keep=original\n");assert(read(root/"unrelated")=="not-backed-up");
 assert(!MagicBox::backupEntryAllowed("../settings")&&!MagicBox::backupEntryAllowed("/etc/shadow")&&!MagicBox::backupEntryAllowed("magicbox-nostalji/../settings")&&!MagicBox::backupEntryAllowed("magicbox-nostalji/account.json.incoming"));
 fs::remove(root/"settings");write(base/"outside","unchanged");fs::create_symlink(base/"outside",root/"settings");refused=false;try{MagicBox::restoreBackup(backup,"test-password",root.string());}catch(...){refused=true;}assert(refused&&read(base/"outside")=="unchanged");
 const auto largeRoot=base/"large-config",largeDisk=base/"large-disk";fs::create_directories(largeRoot);fs::create_directory(largeDisk);
 write(largeRoot/"lamedb",std::string(4*1024*1024,'a'));write(largeRoot/"lamedb5",std::string(4*1024*1024,'b'));
 refused=false;try{MagicBox::createBackup(largeDisk.string(),"test-password",largeRoot.string());}catch(...){refused=true;}assert(refused&&fs::is_empty(largeDisk));
 const auto emptyRoot=base/"empty-config";fs::create_directory(emptyRoot);refused=false;try{MagicBox::createBackup(largeDisk.string(),"test-password",emptyRoot.string());}catch(...){refused=true;}assert(refused&&fs::is_empty(largeDisk));
 fs::remove_all(base);std::cout<<"PASS native encrypted backup round trip, wrong password, tampering, path limits and symlink refusal\n";
}
