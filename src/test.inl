// Run selected routines from the user's exact local build on synthetic rows.
// No game startup, files written, GPU, saves or network. Stand-ins for I/O,
// script allocation and the queue that normally needs the game's TLS.
#pragma warning(disable:4996)
static int queued, sent, listed;
static uint32_t output[128];
static void queueCount(int n) { queued=n; }
static void append(void*,uint32_t* id) { assert(listed<128); output[listed++]=*id; }
static int status(Row* r) {
    alignas(16) Row key[2]={*r,{}};
    return reinterpret_cast<bool(*)(Row*)>(game+0x28be290)(key) ? 0 : 2;
}
static int fakeDecode(bool start,Row* rows,int n) {
    assert(n>0 && n<=32 && rows==cache->request+sent);
    if(start) return 1;
    for(int i=0;i<n;i++) {
        bool loaded=false;
        int slot=reinterpret_cast<int(*)(Row*,bool*)>(game+0x28bf600)(rows+i,&loaded);
        assert(!loaded && slot>=0 && slot<N);
        alignas(16) Row pair[2]={rows[i],{}};
        reinterpret_cast<void(*)(Row*)>(game+0x28993f0)(pair);
        assert(cache->slots[slot].state==3);
    }
    sent+=n;
    return 0;
}
static void standIn(unsigned rva,void* fn) {
    Byte code[]={0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xe0};
    memcpy(code+2,&fn,8);
    memcpy(game+rva,code,sizeof code);
}
static unsigned ownCount=48;
static unsigned mockOwn(){return ownCount;}
static void fixture() {
    FILE* f=nullptr;
    assert(!fopen_s(&f,getenv("MOREPHOTOS_TEST_IMAGE"),"rb"));
    IMAGE_DOS_HEADER dos;
    assert(fread(&dos,sizeof dos,1,f)==1 && dos.e_magic==IMAGE_DOS_SIGNATURE);
    fseek(f,dos.e_lfanew,SEEK_SET);
    IMAGE_NT_HEADERS64 nt;
    assert(fread(&nt,sizeof nt,1,f)==1 && nt.FileHeader.TimeDateStamp==1794606036);
    assert(nt.OptionalHeader.SizeOfImage<0x20000000 && nt.OptionalHeader.SizeOfImage>0x78cf400);
    game=(Byte*)VirtualAlloc(nullptr,nt.OptionalHeader.SizeOfImage+65536,MEM_RESERVE,PAGE_NOACCESS);
    assert(game);
    cache=(Cache*)VirtualAlloc(game+nt.OptionalHeader.SizeOfImage,8192,MEM_COMMIT,PAGE_READWRITE);
    assert(cache);
    for(unsigned i=0;i<nt.FileHeader.NumberOfSections;i++) {
        IMAGE_SECTION_HEADER sec;
        assert(fread(&sec,sizeof sec,1,f)==1);
        long next=ftell(f);
        for(unsigned page:{0x4000,0x4d9d000,0x3c11000,0x3c29000,0x3c31000,
                0x2885000,0x2893000,0x5f43000,0x2898000,0x2899000,0x2895000,0x28bd000,0x28be000,0x28bf000,0x28c0000,
                0x5820000,0x3c0b000,0x3c2e000,0x641c000,0x6751000,0xe5e000,0x78cc000,0x78cd000,0x78ce000,0x78cf000}) {
            if(page<sec.VirtualAddress || page-sec.VirtualAddress>=sec.Misc.VirtualSize) continue;
            assert(VirtualAlloc(game+page,4096,MEM_COMMIT,PAGE_EXECUTE_READWRITE));
            auto offset=page-sec.VirtualAddress;
            if(offset<sec.SizeOfRawData) {
                fseek(f,sec.PointerToRawData+offset,SEEK_SET);
                assert(fread(game+page,1,4096,f)==4096);
            }
        }
        fseek(f,next,SEEK_SET);
    }
    fclose(f);

    game[0x28bf659]^=1;
    assert(!prepare());
    game[0x28bf659]^=1;
    if(!prepare()) { printf("Rejected after %u edits\n",countEdits); exit(2); }
    assert(commit());

    standIn(0x3c31380,(void*)mockOwn);
    standIn(0x28bdf30,(void*)queueCount);
    standIn(0x28bef20,(void*)fakeDecode);
    standIn(0x28be4b0,(void*)status);
    standIn(0xe5eee0,(void*)append);
}
// The VISE Game UI table is adapted to the pinned core save implementation.
// Only the external game save provider, decoder and script array are simulated.
namespace blob=vise::core::save_blob_state;
using vise::core::SaveBlobStatus;
static std::string label,warning;
static vise_status_t VISE_CALL overrideText(void*,uint32_t id,const char* text) {
    assert(id==cameraLabel || id==fullWarning);
    (id==cameraLabel ? label:warning)=text;
    return VISE_OK;
}
static vise_status_t VISE_CALL clearText(void* ctx,uint32_t id) {
    return overrideText(ctx,id,"");
}
static vise_status_t VISE_CALL getData(void*,const char* name,uint64_t* gen,char* buf,
                                       uint32_t capacity,uint32_t* size,int32_t* present) {
    bool found,known;
    std::string bytes;
    assert(vise::core::save_blob_current(name,*gen,bytes,found,known)==SaveBlobStatus::ok);
    *size=static_cast<uint32_t>(bytes.size());
    *present=known?int(found):-1;
    if(bytes.size()>capacity) return VISE_ERR_OUT_OF_MEMORY;
    memcpy(buf,bytes.data(),bytes.size());
    return VISE_OK;
}
static vise_status_t VISE_CALL setData(void*,const char* name,uint64_t gen,const char* data,uint32_t size) {
    return vise::core::save_blob_set(name,gen,data,size)==SaveBlobStatus::ok ? VISE_OK : VISE_ERR_NOT_FOUND;
}
static std::string written() {
    std::map<std::string,std::string> write;
    std::vector<std::string> erase;
    blob::to_write(write,erase);
    return write[blobName];
}
static void load(const SaveBlock& front,std::optional<std::string> extra) {
    static uint64_t time=0;
    blob::read_begins();
    blob::loaded("SARC0015",{{blobName,extra}},time+=100000);
    reinterpret_cast<void(*)(const SaveBlock*)>(game+0x2885c30)(&front);
}
static SaveBlock save() {
    SaveBlock block{};
    reinterpret_cast<void(*)(SaveBlock*)>(game+0x2885c90)(&block);
    assert(block.length==128);
    return block;
}
static auto all=[](Shot){return true;};
static std::string latePayload;
static void add(unsigned id,unsigned ch) {
    auto insert=reinterpret_cast<void(*)(Row*)>(game+0x2893b20);
    Row wide={id,0x400u+ch},square={id,0x800u+ch};
    auto before=save();
    insert(&wide);
    assert(!syncPhotos(all));
    auto half=save();
    assert(!memcmp(&before,&half,sizeof half));
    insert(&square); insert(&square);
    assert(syncPhotos(all));
}
static void checkList(unsigned ch,const Payload& p) {
    auto count=reinterpret_cast<unsigned(*)(unsigned)>(game+0x28bde10);
    auto tag=0x800u+ch;
    queued=sent=listed=0;
    reinterpret_cast<void(*)(unsigned)>(game+0x28bde60)(tag);
    assert(unsigned(queued)==count(tag) && queued>0);
    alignas(16) Byte op[48]={6};
    *(Row**)(op+16)=cache->request;
    *(int*)(op+24)=queued; op[32]=1;
    int rc=1;
    for(int i=0;i<10 && rc==1;++i) rc=reinterpret_cast<int(*)(Byte*)>(game+0x28bec10)(op);
    assert(!rc && sent==queued && lastComplete==queued);
    void* result=output;
    reinterpret_cast<void(*)(void**,unsigned)>(game+0x28be420)(&result,tag);
    unsigned index=0;
    for(unsigned i=0;i<p.count;i++) if(p.shots[i].character==ch) {
        assert(index<unsigned(listed) && output[index]==p.shots[i].id);
        ++index;
    }
    assert(index==unsigned(listed) && listed==queued);
    for(auto& slot:cache->slots) if(slot.state) slot.state=4;
    assert(!releaseAll());
}
int main(int argc,char** argv) {
    setvbuf(stdout,nullptr,_IONBF,0);
    fixture();
    if(argc>1) assert(initProfile());
    ui.ctx=&ui; ui.save_data_get=getData; ui.save_data_set=setData;
    ui.size=sizeof ui; ui.text_override=overrideText; ui.text_clear=clearText;
    blob::reset();
    // As in the game, the first import can precede the first script tick.
    blob::set_late_reader([](const std::string& slot,const std::string& name,std::string& data){
        if(name=="unrelated") return vise::core::SaveBlobLateRead::absent;
        assert(slot=="SARC0015" && name==blobName);
        data=latePayload;
        return vise::core::SaveBlobLateRead::found;
    });
    Payload p={1,91,{}};
    for(unsigned i=0;i<91;++i) p.shots[i]={3000u-i,i<48?18u:17u};
    const bool checkMissing=argc==3 && !strcmp(argv[1],"--verify-missing");
    const bool verifySlot=checkMissing || (argc==3 && !strcmp(argv[1],"--verify"));
    assert(argc<=2 || verifySlot);
    if(argc>=2) {
        FILE* f=nullptr;
        assert(!fopen_s(&f,argv[verifySlot?2:1],"rb"));
        assert(fread(&p,1,sizeof p,f)==sizeof p && fgetc(f)==EOF);
        fclose(f);
        assert(p.count<=maxShots && (verifySlot || p.count==91));
        if(!checkMissing) for(unsigned i=0;i<p.count;++i) assert(pairOnDisk(p.shots[i]));
    }
    SaveBlock stock;
    assert(projectSave(p,stock));
    latePayload.assign((const char*)&p,sizeof p);
    load(stock,latePayload);
    assert(argc>=2 ? syncPhotos(pairOnDisk) : syncPhotos(all));
    if(verifySlot) {
        if(checkMissing) {
            Payload expected{1,0,{}};
            for(unsigned i=0;i<p.count;++i) {
                auto state=inspectPair(p.shots[i]);
                assert(state!=PairState::invalid);
                if(state==PairState::ready) expected.shots[expected.count++]=p.shots[i];
            }
            assert(expected.count+2==p.count);
            p=expected;
        }
        printf("PASS %u private pairs in the separate profile\n",p.count);
        // Exercise both lists with the real saved IDs, without adding fixture shots.
        for(int pass=0;pass<2;++pass) {
            assert(!readOnly() && usedRows()==2*p.count);
            for(unsigned ch:{18u,17u}) {
                unsigned own=0;
                for(unsigned i=0;i<p.count;++i) own+=p.shots[i].character==ch;
                if(own) checkList(ch,p);
                printf("PASS %s %s ordered photos %u\n",pass?"reload":"load",ch==18?"Lucia":"Jason",own);
            }
            auto block=save();
            auto bytes=written();
            assert(!memcmp(&block,&stock,sizeof stock) && bytes==latePayload);
            if(!pass) {load(block,bytes); assert(syncPhotos(pairOnDisk));}
        }
        return 0;
    }
    assert(!readOnly() && usedRows()==182);
    checkList(18,p); checkList(17,p);
    auto first=save();
    std::string extra=written();
    assert(extra.size()==sizeof(Payload) && !memcmp(&stock,&first,sizeof stock));
    load(first,extra);
    assert(syncPhotos(all) && usedRows()==182);
    checkList(18,p); checkList(17,p);
    puts("PASS VISE save / reload 48 + 43, native count, thumbnail jobs and Gallery order");
    unsigned& indexed=*(unsigned*)(game+0x78cdb84);
    for(indexed=252;indexed<=255;++indexed) {
        assert(noRoomForPair()==(indexed>252));
        assert(limit(48,182)==(indexed==252?49u:48u));
        if(indexed>252) assert(captureCount()==63 && !guardedErase(nullptr));
    }
    puts("PASS directory counts 252 through 255 including incomplete pairs");

    indexed=182;
    updateLabels(18); assert(label=="GALLERY (~1~/63)" && !warning.empty());
    updateLabels(17); assert(label=="GALLERY (~1~/63)");
    indexed=254;
    updateLabels(18); assert(label=="GALLERY (~1~/48)");
    assert(captureCount()==63 && !guardedErase(nullptr));
    indexed=182;
    puts("PASS camera labels by character and shared directory pressure");
    add(123450,18);
    assert(usedRows()==184 && indexed==184);
    auto front=save(); auto next=written();
    load(front,next); assert(syncPhotos(all));
    assert(usedRows()==184 && cache->photos[0].id==123450);
    // Delete at the far end of the expanded list, outside the original 128 rows.
    auto remove=reinterpret_cast<void(*)(Row*)>(game+0x2895f60);
    auto find=reinterpret_cast<bool(*)(unsigned)>(game+0x28bddd0);
    Row a=cache->photos[182], b=cache->photos[183];
    assert(find(a.id)); remove(&a); assert(!syncPhotos(all));
    remove(&b); assert(!find(a.id) && syncPhotos(all));
    assert(usedRows()==182);
    load(save(),written()); assert(syncPhotos(all) && usedRows()==182);
    puts("PASS capture and delete over row 128, partial-pair save, repeated load");
    load(stock,extra);
    auto invalid=[](Shot){return PairState::invalid;};
    auto missing=[](Shot){return PairState::missing;};
    assert(!syncPhotos([&](Shot s){return s.id!=p.shots[90].id;},invalid) && readOnly());
    updateLabels(18); assert(label.empty() && warning.empty());
    assert(usedRows()==128);
    load(stock,extra);
    assert(!syncPhotos([](Shot){return false;},missing) && readOnly());
    // A different save deleted one photo in the vanilla subset and one
    // beyond 32. Try loading before and after the game prunes the first.
    auto retained=[&](Shot s){return s.id!=p.shots[1].id && s.id!=p.shots[90].id;};
    Payload surviving{1,0,{}};
    for(unsigned i=0;i<p.count;++i)
        if(retained(p.shots[i])) surviving.shots[surviving.count++]=p.shots[i];
    for(bool pruned:{false,true}) {
        load(stock,extra);
        if(pruned) {Row x=stock.rows[2],y=stock.rows[3];remove(&x);remove(&y);}
        assert(syncPhotos(retained,missing) && !readOnly() && usedRows()==178);
        checkList(18,surviving);checkList(17,surviving);
        auto intact=save();
        assert(!memcmp(&stock,&intact,sizeof stock) && written()==extra);
        // A new edit must commit matching lists that reload without the deleted photos.
        indexed=178;add(891234,18);
        auto revised=save();auto revisedData=written();
        assert(revisedData!=extra);
        load(revised,revisedData);
        assert(syncPhotos(retained,missing) && usedRows()==180);
        assert(find(891234) && !find(p.shots[1].id) && !find(p.shots[90].id));
    }
    load(stock,extra);
    Row unexpected=stock.rows[0],other=stock.rows[1];remove(&unexpected);remove(&other);
    assert(!syncPhotos(retained,missing) && readOnly());
    puts("PASS cross-save deletions, untouched original, edit and reload, unexpected loss rejected");
    load(stock,next); assert(!syncPhotos(all) && readOnly());
    load(stock,extra.substr(1)); assert(!syncPhotos(all) && readOnly());
    load(stock,extra); assert(syncPhotos(all));
    blob::read_begins();
    remove(&cache->photos[181]); remove(&cache->photos[180]);
    assert(!syncPhotos(all) && readOnly() && written()==extra);
    puts("PASS missing photo, wrong save, truncated blob, concurrent load rejected");
    load(stock,extra); assert(syncPhotos(all));
    indexed=182;
    for(unsigned i=0;i<15;i++) add(5000000+i,18);
    ownCount=63;
    assert(limit(63,212)==63 && !guardedErase(nullptr) && captureCount()==63);
    ownCount=43;
    assert(!noRoomForPair() && limit(43,212)==63);
    for(unsigned i=0;i<20;i++) add(6000000+i,17);
    Payload balanced{};
    assert(snapshot(cache->photos,usedRows(),balanced) && balanced.count==126);
    auto both=save(); auto bytes=written();
    load(both,bytes); assert(syncPhotos(all));
    assert(usedRows()==252 && indexed==252 && !guardedErase(nullptr));
    for(unsigned ch:{17u,18u}) {
        checkList(ch,balanced); assert(listed==63);
        updateLabels(ch); assert(label=="GALLERY (~1~/63)");
    }
    puts("PASS 63 each, reload, order, independent limits, camera protection");
    auto old=balanced.shots[125];
    Row x={old.id,0x800+old.character},y={old.id,0x400+old.character};
    remove(&x);remove(&y);assert(syncPhotos(all));
    load(save(),written());assert(syncPhotos(all) && usedRows()==250);
    assert(!find(old.id));
    puts("PASS delete last photo and reload");
    SaveBlock empty{};empty.length=128;
    load(empty,std::nullopt);assert(syncPhotos(all));
    indexed=0;
    for(unsigned i=1;i<=63;i++) add(i,18);
    auto single=save();auto singleBytes=written();
    load(single,singleBytes);assert(syncPhotos(all) && usedRows()==126);
    assert(single.rows[63].id==32 && !single.rows[64].id);
    puts("PASS fresh slot and stock projection");
    // Timeouts must leave the last known-good projection and VISE payload intact.
    auto insert=reinterpret_cast<void(*)(Row*)>(game+0x2893b20);
    Row wide{234567,0x411},thumb{234567,0x811};
    insert(&wide);assert(!syncPhotos(all) && !readOnly());
    const auto since=session.missingSince;
    assert(since);
    insert(&thumb);
    auto delayed=[&](Shot s){return s.id!=wide.id;};
    assert(!syncPhotos(delayed));
    assert(!pendingPhoto(since+19999) && !readOnly());
    assert(!pendingPhoto(since+20000) && readOnly() && !guardedErase(nullptr));
    auto blocked=save();
    assert(!memcmp(&blocked,&single,sizeof single) && written()==singleBytes);
    assert(syncPhotos(all) && !readOnly() && !session.missingSince);
    assert(usedRows()==128 && written()!=singleBytes);
    puts("PASS late file, 20-second timeout, checkpoint and recovery");
    const auto gen=session.generation;
    assert(vise::core::save_blob_set("unrelated",gen,"ok",2)==SaveBlobStatus::ok);
    clearPhotos();startEmpty(0,1000);startEmpty(17,2000);startEmpty(17,4999);
    assert(readOnly());
    startEmpty(17,5000);
    assert(!readOnly() && usedRows()==0 && session.generation==gen);
    std::map<std::string,std::string> blobs;
    std::vector<std::string> erases;
    blob::to_write(blobs,erases);
    assert(blobs.at("unrelated")=="ok");
    Payload blank{1,0,{}};
    assert(written()==std::string((const char*)&blank,sizeof blank));
    indexed=0;add(987601,17);
    load(save(),written());assert(syncPhotos(all) && usedRows()==2 && find(987601));
    clearPhotos();startEmpty(18,1000);
    blob::read_begins();
    blob::loaded("SARC0006",{{blobName,extra}},123456789);
    startEmpty(18,10000);
    assert(readOnly() && written()==extra);
    importPhotos(&stock);assert(syncPhotos(all) && usedRows()==182);
    blob::reset();clearPhotos();startEmpty(17,1000);startEmpty(17,4000);
    assert(!readOnly());indexed=0;add(987602,17);
    assert(usedRows()==2 && find(987602));
    clearPhotos();clearPhotos();startEmpty(17,5000);startEmpty(17,8000);
    assert(!readOnly() && !usedRows());
    assert(written()==std::string((const char*)&blank,sizeof blank));
    // A different payload in the same generation must survive a reset.
    assert(vise::core::save_blob_set(blobName,session.generation,extra.data(),extra.size())==SaveBlobStatus::ok);
    clearPhotos();startEmpty(17,9000);startEmpty(17,13000);
    assert(readOnly() && written()==extra);
    puts("PASS new game, no prior save, unrelated mod preserved, pending slot import");
}
