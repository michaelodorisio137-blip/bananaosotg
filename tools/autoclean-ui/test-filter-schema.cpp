#include "settings_defaults.h"
#include <cassert>
#include <iostream>
int main() {
 using namespace banana;
 assert(settingDefault("rgds_psx_texfilter")=="nearest");
 assert(settingDefault("rgds_saturn_texfilter")=="point");
 assert(settingValid("rgds_psx_texfilter","nearest")&&settingValid("rgds_psx_texfilter","bilinear")&&!settingValid("rgds_psx_texfilter","3point"));
 assert(settingValid("rgds_saturn_texfilter","point")&&settingValid("rgds_saturn_texfilter","bilinear")&&!settingValid("rgds_saturn_texfilter","nearest"));
 assert(settingIsEmulator("rgds_psx_texfilter")&&settingIsEmulator("rgds_saturn_texfilter"));
 std::cout<<"PASS filter defaults and explicit value validation\n";
}
