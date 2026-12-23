// Private VISE payload for a single save's photo IDs. Never contains image data.
// Project the first 32 shots per character into the vanilla list. Only restore
// the larger list if that projection still exactly matches this save.
#pragma once
#include <cstdint>
#include <cstring>
namespace overflow {
constexpr unsigned Max=126;
struct Shot { uint32_t id, character; };
struct Payload {
    uint32_t version, count;
    Shot shots[Max];
};
static_assert(sizeof(Payload)==8+Max*8);
inline bool project(const Payload& state,Shot (&stock)[64]) {
    memset(stock,0,sizeof stock);
    if(state.version!=1 || state.count>Max) return false;
    unsigned kept=0, byCharacter[2]={};
    for(unsigned i=0;i<state.count;++i) {
        auto s=state.shots[i];
        if(!s.id || (s.character!=0x11 && s.character!=0x12)) return false;
        for(unsigned j=0;j<i;++j) if(state.shots[j].id==s.id) return false;
        if(++byCharacter[s.character-0x11]>63) return false;
        if(byCharacter[s.character-0x11]<=32) stock[kept++]=s;
    }
    return true;
}
template<class PairExists>
bool recover(const Shot (&stock)[64],const void* data,size_t bytes,PairExists exists,Payload& out) {
    if(!data || bytes!=sizeof(Payload)) return false;
    Payload staged;
    memcpy(&staged,data,bytes);
    Shot expected[64];
    if(!project(staged,expected) || memcmp(expected,stock,sizeof stock)) return false;
    for(unsigned i=0;i<staged.count;++i) if(!exists(staged.shots[i])) return false;
    out=staged;
    return true;
}
}
