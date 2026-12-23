// ASCII handling is restricted to the explicitly named assistant keyboard.
#pragma once
#include <linux/input.h>
namespace banana {
inline int assistAscii(int key,bool shift) {
    if(key==KEY_BACKSPACE)return 8;
    if(key==KEY_ENTER)return 13;
    if(key==KEY_SPACE)return 32;
    static const int letters[]={KEY_A,KEY_B,KEY_C,KEY_D,KEY_E,KEY_F,KEY_G,KEY_H,KEY_I,KEY_J,KEY_K,KEY_L,KEY_M,KEY_N,KEY_O,KEY_P,KEY_Q,KEY_R,KEY_S,KEY_T,KEY_U,KEY_V,KEY_W,KEY_X,KEY_Y,KEY_Z};
    for(int i=0;i<26;i++)if(key==letters[i])return (shift?'A':'a')+i;
    static const int nums[]={KEY_1,KEY_2,KEY_3,KEY_4,KEY_5,KEY_6,KEY_7,KEY_8,KEY_9,KEY_0};
    for(int i=0;i<10;i++)if(key==nums[i])return (shift?"!@#$%^&*()":"1234567890")[i];
    static const int punctuation[]={KEY_MINUS,KEY_EQUAL,KEY_LEFTBRACE,KEY_RIGHTBRACE,KEY_SEMICOLON,KEY_APOSTROPHE,KEY_GRAVE,KEY_BACKSLASH,KEY_COMMA,KEY_DOT,KEY_SLASH};
    for(int i=0;i<11;i++)if(key==punctuation[i])return (shift?"_+{}:\"~|<>?":"-=[];'\x60\\,./")[i];
    return 0;
}
}
