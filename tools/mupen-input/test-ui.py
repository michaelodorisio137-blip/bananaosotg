#!/usr/bin/env python3
from pathlib import Path
import sys,subprocess,tempfile
root=Path(sys.argv[1])
m=(root/'main.cpp').read_text()
s=(root/'settings.cpp').read_text()
d=(root/'settings_defaults.cpp').read_text()
assert 'n64Mode != "legacy"' not in m
assert 'const bool n64Mupen = sd.id == "n64"' in m
assert 'if(n64Mupen) ra=true;' in m and 'gameScreen = n64Mupen ? 0 :' in m
assert 'n64Mupen ? n64Route : sd.run' in m
assert 'MirrorLink::approved(panel,sd.id,' in m
assert '"n64_native", "Nintendo 64"' not in s
assert s.count('"ra_swap_dpad_stick.n64"')==1
assert '{ "ra_swap_dpad_stick.n64", "off", ENUM, ON_OFF, 0, 0, true }' in d
# Execute the real inserted command selection against obsolete per-system routes;
# exact same C++ source fragment, with the production MirrorLink predicate.
a=m.index('const bool n64Mupen =')
b=m.index('const double letGo',a)
fragment=m[a:b]
assert 'n64Route' in fragment
code='''#include <cassert>
#include <string>
#include "launch-link.h"
struct S {std::string id,run;};
std::string shellQuote(const std::string& s){return "'"+s+"'";}
int main(){
for(auto id:{"n64","snes"}){
 S sd{id,"/usr/libexec/banana/run-n64-standalone opengl480 %ROM%"};
 std::string rom="/roms/My Game.z64",cmd="previous",modLaunch;
 '''+fragment+'''
 if(sd.id=="n64"){
  assert(cmd=="/usr/libexec/banana/run-retroarch mupen64plus_next '/roms/My Game.z64'");
  assert(MirrorLink::approved(true,sd.id,n64Route,true,false));
 }else assert(cmd=="previous");
}
}
'''
with tempfile.TemporaryDirectory() as p:
    f=Path(p)/'fixture.cpp';f.write_text(code)
    subprocess.run(['c++','-std=c++17','-Wall','-Werror','-I'+str(root.resolve()),str(f),'-o',p+'/test'],check=True)
    subprocess.run([p+'/test'],check=True)
print("PASS compiled inserted launch fragment: established Mupen route wins over stale native settings; shared GPU mirror predicate accepts actual route; non-N64 unchanged")
