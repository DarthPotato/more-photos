// More Photos 0.4.2 for 1.0.2.1, VISE Game UI with ViceHook compatibility.
#include <initializer_list>
#include "main.h"
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include "overflow.h"
#include <vise/game_ui.hpp>
#ifdef TEST_GALLERY
#include <vise/save_blob.hpp>

#endif

namespace {
using Byte = unsigned char;
struct Row { uint32_t id, tag; };
struct Slot { Row key; uint32_t state; };
constexpr int N = 126; // Must fit signed imm8. Leave room for full-screen loads.
struct Cache {
    Slot slots[N];
    Row request[128];
    void (*capacity)(void*);
    bool (*erase)(void*);
    Row photos[overflow::Max*2];

};
static_assert(sizeof(Slot)==12 && sizeof(Row)==8);
Byte* game;
Cache* cache;
volatile LONG lastRequested, lastComplete, lastError, returned, releases;
volatile LONG gridOpen, prevented;
constexpr unsigned maxShots=overflow::Max;
bool readOnly();

constexpr unsigned maxRows=maxShots*2;

int lookup(const Row* key) {
    for (int i=N-1;i>=0;--i) {
        const auto& r=cache->slots[i].key;
        if (r.id==key->id && r.tag==key->tag) return i;
    }
    return -1;
}
void resetKeys() { for(auto& slot:cache->slots) slot.key={}; }
void resetMode(int mode) { if(mode==32) resetKeys(); }
template<class Free> int release(Free freeOne) {
    bool ok=true;
    for(auto& slot:cache->slots) ok &= freeOne(&slot);
    return ok ? 0 : 2;
}
int releaseAll() {
    InterlockedExchange(&gridOpen,0);
    InterlockedIncrement(&releases);
    return release(reinterpret_cast<bool(*)(Slot*)>(game+0x28bf4c0));
}

// Preserve the game's one in-flight op 6. Its downstream decode job and
// result objects can only accept 32, regardless of the size of our cache.
struct Batch {
    int offset=0;
    bool start=true;
    int error=0;
    template<class Load> int pump(bool first, Row* rows, int count, Load load) {
        if(first) { offset=0; start=true; error=0; }
        if(!rows || count<1 || count>128 || offset>=count) return 2;
        int n=(std::min)(32,count-offset);
        int rc=load(start,rows+offset,n);
        start=false;
        if(rc==1) return 1;
        if(rc!=0) error=2;
        offset+=n;
        start=true;
        return offset<count ? 1 : error;
    }
} batch;
int loadBatch(Byte* op) {
    auto rows=*reinterpret_cast<Row**>(op+16);
    int n=*reinterpret_cast<int*>(op+24);
    bool first=op[32]!=0;
    if(first) {lastRequested=n; lastComplete=0; lastError=0;}
    int rc=batch.pump(first,rows,n,reinterpret_cast<int(*)(bool,Row*,int)>(game+0x28bef20));
    lastComplete=batch.offset;
    lastError=batch.error;
    return rc;
}
// The camera compares this value to the number of GA4 rows. It will
// still offer stock overwrite at the shared limit. Never count half a pair.
unsigned limit(unsigned own, unsigned used) {
    unsigned freePairs=used<maxRows ? (maxRows-used)/2 : 0u;
    // The indexed directory also includes photos left by other saves.
    unsigned files=*reinterpret_cast<volatile unsigned*>(game+0x78cdb84);
    freePairs=(std::min)(freePairs,files<254 ? (254-files)/2 : 0u);

    return (std::min)(63u,own+freePairs);
}
void capacity(void* frame) {
    unsigned used=*reinterpret_cast<unsigned*>(game+0x78cdb80);
    auto own=reinterpret_cast<unsigned(*)()>(game+0x3c31380)();
    **reinterpret_cast<uint64_t**>(static_cast<Byte*>(frame)+8)=limit(own,used);
}
// Called after the stock list builder has filtered for successfully loaded IDs.
void* readList() {
    int tag=reinterpret_cast<int(*)(bool)>(game+0x28bf990)(true);
    auto list=reinterpret_cast<Byte*(*)(int)>(game+0x28c0bc0)(tag);
    returned=list ? *reinterpret_cast<int*>(list+8) : -1;
    InterlockedExchange(&gridOpen,returned>0);
    return list;
}
// Two files must fit below the game's eviction threshold, even if a prior
// write left an odd number of files.
bool noRoomForPair() {
    if(!readOnly() && reinterpret_cast<unsigned(*)()>(game+0x3c31380)()>=63) return true;
    return *reinterpret_cast<unsigned*>(game+0x78cdb80)>=maxRows-1 ||
           *reinterpret_cast<unsigned*>(game+0x78cdb84)>=253;
}
// Camera overwrite can run BEFORE capture. At capacity do not send a
// delete to the filesystem without an active loaded Gallery list.
bool guardedErase(void* frame) {
    if(readOnly() || (!gridOpen && noRoomForPair())) {
        InterlockedIncrement(&prevented);
        return false;
    }
    unsigned id=**reinterpret_cast<unsigned**>(frame);
    return reinterpret_cast<bool(*)(unsigned)>(game+0x3c29510)(id);
}
unsigned captureCount() {
    if(readOnly() || noRoomForPair()) return 63;
    return reinterpret_cast<unsigned(*)()>(game+0x3c31380)();
}

struct Edit { unsigned rva, size; Byte bytes[16]; DWORD protect; };
Edit edits[64];
unsigned countEdits;
bool plan(unsigned rva,const unsigned char* was,const void* now,unsigned len) {
    if(len>16 || countEdits>=64 || memcmp(game+rva,was,len)) return false;
    auto& e=edits[countEdits++];
    e.rva=rva; e.size=len; memcpy(e.bytes,now,len);
    return true;
}
bool change(unsigned rva, Byte from, Byte to) { return plan(rva,&from,&to,1); }
bool redirect(unsigned rva, unsigned oldTarget, void* target) {
    int32_t old=oldTarget-(rva+4);
    auto off=reinterpret_cast<intptr_t>(target)-reinterpret_cast<intptr_t>(game+rva+4);
    if(off<INT32_MIN || off>INT32_MAX) return false;
    int32_t next=static_cast<int32_t>(off);
    return plan(rva,reinterpret_cast<Byte*>(&old),&next,4);
}
bool jump(unsigned rva,const char* old,void* fn) {
    Byte code[12]={0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xe0};
    memcpy(code+2,&fn,8);
    return plan(rva,reinterpret_cast<const Byte*>(old),code,12);
}
#include "expanded.inl"

bool prepare() {
    countEdits=0;
    cache->capacity=capacity;
    cache->erase=guardedErase;
    // Replace four unrolled loops. All other slot users compute slot+12*i.
    if(!jump(0x2898dd0,"\x56\x57\x48\x81\xec\x38\x04\0\0\xc5\xf8\x29",(void*)lookup)
    || !jump(0x28be910,"\x48\x83\xec\x28\x48\x8d\x0d\x45\xfc\0\x05\xe8",(void*)resetKeys)
    || !jump(0x28bf280,"\x41\x56\x56\x57\x55\x53\x48\x83\xec\x20\x48\x8d",(void*)releaseAll)
    || !jump(0x58207f0,"\x56\x48\x83\xec\x20\x89\xce\x48\x8d\x0d\x62\xdd",(void*)resetMode)) return false;
    for(unsigned rva:{0x2898db0,0x2899410,0x28be1c0,0x28be2b0,0x28bf5d0,0x28bf624,0x28bf671})
        if(!redirect(rva,0x78ce560,cache->slots)) return false;
    if(!change(0x28bf659,32,N)) return false;
    // The counted load request needs separate storage BEFORE photo 33.
    // The original unrolled zeroing stores stay on the original scratch area.
    for(unsigned rva:{0x28bdecb,0x28bdf6c})
        if(!redirect(rva,0x78cda80,cache->request)) return false;
    Byte op[]={0x48,0x89,0xf1,0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xd0,0x90};
    auto pump=&loadBatch;
    memcpy(op+5,&pump,8);
    if(!plan(0x28bec70,(const Byte*)"\x44\x8b\x46\x18\x48\x8b\x56\x10\x8a\x4e\x20\xe8\xa0\x02\0\0",op,16)) return false;
    // Call the limit helper inside the native's existing lock/unlock pair.
    Byte cap[]={0x48,0x89,0xf1,0xff,0x15,0,0,0,0,0x48,0x89,0xf9,0x90,0x90};
    int32_t disp=static_cast<int32_t>((intptr_t)&cache->capacity-(intptr_t)(game+0x3c0ba07));
    memcpy(cap+5,&disp,4);
    if(!plan(0x3c0b9fe,(const Byte*)"\x48\x8b\x46\x08\x48\x89\xf9\x48\xc7\x00\x20\0\0\0",cap,14)) return false;
    Byte erase[]={0x48,0x89,0xf1,0xff,0x15,0,0,0,0,0x48,0x8b,0x4e,0x08,0x90};
    disp=static_cast<int32_t>((intptr_t)&cache->erase-(intptr_t)(game+0x3c11897));
    memcpy(erase+5,&disp,4);
    if(!plan(0x3c1188e,(const Byte*)"\x48\x8b\x06\x8b\x08\xe8\x78\x7c\x01\x00\x48\x8b\x4e\x08",erase,14)) return false;
    Byte count[]={0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xd0};
    auto gate=&captureCount;
    memcpy(count+2,&gate,8);
    if(!plan(0x28c0ada,(const Byte*)"\xe8\xb1\xee\xff\xff\x89\xc1\xe8\x2a\0\0\0",count,12)) return false;
    Byte list[]={0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xd0,0x90,0x90};
    auto reader=&readList;
    memcpy(list+2,&reader,8);
    if(!plan(0x3c2eba8,(const Byte*)"\xb1\x01\xe8\xe1\x0d\xc9\xfe\x89\xc1\xe8\x0a\x20\xc9\xfe",list,14)) return false;
    // Post-write insertion. Count stays below 256, so DL is sufficient.
    Byte bound[]={0x80,0xfa,Byte(maxRows-1),0x90,0x0f,0x87};
    if(!plan(0x2893b8f,(const Byte*)"\x41\x83\xfb\x1f\x0f\x87",
             bound,6)) return false;
    if(!expandPlan()) return false;

    return change(0x28c0ae8,31,62) && change(0x28bd986,32,63) && change(0x28c0d67,32,63);
}
bool commit() {
    unsigned pages=0;
    for(;pages<countEdits;++pages) {
        auto& e=edits[pages];
        if(!VirtualProtect(game+e.rva,e.size,PAGE_EXECUTE_READWRITE,&e.protect)) break;
    }
    bool ok=pages==countEdits;
    if(ok) for(unsigned i=0;i<countEdits;++i) {
        const auto& e=edits[i];
        memcpy(game+e.rva,e.bytes,e.size);
        FlushInstructionCache(GetCurrentProcess(),game+e.rva,e.size);
    }
    while(pages) {
        auto& e=edits[--pages]; DWORD ignore;
        VirtualProtect(game+e.rva,e.size,e.protect,&ignore);
    }
    return ok;
}
}

