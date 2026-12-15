from pathlib import Path
import re,sys
root=Path(sys.argv[1])
p=root/"ui/src/settings.cpp"
s=p.read_text()
a=re.search(r'(?m)^\s*add\(D, "picture", "Screen colours".*$',s)
assert a and s.count('"display_shader"')==0
s=s[:a.start()]+'''
		add(D, "picture", "Display shader", "Fine 240p LCD grid or scanlines on the final image, without resizing.", menu, "display_shader",
			{ "Clean", "LCD Grid", "Scanlines" }, { "clean", "lcd_grid", "scanlines" });'''+s[a.start():]
a=re.search(r'(?m)^(\s*\{ "Display & sound", \{ )([^\n]*)(\} \},.*)$',s)
assert a and '"Screen colours"' in a[2]
s=s[:a.start()]+a[1]+a[2].replace('"Screen colours"','"Display shader", "Screen colours"')+a[3]+s[a.end():]
p.write_text(s)
p=root/"ui/src/settings_defaults.cpp"
s=p.read_text()
a='const KeyDef KEYS[] = {'
assert s.count(a)==1
p.write_text(s.replace(a,'const char* const DISPLAY_SHADER[] = { "clean", "lcd_grid", "scanlines", nullptr };\n\t\t'+a+'\n\t\t\t{ "display_shader", "clean", ENUM, DISPLAY_SHADER, 0, 0 },'))
