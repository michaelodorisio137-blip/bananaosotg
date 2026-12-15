from pathlib import Path
import re
import sys

root = Path(sys.argv[1]) / "ui" / "src"

def replace_in_function(source, name, old, new):
    marker = name + "\n\t{"
    assert source.count(marker) == 1, name
    start = source.index(marker)
    end = source.index("\n\t}", start)
    body = source[start:end]
    assert body.count(old) == 1, (name, body)
    return source[:start] + body.replace(old, new, 1) + source[end:]

p = root / "library.cpp"
s = p.read_text()
s = replace_in_function(s, "int Library::gameCount()",
    "(int)shelves[lib].games.size()",
    "(genre.empty() ? (int)shelves[lib].games.size() : (int)genreRows.size())")
s = replace_in_function(s, "rnds::GameInfo Library::game(int i)",
    "const Game& g = shelves[lib].games[i];", "const Game& g = gameAt(i);")
p.write_text(s)

p = root / "settings.h"
s = p.read_text()
member = re.compile(r"(\benum Page\s*\{[^}]+?)(\s*\}\s*page\s*=\s*LIST;)")
s, n = member.subn(lambda m: m[1].rstrip() + ", GENRES" + m[2] + """
		std::vector<std::pair<std::string, int>> genreChoices;
		std::string genreTitle;
		int genreSel = 0, genreTop = 0;
		static constexpr int GENRE_Y = 76, GENRE_PITCH = 41, GENRE_VIS = 8;
		Result pressGenres(Key);
		void renderGenres();""", s)
assert n == 1, "Settings page enum"
p.write_text(s)
