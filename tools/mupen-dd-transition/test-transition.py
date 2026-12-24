#!/usr/bin/env python3
import sys,tempfile,subprocess,pathlib
root=pathlib.Path(sys.argv[1])
lib=(root/'libretro/libretro.c').read_text();main=(root/'mupen64plus-core/src/main/main.c').read_text()
audio=(root/'custom/mupen64plus-core/plugin/audio_libretro/audio_backend_libretro.c').read_text()
state=lib[lib.index('static unsigned mike_transition;'):lib.index('static void* mike_deferred_state;')]
muter=audio[audio.index('static void mike_transition_audio('):audio.index('\n}',audio.index('static void mike_transition_audio('))+2]
assert 'state->fade_wait=6;' in main
assert main.index('mike_transition_fade_tick(state->fade_wait)')<main.index('mike_insert_reset_disk(&g_dev.dd)',main.index('state->fade_wait'))
assert 'if (!mike_dd_boot_active() && (g_dev.vi.regs[VI_STATUS_REG]&3)>=2' in main
h=root/'mupen64plus-core/src/device/dd/mike_reset.h'
test=f'''
#include <stdbool.h>
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include "{h.resolve()}"
{state}
{muter}
int main(void) {{
  struct mike_reset s={{0}};
  assert(mike_transition_audio_gain()==1.f);
  assert(!mike_reset_start(&s,1));
  s.seen_empty=1; for(int i=0;i<240;i++) mike_reset_scanout(&s,1);
  assert(!mike_reset_start(&s,1)); assert(!mike_reset_start(&s,0));
  assert(mike_reset_start(&s,1)); s.fade_wait=6; mike_transition_begin();
  float last=1.f;
  for(int i=6;i>0;--i) {{
    float gain=mike_transition_present_gain(); assert(gain<=last && gain>0.f);
    assert(!mike_reset_write(&s,MIKE_RESET_ADDRESS,MIKE_RESET_MAGIC,UINT32_MAX));
    --s.fade_wait; mike_transition_fade_tick(s.fade_wait); last=gain;
  }}
  assert(mike_reset_write(&s,MIKE_RESET_ADDRESS,MIKE_RESET_MAGIC,UINT32_MAX));
  int16_t samples[]={{1000,-1000}};
  for(int i=0;i<60;i++) {{
    assert(mike_transition_present_gain()==0.f);
    samples[0]=1000;samples[1]=-1000; mike_transition_audio(samples,1);
    assert(samples[0]==0 && samples[1]==0);
  }}
  mike_transition_cart();
  last=-1.f;
  for(int i=0;i<9;i++) {{float gain=mike_transition_present_gain(); assert(gain>last); last=gain;}}
  assert(last==1.f && mike_transition_audio_gain()==1.f);
  samples[0]=1000;samples[1]=-1000; mike_transition_audio(samples,1);
  assert(samples[0]==1000 && samples[1]==-1000);
  mike_transition_begin();mike_transition_clear();assert(mike_transition_present_gain()==1.f);
}}
'''
with tempfile.TemporaryDirectory() as d:
 p=pathlib.Path(d)/'t.c';p.write_text(test);exe=p.with_suffix('')
 subprocess.run(['cc','-std=c11','-O2','-Wall','-Werror',str(p),'-o',str(exe)],check=True);subprocess.run([str(exe)],check=True)
print('PASS no fade before accepted Start; 6-step monotonic fade; reset magic rejected until insertion; blackout + mute; monotonic cart fade, exact idle; unload resets')