#ifndef TEST_GALLERY
static void monitor() {
    char prior[200]={};
    for(;;) {
        tickSaves();

        unsigned ready=0,active=0;
        for(auto& slot:cache->slots) {
            if(slot.state==3) ++ready;
            if(slot.state==1) ++active;
        }
        char msg[200];
        sprintf_s(msg,"[MorePhotos] rows=%u request=%ld completed=%ld error=%ld ready=%u active=%u list=%ld releases=%ld protected=%ld",
            *reinterpret_cast<unsigned*>(game+0x78cdb80),lastRequested,lastComplete,lastError,ready,active,returned,releases,prevented);
        if(strcmp(msg,prior)) { logLine(msg); strcpy_s(prior,msg); }
        scriptWait(maxShots>64 ? 0 : 200);
    }
}
// The mod stays off: say why, in the log and in the game.
static const char* offReason;
static void sayOff() {
    scriptWait(15000);
    showNotification(offReason);
    for(;;) scriptWait(60000);
}
static BOOL off(HMODULE self,const char* why) {
    offReason=why;
    char line[300];
    sprintf_s(line,"[MorePhotos] Off. %s",why);
    logLine(line);
    scriptRegister(self,sayOff);
    return TRUE;
}
BOOL APIENTRY DllMain(HMODULE self,DWORD why,LPVOID reserved) {
    if(why==DLL_PROCESS_DETACH && !reserved) scriptUnregister(self);
    if(why!=DLL_PROCESS_ATTACH) return TRUE;
    if(getGameVersion()!=1794606036) return off(self,"More Photos is made for game version 1.0.2.1 only.");
    if(!GetModuleHandleW(L"vise_core.dll")) return off(self,"More Photos needs VISE (0.9.7 or newer).");
    game=static_cast<Byte*>(getGameBase());
    if(!game) return TRUE;
    if(!memcmp(game+0x2885c30,"\x48\xb8",2))
        return off(self,"More Photos found an existing Gallery hook. Restart the game and check for duplicate plugins.");
    if(*reinterpret_cast<unsigned*>(game+0x78cdb80) || *reinterpret_cast<unsigned*>(game+0x78cf0e8))
        return off(self,"More Photos: restart the game to switch it on.");
    for(uintptr_t n=0x10000000;n<0x70000000 && !cache;n+=65536) {
        cache=static_cast<Cache*>(VirtualAlloc((void*)((uintptr_t)game-n),sizeof(Cache),MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
    }
    // No hot unload while the queue or a game-owned texture references this cache.
    if(!cache) return off(self,"More Photos couldn't allocate memory. Restart the game.");
    if(!prepare()) return off(self,"More Photos couldn't verify the game code. Check the game version and other Gallery mods.");
    if(!initProfile()) return off(self,"More Photos couldn't locate or back up your data folder. Check the install guide.");
    HMODULE keep;
    if(!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_PIN|GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
       reinterpret_cast<LPCSTR>(self),&keep) || !commit()) {
        return off(self,"More Photos couldn't start. Restart the game and check vise.log.");
    }
    logLine("[MorePhotos] 0.4.2 active, up to 63 photos per character, waiting for matching VISE save");

    scriptRegister(self,monitor);
    return TRUE;
}
#else
#include "test.inl"
#endif
