#include <cassert>
#include <cmath>
#include <algorithm>
#include <cstdio>
enum class Key { NONE, LEFT, RIGHT };
struct Repeat
{
	Key key = Key::NONE;
	double since = 0, last = 0;
	bool fastList = false;
	double delay() const { return fastList ? 180 : 400; }
	double gap(double held) const
	{
		if (!fastList) return held > 1500 ? 60 : 120;
		return held >= 1800 ? 25 : held >= 850 ? 38 : 70;
	}
	bool due(double now)
	{
		if (key == Key::NONE) return false;
		double held = now - since;
		if (held < delay() || now - last < gap(held)) return false;
		last = now;
		return true;
	}
	int wait(double now) const
	{
		if (key == Key::NONE) return -1;
		double held = now - since;
		if (held < delay()) return (int)std::ceil(delay() - held);
		return (int)std::max(0.0, std::ceil(last + gap(held) - now));
	}
};

static unsigned count(bool fast) {
 Repeat r; r.key=Key::RIGHT; r.fastList=fast;
 unsigned n=1;
 for(int t=0;t<=3000;t++) if(r.due(t))++n;
 return n;
}
int main(){
 Repeat r;r.key=Key::RIGHT;r.fastList=true;
 assert(!r.due(179)&&r.wait(179)==1&&r.due(180));
 assert(!r.due(249)&&r.due(250));
 r.key=Key::NONE;assert(!r.due(3000)&&r.wait(3000)==-1);
 r.key=Key::LEFT;r.fastList=false;r.last=r.since=0;
 assert(!r.due(399)&&r.wait(399)==1&&r.due(400));
 assert(!r.due(519)&&r.due(520));
 auto old=count(false), quick=count(true); assert(quick>old*2);
 std::printf("PASS exact single taps, release, old settings cadence; 3s held moves %u -> %u\n",old,quick);
}
