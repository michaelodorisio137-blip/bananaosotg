#include "remote-key.h"
#include <cassert>
using banana::assistAscii;
int main(){
assert(assistAscii(KEY_A,false)=='a' && assistAscii(KEY_A,true)=='A');
assert(assistAscii(KEY_1,false)=='1' && assistAscii(KEY_1,true)=='!');
assert(assistAscii(KEY_MINUS,true)=='_' && assistAscii(KEY_EQUAL,true)=='+');
assert(assistAscii(KEY_BACKSLASH,true)=='|' && assistAscii(KEY_BACKSLASH,false)=='\\');
assert(assistAscii(KEY_BACKSPACE,false)==8 && assistAscii(KEY_ENTER,false)==13);
assert(!assistAscii(KEY_F1,false) && !assistAscii(KEY_ESC,false) && !assistAscii(KEY_LEFT,false));
}
