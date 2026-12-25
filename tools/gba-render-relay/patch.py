from pathlib import Path
import sys, shutil
root=Path(sys.argv[1])
p=root/'monitor.go';s=p.read_text()
old='\tpreviousPID int\n'; assert s.count(old)==1;s=s.replace(old,old+'\trendererDir string // fixed runtime storage, empty for test monitors\n')
old='''\tif mode == 0 {
\t\tm.events = nil''';assert s.count(old)==1;s=s.replace(old,'''\tif mode == 0 {
\t\tstopRendererProbe(m.rendererDir)
\t\tm.events = nil''')
old='''\toldpid := m.previousPID
\tif running {''';assert s.count(old)==1;s=s.replace(old,'''\toldpid := m.previousPID
\tif running && engine == "gba" && keepRendererProbe(m.rendererDir) {
\t\taddRendererProbe(out, m.rendererDir, n, time.Now())
\t} else {
\t\tstopRendererProbe(m.rendererDir)
\t}
\tif running {''')
p.write_text(s)
p=root/'main.go';s=p.read_text();old='''\ta := &assist{token: secret, dir: runtimeDir, state: state, armedAt: time.Now(), mon: newMonitor(), stop: cancel}
''';assert s.count(old)==1
s=s.replace(old,old+'''\t// Never touch the device's marker in unit-test loopback runtimes.
\tif runtimeDir == "/run/banana/mikeos-assist" {
\t\ta.mon.rendererDir = "/run/banana"
\t\tstopRendererProbe(a.mon.rendererDir)
\t\tdefer stopRendererProbe(a.mon.rendererDir)
\t}
''')
p.write_text(s)
for name in ('renderer_probe.go','renderer_probe_test.go'):
 shutil.copyfile(Path(__file__).with_name(name),root/name)
