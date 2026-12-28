#include "speaker_eq.h"
#include "settings.h"
#include "settings_defaults.h"
#include <cassert>
#include <cstdlib>
#include <cstdio>
#include <unistd.h>
#include <sys/stat.h>
static std::string value="off";
namespace banana {
 std::string getConfValue(const std::string&,const std::string&key,const std::string&def){return key=="stereo_width"?value:def;}
 std::string settingDefault(const std::string&key){assert(key=="stereo_width");return "off";}
}
int main(){
 const char*path="stereo62/test-settings-width-marker";
 std::string route=std::string(path)+"-route.conf";
 setenv("MIKEOS_STEREO_WIDTH_FILE",path,1);unlink(path);unlink(route.c_str());
 assert(banana::speakereq::applySavedWidth("."));assert(access(path,F_OK)!=0);assert(access(route.c_str(),F_OK)!=0);
 value="on";assert(banana::speakereq::applySavedWidth("."));struct stat st;assert(!stat(path,&st)&&st.st_size==2);assert(!stat(route.c_str(),&st)&&st.st_size>20);
 assert(banana::speakereq::applyWidth(false));assert(access(path,F_OK)!=0);assert(access(route.c_str(),F_OK)!=0);
 assert(banana::speakereq::applyWidth(true));assert(!stat(path,&st)&&st.st_size==2);assert(!stat(route.c_str(),&st)&&st.st_size>20);
 value="off";assert(banana::speakereq::applySavedWidth("."));assert(access(path,F_OK)!=0);assert(access(route.c_str(),F_OK)!=0);
 puts("Settings live marker persistent On/Off and startup/reset helper PASS");
}
