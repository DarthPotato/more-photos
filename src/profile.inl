// Only Win32 file operations during startup. Never overwrite a previous backup.
wchar_t profile[MAX_PATH];
static bool folder(const wchar_t* p) {
    DWORD a=GetFileAttributesW(p);
    return a!=INVALID_FILE_ATTRIBUTES && (a&FILE_ATTRIBUTE_DIRECTORY) && !(a&FILE_ATTRIBUTE_REPARSE_POINT);
}
static bool sub(wchar_t (&p)[MAX_PATH],const wchar_t* dir,const wchar_t* name) {
    return _snwprintf_s(p,MAX_PATH,_TRUNCATE,L"%s\\%s",dir,name)>0;
}
static bool copyTree(const wchar_t* src,const wchar_t* dst,unsigned depth=0) {
    wchar_t glob[MAX_PATH];
    if(depth>16 || !folder(src) || !sub(glob,src,L"*") || !CreateDirectoryW(dst,nullptr)) return false;
    WIN32_FIND_DATAW fd;
    HANDLE h=FindFirstFileW(glob,&fd);
    if(h==INVALID_HANDLE_VALUE) return GetLastError()==ERROR_FILE_NOT_FOUND;
    bool ok=true;
    do {
        if(!wcscmp(fd.cFileName,L".") || !wcscmp(fd.cFileName,L"..")) continue;
        wchar_t a[MAX_PATH],b[MAX_PATH];
        if((fd.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT) || !sub(a,src,fd.cFileName) ||
           !sub(b,dst,fd.cFileName)) {ok=false;break;}
        if(fd.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) ok=copyTree(a,b,depth+1);
        else ok=CopyFileW(a,b,TRUE)!=0;
        if(!ok) break;
    } while(FindNextFileW(h,&fd));
    ok=ok && GetLastError()==ERROR_NO_MORE_FILES;
    FindClose(h);
    return ok;
}
// The launchers keep crashes.log open in the data folder they use, from before the game starts.
static bool inUse(const wchar_t* root) {
    wchar_t title[MAX_PATH],file[MAX_PATH];
    if(!folder(root) || !sub(title,root,L"7952987A") || !folder(title) || !sub(file,title,L"crashes.log")) return false;
    HANDLE h=CreateFileW(file,GENERIC_READ,0,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(h==INVALID_HANDLE_VALUE) return GetLastError()==ERROR_SHARING_VIOLATION;
    CloseHandle(h);
    return false;
}
static bool absolute(const wchar_t* p) {
    return wcslen(p)>=3 && p[1]==L':' && (p[2]==L'\\' || p[2]==L'/');
}
// The same places the launchers look: LARP_DATA_DIR, else "data" beside the program (portable), else
// %LOCALAPPDATA%\larp\data. Without LARP_DATA_DIR exactly one of them must be in use, or the mod stays off.
static bool findRoot(wchar_t (&root)[MAX_PATH]) {
    SetLastError(0);
    DWORD n=GetEnvironmentVariableW(L"LARP_DATA_DIR",root,MAX_PATH);
    if(n>=MAX_PATH) return false;
    if(n) return absolute(root) && folder(root);
    wchar_t base[MAX_PATH],found[2][MAX_PATH];
    unsigned count=0;
    n=GetModuleFileNameW(nullptr,base,MAX_PATH);
    if(n && n<MAX_PATH) if(wchar_t* slash=wcsrchr(base,L'\\')) {
        *slash=0;
        if(sub(found[count],base,L"data") && inUse(found[count])) ++count;
    }
    n=GetEnvironmentVariableW(L"LOCALAPPDATA",base,MAX_PATH);
    if(n && n<MAX_PATH && absolute(base) && sub(found[count],base,L"larp\\data") && inUse(found[count])) ++count;
    return count==1 && !wcscpy_s(root,found[0]);
}
static bool initProfile() {
    wchar_t root[MAX_PATH],dest[MAX_PATH],tmp[MAX_PATH];
    if(!findRoot(root) || !sub(profile,root,L"7952987A") || !folder(profile) ||
       !sub(dest,root,L"MorePhotos-backup-v1")) return false;
    if(folder(dest)) {
        wchar_t a[MAX_PATH],b[MAX_PATH],m[MAX_PATH];
        return sub(a,dest,L"saves") && folder(a) && sub(b,dest,L"storage") && folder(b) &&
               sub(m,dest,L"complete.txt") && GetFileAttributesW(m)!=INVALID_FILE_ATTRIBUTES;
    }
    wchar_t suffix[80];
    swprintf_s(suffix,L"MorePhotos-partial-%lu-%llu",GetCurrentProcessId(),GetTickCount64());
    if(!sub(tmp,root,suffix) || !CreateDirectoryW(tmp,nullptr)) return false;
    for(auto name:{L"saves",L"storage"}) {
        wchar_t src[MAX_PATH],dst[MAX_PATH];
        if(!sub(src,profile,name) || !sub(dst,tmp,name) || !copyTree(src,dst)) return false;
    }
    wchar_t file[MAX_PATH];
    if(!sub(file,tmp,L"complete.txt")) return false;
    HANDLE f=CreateFileW(file,GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE) return false;
    CloseHandle(f);
    return MoveFileW(tmp,dest)!=0;
}