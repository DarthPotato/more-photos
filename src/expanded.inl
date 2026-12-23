#include "profile.inl"
constexpr char blobName[]="morephotos.gallery.v1";
struct SaveBlock { Row rows[128]; uint32_t length; };
static_assert(sizeof(SaveBlock)==0x404);
using overflow::Payload;
using overflow::Shot;
enum class Phase { waiting, imported, active, fault };
struct Session {
    Phase phase=Phase::waiting;
    uint64_t generation=0;
    uint64_t missingSince=0, started=0;
    bool cleared=false, notified=false;
    Payload stored{};
    SaveBlock committed{};
    Payload accepted{};
};
Session session;
SRWLOCK stateLock=SRWLOCK_INIT;
struct Locked {
    Locked(){AcquireSRWLockExclusive(&stateLock);}
    ~Locked(){ReleaseSRWLockExclusive(&stateLock);}
};
volatile LONG writable=0;
bool readOnly() {return !writable;}
unsigned usedRows() {return *reinterpret_cast<volatile unsigned*>(game+0x78cdb80);}
void publishCount(unsigned n) {InterlockedExchange(reinterpret_cast<LONG*>(game+0x78cdb80),n);}
void setRows(Row* rows,unsigned i,Shot s) {
    rows[2*i]={s.id,0x800u+s.character};
    rows[2*i+1]={s.id,0x400u+s.character};
}
bool snapshot(const Row* rows,unsigned used,Payload& out) {
    if(used>maxRows || used%2) return false;
    out={1,used/2,{}};
    for(unsigned i=0;i<out.count;++i) {
        Row a=rows[i*2], b=rows[i*2+1];
        unsigned ch=a.tag&255u;
        if(!a.id || a.id!=b.id || (ch!=17 && ch!=18) ||
           a.tag!=0x800u+ch || b.tag!=0x400u+ch) return false;
        out.shots[i]={a.id,ch};
    }
    return true;
}
bool projectSave(const Payload& p,SaveBlock& out) {
    Shot front[64];
    if(!overflow::project(p,front)) return false;
    out={}; out.length=128;
    for(unsigned i=0;i<64 && front[i].id;++i) setRows(out.rows,i,front[i]);
    return true;
}
void clearPhotos() {
    Locked lock;
    const auto previous=session.generation;
    const auto previousList=session.stored;
    InterlockedExchange(&writable,0);
    InterlockedExchange(&gridOpen,0);
    publishCount(0);
    memset(cache->photos,0,sizeof cache->photos);
    session={};
    session.cleared=true;
    session.generation=previous;
    session.stored=previousList;
    session.committed.length=128;
}
void importPhotos(const SaveBlock* in) {
    Locked lock;
    InterlockedExchange(&writable,0);
    InterlockedExchange(&gridOpen,0);
    session={};
    session.committed=*in;
    session.phase=Phase::imported;
    publishCount(0);
    memset(cache->photos,0,sizeof cache->photos);
    if(in->length>128) {session.phase=Phase::fault; return;}
    unsigned used=0;
    for(unsigned i=0;i<in->length;++i)
        if(in->rows[i].id) cache->photos[used++]=in->rows[i];
    publishCount(used);
}
void exportPhotos(SaveBlock* out) {
    Locked lock;
    // Never serialize half of a capture, a torn delete or a rejected VISE write.
    *out=session.committed;
}
void removeRow(const Row* row) {
    Locked lock;
    unsigned n=usedRows();
    if(!row || !row->id || n>maxRows) return;
    auto r=cache->photos;
    for(unsigned i=0;i<n;++i) {
        if(r[i].id!=row->id || r[i].tag!=row->tag) continue;
        memmove(r+i,r+i+1,(n-i-1)*sizeof(Row));
        r[n-1]={};
        publishCount(n-1);
        return;
    }
}
bool expandPlan() {
    // All sites use the counted table. Two fixed-size transfers and the
    // unrolled 128-row erase are replaced instead of widening the disk block.
    for(unsigned offset:{0x2893b55,0x2893c26,0x2895a17,0x28bd965,0x28bdcb1,
                         0x28bdded,0x28bde2e,0x28bdec4,0x28bdfa9,0x28be439,
                         0x28be551,0x28be5cb,0x28be613,0x28be631,0x28be682})
        if(!redirect(offset,0x78cce70,cache->photos)) return false;
    static_assert(maxRows<256 && 63+2<=N);
    Byte bound[]={0x3d,Byte(maxRows),0,0,0,0x73,0x29};
    return plan(0x28bd959,(const Byte*)"\x3d\x80\0\0\0\x74\x29",bound,7)
       && jump(0x2885c30,"\xc7\x05\x46\x7f\x04\x05\0\0\0\0\x31\xd2",(void*)importPhotos)
       && jump(0x2885c90,"\x31\xc0\x48\x8d\x15\xd7\x71\x04\x05\xc7\x81\0",(void*)exportPhotos)
       && jump(0x2895f60,"\xc5\xf9\x6f\x01\x8b\x15\x16\x7c\x03\x05\x48\x8d",(void*)removeRow)
       && jump(0x28be6d0,"\x48\x83\xec\x28\x48\x8d\x0d\x95\xe7\0\x05\x41",(void*)clearPhotos);
}

