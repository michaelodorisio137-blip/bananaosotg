#pragma once
#include "RndsUI.h"
#include <cmath>

namespace rnds {
	// 10-pixel jewel, with a dark setting and a pale upper-left glint.
	inline void drawPlayedJewel(Backend& b, float x, float y, float scale, bool played, float opacity = 1)
	{
		static constexpr char pixels[10][11] = {
			"   oooo   ", "  oHHHHo  ", " oHWWHHHo ", "oHWWHMMMMo", "oHHHMMMMMo",
			"oHHMMMMMLo", "oMMMMMLLLo", " oMMLLLLo ", "  oLLLLo  ", "   oooo   "
		};
		auto ink = [&](char p) {
			Color c = Color::hex(p == 'o' ? 0x39232c : p == 'W' ? 0xfff5db :
				p == 'H' ? (played ? 0xff978d : 0xffee92) :
				p == 'M' ? (played ? 0xe9364d : 0xffcb2e) :
				(played ? 0xa91536 : 0xc68310));
			c.a = opacity;
			return c;
		};
		for (int row = 0; row < 10; ++row) {
			float top = std::round(y + row * scale), bottom = std::round(y + (row + 1) * scale);
			if (bottom <= top) continue;
			for (int i = 0; i < 10;) {
				char p = pixels[row][i];
				int j = i + 1;
				while (j < 10 && pixels[row][j] == p) ++j;
				float left = std::round(x + i * scale), right = std::round(x + j * scale);
				if (p != ' ' && right > left) b.fill(left, top, right - left, bottom - top, ink(p));
				i = j;
			}
		}
	}
}
