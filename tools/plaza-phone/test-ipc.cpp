#include "phone_entry.h"
#include <cassert>
#include <chrono>
#include <thread>
#include <cstdio>
using banana::modnative::PhoneEntry;
int main(int argc,char** argv){
    assert(argc==2);
    PhoneEntry p;
    assert(p.start("/tmp/not-used-by-fixture",argv[1]));
    for(int i=0;i<100&&p.state==PhoneEntry::Starting;i++){
        p.refresh();std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    assert(p.state==PhoneEntry::Ready&&p.host=="192.168.1.20:12345"&&p.code=="12345678");
    p.cancel();assert(p.state==PhoneEntry::Idle&&p.host.empty()&&p.code.empty());
    assert(p.start("/tmp/not-used-by-fixture",argv[1]));
    for(int i=0;i<200&&p.state!=PhoneEntry::Saved;i++){
        p.refresh();std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    assert(p.state==PhoneEntry::Saved);
    p.cancel();
    std::puts("PASS real child status IPC, cancel, completion and no secret in UI");
}

