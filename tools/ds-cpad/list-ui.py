#!/usr/bin/env python3
from pathlib import Path
import sys
root=Path(sys.argv[1])/'ui/src'
raw=Path(__file__).with_name('catalog.h').read_text()
fn=raw.index('inline std::vector<Entry> load(')
a=raw.index('    std::ifstream f(catalog',fn)
z=raw.index('    size_t p=0, upper=',a)
load_bytes=raw[a:z].replace('return {};','return false;')
load_bytes=load_bytes.replace('std::vector<uint8_t> b(static_cast<size_t>(sz));','b.resize(static_cast<size_t>(sz));')
raw=(raw[:fn]+'inline bool readCatalog(const std::string& catalog, std::vector<uint8_t>& b) {\n'+load_bytes+'    return true;\n}\n'
     +raw[fn:a].replace('const std::string& catalog','const std::vector<uint8_t>& b')
         .replace('const std::string& rom','const std::array<uint8_t,512>& h')
         .replace('reinterpret_cast<char*>(h.data()+12)','reinterpret_cast<const char*>(h.data()+12)')
         .replace('    std::array<uint8_t,512> h{};\n    std::ifstream r(rom,std::ios::binary);\n    if(!r.read(reinterpret_cast<char*>(h.data()),h.size())) return {};\n','')+raw[z:].replace("reinterpret_cast<char*>(&b[","reinterpret_cast<const char*>(&b["))
(root/'az-cpad-catalog.h').write_text(raw)
def rep(file,a,b):
 p=root/file;s=p.read_text();assert s.count(a)==1,(file,a,s.count(a));p.write_text(s.replace(a,b,1))
rep('library.cpp','#include "library.h"','#include "library.h"\n#include "az-cpad-catalog.h"\n#include "zip.h"\n#include <filesystem>\n#include <cstdlib>')
rep('library.cpp','\tstatic std::string genreLabel(const Game& g)', '''	static constexpr const char* cpadChoice = "CPAD Games";
	static const std::vector<uint8_t>& cpadBytes()
	{
		const char* path = std::getenv("AZEEZOS_CPAD_CATALOG");
		if (!path || !*path) path = "/data/bananads/usrcheat-analog.dat";
		static std::string prior;
		static std::vector<uint8_t> bytes;
		static std::filesystem::file_time_type stamp{};
		static uintmax_t length = 0;
		std::error_code ec;
		const auto size = std::filesystem::file_size(path, ec);
		if (ec) { bytes.clear(); return bytes; }
		const auto time = std::filesystem::last_write_time(path, ec);
		if (ec) { bytes.clear(); return bytes; }
		if (bytes.empty() || prior != path || time != stamp || size != length) {
			bytes.clear();
			if (!azcatalog::readCatalog(path, bytes)) bytes.clear();
			stamp = time; length = size; prior = path;
		}
		return bytes;
	}
	static bool cpadMatch(const Game& g, const std::vector<uint8_t>& catalog)
	{
		std::string key;
		if (catalog.empty()) return false;
		std::array<uint8_t,512> header{};
		const auto extension = lower(std::filesystem::path(g.path).extension().string());
		if (extension == ".zip") {
			size_t n = 0;
			readZip(g.path, [](const std::vector<rnds::ZipMember>& members) {
				int pick = -1;
				for (size_t i=0; i<members.size(); ++i) {
					const auto ext = lower(std::filesystem::path(members[i].name).extension().string());
					if (ext != ".nds" && ext != ".dsi" && ext != ".cia") continue;
					if (pick >= 0 || ext == ".cia" || members[i].size < 512) return -1;
					pick = static_cast<int>(i);
				}
				return pick;
			}, [&](const uint8_t* p, size_t len) {
				const size_t take = std::min(len, header.size() - n);
				std::copy_n(p, take, header.begin() + n);
				n += take;
				return n < header.size();
			});
			if (n != header.size()) return false;
		} else {
			if (extension != ".nds" && extension != ".dsi") return false;
			std::ifstream in(g.path, std::ios::binary);
			if (!in.read(reinterpret_cast<char*>(header.data()), header.size())) return false;
		}
		return !azcatalog::load(header, catalog, key).empty();
	}
	static std::string genreLabel(const Game& g)''')
rep('library.cpp','\t\tfor (const auto& group : groups) out.push_back(group.second);','''		for (const auto& group : groups) out.push_back(group.second);
		if (shelves[lib].def.id == "nds") {
			const auto& catalog = cpadBytes();
			int matches = 0;
			if (!catalog.empty()) for (const auto& g : shelves[lib].games) if (cpadMatch(g, catalog)) ++matches;
			out.emplace_back(catalog.empty() ? "CPAD Games (catalog unavailable)" : cpadChoice, matches);
		}''')
rep('library.cpp','\t\t\t\tif (lower(genreLabel(shelves[s].games[i])) == key) genreRows.push_back(i);','''				if (shelves[s].def.id == "nds" && genre == cpadChoice ? cpadMatch(shelves[s].games[i], cpadBytes()) :
				    lower(genreLabel(shelves[s].games[i])) == key) genreRows.push_back(i);''')
rep('settings.cpp','\t\t\tgenreChoice = genreSel == 0 ? "" : genreChoices[genreSel].first;', '''			if (genreSel > 0 && genreChoices[genreSel].second == 0 &&
			    genreChoices[genreSel].first.rfind("CPAD Games", 0) == 0) return NONE;
			genreChoice = genreSel == 0 ? "" : genreChoices[genreSel].first;''')

p=root/'main.cpp'
s=p.read_text()
start='        if(!panel && sd.id=="nds" && !ndsPage && disp.isOpen() && ndsMode!="test"){\n'
assert s.count(start)==1
a=s.index(start);b=s.index('        if (!panel)\n',a)
assert 'makeAzeezScanPage' in s[a:b]
p.write_text(s[:a]+s[b:])
