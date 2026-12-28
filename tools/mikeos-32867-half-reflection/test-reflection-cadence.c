#include <assert.h>
#include <stdio.h>
#include "reflection-cadence.h"
static void check(unsigned count) {
    struct mikeos_reflection_cadence c={0}; unsigned reflected=0;
    for(unsigned i=0;i<count;i++){
        assert(c.skip==((i&1)!=0));
        reflected+=mikeos_reflection_due(&c);
    }
    assert(reflected==(count+1)/2);
}
int main(void){
    for(unsigned n=0;n<10000;n++)check(n);
    struct mikeos_reflection_cadence a={0},b={0};
    assert(mikeos_reflection_due(&a));assert(!mikeos_reflection_due(&a));
    assert(mikeos_reflection_due(&b));assert(mikeos_reflection_due(&a));assert(!mikeos_reflection_due(&b));
    puts("PASS half actual top presentation cadence, independent sessions, no wait/catch-up");
    return 0;
}
