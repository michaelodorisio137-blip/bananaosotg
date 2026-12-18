#include "Graphics/RgdsCopyRows.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <vector>
int main() {
    unsigned cases=0;
    for (std::size_t bpp : {1, 2, 4}) for (std::size_t w : {1, 7, 303, 320, 640})
        for (std::size_t n : {0, 1, 37, 240, 480}) for (std::size_t offset : {0, 1, 3})
            for (std::size_t pad : {0, 4, 64}) {
                auto bytes=w*bpp, stride=bytes+pad;
                std::vector<unsigned char> src((n+offset+1)*stride), dst(n*bytes+32, 0xa3), old=dst;
                unsigned seed=129;
                for(auto& p:src) { seed=seed*1664525u+1013904223u; p=seed>>24; }
                for(std::size_t i=0;i<n;++i) std::memcpy(old.data()+i*bytes,src.data()+(i+offset)*stride,bytes);
                rgdsCopyRows::copy(dst.data(),src.data(),n,bytes,stride,offset);
                assert(old==dst);
                ++cases;
            }
    std::printf("%u readback cases: bytes and tail guards match\n",cases);
}
