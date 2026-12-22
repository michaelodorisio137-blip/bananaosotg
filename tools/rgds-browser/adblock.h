#pragma once
#include <wpe/webkit.h>
/* Compile before loading a page: actual WebKit network content blocking. */
WebKitUserContentFilter* rgds_adblock_compile(const char* fixture, GError** error);
