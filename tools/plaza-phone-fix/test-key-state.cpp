#include "mod_native.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
int main(){
 using namespace banana::modnative;
 char dir[]="/tmp/plaza-key-state-XXXXXX";assert(mkdtemp(dir));
 std::string base=dir, privatePath=base+"/posix", fallback=base+"/session", shared=base+"/shared";
 assert(keyState(privatePath,fallback)==privatePath);
 assert(privateKeyDir(privatePath));assert(!keyAvailable(privatePath));
 assert(saveKey(privatePath,"fixture-only-posix"));assert(keyAvailable(privatePath));
 assert(mkdir(shared.c_str(),0755)==0);chmod(shared.c_str(),0777);
 assert(keyState(shared,fallback)==fallback);
 assert(privateKeyDir(fallback));assert(!keyAvailable(fallback));
 assert(saveKey(fallback,"fixture-only-session"));assert(keyAvailable(fallback));
 assert(!std::filesystem::exists(shared+"/plaza.key"));
 assert(!saveKey(shared,"unsafe"));assert(!keyAvailable(shared));
 std::filesystem::remove(base+"/session/plaza.key");
 assert(!keyAvailable(fallback));assert(keyAvailable(privatePath)); // simulated reboot, only session key disappears
 std::filesystem::remove_all(base);
 std::cout<<"PASS owner-only POSIX key, insecure-exFAT fallback, no shared secret, private file access, reboot behavior\n";
}