vise_gameui_api_v1 ui{};
bool bindUI() {
    if(ui.ctx && ui.save_data_get && ui.save_data_set) return true;
    using Get=int (VISE_CALL*)(void*,uint32_t);
    auto core=GetModuleHandleW(L"vise_core.dll");
    if(!core) return false;
    auto get=reinterpret_cast<Get>((void*)GetProcAddress(core,"vise_core_get_gameui_api"));
    vise_gameui_api_v1 info{};
    if(!get || !get(&info,sizeof info) || !info.available ||
       info.size<offsetof(vise_gameui_api_v1,save_data_set)+sizeof(info.save_data_set) ||
       !info.ctx || !info.save_data_get || !info.save_data_set) return false;
    ui=info;
    return true;
}
enum class PairState { ready, missing, invalid };
PairState inspectPair(Shot s) {
    unsigned missing=0;
    for(unsigned k:{8u,4u}) {
        wchar_t path[MAX_PATH];
        wchar_t name[64];
        swprintf_s(name,L"storage\\GA%u%02x_%u",k,s.character,s.id);
        if(!sub(path,profile,name)) return PairState::invalid;
        WIN32_FILE_ATTRIBUTE_DATA info{};
        if(!GetFileAttributesExW(path,GetFileExInfoStandard,&info)) {
            if(GetLastError()!=ERROR_FILE_NOT_FOUND) return PairState::invalid;
            ++missing;
            continue;
        }
        if(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT) ||
           info.nFileSizeHigh || info.nFileSizeLow!=(k==8 ? 213724u:318580u)) return PairState::invalid;
    }
    return missing==2 ? PairState::missing : missing ? PairState::invalid : PairState::ready;
}
bool pairOnDisk(Shot s) {return inspectPair(s)==PairState::ready;}
bool failClosed() {
#ifndef TEST_GALLERY
    logLine("[MorePhotos] Restore or write failed. Exit without saving and check the backup.");
#endif
    session.phase=Phase::fault;
    InterlockedExchange(&writable,0);
    return false;
}
bool setBlob(uint64_t gen,const Payload& p) {
    return ui.save_data_set(ui.ctx,blobName,gen,(const char*)&p,sizeof p)==VISE_OK;
}
// Pause-menu New Game clears the game table without importing a save.
// Do not call VISE's global reset. It also clears unrelated plugins' state.
static void startEmpty(unsigned ch,uint64_t now) {
    Locked lock;
    if(session.phase!=Phase::waiting || !session.cleared) return;
    if((ch!=17 && ch!=18) || usedRows() || gridOpen ||
       *reinterpret_cast<volatile unsigned*>(game+0x78cf0e8)) {
        session.started=0;
        return;
    }
    if(!session.started) {session.started=now;return;}
    if(now-session.started<3000 || !bindUI()) return;
    Payload prior{};
    uint64_t gen=0;
    uint32_t size=0;
    int32_t present=-1;
    if(ui.save_data_get(ui.ctx,blobName,&gen,(char*)&prior,sizeof prior,&size,&present)!=VISE_OK ||
       present<0) return;
    // Only retire a list from the Gallery we actually cleared. A different
    // list may belong to a load in progress, even if its generation is zero.
    if(present && (session.stored.version!=1 || gen!=session.generation || size!=sizeof prior ||
        memcmp(&prior,&session.stored,sizeof prior))) return;
    Payload empty{1,0,{}};
    if(present && !setBlob(gen,empty)) return;
    session.stored=present?empty:Payload{};
    session.generation=gen;
    session.accepted=empty;
    session.phase=Phase::active;
    session.started=0;
    InterlockedExchange(&writable,1);
}
static bool pendingPhoto(uint64_t now) {
    if(!session.missingSince) session.missingSince=now;
    if(now-session.missingSince>=20000) InterlockedExchange(&writable,0);
    return false;
}
template<class Exists, class Inspect=decltype(&inspectPair)>
bool syncPhotos(Exists exists,Inspect inspect=inspectPair) {
    if(!bindUI()) return false;
    Locked lock;
    if(session.phase==Phase::waiting || session.phase==Phase::fault) return false;
    if(*reinterpret_cast<volatile unsigned*>(game+0x78cf0e8)!=0) return false;
    const unsigned n=usedRows();
    Payload live{};
    if(!snapshot(cache->photos,n,live))
        return session.phase==Phase::active ? pendingPhoto(GetTickCount64()) : false;
    const bool initial=session.phase==Phase::imported;
    const bool unchanged=!initial && !memcmp(&live,&session.accepted,sizeof live);
    if(unchanged && !readOnly()) {session.missingSince=0;return true;}
    Payload payload{};
    uint64_t gen=0;
    uint32_t size=0;
    int32_t present=-1;
    if(ui.save_data_get(ui.ctx,blobName,&gen,(char*)&payload,sizeof payload,&size,&present)!=VISE_OK ||
       (!gen && initial) || present<0) {
        InterlockedExchange(&writable,0);
        return false;
    }
    SaveBlock front{};
    if(!projectSave(live,front)) return failClosed();
    if(initial) {
        // Validate the complete, original projection before considering any
        // deletions. The game may already have pruned missing IDs in memory.
        if(!present) {payload=live;size=sizeof payload;}
        SaveBlock original{};
        if(size!=sizeof payload || !projectSave(payload,original) ||
           memcmp(original.rows,session.committed.rows,sizeof original.rows)) return failClosed();
        Payload kept{1,0,{}};
        unsigned seen[2]={}, cursor=0;
        for(unsigned i=0;i<payload.count;++i) {
            auto s=payload.shots[i];
            bool missing=!exists(s);
            if(missing && (!present || inspect(s)!=PairState::missing)) return failClosed();
            if(++seen[s.character-17]<=32) {
                if(cursor<live.count && live.shots[cursor].id==s.id &&
                   live.shots[cursor].character==s.character) ++cursor;
                else if(!missing) return failClosed();
            }
            if(!missing) kept.shots[kept.count++]=s;
        }
        if(cursor!=live.count || (payload.count && !kept.count)) return failClosed();
        Payload current{};
        if(usedRows()!=n || !snapshot(cache->photos,n,current) || memcmp(&current,&live,sizeof live) ||
           *reinterpret_cast<volatile unsigned*>(game+0x78cf0e8) || gridOpen) return false;
        // Keep the original save and VISE data intact until a real edit.
        front=session.committed;
        session.stored=present?payload:Payload{};
        live=kept;
        Row staged[maxRows]={};
        for(unsigned i=0;i<live.count;++i) setRows(staged,i,live.shots[i]);
        memcpy(cache->photos,staged,sizeof staged);
        publishCount(live.count*2);
#ifndef TEST_GALLERY
        if(kept.count!=payload.count)
            logLine("[MorePhotos] Skipped missing file pairs. Original saved list retained until a photo edit.");
#endif
        session.generation=gen;
        session.phase=Phase::active;
    } else {
        if(session.generation!=gen) return failClosed();
        if(unchanged) {
            session.missingSince=0;
            session.notified=false;
            InterlockedExchange(&writable,1);
            return true;
        }
        for(unsigned i=0;i<live.count;++i)
            if(!exists(live.shots[i])) return pendingPhoto(GetTickCount64());
        if(!setBlob(gen,live)) return failClosed();
        session.stored=live;
    }
    session.committed=front;
    session.accepted=live;
    session.missingSince=0;
    session.notified=false;
    InterlockedExchange(&writable,1);
    return true;
}
// Camera text is formatted separately from the Gallery bar. The camera
// supplies a constant second argument. Keep its first count placeholder.
constexpr uint32_t cameraLabel=0xe80c5bbeu, fullWarning=0xd71871fcu;
static void updateLabels(unsigned ch) {
    static unsigned shown=0;
    static bool replacedWarning=false;
    if(!ui.ctx || ui.size<offsetof(vise_gameui_api_v1,text_override)+sizeof(ui.text_override) ||
       !ui.text_override || !ui.text_clear) return;
    if(readOnly() || (ch!=17 && ch!=18)) {
        if(shown) ui.text_clear(ui.ctx,cameraLabel);
        if(replacedWarning) ui.text_clear(ui.ctx,fullWarning);
        shown=0;
        replacedWarning=false;
        return;
    }
    unsigned n=usedRows();
    if(n%2 || n>maxRows) return;
    unsigned own=0;
    for(unsigned i=0;i<n;++i) own+=cache->photos[i].tag==0x400u+ch;
    unsigned cap=limit(own,n);
    if(cap!=shown || !cap) {
        char label[64];
        sprintf_s(label,"GALLERY (~1~/%u)",cap);
        if(ui.text_override(ui.ctx,cameraLabel,label)==VISE_OK) shown=cap;
    }
    if(!replacedWarning)
        replacedWarning=ui.text_override(ui.ctx,fullWarning,
            "Photo storage is full. Delete a photo in Gallery to free up space.")==VISE_OK;
}
#ifndef TEST_GALLERY
static unsigned currentCharacter() {
    // The tag helper dereferences the player pointer during character switches.
    __try {
        auto p=*reinterpret_cast<Byte**>(game+0xab56e38);
        if(!p || !*reinterpret_cast<void**>(p+0x20)) return 0;
        return reinterpret_cast<unsigned(*)(bool)>(game+0x28bf990)(false)&0xff;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return 0;}
}
static void explain(uint64_t now) {
    const char* message=nullptr;
    {
        Locked lock;
        if(session.notified) return;
        if(session.phase==Phase::fault)
            message="More Photos couldn't load or save the photo list. Exit without saving and check your backup.";
        else if(session.phase==Phase::active && readOnly() && session.missingSince)
            message="More Photos is waiting for a photo file. Capture paused. Check disk space before saving.";
        else if(session.phase==Phase::imported) {
            if(!session.started) session.started=now;
            if(now-session.started>=30000)
                message="More Photos can't read this save. Check VISE 0.9.7 and your photo files before saving.";
        }
        if(!message) return;
        session.notified=true;
    }
    logLine(message);
    showNotification(message);
}
void tickSaves() {
    static char prior[200]={};
    const auto now=GetTickCount64();
    const auto current=currentCharacter();
    startEmpty(current,now);
    syncPhotos(pairOnDisk);
    explain(now);
    const auto ch=readOnly()?0:current;
    updateLabels(ch);
    char msg[200];
    {
        Locked lock;
        // Log the ordinal of the ready wide image without exposing the photo ID.
        unsigned wide=0;
        for(const auto& slot:cache->slots) {
            if(slot.state!=3 || slot.key.tag!=0x400+ch) continue;
            unsigned ordinal=0;
            for(unsigned i=0;i<session.accepted.count;++i) {
                const auto& shot=session.accepted.shots[i];
                if(shot.character!=ch) continue;
                ++ordinal;
                if(slot.key.id==shot.id) {wide=ordinal;break;}
            }
        }
        sprintf_s(msg,"[MorePhotos] phase=%d generation=%llu rows=%u writable=%ld savedPairs=%u character=%x wide=%u",
            (int)session.phase,session.generation,usedRows(),writable,session.accepted.count,ch,wide);
    }
    if(strcmp(prior,msg)) {
        logLine(msg);
        strcpy_s(prior,msg);
    }
}
#endif

