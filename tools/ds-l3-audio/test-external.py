#!/usr/bin/env python3
import subprocess,sys,tempfile
from pathlib import Path
s=(Path(sys.argv[1])/'bananads/src/frontend_kms.cpp').read_text()
assert 'id.bustype==BUS_USB || id.bustype==BUS_BLUETOOTH' in s
assert 'if ((mt || st) && !dv.external_pad)' in s
assert s.index('inotify_add_watch')<s.index('std::vector<InputDev> devs = open_inputs(touch)')
assert s.index('pfd.push_back({pad_watch,POLLIN,0});')>s.index('pfd.push_back({d.disconnected?-1:d.fd, POLLIN, 0});' if 'int cpad_fd=-1;' in s else 'pfd.push_back({d.fd, POLLIN, 0});')
assert 'if(d.external_pad && !known) devs.push_back' in s
assert 'd.held_stick = stick_dpad(d.x, d.y, d.stick);' in s
assert 'if(!d.disconnected) stick_keys|=d.held_stick;' in s
group=s[s.index('    auto device_pad_set='):s.index('    std::vector<pollfd> pfd;\n    long shown_mark')]
with tempfile.TemporaryDirectory() as t:
    cpp=Path(t)/'test.cpp'
    cpp.write_text('''#include <vector>
#include <cstdint>
#include <cassert>
struct InputDev { bool disconnected=false; uint32_t held_pad=0; };
int main(){
    std::vector<InputDev> devs(2);
    bool game=false;
    auto pad_set=[&](int p,bool down){assert(p==3);game=down;};
'''+group+'''
    device_pad_set(devs[0],3,true);assert(game);
    device_pad_set(devs[1],3,true);assert(game);
    device_pad_set(devs[1],3,false);assert(game);
    device_pad_set(devs[0],3,false);assert(!game);
    device_pad_set(devs[1],3,true);assert(game);
    devs[1].disconnected=true;
    device_pad_set(devs[0],3,false);assert(!game);
}
''')
    subprocess.run(['c++','-std=c++17','-Wall','-Wextra','-Werror',str(cpp),'-o',str(cpp.with_suffix(''))],check=True)
    subprocess.run([str(cpp.with_suffix(''))],check=True)
print('PASS external classification/watch anchors, independent stick state and shared press/release')
