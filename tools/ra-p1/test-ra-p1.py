#!/usr/bin/env python3
from pathlib import Path
import subprocess,sys,tempfile
s=(Path(sys.argv[1])/"input/input_driver.c").read_text()
a=s.index("void input_remapping_update_port_map(void)")
b=s.index("void input_remapping_deinit",a)
code=r'''
#define _POSIX_C_SOURCE 200809L
#include <stdlib.h>
#include <stdbool.h>
#include <assert.h>
#define MAX_USERS 4
typedef struct {struct {unsigned input_remap_ports[4],input_remap_port_map[4][5],input_max_users,input_joypad_index[4];} uints;} settings_t;
static settings_t fixture={.uints={.input_remap_ports={0,1,2,3},.input_max_users=4,.input_joypad_index={0,1,2,3}}};
static settings_t *config_get_ptr(void){return &fixture;}
'''+s[a:b]+r'''
int main(void) {
  unsigned (*map)[5]=fixture.uints.input_remap_port_map;
  unsetenv("MIKEOS_RA_EXTERNAL_P1");
  input_remapping_update_port_map();
  assert(map[0][0]==0 && map[0][1]==4 && map[1][0]==1);
  setenv("MIKEOS_RA_EXTERNAL_P1","1",1);
  input_remapping_update_port_map();
  assert(map[0][0]==0 && map[0][1]==1 && map[1][0]==4 && map[2][0]==2);
  assert(fixture.uints.input_remap_ports[1]==1);
  fixture.uints.input_remap_ports[1]=2;
  input_remapping_update_port_map();
  assert(map[0][1]==4 && map[2][0]==1 && map[2][1]==2);
  fixture.uints.input_remap_ports[1]=1;
  fixture.uints.input_joypad_index[1]=0;
  input_remapping_update_port_map();
  assert(map[0][1]==4 && map[1][0]==1);
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'test.c';p.write_text(code)
 exe=Path(d)/'test'
 subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror',str(p),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
print("PASS: derived Port 1 mirror, unchanged saved maps and special port assignments")
