/* SPDX-License-Identifier: GPL-2.0-or-later */
#define SDL_MAIN_HANDLED
#ifndef OVA_DEFAULT_PORTABLE
#define OVA_DEFAULT_PORTABLE 0
#endif
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "server_browser.h"
#include "master_browser.h"
#include "ql_worker.h"
#include "../../../gamecode/code/qcommon/ova_name_limits.h"
#include "../../../code/qcommon/ova_profile.h"
#include <errno.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include "../../../code/win32/ova_folder_picker.h"
#ifdef _MSC_VER
#pragma comment(lib,"uuid.lib")
#endif
#ifdef _MSC_VER
#include <delayimp.h>
#endif
#define strcasecmp _stricmp
#else
#include <fcntl.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __linux__
#include <mntent.h>
#endif
#endif

#define MAX_OSPATH 1024
#define VERSION "1.0.4"
typedef int qboolean;
enum { qfalse, qtrue };
#define Q_stricmp strcasecmp
#define Q_isalpha(c) (((c)>='A'&&(c)<='Z')||((c)>='a'&&(c)<='z'))
#define Com_sprintf snprintf
static void Q_strncpyz(char *to,const char *from,size_t size) { snprintf(to,size,"%s",from); }
static const char *Q_stristr(const char *s,const char *query) {
    size_t count = strlen(query);
    for (; *s; ++s) {
#ifdef _WIN32
        if (!_strnicmp(s,query,count)) return s;
#else
        if (!strncasecmp(s,query,count)) return s;
#endif
    }
    return NULL;
}
static FILE *Sys_QLFileOpen(const char *path) {
#ifdef _WIN32
    wchar_t *wide=(wchar_t *)SDL_iconv_string("UTF-16LE","UTF-8",path,strlen(path)+1);
    FILE *file=wide?_wfopen(wide,L"rb"):NULL;
    SDL_free(wide);
    return file;
#else
    return fopen(path,"rb");
#endif
}
static qboolean FS_QLStockArchiveReadable(const char *path);
#include "../../../code/qcommon/ova_steam_ql.inc"

typedef struct {
#ifdef _WIN32
    HANDLE process, readChannel;
#else
    pid_t process;
    int readChannel;
#endif
    int assetFailure;
} child_t;

#ifdef _WIN32
#ifdef _MSC_VER
static HMODULE launcherSDL;

static FARPROC WINAPI launcherDelayLoad(unsigned event, PDelayLoadInfo info) {
    if (event == dliNotePreLoadLibrary && !_stricmp(info->szDll, "SDL264.dll")) {
        return (FARPROC)launcherSDL;
    }
    return NULL;
}

const PfnDliHook __pfnDliNotifyHook2 = launcherDelayLoad;

static int loadLauncherSDL(void) {
    wchar_t path[32768];
    DWORD length = GetModuleFileNameW(NULL, path, ARRAYSIZE(path));
    if (!length || length >= ARRAYSIZE(path)) return 0;
    wchar_t *file = wcsrchr(path, L'\\');
    if (!file) return 0;
    ++file;
    const int standalone = !_wcsicmp(file, L"openvamparena-launcher.x64.exe");
    size_t remaining = ARRAYSIZE(path) - (file - path);
    if (wcscpy_s(file, remaining, L"bin\\SDL264.dll")) return 0;
    if (standalone && GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES && GetLastError() == ERROR_PATH_NOT_FOUND) {
        /* The standalone build has yet to be arranged as a client package. */
        if (wcscpy_s(file, remaining, L"SDL264.dll")) return 0;
    }
    launcherSDL = LoadLibraryExW(path, NULL, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    return launcherSDL != NULL;
}
#endif

static wchar_t *wide(const char *s) {
    return (wchar_t *)SDL_iconv_string("UTF-16LE","UTF-8",s,strlen(s)+1);
}
static void appendArgument(wchar_t *command,size_t capacity,const wchar_t *arg,int executable) {
    size_t n=wcslen(command);
    if(n+4+wcslen(arg)>=capacity)return;
    if(n)command[n++]=L' ';
    int quoted=executable || (arg[0]!=L'"' && wcspbrk(arg,L" \t")!=NULL);
    if(quoted)command[n++]=L'"';
    while(*arg)command[n++]=*arg++;
    if(quoted)command[n++]=L'"';
    command[n]=0;
}
#endif

static int startProcess(char **argv,const char *directory,child_t *child) {
    char handle[40];
    child->assetFailure=0;
#ifdef _WIN32
    SECURITY_ATTRIBUTES attrs={sizeof(attrs),NULL,TRUE};
    STARTUPINFOEXW startup={0};
    SIZE_T attrsSize=0;
    PROCESS_INFORMATION proc;
    HANDLE writeChannel;
    wchar_t command[32767]={0};
    wchar_t *exe=wide(argv[0]);
    startup.StartupInfo.cb=sizeof(startup);
    if(!exe || !CreatePipe(&child->readChannel,&writeChannel,&attrs,0)){ SDL_free(exe); return 0; }
    SetHandleInformation(child->readChannel,HANDLE_FLAG_INHERIT,0);
    for(int i=0;argv[i];++i) {
        wchar_t *argument=wide(argv[i]);
        size_t size=argument?wcslen(argument):0;
        if(!argument || wcslen(command)+size*2+4>=32767) {
            SDL_free(argument); SDL_free(exe); CloseHandle(writeChannel); CloseHandle(child->readChannel); return 0;
        }
        appendArgument(command,32767,argument,i==0);
        SDL_free(argument);
    }
    snprintf(handle,sizeof(handle),"%llu",(unsigned long long)(uintptr_t)writeChannel);
    wchar_t *cwd=wide(directory);
    InitializeProcThreadAttributeList(NULL,1,0,&attrsSize);
    startup.lpAttributeList=malloc(attrsSize);
    BOOL ok=FALSE;
    if(startup.lpAttributeList && InitializeProcThreadAttributeList(startup.lpAttributeList,1,0,&attrsSize)) {
        if(cwd && UpdateProcThreadAttribute(startup.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                            &writeChannel,sizeof(writeChannel),NULL,NULL) &&
           SetEnvironmentVariableA("OVA_LAUNCHER_READY_HANDLE",handle)) {
            ok=CreateProcessW(exe,command,NULL,NULL,TRUE,EXTENDED_STARTUPINFO_PRESENT,NULL,cwd,&startup.StartupInfo,&proc);
            SetEnvironmentVariableA("OVA_LAUNCHER_READY_HANDLE",NULL);
        }
        DeleteProcThreadAttributeList(startup.lpAttributeList);
    }
    free(startup.lpAttributeList);SDL_free(cwd);
    SDL_free(exe);CloseHandle(writeChannel);
    if(!ok){CloseHandle(child->readChannel);return 0;}
    CloseHandle(proc.hThread);child->process=proc.hProcess;
#else
    int channels[2];
    if(socketpair(AF_UNIX,SOCK_STREAM,0,channels)<0)return 0;
    snprintf(handle,sizeof(handle),"%d",channels[1]);
    if(setenv("OVA_LAUNCHER_READY_HANDLE",handle,1)<0){close(channels[0]);close(channels[1]);return 0;}
    child->process=fork();
    if(child->process==0) {
        close(channels[0]);
        if(chdir(directory)==0)execv(argv[0],argv);
        _exit(127);
    }
    unsetenv("OVA_LAUNCHER_READY_HANDLE");
    close(channels[1]);
    if(child->process<0){close(channels[0]);return 0;}
    child->readChannel=channels[0];
    fcntl(channels[0],F_SETFL,O_NONBLOCK);
#endif
    return 1;
}
static int ready(child_t *child) {
    char marker;
#ifdef _WIN32
    DWORD available=0,read=0;
    if(PeekNamedPipe(child->readChannel,NULL,0,NULL,&available,NULL) && available &&
       ReadFile(child->readChannel,&marker,1,&read,NULL) && read==1) {
        if(marker=='R')return 1;
        child->assetFailure=marker=='A';
    }
    if(WaitForSingleObject(child->process,0)!=WAIT_OBJECT_0)return 0;
#else
    if(recv(child->readChannel,&marker,1,MSG_DONTWAIT)==1) {
        if(marker=='R')return 1;
        child->assetFailure=marker=='A';
    }
    if(waitpid(child->process,NULL,WNOHANG)!=child->process)return 0;
#endif
    return child->assetFailure?-2:-1;
}
static void closeChild(child_t *child) {
#ifdef _WIN32
    CloseHandle(child->readChannel);CloseHandle(child->process);
#else
    close(child->readChannel);
#endif
}

static int resolveSteam(const char *root,char *found) {
    if(!Sys_QLAbsolutePath(root) || Q_stristr(root,"/steamapps/workshop/") || Q_stristr(root,"\\steamapps\\workshop\\"))return 0;
    char candidate[MAX_OSPATH];
    if(Sys_QLPathReadable(root))Q_strncpyz(candidate,root,sizeof(candidate));
    else if(!Sys_QLFromSteamRoot(root,candidate,sizeof(candidate)))return 0;
#ifdef _WIN32
    for(char *p=candidate;*p;++p)if(*p=='\\')*p='/';
#endif
    Q_strncpyz(found,candidate,MAX_OSPATH);
    return 1;
}

static int resolveSteamBelow(const char *root,const char *directory,char *found) {
    char candidate[MAX_OSPATH];
    const int length=snprintf(candidate,sizeof(candidate),"%s/%s",root,directory);
    return length>0&&(size_t)length<sizeof(candidate)&&resolveSteam(candidate,found);
}

static int detectSteamOnVolume(const char *root,char *found) {
    return resolveSteam(root,found)||resolveSteamBelow(root,"SteamLibrary",found)||
        resolveSteamBelow(root,"Steam",found);
}

#ifdef _WIN32
static int detectRegisteredSteam(HKEY hive,const wchar_t *key,const wchar_t *value,REGSAM view,char *found) {
    HKEY entry;
    wchar_t path[MAX_OSPATH];
    DWORD count=sizeof(path);
    if(RegOpenKeyExW(hive,key,0,KEY_QUERY_VALUE|view,&entry)!=ERROR_SUCCESS)return 0;
    const LSTATUS result=RegGetValueW(entry,NULL,value,RRF_RT_REG_SZ,NULL,path,&count);
    RegCloseKey(entry);
    if(result!=ERROR_SUCCESS)return 0;
    char *utf=SDL_iconv_string("UTF-8","UTF-16LE",(char *)path,count);
    const int detected=utf&&resolveSteam(utf,found);
    SDL_free(utf);
    return detected;
}

static int detectSteamOnWindowsVolumes(char *found) {
    DWORD previousErrorMode;
    const BOOL changedMode=SetThreadErrorMode(SEM_FAILCRITICALERRORS,&previousErrorMode);
    const DWORD drives=GetLogicalDrives();
    int detected=0;
    for(int drive=0;drive<26&&!detected;++drive) {
        if(!(drives&(1u<<drive)))continue;
        char device[]={(char)('A'+drive),':','\\',0};
        const UINT type=GetDriveTypeA(device);
        if(type!=DRIVE_FIXED&&type!=DRIVE_REMOVABLE&&type!=DRIVE_RAMDISK)continue;
        detected=detectSteamOnVolume(device,found)||
            resolveSteamBelow(device,"Program Files (x86)/Steam",found)||
            resolveSteamBelow(device,"Program Files/Steam",found);
    }
    if(changedMode)SetThreadErrorMode(previousErrorMode,NULL);
    return detected;
}
#elif defined(__linux__)
static int detectSteamOnLinuxVolumes(char *found) {
    FILE *mounts=setmntent("/proc/self/mounts","r");
    if(!mounts)return 0;
    int detected=0;
    struct mntent *mount;
    while(!detected&&(mount=getmntent(mounts))) {
        const char *root=mount->mnt_dir;
        if(root[0]!='/'||!root[1])continue;
        if(strncmp(mount->mnt_fsname,"/dev/",5)&&strncmp(root,"/run/media/",11)&&
           strncmp(root,"/media/",7)&&strncmp(root,"/mnt/",5))continue;
        detected=detectSteamOnVolume(root,found);
    }
    endmntent(mounts);
    return detected;
}
#endif

static void detectSteam(char *found) {
    const char *override=SDL_getenv("STEAM_PATH");
    if(override&&resolveSteam(override,found))return;
#ifdef _WIN32
    static const wchar_t steamKey[]=L"Software\\Valve\\Steam";
    static const wchar_t quakeLiveKey[]=L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Steam App 282440";
    const REGSAM views[]={KEY_WOW64_32KEY,KEY_WOW64_64KEY};
    for(size_t i=0;i<SDL_arraysize(views);++i) {
        if(detectRegisteredSteam(HKEY_LOCAL_MACHINE,quakeLiveKey,L"InstallLocation",views[i],found))return;
    }
    if(detectRegisteredSteam(HKEY_CURRENT_USER,steamKey,L"SteamPath",0,found))return;
    for(size_t i=0;i<SDL_arraysize(views);++i) {
        if(detectRegisteredSteam(HKEY_LOCAL_MACHINE,steamKey,L"InstallPath",views[i],found))return;
    }
    if(detectRegisteredSteam(HKEY_CURRENT_USER,steamKey,L"InstallPath",0,found))return;
    detectSteamOnWindowsVolumes(found);
#else
    const char *data=SDL_getenv("XDG_DATA_HOME"),*home=SDL_getenv("HOME");
    const char *paths[]={".steam/steam",".steam/root",".local/share/Steam",
                         ".var/app/com.valvesoftware.Steam/.local/share/Steam",
                         ".var/app/com.valvesoftware.Steam/data/Steam"};
    if(data&&Sys_QLAbsolutePath(data)&&resolveSteamBelow(data,"Steam",found))return;
    if(home&&Sys_QLAbsolutePath(home)) {
        for(size_t i=0;i<SDL_arraysize(paths);++i)
            if(resolveSteamBelow(home,paths[i],found))return;
    }
#ifdef __linux__
    detectSteamOnLinuxVolumes(found);
#endif
#endif
}

#include "launcher_strings.h"

enum { OA, QL };
enum { VULKAN, GL2, GL1 };
static const char *renderers[]={"Vulkan","OpenGL 2","OpenGL 1"};
static const char *rendererCvars[]={"vulkan","opengl2","opengl"};
static const char *providerNames[]={"OpenArena","Quake Live"};
static const char *providerCvars[]={"oa","ql"};
typedef struct {
    int provider, renderer, prepareQL, quality, qualityChanged, rendererChanged;
    int disableChecks, minimizeClose, startSmall, language, setupPending;
    unsigned favorites;
    char serverSearch[80];
    char favoriteAddress[OVA_MASTER_SERVER_COUNT][32];
    char qlPath[MAX_OSPATH], name[OVA_NAME_RAW_CAPACITY];
} settings_t;

static void finishString(char *output,size_t cap,const char *input) {
    size_t used=0;
    while(*input && *input!='\n' && *input!='\r' && used+1<cap) {
        char c=*input++;
        if(c=='"')break;
        if(c=='\\' && (*input=='\\' || *input=='"'))c=*input++;
        output[used++]=c;
    }
    output[used]=0;
}
static int validEndpoint(const char *endpoint);

static int readRenderer(const char *value,int fallback) {
    for(int i=VULKAN;i<=GL1;++i) {
        const size_t len=strlen(rendererCvars[i]);
        if(!SDL_strncasecmp(value,rendererCvars[i],len) && value[len]=='"')return i;
    }
    return fallback;
}

static int loadSettings(const char *path,settings_t *s) {
    SDL_RWops *fp=SDL_RWFromFile(path,"rb");
    char text[4096];
    size_t count;
    if(!fp)return 0;
    int prepareQL=-1,legacyConsent=0;
    s->rendererChanged=0;
    count=SDL_RWread(fp,text,1,sizeof(text)-1);
    SDL_RWclose(fp);text[count]=0;
    for(char *line=strtok(text,"\n");line;line=strtok(NULL,"\n")) {
        if(!strcmp(line,"ql_decision = true")||!strcmp(line,"ql_decision = true\r"))legacyConsent=1;
        if(!strncmp(line,"prepare_ql = ",13))prepareQL=!strncmp(line+13,"true",4);
        if(!strncmp(line,"disable_updates = ",18))s->disableChecks=!strncmp(line+18,"true",4);
        if(!strncmp(line,"minimize_close = ",17))s->minimizeClose=!strncmp(line+17,"true",4);
        if(!strncmp(line,"start_minimized = ",18))s->startSmall=!strncmp(line+18,"true",4);
        if(sscanf(line,"quality = %d",&s->quality)==1 && (s->quality<0 || s->quality>6))s->quality=3;
        if(!strncmp(line,"apply_renderer = ",17))s->rendererChanged=!strncmp(line+17,"true",4);
        if(!strncmp(line,"apply_quality = ",16))s->qualityChanged=!strncmp(line+16,"true",4);
        if(!strncmp(line,"setup_pending = ",16))s->setupPending=!strncmp(line+16,"true",4);
        unsigned favorites;
        if(sscanf(line,"favorites = %u",&favorites)==1)s->favorites=favorites&63u;
        const char *value=strchr(line,'"');
        if(!value)continue;
        ++value;
        if(!strncmp(line,"language = ",11)) {
            for(int i=0;i<=5;i++){
                size_t len=strlen(languageCodes[i]);
                if(!strncmp(value,languageCodes[i],len) && value[len]=='"')s->language=i;
            }
        }
        if(!strncmp(line,"provider = ",11))s->provider=!strncmp(value,"ql\"",3)?QL:OA;
        if(!strncmp(line,"renderer = ",11))s->renderer=readRenderer(value,s->renderer);
        if(!strncmp(line,"server_search = ",16))finishString(s->serverSearch,sizeof(s->serverSearch),value);
        if(!strncmp(line,"ql_path = ",10))finishString(s->qlPath,sizeof(s->qlPath),value);
        unsigned slot;
        if(sscanf(line,"favorite_%2u =",&slot)==1&&slot<SDL_arraysize(s->favoriteAddress)) {
            finishString(s->favoriteAddress[slot],sizeof(s->favoriteAddress[slot]),value);
            if(!validEndpoint(s->favoriteAddress[slot]))s->favoriteAddress[slot][0]=0;
        }
    }
    s->prepareQL=prepareQL>=0?prepareQL:s->provider==QL||(legacyConsent&&s->qlPath[0]);
    return 1;
}
static void escapeToml(char *dest,size_t size,const char *input) {
    size_t n=0;
    while(*input && n+2<size) {
        const unsigned char c=(unsigned char)*input++;
        if(c<32 || c==127)continue;
        if(c=='\\' || c=='"')dest[n++]='\\';
        dest[n++]=(char)c;
    }
    dest[n]=0;
}
static int saveSettings(const char *path,const settings_t *s) {
    char temp[MAX_OSPATH],safePath[MAX_OSPATH*2],text[MAX_OSPATH*3];
#ifdef _WIN32
    const unsigned long id=GetCurrentProcessId();
#else
    const unsigned long id=(unsigned long)getpid();
#endif
    if(snprintf(temp,sizeof(temp),"%s.%lu.tmp",path,id)>=(int)sizeof(temp))return 0;
    char safeSearch[sizeof(s->serverSearch)*2+1];
    escapeToml(safeSearch,sizeof(safeSearch),s->serverSearch);
    escapeToml(safePath,sizeof(safePath),s->qlPath);
    int length=snprintf(text,sizeof(text),"provider = \"%s\"\nrenderer = \"%s\"\nql_path = \"%s\"\nprepare_ql = %s\nfavorites = %u\nquality = %d\napply_quality = %s\napply_renderer = %s\ndisable_updates = %s\nminimize_close = %s\nstart_minimized = %s\nlanguage = \"%s\"\nsetup_pending = %s\nserver_search = \"%s\"\n",
        providerCvars[s->provider],rendererCvars[s->renderer],safePath,s->prepareQL?"true":"false",s->favorites,s->quality,s->qualityChanged?"true":"false",s->rendererChanged?"true":"false",
        s->disableChecks?"true":"false",s->minimizeClose?"true":"false",s->startSmall?"true":"false",
        languageCodes[s->language],s->setupPending?"true":"false",safeSearch);
    if(length<0||(size_t)length>=sizeof(text))return 0;
    for(unsigned i=0;i<SDL_arraysize(s->favoriteAddress);++i) {
        if(!s->favoriteAddress[i][0])continue;
        const int extra=snprintf(text+length,sizeof(text)-(size_t)length,
            "favorite_%02u = \"%s\"\n",i,s->favoriteAddress[i]);
        if(extra<0||(size_t)extra>=sizeof(text)-(size_t)length)return 0;
        length+=extra;
    }
    SDL_RWops *fp=SDL_RWFromFile(temp,"wb");
    if(!fp)return 0;
    const int written=SDL_RWwrite(fp,text,1,(size_t)length)==(size_t)length;
    if(SDL_RWclose(fp)<0 || !written)return 0;
#ifdef _WIN32
    wchar_t *source=wide(temp),*dest=wide(path);
    const int ok=source&&dest&&MoveFileExW(source,dest,MOVEFILE_REPLACE_EXISTING);
    SDL_free(source);SDL_free(dest);return ok;
#else
    return rename(temp,path)==0;
#endif
}

enum { SELECT_INSTALL_FOLDER, SELECT_PROFILE_FOLDER, SELECT_CONFIG_FILE };

static int browsePath(char *path,int selection,const char *initial) {
#ifndef _WIN32
    (void)initial;
#endif
#ifdef _WIN32
    wchar_t selected[MAX_OSPATH]={0};
    if(selection==SELECT_CONFIG_FILE) {
        // SetFolder overrides Explorer's last-used folder, even after Cancel.
        IFileOpenDialog *dialog=NULL;
        IShellItem *start=NULL,*choice=NULL;
        PWSTR picked=NULL;
        const COMDLG_FILTERSPEC filter={L"Game configuration (*.cfg)",L"*.cfg"};
        wchar_t *folder=initial && *initial?wide(initial):NULL;
        if(folder)for(wchar_t *c=folder;*c;++c)if(*c==L'/')*c=L'\\';
        if(folder)SHCreateItemFromParsingName(folder,NULL,&IID_IShellItem,(void **)&start);
        SDL_free(folder);
        if(!start)SHGetKnownFolderItem(&FOLDERID_RoamingAppData,KF_FLAG_DEFAULT,NULL,&IID_IShellItem,(void **)&start);
        if(!start)return 0;
        HRESULT result=CoCreateInstance(&CLSID_FileOpenDialog,NULL,CLSCTX_INPROC_SERVER,
                                        &IID_IFileOpenDialog,(void**)&dialog);
        if(SUCCEEDED(result))result=dialog->lpVtbl->SetFolder(dialog,start);
        start->lpVtbl->Release(start);
        if(SUCCEEDED(result))result=dialog->lpVtbl->SetTitle(dialog,L"Select a game configuration");
        if(SUCCEEDED(result))result=dialog->lpVtbl->SetFileTypes(dialog,1,&filter);
        if(SUCCEEDED(result))result=dialog->lpVtbl->SetOptions(dialog,FOS_FILEMUSTEXIST|FOS_PATHMUSTEXIST|
                                                   FOS_FORCEFILESYSTEM|FOS_NOCHANGEDIR|FOS_DONTADDTORECENT);
        if(SUCCEEDED(result))result=dialog->lpVtbl->Show(dialog,GetActiveWindow());
        if(SUCCEEDED(result))result=dialog->lpVtbl->GetResult(dialog,&choice);
        if(SUCCEEDED(result))result=choice->lpVtbl->GetDisplayName(choice,SIGDN_FILESYSPATH,&picked);
        if(picked && wcslen(picked)<SDL_arraysize(selected))wcscpy(selected,picked);
        CoTaskMemFree(picked);
        if(choice)choice->lpVtbl->Release(choice);
        if(dialog)dialog->lpVtbl->Release(dialog);
        if(!selected[0])return 0;
        char *utf=SDL_iconv_string("UTF-8","UTF-16LE",(char *)selected,(wcslen(selected)+1)*sizeof(wchar_t));
        int ok=utf&&strlen(utf)<MAX_OSPATH;
        if(ok)Q_strncpyz(path,utf,MAX_OSPATH);
        SDL_free(utf);
        return ok;
    }
    PWSTR picked=NULL;
    const wchar_t *title=selection==SELECT_PROFILE_FOLDER?L"Select your old OpenVampArena profile":
        L"Choose a drive, Steam library or Quake Live folder";
    if(FAILED(OVA_PickFolder(GetActiveWindow(),title,&picked)))return 0;
    char *utf=SDL_iconv_string("UTF-8","UTF-16LE",(char *)picked,(wcslen(picked)+1)*sizeof(wchar_t));
    int ok=utf&&strlen(utf)<MAX_OSPATH;
    if(ok)Q_strncpyz(path,utf,MAX_OSPATH);
    SDL_free(utf);
    CoTaskMemFree(picked);
    return ok;
#else
    /* The path field remains a native input on desktops without Zenity. */
    int channels[2],status=0;
    if(pipe(channels)<0)return 0;
    pid_t child=fork();
    if(child==0) {
        close(channels[0]);dup2(channels[1],STDOUT_FILENO);close(channels[1]);
        if(selection==SELECT_CONFIG_FILE) {
            execlp("zenity","zenity","--file-selection","--file-filter=Config files | *.cfg *.CFG",
                   "--title=Select a game configuration",(char *)NULL);
            execlp("kdialog","kdialog","--getopenfilename",".","*.cfg *.CFG|Game configuration",(char *)NULL);
        } else {
            execlp("zenity","zenity","--file-selection","--directory",
                   selection==SELECT_PROFILE_FOLDER?"--title=Select your old OpenVampArena profile":
                   "--title=Select the Quake Live folder or a Steam library",(char *)NULL);
            execlp("kdialog","kdialog","--getexistingdirectory",".",(char *)NULL);
        }
        _exit(127);
    }
    close(channels[1]);
    ssize_t length=child>0?read(channels[0],path,MAX_OSPATH-1):0;
    close(channels[0]);
    if(child>0)waitpid(child,&status,0);
    if(length<=0 || !WIFEXITED(status) || WEXITSTATUS(status)!=0)return 0;
    while(length>0 && (path[length-1]=='\n' || path[length-1]=='\r'))--length;
    path[length]=0;return length>0;
#endif
}

#include "glyph_metrics.h"

static SDL_Renderer *screen;
static SDL_Texture *font,*smallFont;
static int glyphW,glyphH;
static int pointerX=-1,pointerY=-1;
static int inside(SDL_Rect r,int x,int y){return x>=r.x&&x<r.x+r.w&&y>=r.y&&y<r.y+r.h;}
static void fill(SDL_Rect box,Uint8 r,Uint8 g,Uint8 b) {
    SDL_SetRenderDrawColor(screen,r,g,b,255);SDL_RenderFillRect(screen,&box);
}
static const float g_color_table[9][4] = {
#include "../../../gamecode/code/qcommon/ova_name_colors.inc"
};
#define OVA_NAME_STYLE_IMPLEMENTATION
#include "../../../gamecode/code/qcommon/ova_name_style.h"

static unsigned int atlasGlyph(unsigned int c) {
    if (c == 0x2013 || c == 0x2014 || c == 0x2212) return '-';
    if (c == 0x2018 || c == 0x2019) return 39;
    if (c == 0x201c || c == 0x201d) return 34;
    if (c >= 32 && c < 256) return c;
    return 0xb7;
}

static void drawGlyph(SDL_Texture *atlas,unsigned int c,int x,int y,const float *rgba) {
    const SDL_Rect src={(int)(c%16)*glyphW,(int)(c/16)*glyphH,glyphW,glyphH};
    const SDL_Rect dst={x,y,24,26};

    SDL_SetTextureColorMod(atlas,(Uint8)(rgba[0]*255),(Uint8)(rgba[1]*255),(Uint8)(rgba[2]*255));
    SDL_SetTextureAlphaMod(atlas,(Uint8)(rgba[3]*255));
    SDL_RenderCopy(screen,atlas,&src,&dst);
}

static void rawText(SDL_Texture *atlas,int x,int y,const char *message,int limit,Uint8 r,Uint8 g,Uint8 b) {
    const unsigned char *widths=atlas==smallFont?smallAdvance:textAdvance;
    const float color[4]={r/255.f,g/255.f,b/255.f,1};

    while(*message && limit>0) {
        const unsigned int c=atlasGlyph(OVA_TextScalar(&message));
        const int advance=widths[c];
        if(advance>limit)break;
        drawGlyph(atlas,c,x,y,color);
        x+=advance;
        limit-=advance;
    }
}
static void text(SDL_Texture *atlas,int x,int y,const char *message,int limit,Uint8 r,Uint8 g,Uint8 b) {
    rawText(atlas,x,y,tr(message),limit,r,g,b);
}

static int nameWidth(const char *name,int bytes) {
    const char *cursor=name;
    int width=0;
    while(*cursor && cursor-name<bytes)
        width+=textAdvance[atlasGlyph(OVA_TextScalar(&cursor))];
    return width;
}

static void drawNamePreview(const char *name,int x,int y,int limit,Uint32 now) {
    static const float white[4]={1,1,1,1};
    ovaTextCursor_t cursor;
    ovaTextGlyph_t glyph;
    float rgba[4];

    OVA_TextBegin(&cursor,name,now);
    while(OVA_TextNext(&cursor,&glyph)) {
        const unsigned int c=atlasGlyph(glyph.scalar);
        const int width=textAdvance[c];
        const float alpha=OVA_NameOpacity(glyph.pulse,now);

        if(width>limit)break;
        if(glyph.background!=OVA_NO_INK) {
            OVA_TextInk(glyph.background,white,1,rgba);
            fill((SDL_Rect){x,y,width,26},(Uint8)(rgba[0]*255),(Uint8)(rgba[1]*255),(Uint8)(rgba[2]*255));
        }
        if(glyph.shade!=OVA_NO_INK) {
            OVA_TextInk(glyph.shade,white,alpha,rgba);
            drawGlyph(font,c,x+2,y+2,rgba);
        }
        OVA_TextInk(glyph.face,white,alpha,rgba);
        drawGlyph(font,c,x,y,rgba);
        x+=width;
        limit-=width;
    }
}

static void controlPlate(SDL_Rect box,int selected,int enabled,int focused) {
    if(!enabled)fill(box,32,34,40);
    else if(inside(box,pointerX,pointerY))fill(box,54,59,69);
    else if(selected)fill(box,81,43,42);
    else fill(box,40,43,50);
    if(enabled&&focused)fill((SDL_Rect){box.x,box.y+box.h-2,box.w,2},238,83,62);
}
static void button(SDL_Rect box,const char *label,int selected,int enabled,int focused) {
    label=tr(label);
    /* 1 selects an option, 2 is the main action. */
    if(selected==2&&enabled) {
        if(inside(box,pointerX,pointerY))fill(box,251,100,75);
        else fill(box,238,83,62);
        if(focused&&pointerX<0)fill((SDL_Rect){box.x,box.y+box.h-2,box.w,2},255,161,143);
    } else if(box.y==104) {
        if(inside(box,pointerX,pointerY)||focused)fill(box,36,39,46);
        if(selected)fill((SDL_Rect){box.x,box.y+box.h-3,box.w,3},238,83,62);
    } else controlPlate(box,selected,enabled,focused);
    int width=0;
    const char *glyph=label;
    while(*glyph)width+=smallAdvance[atlasGlyph(OVA_TextScalar(&glyph))];
    int accent=selected==1&&enabled;
    rawText(smallFont,box.x+SDL_max(5,(box.w-width)/2),box.y+(box.h-24)/2,
         label,box.w-9,!enabled?132:accent?255:244,!enabled?137:accent?179:244,!enabled?148:accent?165:246);
}
static void nameColorButton(SDL_Rect box,int index,int focused) {
    const float white[4]={1,1,1,1};
    float ink[4];
    const char label[2]={(char)('0'+index),0};
    const int numberWidth=smallAdvance[(unsigned char)label[0]];
    const int gap=7, size=16;
    const int left=box.x+(box.w-numberWidth-gap-size)/2;
    const int chip=left+numberWidth+gap, top=box.y+(box.h-size)/2;

    controlPlate(box,0,1,focused);
    rawText(smallFont,left,box.y+(box.h-24)/2,label,numberWidth,244,244,246);
    OVA_TextInk(OVA_PALETTE_INK|index,white,1,ink);
    fill((SDL_Rect){chip-1,top-1,size+2,size+2},101,106,116);
    fill((SDL_Rect){chip,top,size,size},(Uint8)(ink[0]*255),(Uint8)(ink[1]*255),(Uint8)(ink[2]*255));
}
static void inputBox(SDL_Rect box,const char *value,const char *prompt,int focused) {
    if(focused)fill(box,238,83,62);
    else fill(box,56,60,69);
    fill((SDL_Rect){box.x+1,box.y+1,box.w-2,box.h-2},16,17,21);
    int active=value&&*value;
    rawText(smallFont,box.x+9,box.y+(box.h-24)/2,active?value:tr(prompt),box.w-18,
         active?244:160,active?244:167,active?246:181);
}
static void section(int x,int y,const char *title) {
    text(smallFont,x,y,title,355,171,177,189);
}
static void rosterTime(char *out,size_t size,int seconds) {
    if(seconds<0)Q_strncpyz(out,"-",size);
    else snprintf(out,size,"%d:%02d",seconds/60,seconds%60);
}

static void rosterNumberLabel(char *out,size_t size,int number) {
    if(number<0)Q_strncpyz(out,"-",size);
    else snprintf(out,size,"%d",number);
}

#define LAUNCHER_WIDTH 1060
#define LAUNCHER_HEIGHT 696
#define PAGE_MARGIN 35
#define PAGE_WIDTH (LAUNCHER_WIDTH - 2 * PAGE_MARGIN)
#define SERVER_COLUMN 437
#define SERVER_WIDTH 586
#define PRIMARY_ACTION_Y 576
#define ROSTER_VISIBLE 11
#define ROSTER_HEADER_HEIGHT 102
#define ROSTER_ROW_HEIGHT 23
#define ROSTER_POINTER_GAP 12
#define ROSTER_WINDOW_MARGIN 8

static int rosterVisibleRows(int pointerY) {
    const int above=pointerY-ROSTER_POINTER_GAP-ROSTER_WINDOW_MARGIN-ROSTER_HEADER_HEIGHT;
    return SDL_min(ROSTER_VISIBLE,SDL_max(1,above/ROSTER_ROW_HEIGHT));
}

static void drawRoster(const OvaServerStatus *server,const OvaServerRoster *roster,int result,int scroll,
                       int pointerX,int pointerY) {
    static const char *teams[]={"Free","Red","Blue","Spectator"};
    char line[180], clock[24];
    const int visible=rosterVisibleRows(pointerY);
    scroll=SDL_min(SDL_max(0,scroll),SDL_max(0,roster->count-visible));
    const int count=result>0?SDL_min(visible,roster->count-scroll):0;
    const int w=count ? 502 : 390;
    const int height=ROSTER_HEADER_HEIGHT+count*ROSTER_ROW_HEIGHT;
    const int x=SDL_min(pointerX+ROSTER_POINTER_GAP,LAUNCHER_WIDTH-w-ROSTER_WINDOW_MARGIN);
    const int y=SDL_max(ROSTER_WINDOW_MARGIN,pointerY-height-ROSTER_POINTER_GAP);
    const SDL_Rect panel={x,y,w,height};

    fill(panel,20,23,31);
    rawText(font,x+12,y+8,server->hostname,w-25,245,238,238);
    rosterTime(clock,sizeof(clock),roster->seconds);
    if(result>0) {
        if(roster->phase==0)snprintf(line,sizeof(line),"%s  |  %s %s",server->map,tr("Match"),clock);
        else if(roster->phase==1 && roster->seconds>0)
            snprintf(line,sizeof(line),"%s  |  %s %s",server->map,tr("Warmup"),clock);
        else snprintf(line,sizeof(line),"%s  |  %s",server->map,tr(roster->phase==1?"Warmup":
                      roster->phase==2?"Intermission":"Match status unavailable"));
    } else snprintf(line,sizeof(line),"%s  |  %s",server->map,tr(result<0?"Server details unavailable":"Loading players"));
    rawText(smallFont,x+12,y+34,line,w-25,190,188,198);
    if(result<=0)return;
    if(!roster->count) {
        text(smallFont,x+12,y+63,"No players connected",w-25,222,223,229);
        return;
    }
    text(smallFont,x+12,y+59,"Player",170,190,188,198);
    text(smallFont,x+188,y+59,"Team",94,190,188,198);
    text(smallFont,x+276,y+59,"Score",56,190,188,198);
    text(smallFont,x+323,y+59,"Frags",52,190,188,198);
    text(smallFont,x+370,y+59,"Deaths",58,190,188,198);
    text(smallFont,x+432,y+59,"Time",56,190,188,198);
    for(int i=0;i<count;i++) {
        const OvaServerPlayer *player=&roster->players[scroll+i];
        const int row=y+82+i*ROSTER_ROW_HEIGHT;
        if(!(i&1))fill((SDL_Rect){x+4,row,w-8,ROSTER_ROW_HEIGHT},30,32,42);
        rawText(smallFont,x+12,row,player->name,168,239,241,244);
        text(smallFont,x+188,row,player->team>=0 && player->team<4?teams[player->team]:"-",87,
            player->team==1?250:199,player->team==2?218:190,player->team==2?255:196);
        snprintf(line,sizeof(line),"%d",player->score);
        text(smallFont,x+283,row,line,40,224,228,234);
        rosterNumberLabel(line,sizeof(line),player->frags);
        text(smallFont,x+331,row,line,41,224,228,234);
        rosterNumberLabel(line,sizeof(line),player->deaths);
        text(smallFont,x+382,row,line,48,224,228,234);
        rosterTime(clock,sizeof(clock),player->seconds);
        text(smallFont,x+432,row,clock,66,224,228,234);
    }
    if(roster->count>count) {
        snprintf(line,sizeof(line),tr("%d-%d / %d   Scroll for more"),scroll+1,scroll+count,roster->count);
        text(smallFont,x+12,y+81+count*ROSTER_ROW_HEIGHT,line,w-25,184,180,190);
    }
}

static void packagePath(const char *base,const char *leaf,char *output,size_t cap);

static SDL_Surface *readBitmap(const char *base,const char *file) {
    char path[MAX_OSPATH];
    char leaf[128];
    snprintf(leaf,sizeof(leaf),"runtime/launcher/assets/%s",file);
    packagePath(base,leaf,path,sizeof(path));
    return SDL_LoadBMP(path);
}

/* SDL software rendering may scale bitmaps with nearest-neighbour. Keep
 * source pixels and build a filtered texture only when display scale changes. */
typedef struct {
    SDL_Surface *source;
    SDL_Texture *texture;
    SDL_Rect box;
    int w,h;
} headerArt_t;
static headerArt_t textSource,smallSource;
static headerArt_t wordmark={.box={20,36,222,33}};
static headerArt_t rocket={.box={LAUNCHER_WIDTH-527,0,527,214}};

static void loadHeader(headerArt_t *art,const char *base,const char *name) {
    SDL_Surface *bmp=readBitmap(base,name);
    if(!bmp)return;
    if(art!=&rocket||(bmp->w==2030&&bmp->h==775))
        art->source=SDL_ConvertSurfaceFormat(bmp,SDL_PIXELFORMAT_RGBA32,0);
    SDL_FreeSurface(bmp);
}

static SDL_Texture *filterArtwork(const headerArt_t *art,int w,int h) {
    SDL_Surface *src=art->source;
    int weapon=art==&rocket,mask=art==&textSource||art==&smallSource;
    const float dx=(weapon?1120:src->w)/(float)w;
    const float dy=weapon?dx:src->h/(float)h;
    SDL_Surface *dst=SDL_CreateRGBSurfaceWithFormat(0,w,h,32,SDL_PIXELFORMAT_RGBA32);
    if(!dst)return NULL;
    for(int y=0;y<h;++y) {
        Uint8 *out=(Uint8 *)dst->pixels+y*dst->pitch;
        float top=(weapon?222:0)+y*dy,bottom=SDL_min(top+dy,src->h);
        for(int x=0;x<w;++x,out+=4) {
            float left=(weapon?910:0)+x*dx,right=SDL_min(left+dx,src->w);
            /* The supplied art has a second wordmark above the barrel. */
            if(weapon&&left<1580&&top<286){SDL_memset(out,0,4);continue;}
            float rgb[3]={0};
            for(int sy=(int)top;sy<bottom;++sy) {
                const Uint8 *line=(const Uint8 *)src->pixels+sy*src->pitch;
                float span=SDL_min(sy+1.0f,bottom)-SDL_max((float)sy,top);
                for(int sx=(int)left;sx<right;++sx) {
                    float weight=span*(SDL_min(sx+1.0f,right)-SDL_max((float)sx,left));
                    for(int c=0;c<3;++c)rgb[c]+=weight*line[4*sx+c];
                }
            }
            float gain=(weapon?.15f:1.0f)/(dx*dy);
            if(weapon&&top>560)gain*=SDL_max(0.0f,(670-top)/110);
            for(int c=0;c<3;++c)out[c]=(Uint8)SDL_min(255.0f,rgb[c]*gain+.5f);
            if(mask){
                out[3]=out[0];
                out[0]=out[1]=out[2]=255;
            } else out[3]=255;
        }
    }
    SDL_Texture *tx=SDL_CreateTextureFromSurface(screen,dst);
    SDL_FreeSurface(dst);
    if(tx)SDL_SetTextureBlendMode(tx,mask?SDL_BLENDMODE_BLEND:SDL_BLENDMODE_NONE);
    return tx;
}
/* Align each atlas cell to the physical pixels of the scaled SDL
 * destination. Rebuild only when its integer dimensions change. */
static void refreshFonts(void) {
    float sx,sy;
    SDL_RenderGetScale(screen,&sx,&sy);
    int w=SDL_max(1,SDL_min((int)(24*sx),72)),h=SDL_max(1,SDL_min((int)(26*sy),78));
    if((glyphW==w && glyphH==h)||!textSource.source||!smallSource.source)return;
    SDL_Texture *normal=filterArtwork(&textSource,w*16,h*16);
    SDL_Texture *compactAtlas=filterArtwork(&smallSource,w*16,h*16);
    if(!normal||!compactAtlas){
        if(normal)SDL_DestroyTexture(normal);
        if(compactAtlas)SDL_DestroyTexture(compactAtlas);
        return;
    }
    if(font)SDL_DestroyTexture(font);
    if(smallFont)SDL_DestroyTexture(smallFont);
    font=normal;smallFont=compactAtlas;glyphW=w;glyphH=h;
}

static void drawHeader(headerArt_t *art) {
    if(!art->source)return;
    float scale;
    SDL_RenderGetScale(screen,&scale,NULL);
    scale=SDL_min(3.0f,SDL_max(scale,.5f));
    const int w=(int)(art->box.w*scale),h=(int)(art->box.h*scale);
    if(art->w!=w||art->h!=h) {
        SDL_Texture *tx=filterArtwork(art,w,h);
        if(tx) {
            if(art->texture)SDL_DestroyTexture(art->texture);
            art->texture=tx;
        }
        art->w=w;art->h=h;
    }
    if(art->texture)SDL_RenderCopy(screen,art->texture,NULL,&art->box);
}

enum { SELECT_OA,SELECT_QL,SELECT_VK,SELECT_GL2,SELECT_GL1,
    FIELD_STEAM,DETECT_STEAM,BROWSE,FIELD_NAME,PLAY,QUALITY,QUALITY_VISIBILITY,QUALITY_NORMAL,QUALITY_BALANCED,QUALITY_HIGH,QUALITY_CINEMA,QUALITY_CUSTOM,UPDATE_CLIENT,OPEN_CONFIG,OPEN_SITE,IMPORT_QL_CONFIG,BROWSE_QL_CONFIG,EDIT_PLAYER,EDIT_HUD,EDIT_WEAPONS,EDIT_AIM,EDIT_EFFECTS,EDIT_GUIDE,EDIT_PREVIEW,EDIT_GRAPHICS,EDIT_INPUT,EDIT_EXPORT,EDIT_RESTORE,EDIT_CONFIG,EDIT_AUTOEXEC,EDIT_DEMOS,EDIT_SYMBOLS,TAB_HOME,TAB_CUSTOM,TAB_FILES,TAB_NAME,REFRESH,JOIN,DIRECT_IP,FAVORITE,FILTER,SORT,HEAD_NAME,HEAD_MAP,HEAD_MODE,HEAD_PLAYERS,HEAD_PING,SAVE_NAME,PREV_PAGE,NEXT_PAGE,SEARCH,CLEAR_SEARCH,IMPORT_PROFILE,ROW_0,ROW_1,ROW_2,ROW_3,ROW_4,ROW_5,
    NAME_COLOR_0, NAME_COLOR_9=NAME_COLOR_0+9, NAME_RGB, NAME_FACE, NAME_SHADE, NAME_BACKGROUND,
    NAME_CLEAR_BG, NAME_CLEAR_STYLE, NAME_STEADY, NAME_FLASH_B=NAME_STEADY+4, CONTROL_COUNT };
static const SDL_Rect boxes[CONTROL_COUNT]={
    [SELECT_OA]={37,191,175,33}, [SELECT_QL]={216,191,175,33},
    [FIELD_STEAM]={37,228,229,33}, [DETECT_STEAM]={270,228,80,33}, [BROWSE]={354,228,37,33},
    [FIELD_NAME]={PAGE_MARGIN,170,PAGE_WIDTH,42},
    [QUALITY]={37,311,114,37},[QUALITY_VISIBILITY]={157,311,114,37},[QUALITY_NORMAL]={277,311,114,37},
    [QUALITY_BALANCED]={37,354,86,37},[QUALITY_HIGH]={128,354,76,37},[QUALITY_CINEMA]={209,354,88,37},[QUALITY_CUSTOM]={302,354,89,37},
    [SELECT_VK]={37,506,114,38},[SELECT_GL2]={157,506,114,38},[SELECT_GL1]={277,506,114,38},
    [TAB_CUSTOM]={225,104,199,38},
    [TAB_FILES]={840,104,199,38},
    [EDIT_SYMBOLS]={658,431,145,40},
    [EDIT_DEMOS]={635,104,199,38},
    [EDIT_INPUT]={37,327,174,49},
    [EDIT_EXPORT]={37,207,174,46},
    [EDIT_RESTORE]={217,207,174,46},
    [EDIT_CONFIG]={37,264,174,46},
    [EDIT_AUTOEXEC]={217,264,174,46},
    [EDIT_GUIDE]={652,36,125,34},
    [EDIT_GRAPHICS]={37,397,174,38}, [EDIT_PREVIEW]={217,397,174,38}, [IMPORT_QL_CONFIG]={37,432,301,44}, [BROWSE_QL_CONFIG]={344,432,47,44},
    [EDIT_PLAYER]={37,207,174,49}, [EDIT_WEAPONS]={217,207,174,49},
    [EDIT_HUD]={37,267,174,49}, [EDIT_AIM]={217,267,174,49}, [EDIT_EFFECTS]={217,327,174,49},
    [HEAD_NAME]={437,212,245,32}, [HEAD_MAP]={682,212,111,32}, [HEAD_MODE]={793,212,92,32},
    [HEAD_PLAYERS]={885,212,79,32}, [HEAD_PING]={964,212,59,32},
    [OPEN_CONFIG]={37,321,174,46},[OPEN_SITE]={217,321,174,46},[UPDATE_CLIENT]={910,648,130,33},
    [PLAY]={37,PRIMARY_ACTION_Y,354,40},
    [TAB_HOME]={20,104,199,38}, [TAB_NAME]={430,104,199,38},
    [REFRESH]={929,168,94,33}, [JOIN]={915,PRIMARY_ACTION_Y,108,40},
    [DIRECT_IP]={SERVER_COLUMN,PRIMARY_ACTION_Y,472,40},
    [FAVORITE]={SERVER_COLUMN,510,116,33}, [FILTER]={707,168,112,33}, [SORT]={824,168,100,33},
    [SAVE_NAME]={35,519,230,44}, [PREV_PAGE]={945,510,37,33}, [NEXT_PAGE]={986,510,37,33},
    [SEARCH]={SERVER_COLUMN,168,228,33}, [CLEAR_SEARCH]={669,168,33,33}, [IMPORT_PROFILE]={276,519,254,44},
    [ROW_0]={SERVER_COLUMN,244,SERVER_WIDTH,42}, {SERVER_COLUMN,286,SERVER_WIDTH,42},
    {SERVER_COLUMN,328,SERVER_WIDTH,42}, {SERVER_COLUMN,370,SERVER_WIDTH,42},
    {SERVER_COLUMN,412,SERVER_WIDTH,42}, {SERVER_COLUMN,454,SERVER_WIDTH,42},
    [NAME_COLOR_0]={35,327,45,35},{87,327,45,35},{139,327,45,35},{191,327,45,35},{243,327,45,35},
    {295,327,45,35},{347,327,45,35},{399,327,45,35},{451,327,45,35},{503,327,45,35},
    [NAME_RGB]={35,375,153,38}, [NAME_FACE]={199,375,77,38}, [NAME_SHADE]={285,375,95,38},
    [NAME_BACKGROUND]={390,375,145,38}, [NAME_CLEAR_BG]={545,375,120,38}, [NAME_CLEAR_STYLE]={675,375,133,38},
    [NAME_STEADY]={35,431,99,40},{144,431,122,40},{276,431,122,40},{408,431,114,40},{532,431,114,40}
};
static const char *nameEffects[]={"Steady","Soft Pulse","Full Pulse","Flash A","Flash B"};
static const char *nameEffectCodes[]={"^N","^B","^b","^F","^f"};

static int allowed(const char *value) {
    return !strpbrk(value,"\";\r\n");
}
static int resolveSelectedInstall(const char *path,char *candidate) {
    if(!allowed(path))return 0;
#ifdef _WIN32
    return Sys_QLResolveSelection(path,candidate,MAX_OSPATH);
#else
    return resolveSteam(path,candidate);
#endif
}
static void appendText(char *out,size_t cap,const char *value) {
    const size_t prior=strlen(out),added=strlen(value);
    if(allowed(value)&&prior+added<cap)memcpy(out+prior,value,added+1);
}
static void eraseText(char *out) {
    size_t length=strlen(out);
    if(!length)return;
    do{--length;}while(length && ((unsigned char)out[length]&0xc0)==0x80);
    out[length]=0;
}

static int nameBoundary(const char *name,int position) {
    int at=0;
    while(name[at] && at<position) {
        const int next=at+OVA_TextSpan(name+at);
        if(next>position)break;
        at=next;
    }
    return at;
}

static int nameOffset(const char *name,int pixels) {
    int at=0,width=0;
    while(name[at]) {
        const int next=at+OVA_TextSpan(name+at);
        const int advance=nameWidth(name+at,next-at);
        if(width+(advance+1)/2>pixels)break;
        width+=advance;
        at=next;
    }
    return at;
}

static int insertName(char *name,int *cursor,int *selection,const char *value) {
    const int length=(int)strlen(name), count=(int)strlen(value);
    int begin=*cursor,end=*cursor;
    if(*selection>=0) {
        begin=SDL_min(*cursor,*selection);
        end=SDL_max(*cursor,*selection);
    }
    if(!allowed(value) || length+count-end+begin>=OVA_NAME_RAW_CAPACITY || (!count&&begin==end)) return 0;
    memmove(name+begin+count,name+end,(size_t)(length-end+1));
    memcpy(name+begin,value,(size_t)count);
    *cursor=begin+count;
    *selection=-1;
    return 1;
}

static void appendHex(char hex[7],const char *input) {
    size_t length=strlen(hex);
    for (;*input && length<6;input++)
        if(strchr("0123456789abcdefABCDEF",*input))hex[length++]=*input;
    hex[length]=0;
}

static void nameInkCode(char *code,size_t size,int target,int swatch,const char *hex) {
    static const char inks[] = {'#','x','Y'};
    if (swatch >= 0 && target == NAME_FACE) {
        snprintf(code,size,"^%d",swatch);
    } else if (swatch >= 0) {
        static const float white[] = {1,1,1,1};
        float rgb[4];
        OVA_TextInk(OVA_PALETTE_INK | (unsigned)swatch,white,1,rgb);
        snprintf(code,size,"^%c%02X%02X%02X",inks[target-NAME_FACE],
                 (unsigned)(rgb[0]*255+.5f),(unsigned)(rgb[1]*255+.5f),(unsigned)(rgb[2]*255+.5f));
    } else if (strlen(hex) == 6) {
        snprintf(code,size,"^%c%s",inks[target-NAME_FACE],hex);
    }
}

static void packagePath(const char *base,const char *leaf,char *output,size_t cap) {
    size_t length=strlen(base);
#ifndef _WIN32
    if(length && base[length-1]=='/')--length;
    while(length && base[length-1]!='/')--length;
#endif
    snprintf(output,cap,"%.*s%s",(int)length,base,leaf);
}

/* The editor hands back a relative demo filename, never command text. */
static int readChoice(const char *profile,char *name,size_t size,int symbols) {
    char path[MAX_OSPATH];
#ifdef _WIN32
    const long pid=(long)GetCurrentProcessId();
#else
    const long pid=(long)getpid();
#endif
    if(snprintf(path,sizeof(path),"%s/.ova-choice-%ld",profile,pid)>=(int)sizeof(path))return 0;
    SDL_RWops *file=SDL_RWFromFile(path,"rb");
    if(!file)return 0;
    size_t n=SDL_RWread(file,name,1,size);
    SDL_RWclose(file);
#ifdef _WIN32
    wchar_t *w=wide(path);
    if(w){DeleteFileW(w);SDL_free(w);}
#else
    unlink(path);
#endif
    if(symbols) {
        if(!n||n>=size||memchr(name,0,n))return 0;
        name[n]=0;
        return OVA_TextValidate(name,OVA_NAME_RAW_CAPACITY-1,OVA_NAME_VISIBLE_LIMIT,0);
    }
    if(n<=6||n>=size||name[0]=='.'||name[0]=='/'||name[0]=='-')return 0;
    name[n]=0;
    for(size_t i=0;i<n;i++) {
        char ch=name[i];
        if(!((ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')||
             ch=='-'||ch=='_'||ch=='.'||ch=='/'))return 0;
    }
    return !strstr(name,"..")&&!strstr(name,"//")&&!strstr(name,"/.")&&
           (!SDL_strcasecmp(name+n-6,".dm_68")||!SDL_strcasecmp(name+n-6,".dm_71"));
}

static int launch(const char *base, char **extra, int extraCount, const settings_t *state,
                  const char *qlInstall,int explicitName,const char *endpoint,const char *qlReceipt,char *demo,child_t *child) {
    char exe[MAX_OSPATH],binaryDir[MAX_OSPATH],package[MAX_OSPATH];
    char *arguments[256];
    char quoted[16][MAX_OSPATH+2], forwarded[8][MAX_OSPATH+2];
    int n=0,values=0,forwardedCount=0;
#ifdef _WIN32
    const char *binary="bin/openvamparena.x64.exe";
#else
    const char *binary="openvamparena.x64";
#endif
    if(extraCount>210 || snprintf(exe,sizeof(exe),"%s%s",base,binary)>=(int)sizeof(exe))return 0;
    arguments[n++]=exe;
    int portable=OVA_DEFAULT_PORTABLE,explicitBase=0;
#ifdef _WIN32
    snprintf(binaryDir,sizeof(binaryDir),"%sbin",base);
#else
    snprintf(binaryDir,sizeof(binaryDir),"%s",base);
#endif
    packagePath(base,"",package,sizeof(package));
    for(int i=0;i<extraCount;++i) {
        if(!strcmp(extra[i],"fs_basepath"))explicitBase=1;
        if(!strcmp(extra[i],"--portable"))portable=1;
        else if(i>=2 && !strcmp(extra[i-2],"+set") &&
                (!strcmp(extra[i-1],"fs_basepath") || !strcmp(extra[i-1],"s_alDriver")) &&
                extra[i][0]!='"') {
            if(forwardedCount>=8 || !allowed(extra[i]) ||
               snprintf(forwarded[forwardedCount],sizeof(forwarded[forwardedCount]),"\"%s\"",extra[i])
                   >=(int)sizeof(forwarded[forwardedCount]))return 0;
            arguments[n++]=forwarded[forwardedCount++];
        } else arguments[n++]=extra[i];
    }
#define SET(key,value) do { \
    const char *input=(value); \
    if(!allowed(input) || snprintf(quoted[values],sizeof(quoted[values]),"\"%s\"",input)>=(int)sizeof(quoted[values]))return 0; \
    arguments[n++]="+set";arguments[n++]=key;arguments[n++]=quoted[values++]; \
} while(0)
    {
        static const char *const explicitNames[]={"!custom","!competitive","!cinema","!normal","!visibility","!balanced","!high"};
        SET("ova_launcherQuality",explicitNames[state->quality]);
    }
    SET("ova_launcherProvider",providerCvars[state->provider]);
    if(endpoint&&*endpoint)SET("ova_launcherEndpoint",endpoint);
    if(!explicitBase)SET("fs_basepath",package);
    SET("cl_renderer",rendererCvars[state->renderer]);
    if(state->provider==QL) {
        SET("fs_qlPath",qlInstall);
        if(qlReceipt)SET("ova_launcherQLReady",qlReceipt);
    }
    if(explicitName && state->name[0]) {
        SET("name",state->name);
        SET("ova_namePromptDone","1");
    }
    char userDir[MAX_OSPATH];
    if(portable) {
        packagePath(base,"userdata",userDir,sizeof(userDir));
        SET("fs_homepath",userDir);
        SET("fs_homeconfigpath",userDir);
        SET("fs_homedatapath",userDir);
        SET("fs_homestatepath",userDir);
    }
    if(demo[0]){arguments[n++]="+demo";arguments[n++]=demo;}
    arguments[n]=NULL;
#undef SET
    return startProcess(arguments,binaryDir,child);
}

static char *launcherPreferencesPath(void) {
#ifdef _WIN32
    /* Keep the launcher under the same roaming profile as Sys_DefaultHomePath. */
    static const wchar_t suffix[]=L"\\OpenVampArena\\Launcher";
    wchar_t path[MAX_OSPATH];
    const DWORD capacity=SDL_arraysize(path)-SDL_arraysize(suffix);
    const DWORD length=GetEnvironmentVariableW(L"APPDATA",path,capacity);
    if(length) {
        if(length>=capacity)return NULL;
        memcpy(path+length,suffix,sizeof(suffix));
        const int created=SHCreateDirectoryExW(NULL,path,NULL);
        if(created!=ERROR_SUCCESS) {
            const DWORD attributes=GetFileAttributesW(path);
            if(attributes==INVALID_FILE_ATTRIBUTES || !(attributes&FILE_ATTRIBUTE_DIRECTORY))return NULL;
        }
        path[length+SDL_arraysize(suffix)-1]=L'\\';
        path[length+SDL_arraysize(suffix)]=L'\0';
        return SDL_iconv_string("UTF-8","UTF-16LE",(const char *)path,
                                (length+SDL_arraysize(suffix)+1)*sizeof(path[0]));
    }
#endif
    return SDL_GetPrefPath("OpenVampArena","Launcher");
}

typedef enum { ASSETS_CHECK,ASSETS_BUILD,ASSETS_FULL,ASSETS_BASE,ASSETS_ERROR } assetState_t;

static unsigned zipWord(const unsigned char *bytes) {
    return (unsigned)bytes[0]|(unsigned)bytes[1]<<8;
}

static Uint32 zipOffset(const unsigned char *bytes) {
    return (Uint32)zipWord(bytes)|(Uint32)zipWord(bytes+2)<<16;
}

static qboolean readablePK3(const char *path) {
    enum { zipEndSize=22, maxZipTail=65535+zipEndSize };
    SDL_RWops *file=SDL_RWFromFile(path,"rb");
    if(!file)return 0;
    unsigned char magic[4],tail[maxZipTail];
    Sint64 size=SDL_RWsize(file);
    int count=(int)SDL_min(size,maxZipTail);
    int ready=0;
    if(count>=zipEndSize&&SDL_RWread(file,magic,1,sizeof(magic))==sizeof(magic)&&
       !memcmp(magic,"PK\003\004",sizeof(magic))&&SDL_RWseek(file,size-count,RW_SEEK_SET)>=0&&
       SDL_RWread(file,tail,1,(size_t)count)==(size_t)count) {
        for(int i=count-zipEndSize;i>=0;--i) {
            const unsigned char *end=tail+i;
            if(memcmp(end,"PK\005\006",4)||i+zipEndSize+(int)zipWord(end+20)!=count)continue;
            const unsigned entries=zipWord(end+10);
            const Uint32 directorySize=zipOffset(end+12),offset=zipOffset(end+16);
            if(!zipWord(end+4)&&!zipWord(end+6)&&entries&&entries!=65535&&entries==zipWord(end+8)&&
               directorySize>=46u*entries&&offset>=30&&(Sint64)offset+directorySize==size-count+i&&
               SDL_RWseek(file,offset,RW_SEEK_SET)>=0&&SDL_RWread(file,magic,1,sizeof(magic))==sizeof(magic)&&
               !memcmp(magic,"PK\001\002",sizeof(magic)))ready=1;
            break;
        }
    }
    SDL_RWclose(file);
    return ready;
}

static qboolean FS_QLStockArchiveReadable(const char *path) {
    return readablePK3(path);
}

static int checkOAAssets(const char *base) {
    char path[MAX_OSPATH];
    packagePath(base,"baseoa/ova00.pk3",path,sizeof(path));
    return readablePK3(path);
}

static const char *assetReceipt(assetState_t state) {
    return state==ASSETS_FULL?"full":state==ASSETS_BASE?"base":NULL;
}
static int assetsReady(int provider,int oaReady,assetState_t quakeLive,const ovaQLWorker_t *worker) {
    return provider==OA?oaReady:!worker->process&&assetReceipt(quakeLive)!=NULL;
}

static const char *assetPhase(int provider,int oaReady,assetState_t quakeLive,const ovaQLWorker_t *worker) {
    if(provider==OA)return oaReady?"OpenArena assets ready":"OpenArena assets missing or invalid. Check baseoa/ova00.pk3.";
    if(quakeLive==ASSETS_FULL)return "Quake Live assets ready";
    if(quakeLive==ASSETS_BASE)return "Quake Live base assets ready";
    if(quakeLive==ASSETS_ERROR)return "Quake Live asset preparation failed. Check its folder and preparation.log.";
    if(worker->canceled&&worker->process)return "Finishing previous asset task";
    if(quakeLive==ASSETS_CHECK)return "Checking Quake Live assets and cache";
    switch(worker->stage) {
        case 2:return !strcmp(worker->asset,"maps")?"Preparing Quake Live maps":"Checking Quake Live resources";
        case 3:return "Preparing Quake Live model resources";
        case 4:return "Converting Quake Live animations";
        case 5:return "Validating Quake Live resources";
        case 6:return "Saving the Quake Live asset cache";
        case 7:return "Finishing Quake Live asset preparation";
        case 9:return "Baking Quake Live weapon materials";
        default:return "Starting Quake Live asset preparation";
    }
}

#include "../../../code/qcommon/ova_launcher_address.inc"

static int validEndpoint(const char *endpoint) {
    return OVA_ValidLauncherAddress(endpoint,128);
}

// Keep the user's active asset choice intact. Only this connection may
// temporarily use OA when a QL user joins an OpenArena server.
typedef enum { MATCH_ASSETS, USE_INCLUDED_OA, NEED_QL } joinPolicy_t;
/* Match independent terms against the same data as the server rows.
 * Provider and mode tokens have exact semantics, even in custom hostnames. */
static int matchesServer(const OvaServerStatus *server, const char *query, const char *address) {
    const char *mode=server->mode?server->mode:"";
    while(*query) {
        char word[80];
        size_t n;
        query+=strspn(query," \t,#");
        if(!*query)break;
        n=strcspn(query," \t,");
        if(n>=sizeof(word))return 0;
        memcpy(word,query,n);
        word[n]=0;
        query+=n;
        if(!SDL_strcasecmp(word,"ql") || !SDL_strcasecmp(word,"quakelive")) {
            if(strcmp(server->provider,"ql"))return 0;
        } else if(!SDL_strcasecmp(word,"oa") || !SDL_strcasecmp(word,"openarena")) {
            if(strcmp(server->provider,"oa"))return 0;
        } else if(!SDL_strcasecmp(word,"race") || !SDL_strcasecmp(word,"vamp") ||
                  !SDL_strcasecmp(word,"classic")) {
            if(SDL_strcasecmp(mode,word))return 0;
        } else if(!Q_stristr(server->hostname,word) && !Q_stristr(server->map,word) &&
                  !Q_stristr(mode,word) && !Q_stristr(server->provider,word) &&
                  (!address || !Q_stristr(address,word)))return 0;
    }
    return 1;
}

static joinPolicy_t joinPolicy(int provider,const OvaServerStatus *server) {
    if(!server || !server->provider || server->state!=OVA_SERVER_ONLINE)return MATCH_ASSETS;
    if(!strcmp(server->provider,"ql"))return provider==QL?MATCH_ASSETS:NEED_QL;
    return provider==QL?USE_INCLUDED_OA:MATCH_ASSETS;
}

// Expand only the manual entry. Keep persisted addresses and the engine
// interface strict, including the port (PORT_SERVER in qcommon.h).
static int directEndpoint(const char *input,char *output,size_t capacity) {
    if(!capacity)return 0;
    const int useDefault=!strchr(input,':') || (input[0]=='[' && input[strlen(input)-1]==']');
    const int n=snprintf(output,capacity,"%s%s",input,useDefault?":27960":"");
    if(n<0 || (size_t)n>=capacity || !validEndpoint(output)) {
        output[0]=0;
        return 0;
    }
    return 1;
}

static const OvaServerStatus *joinTarget(int selected,const char *input,int count,
                                        const OvaServerStatus *servers,const char *const *addresses,
                                        char direct[128]) {
    direct[0]=0;
    if(selected>=0)return selected<count?&servers[selected]:NULL;
    if(!input[0] || !directEndpoint(input,direct,128))return NULL;
    const char *port=strrchr(direct,':');
    const size_t len=(size_t)(port-direct);
    const int number=atoi(port+1);
    for(int i=0;i<count;i++) {
        if(servers[i].port==number && strlen(addresses[i])==len && !strncmp(addresses[i],direct,len))
            return &servers[i];
    }
    return NULL; // Unlisted endpoints still use the selected provider and the game's join checks.
}

static int favoriteSlot(const settings_t *state,const char *address,unsigned port) {
    char endpoint[32];
    snprintf(endpoint,sizeof(endpoint),"%s:%u",address,port);
    for(unsigned i=0;i<SDL_arraysize(state->favoriteAddress);++i)
        if(!strcmp(state->favoriteAddress[i],endpoint))return (int)i;
    return -1;
}

static int isFavorite(const settings_t *state,int row,const char *address,unsigned port) {
    (void)row;
    return favoriteSlot(state,address,port)>=0;
}

static int toggleFavorite(settings_t *state,int row,const char *address,unsigned port) {
    (void)row;
    const int existing=favoriteSlot(state,address,port);
    if(existing>=0) {
        state->favoriteAddress[existing][0]=0;
        return 1;
    }
    for(unsigned i=0;i<SDL_arraysize(state->favoriteAddress);++i)
        if(!state->favoriteAddress[i][0]) {
            snprintf(state->favoriteAddress[i],sizeof(state->favoriteAddress[i]),"%s:%u",address,port);
            return 1;
        }
    return 0;
}

static void folderButton(int id,int enabled,int focus) {
    const SDL_Rect box=boxes[id];
    const int x=box.x+(box.w-18)/2,y=box.y+(box.h-13)/2;
    const Uint8 ink=enabled?205:112;
    controlPlate(box,0,enabled,focus==id);
    fill((SDL_Rect){x,y,8,4},ink,ink,ink);
    fill((SDL_Rect){x,y+3,18,10},ink,ink,ink);
    fill((SDL_Rect){x+2,y+5,14,6},50,51,61);
}

typedef enum { SETUP_DONE, SETUP_ASSETS, SETUP_CONFIG, SETUP_IMPORTING, SETUP_NAME } setupStep_t;

static const char *serverMapLabel(const char *map,char *label,size_t capacity) {
    size_t n=strlen(map);
    if(strncmp(map,"ova_gen_",8)||n<=14)return map;
    snprintf(label,capacity,"Race #%s",map+n-6);
    return label;
}

static int orderServers(const OvaServerStatus *a,const OvaServerStatus *b,int column,int reverse) {
    int result=0;
    char left[32],right[32];
    if(column!=HEAD_NAME) {
        int unknownA=a->state!=OVA_SERVER_ONLINE,unknownB=b->state!=OVA_SERVER_ONLINE;
        if(unknownA||unknownB)return unknownA-unknownB;
    }
    switch(column) {
        case HEAD_NAME:result=SDL_strcasecmp(a->hostname,b->hostname);break;
        case HEAD_MAP:result=SDL_strcasecmp(serverMapLabel(a->map,left,sizeof(left)),serverMapLabel(b->map,right,sizeof(right)));break;
        case HEAD_MODE:
            result=SDL_strcasecmp(a->provider,b->provider);
            if(!result)result=SDL_strcasecmp(a->mode,b->mode);
            break;
        case HEAD_PLAYERS:
            result=a->clients-b->clients;
            if(!result)result=a->max_clients-b->max_clients;
            break;
        case HEAD_PING:result=a->ping_ms-b->ping_ms;break;
    }
    return reverse?-result:result;
}

static int visibleControl(int control,int tab,int portable,setupStep_t setup,int qlReady) {
    if(control==EDIT_GUIDE)return setup==SETUP_DONE;
    if(control==EDIT_SYMBOLS)return tab==TAB_NAME;
    if(control==SELECT_QL&&!qlReady)return 0;
    if((control>=TAB_HOME&&control<=TAB_NAME)||control==EDIT_DEMOS||control==UPDATE_CLIENT)
        return setup==SETUP_DONE;
    if(tab==TAB_NAME)
        return control==FIELD_NAME||control==SAVE_NAME||(portable&&setup==SETUP_DONE&&control==IMPORT_PROFILE)||control>=NAME_COLOR_0;
    if(control==SAVE_NAME||control==IMPORT_PROFILE||control>=NAME_COLOR_0)return 0;
    if(control>=REFRESH||control==PLAY)return 1;
    if(control==EDIT_INPUT||(control>=EDIT_PLAYER&&control<=EDIT_EFFECTS))return tab==TAB_CUSTOM;
    if((control>=EDIT_EXPORT&&control<=EDIT_AUTOEXEC)||control==OPEN_CONFIG||control==OPEN_SITE||
       control==IMPORT_QL_CONFIG||control==BROWSE_QL_CONFIG)return tab==TAB_FILES;
    return tab==TAB_HOME&&control!=FIELD_NAME;
}

// Settings store stable IDs. Cycle by display order without remapping old profiles.
// The stored IDs are shared with existing launcher settings.
static const int qualityId[]={1,4,3,5,6,2,0};
static const char *const qualityLabels[]={"Competitive","Visibility","Normal","Balanced","High","Cinema","Custom"};
static int qualityControl(int id) { return id>=QUALITY && id<=QUALITY_CUSTOM; }
static void qualityButtons(int current,int focus) {
    for(int id=QUALITY;id<=QUALITY_CUSTOM;++id) {
        button(boxes[id],qualityLabels[id-QUALITY],current==qualityId[id-QUALITY],1,focus==id);
    }
}

static const SDL_Rect menuToggle={789,36,148,34};
static const SDL_Rect languageBox={953,36,84,34};
static void launcherHelp(int tab,int portable,setupStep_t setup,int qlReady,Uint32 now) {
    static int last=-1;
    static Uint32 since;
    if(tab<0){last=-1;since=now;return;}
    static const char *const tip[CONTROL_COUNT]={
        [SELECT_OA]="Use the included assets. Red servers require Quake Live and cannot be joined.",
        [SELECT_QL]="Use local Quake Live assets. Grey OpenArena servers are still playable.",
        [SELECT_VK]="Use Vulkan for modern effects and low latency.",
        [SELECT_GL2]="Try this renderer if Vulkan is unstable or unavailable.",
        [SELECT_GL1]="Compatibility mode for older GPUs. Some effects are unavailable.",
        [FIELD_STEAM]="Enter the path to your local base game installation.",
        [DETECT_STEAM]="Find Quake Live and prepare its assets locally.",
        [BROWSE]="Choose your base game installation folder.",
        [FIELD_NAME]="Edit your name. Select text to apply a color or effect.",
        [EDIT_PLAYER]="Compare your model, teammates and enemies. Set colours and outlines for each group.",
        [EDIT_EFFECTS]="Effects",
        [EDIT_GUIDE]="Cvar Guide",
        [EDIT_AIM]="Set a pixel crosshair or load a local PNG. Each weapon can have its own sight.",
        [EDIT_HUD]="Move and resize on-screen displays such as health and ammo before playing.",
        [EDIT_WEAPONS]="Choose a model and sound per weapon. Listen before saving or apply a source to all compatible weapons.",
        [EDIT_INPUT]="Bind movement, weapons and mouse buttons before playing.",
        [EDIT_EXPORT]="Save launcher settings, binds, HUD, graphics and autoexec to a profile file.",
        [EDIT_RESTORE]="Restore a trusted profile after backing up your current settings.",
        [EDIT_CONFIG]="Open the active game configuration in a text editor.",
        [EDIT_SYMBOLS]="Insert a supported character at the cursor.",
        [EDIT_DEMOS]="Browse, import and play recorded matches with the selected game assets.",
        [EDIT_AUTOEXEC]="Open autoexec.cfg for commands run at startup. Create it if missing.",
        [EDIT_GRAPHICS]="Save or load your own graphics profiles for this renderer.",
        [EDIT_PREVIEW]="Render a local map with this profile. Your settings stay unchanged.",
        [PLAY]="Open the main menu with this renderer and profile. Use Join to enter a server directly.",
        [UPDATE_CLIENT]="Check for the latest signed version and install it directly without intermediate updates.",
        [OPEN_CONFIG]="Open the folder containing your game settings.",
        [OPEN_SITE]="Open the official website.",
        [IMPORT_QL_CONFIG]="Import controls and scripts from QL, ioq3, Quake Zero or FNQL. Keep your graphics profile.",
        [BROWSE_QL_CONFIG]="Choose the exact game CFG file to import.",
        [TAB_HOME]="Choose your assets, renderer and graphics profile.",
        [TAB_NAME]="Edit your player name, colors and animation.",
        [REFRESH]="Request current map, player count and ping for each server.",
        [JOIN]="Connect to the selected server or address. Grey is playable. Red requires Quake Live.",
        [DIRECT_IP]="Enter host or IP. Default port is 27960.",
        [FAVORITE]="Add or remove the selected server from your favorites.",
        [FILTER]="Switch between all servers and your favorites.",
        [SORT]="Switch between sorting by mode and by ping.",
        [SAVE_NAME]="Save your player name and its formatting.",
        [PREV_PAGE]="Show the previous page of servers.",
        [NEXT_PAGE]="Show the next page of servers.",
        [CLEAR_SEARCH]="Clear the server search.",
        [SEARCH]="Type a name, map, mode or provider to narrow the list.",
        [IMPORT_PROFILE]="Copy and verify settings from a previous portable profile.",
        [NAME_RGB]="Enter six hexadecimal digits and press Enter to apply.",
        [NAME_FACE]="Apply the next color to the text of your name.",
        [NAME_SHADE]="Apply the next color to the shadow behind your name.",
        [NAME_BACKGROUND]="Apply the next color to the background of your name.",
        [NAME_CLEAR_BG]="Remove the background color.",
        [NAME_CLEAR_STYLE]="Remove all formatting while keeping the name text.",
        [NAME_STEADY]="Stop the animation and keep a steady color.",
        [NAME_STEADY+1]="Apply a gentle pulse to the name.",
        [NAME_STEADY+2]="Apply a stronger pulse to the name.",
        [NAME_STEADY+3]="Flash the text in the first timing phase.",
        [NAME_STEADY+4]="Flash the text in the opposite timing phase."
    };
    static const char *const profiles[]={
        "Restore the graphics you last edited or imported for this renderer.",
        "Maximise FPS. Simple surfaces and no optional screen effects.",
        "Full lighting and depth effects. Use Vulkan for the most effects. Costs more FPS.",
        "Full textures and low-cost lighting.",
        "Bright surfaces without motion blur, depth blur or reflections.",
        "Full textures, material shading and soft ambient shadows.",
        "Detailed reflections and shadows without lens blur."
    };
    int i=-1;
    for(int c=0;c<CONTROL_COUNT;c++){
        if((visibleControl(c,tab,portable,setup,qlReady) || (c==SELECT_QL && tab==TAB_HOME)) &&
            inside(boxes[c],pointerX,pointerY)){i=c;break;}
    }
    if(inside(languageBox,pointerX,pointerY))i=CONTROL_COUNT;
    if(inside(menuToggle,pointerX,pointerY))i=CONTROL_COUNT+1;
    if(i!=last){last=i;since=now;return;}
    if(i<0 || now-since<350 || now-since>=4350)return;
    const char *line=i==CONTROL_COUNT?"Choose a language or follow the system. Your choice is saved. Shortcut F9.":
        i==CONTROL_COUNT+1?"Set update checks, startup and what happens when you close the launcher.":tip[i];
    if(i==SELECT_QL && !qlReady)line="Detect Quake Live or choose a folder to prepare these assets.";
    if(i>=NAME_COLOR_0 && i<=NAME_COLOR_9)line="Apply this color to the selected part of your name.";
    if(qualityControl(i))line=profiles[qualityId[i-QUALITY]];
    if(!line)return; // Server rows already show the live roster on hover.
    const SDL_Rect box=i==CONTROL_COUNT?languageBox:i==CONTROL_COUNT+1?menuToggle:boxes[i];
    const int h=qualityControl(i)?58:36;
    int w=24;
    line=tr(line);
    for(const char *p=line;*p;)w+=smallAdvance[atlasGlyph(OVA_TextScalar(&p))];
    if(qualityControl(i)){
        int subWidth=24;
        for(const char *p=tr("Custom graphics are saved automatically per renderer.");*p;)
            subWidth+=smallAdvance[atlasGlyph(OVA_TextScalar(&p))];
        w=SDL_max(w,subWidth);
    }
    int x=SDL_max(10,SDL_min(box.x+(box.w-w)/2,LAUNCHER_WIDTH-w-10));
    int y=box.y-h-7;
    if(y<10)y=box.y+box.h+7;
    fill((SDL_Rect){x-1,y-1,w+2,h+2},83,73,82);
    fill((SDL_Rect){x,y,w,h},30,31,40);
    text(smallFont,x+12,y+9,line,w-24,246,246,248);
    if(qualityControl(i))text(smallFont,x+12,y+31,"Custom graphics are saved automatically per renderer.",w-24,207,201,210);
}

static int configFolder(const char *base,int portable,char *output,size_t capacity) {
    char root[MAX_OSPATH];
    if(portable)packagePath(base,"userdata",root,sizeof(root));
    else {
#ifdef _WIN32
        wchar_t roaming[MAX_OSPATH];
        DWORD length=GetEnvironmentVariableW(L"APPDATA",roaming,SDL_arraysize(roaming));
        if(!length||length>=SDL_arraysize(roaming))return 0;
        char *utf8=SDL_iconv_string("UTF-8","UTF-16LE",(const char *)roaming,(length+1)*sizeof(*roaming));
        if(!utf8)return 0;
        int count=snprintf(root,sizeof(root),"%s/OpenVampArena",utf8);
        SDL_free(utf8);
#else
        const char *home=getenv("HOME");
        if(!home||!*home)return 0;
        int count=snprintf(root,sizeof(root),"%s/.openvamparena",home);
#endif
        if(count<0||(size_t)count>=sizeof(root))return 0;
    }
    return snprintf(output,capacity,"%s/openvamparena",root)<(int)capacity;
}

static int ensureDirectory(const char *directory) {
#ifdef _WIN32
    wchar_t *path=wide(directory);
    if(!path)return 0;
    const int result=SHCreateDirectoryExW(NULL,path,NULL);
    const DWORD attributes=GetFileAttributesW(path);
    SDL_free(path);
    return result==ERROR_SUCCESS||(attributes!=INVALID_FILE_ATTRIBUTES&&(attributes&FILE_ATTRIBUTE_DIRECTORY));
#else
    struct stat info;
    return mkdir(directory,0700)==0||(errno==EEXIST&&stat(directory,&info)==0&&S_ISDIR(info.st_mode));
#endif
}

static int atomicConfigReplace(const char *temporary,const char *destination) {
#ifdef _WIN32
    wchar_t *source=wide(temporary),*target=wide(destination);
    const int ok=source&&target&&MoveFileExW(source,target,MOVEFILE_REPLACE_EXISTING);
    if(source&&!ok)DeleteFileW(source);
    SDL_free(source);
    SDL_free(target);
    return ok;
#else
    const int ok=rename(temporary,destination)==0;
    if(!ok)unlink(temporary);
    return ok;
#endif
}

static const char *gameProfileName(const char *directory) {
    char path[MAX_OSPATH];
    if (snprintf(path, sizeof(path), "%s/" OVA_PROFILE_CFG, directory) >= (int)sizeof(path))
        return OVA_PROFILE_CFG;
    FILE *file = Sys_QLFileOpen(path);
    if (file) {
        fclose(file);
        return OVA_PROFILE_CFG;
    }
    if (snprintf(path, sizeof(path), "%s/q3config.cfg", directory) >= (int)sizeof(path))
        return OVA_PROFILE_CFG;
    file = Sys_QLFileOpen(path);
    if (!file) return OVA_PROFILE_CFG;
    const int legacy = OVA_IsLegacyProfile(file);
    fclose(file);
    return legacy ? "q3config.cfg" : OVA_PROFILE_CFG;
}

/* Preserve other settings, binds, comments and line endings. */
static int storeProfileSetting(const char *directory,const char *key,const char *name) {
    char parent[MAX_OSPATH],path[MAX_OSPATH],temp[MAX_OSPATH],block[4096],setting[OVA_NAME_RAW_CAPACITY+20];
    if(!*directory)return 0;
    Q_strncpyz(parent,directory,sizeof(parent));
    char *separator=strrchr(parent,'/');
    if(!separator)return 0;
    *separator=0;
    if(!ensureDirectory(parent)||!ensureDirectory(directory)||
       snprintf(path,sizeof(path),"%s/%s",directory,gameProfileName(directory))>=(int)sizeof(path))return 0;
#ifdef _WIN32
    const unsigned long process=GetCurrentProcessId();
#else
    const unsigned long process=(unsigned long)getpid();
#endif
    if(snprintf(temp,sizeof(temp),"%s.%lu.name.tmp",path,process)>=(int)sizeof(temp))return 0;
    FILE *source=Sys_QLFileOpen(path);
    if(!source&&errno!=ENOENT)return 0;
    SDL_RWops *target=SDL_RWFromFile(temp,"wb");
    if(!target) {
        if(source)fclose(source);
        return 0;
    }
    int ok=1;
    if(source) {
        int continuation=0;
        while(fgets(block,sizeof(block),source)) {
            const size_t bytes=strlen(block);
            char command[16],variable[96];
            int complete=bytes && block[bytes-1]=='\n';
            int replace=!continuation && (complete||feof(source)) && !strchr(block,';') &&
                sscanf(block,"%15s %95s",command,variable)==2 &&
                !SDL_strcasecmp(command,"seta") && !SDL_strcasecmp(variable,key);
            continuation=!complete;
            if(!replace && SDL_RWwrite(target,block,1,bytes)!=bytes){ok=0;break;}
        }
        if(ferror(source)||(continuation&&SDL_RWwrite(target,"\n",1,1)!=1))ok=0;
        fclose(source);
    }
    const int count=snprintf(setting,sizeof(setting),"seta %s \"%s\"\n",key,name);
    if(ok)ok=count>0&&(size_t)count<sizeof(setting)&&SDL_RWwrite(target,setting,1,(size_t)count)==(size_t)count;
    if(SDL_RWclose(target)<0)ok=0;
    if(ok)return atomicConfigReplace(temp,path);
#ifdef _WIN32
    wchar_t *temporary=wide(temp);
    if(temporary)DeleteFileW(temporary);
    SDL_free(temporary);
#else
    unlink(temp);
#endif
    return 0;
}

static int openWebsite(void) {
#ifdef _WIN32
    return (INT_PTR)ShellExecuteW(NULL,L"open",L"https://openvamparena.95-156-225-8.sslip.io/",NULL,NULL,SW_SHOWNORMAL)>32;
#else
    return SDL_OpenURL("https://openvamparena.95-156-225-8.sslip.io/")==0;
#endif
}

static int storeProfileName(const char *directory,const char *name) {
    return OVA_TextValidate(name,OVA_NAME_RAW_CAPACITY-1,OVA_NAME_VISIBLE_LIMIT,0) &&
        storeProfileSetting(directory,"name",name);
}

static void loadGameProfile(const char *directory,settings_t *state,int useLastProvider) {
    char path[MAX_OSPATH],line[1024];
    if(snprintf(path,sizeof(path),"%s/%s",directory,gameProfileName(directory))>=(int)sizeof(path))return;
    FILE *file=Sys_QLFileOpen(path);
    if(!file)return;
    while(fgets(line,sizeof(line),file)) {
        if(!strncmp(line,"seta name \"",11))finishString(state->name,sizeof(state->name),line+11);
        if(!state->rendererChanged && !SDL_strncasecmp(line,"seta cl_renderer \"",18))
            state->renderer=readRenderer(line+18,state->renderer);
        if(!state->qualityChanged) {
            /* OVA stores these same IDs. Button order is independent. */
            int preset;
            if(!SDL_strncasecmp(line,"seta ova_graphicsPreset ",24) &&
               sscanf(line+24,"\"%d",&preset)==1 && preset>=0 && preset<7)
                state->quality=preset;
        }
        if(useLastProvider) {
            if(!strncmp(line,"seta ova_assetMode \"ql\"",23))state->provider=QL;
            if(!strncmp(line,"seta ova_assetMode \"oa\"",23))state->provider=OA;
        }
    }
    fclose(file);
    if(state->provider==QL)state->prepareQL=1;
}

static int openConfigFolder(const char *directory) {
#ifdef _WIN32
    wchar_t *path=wide(directory);
    if(!path)return 0;
    const int created=SHCreateDirectoryExW(NULL,path,NULL);
    const DWORD attributes=GetFileAttributesW(path);
    int opened=(created==ERROR_SUCCESS||(attributes!=INVALID_FILE_ATTRIBUTES&&
                 (attributes&FILE_ATTRIBUTE_DIRECTORY)))&&
               (INT_PTR)ShellExecuteW(NULL,L"open",path,NULL,NULL,SW_SHOWNORMAL)>32;
    SDL_free(path);
    return opened;
#else
    char parent[MAX_OSPATH];
    Q_strncpyz(parent,directory,sizeof(parent));
    char *slash=strrchr(parent,'/');
    if(!slash)return 0;
    *slash=0;
    if(!ensureDirectory(parent)||!ensureDirectory(directory))return 0;
    char url[3*MAX_OSPATH+8]="file://";
    char *out=url+7;
    static const char hex[]="0123456789ABCDEF";
    for(const unsigned char *p=(const unsigned char *)directory;*p;++p) {
        if(Q_isalpha(*p)||(*p>='0'&&*p<='9')||strchr("/-_.~",*p))*out++=(char)*p;
        else {*out++='%';*out++=hex[*p>>4];*out++=hex[*p&15];}
    }
    *out=0;
    return SDL_OpenURL(url)==0;
#endif
}

#ifdef _WIN32
#define LAUNCH_APP L"OpenVampArena"
#include "launcher_login.h"
#endif

/* A legacy update uses its original, signed package layout until restart. */
static int finishLayout(const char *base) {
    char marker[MAX_OSPATH],script[MAX_OSPATH];
    packagePath(base,"docs/client-files.json",marker,sizeof(marker));
    SDL_RWops *file=SDL_RWFromFile(marker,"rb");
    if(!file) {
        packagePath(base,"runtime/transaction.json",marker,sizeof(marker));
        file=SDL_RWFromFile(marker,"rb");
    }
    if(!file) return 1;
    SDL_RWclose(file);
    packagePath(base,"runtime/update_client.py",script,sizeof(script));
#ifdef _WIN32
    char py[MAX_OSPATH],line[2*MAX_OSPATH+80];
    packagePath(base,"runtime/python/python.exe",py,sizeof(py));
    int n=snprintf(line,sizeof(line),"\"%s\" -I -B \"%s\" --finish-layout",py,script);
    if(n<0 || (size_t)n>=sizeof(line)) return 0;
    wchar_t *exe=wide(py),*args=wide(line);
    STARTUPINFOW si={0}; PROCESS_INFORMATION proc={0}; DWORD status=1;
    si.cb=sizeof(si);
    if(exe&&args&&CreateProcessW(exe,args,NULL,NULL,FALSE,CREATE_NO_WINDOW,NULL,NULL,&si,&proc)){
        CloseHandle(proc.hThread);
        if(WaitForSingleObject(proc.hProcess,INFINITE)==WAIT_OBJECT_0) GetExitCodeProcess(proc.hProcess,&status);
        CloseHandle(proc.hProcess);
    }
    SDL_free(exe);SDL_free(args);
    return status==0;
#else
    pid_t child=fork();
    if(child==0){
        execlp("python3","python3","-I","-B",script,"--finish-layout",(char *)NULL);
        _exit(1);
    }
    int status=0;
    return child>0 && waitpid(child,&status,0)==child && WIFEXITED(status) && !WEXITSTATUS(status);
#endif
}

/* Both the updater and Play atomically claim this empty directory.
 * A missing ticket after consent means installation has already started. */
static char checkTicket[MAX_OSPATH];
static int checkCancelled;
static int removeTicket(void) {
    if(!checkTicket[0])return 0;
#ifdef _WIN32
    wchar_t *path=wide(checkTicket);
    int ok=path && RemoveDirectoryW(path);
    SDL_free(path);
    return ok;
#else
    return !rmdir(checkTicket);
#endif
}
#ifdef _WIN32
static HANDLE updateProcess;
static int updateActive(void) {
    if(!updateProcess)return 0;
    if(WaitForSingleObject(updateProcess,0)==WAIT_TIMEOUT)return 1;
    CloseHandle(updateProcess);updateProcess=NULL;
    removeTicket();
    return 0;
}
#else
static pid_t updateProcess;
static int updateActive(void) {
    if(updateProcess<=0)return 0;
    if(waitpid(updateProcess,NULL,WNOHANG)==0)return 1;
    updateProcess=0;
    removeTicket();
    return 0;
}
#endif
static int allowPlay(void) {
    if(!updateActive()||checkCancelled)return 1;
    checkCancelled=removeTicket();
    return checkCancelled||!updateActive();
}
static int checkClientUpdates(const char *base,int startup,int portable) {
    char path[MAX_OSPATH];
    if(updateActive())return 1;
    char leaf[80];
#ifdef _WIN32
    const long pid=(long)GetCurrentProcessId();
#else
    const long pid=(long)getpid();
#endif
    snprintf(leaf,sizeof(leaf),"runtime/check-%ld.pending",pid);
    packagePath(base,leaf,checkTicket,sizeof(checkTicket));
    if(strlen(checkTicket)>=sizeof(checkTicket)-1||!ensureDirectory(checkTicket))return 0;
    checkCancelled=0;
    packagePath(base,"runtime/update_client.py",path,sizeof(path));
#ifdef _WIN32
    char py[MAX_OSPATH],opts[MAX_OSPATH+96];
    packagePath(base,"runtime/python/python.exe",py,sizeof(py));
    snprintf(opts,sizeof(opts),"-I -B \"%s\" --cancellable --launcher-pid %lu --lang %s%s%s",path,(unsigned long)GetCurrentProcessId(),languageCodes[uiLanguage],
             startup?" --startup":"",portable?" --portable":"");
    wchar_t *program=wide(py),*args=wide(opts);
    SHELLEXECUTEINFOW info={0};
    info.cbSize=sizeof(info);info.fMask=SEE_MASK_NOCLOSEPROCESS;
    info.lpVerb=L"open";info.lpFile=program;info.lpParameters=args;info.nShow=SW_HIDE;
    int ok=program && args && ShellExecuteExW(&info);
    if(ok)updateProcess=info.hProcess;
    else removeTicket();
    SDL_free(program);SDL_free(args);
    return ok;
#else
    char id[32];
    snprintf(id,sizeof(id),"%ld",(long)getpid());
    pid_t action=fork();
    if(action==0){
        char *args[]={"python3","-I","-B",path,"--launcher-pid",id,"--cancellable","--lang",(char *)languageCodes[uiLanguage],NULL,NULL,NULL};
        int n=9;
        if(startup)args[n++]="--startup";
        if(portable)args[n++]="--portable";
        execvp(args[0],args);
        _exit(1);
    }
    if(action<0)removeTicket();
    updateProcess=action;
    return action>0;
#endif
}
/* One gate for both SDL input and the visible wait state. Keep processing
 * window and updater exit events, including during initial setup. */
static const char *launcherActivity(int copying,int importing,int checking,
                                    int preparing,const char *phase,int fetching) {
    if(copying)return importing?"Importing config...":"Copying and verifying the old portable profile...";
    if(checking)return "Checking GitHub releases...";
    if(preparing)return phase;
    return fetching?"Looking for servers...":NULL;
}
static void drawActivity(const char *activity,int percent,Uint32 now) {
    if(!activity)return;
    SDL_SetRenderDrawBlendMode(screen,SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(screen,5,6,10,200);
    SDL_RenderFillRect(screen,NULL);
    SDL_SetRenderDrawBlendMode(screen,SDL_BLENDMODE_NONE);
    fill((SDL_Rect){224,269,612,139},28,30,37);
    text(font,250,285,"Please wait",448,250,250,252);
    text(smallFont,250,331,activity,560,206,212,225);
    if(percent>0) {
        char value[12];
        snprintf(value,sizeof(value),"%d%%",percent);
        rawText(font,749,285,value,66,250,250,252);
    }
    fill((SDL_Rect){250,379,560,5},64,67,78);
    const int width=percent>0?560*percent/100:110;
    const int x=percent>0?0:SDL_abs((int)(now%1800)/2-450);
    fill((SDL_Rect){250+x,379,width,5},238,83,62);
}
enum { MENU_UPDATES,MENU_CLOSE,MENU_MINIMIZED,
#ifdef _WIN32
       MENU_WINDOWS,
#endif
       MENU_CHECK,MENU_EXIT,MENU_COUNT };
static SDL_Rect languageItem(int i){return (SDL_Rect){817,76+36*i,220,34};}
static void languageMenu(int open,int row,int preference) {
    static const char *const abbreviations[]={"","EN","DE","FR","IT","ES"};
    int x=languageBox.x+10,y=languageBox.y+10;
    controlPlate(languageBox,open,1,0);
    /* Original small flag marks. No reliance on OS emoji fonts. */
    fill((SDL_Rect){x-1,y-1,26,18},75,79,87);
    if(uiLanguage==1) {
        fill((SDL_Rect){x,y,24,16},24,49,104);
        for(int i=0;i<24;i++) {
            for(int j=0;j<2;j++){
                int top=j?13-i*13/23:i*13/23;
                fill((SDL_Rect){x+i,y+top,1,3},244,245,250);
                fill((SDL_Rect){x+i,y+top+1,1,1},204,43,54);
            }
        }
        fill((SDL_Rect){x,y+5,24,6},244,245,250);
        fill((SDL_Rect){x+9,y,6,16},244,245,250);
        fill((SDL_Rect){x,y+6,24,4},194,30,57);
        fill((SDL_Rect){x+10,y,4,16},194,30,57);
    } else if(uiLanguage==2 || uiLanguage==5) {
        fill((SDL_Rect){x,y,24,16},196,31,38);
        if(uiLanguage==2)fill((SDL_Rect){x,y,24,5},13,13,15);
        fill((SDL_Rect){x,y+(uiLanguage==2?11:4),24,uiLanguage==2?5:8},255,195,19);
    } else {
        if(uiLanguage==3)fill((SDL_Rect){x,y,8,16},19,59,154);
        else fill((SDL_Rect){x,y,8,16},12,146,91);
        fill((SDL_Rect){x+8,y,8,16},250,250,250);
        fill((SDL_Rect){x+16,y,8,16},210,36,53);
    }
    rawText(smallFont,x+30,y-4,abbreviations[uiLanguage],24,244,244,246);
    for(int i=0;i<4;i++)fill((SDL_Rect){x+57+i,y+6+i,8-i*2,1},220,222,227);
    if(!open)return;
    fill((SDL_Rect){812,71,230,224},14,15,18);
    for(int i=0;i<6;i++)button(languageItem(i),languageNames[i],i==preference,1,row==i);
}

static SDL_Rect menuItem(int i){return (SDL_Rect){677,76+38*i,346,36};}
static void launcherMenu(int open,int row,const settings_t *state,int mode) {
#ifndef _WIN32
    (void)mode;
#endif
    button(menuToggle,open?"Launcher   -":"Launcher   +",open,1,0);
    if(!open)return;
    static const char *labels[MENU_COUNT]={"Check updates on startup","Minimize on close","Start minimized",
#ifdef _WIN32
        "Start with Windows",
#endif
        "Check for updates","Exit launcher"};
    fill((SDL_Rect){672,71,356,38*MENU_COUNT+8},22,23,30);
    for(int i=0;i<MENU_COUNT;i++) {
        int on=i==MENU_UPDATES?!state->disableChecks:i==MENU_CLOSE?state->minimizeClose:i==MENU_MINIMIZED?state->startSmall:
#ifdef _WIN32
            i==MENU_WINDOWS?mode==1:
#endif
            0;
        SDL_Rect area=menuItem(i);
        button(area,labels[i],on,1,i==row);
        if(i<MENU_CHECK)text(smallFont,area.x+289,area.y+9,on?"ON":"OFF",48,251,247,242);
    }
}

int main(int argc,char **argv) {
    int loginMode=0;
#ifdef _WIN32
    int login=argc>=2 && (!strcmp(argv[1],"--login-windows")||!strcmp(argv[1],"--login-steam"));
    if(login) {
        int fromSteam=!strcmp(argv[1],"--login-steam");
        if(!launcherLogin(fromSteam,argc==3 && !strcmp(argv[2],"--portable")))return 0;
        memmove(argv+1,argv+2,(size_t)(argc-1)*sizeof(*argv));argc--;
    }
    if(!launcherSession(login))return 0;
#endif
#if defined(_WIN32) && defined(_MSC_VER)
    if (!loadLauncherSDL()) {
        MessageBoxW(NULL, L"Cannot load the bundled SDL2 library.", L"OpenVampArena", MB_OK | MB_ICONERROR);
        return 1;
    }
#endif
#ifdef _WIN32
    SetProcessDPIAware();
#endif
    SDL_SetMainReady();
    if(SDL_Init(SDL_INIT_VIDEO)<0) {
        const char *error=SDL_GetError();
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,"Cannot start the launcher video system: %s",error);
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"OpenVampArena",error,NULL);
        return 1;
    }
#ifdef _WIN32
    const HRESULT com=CoInitializeEx(NULL,COINIT_APARTMENTTHREADED);
#endif
    int portable=OVA_DEFAULT_PORTABLE;
    for(int i=1;i<argc;++i)if(!strcmp(argv[i],"--portable"))portable=1;
    char *base=SDL_GetBasePath(),*prefs=portable?NULL:launcherPreferencesPath();
    char config[MAX_OSPATH],install[MAX_OSPATH]="",status[128]="",selectedConfig[MAX_OSPATH]="";
    int statusKind=0;
    settings_t state={0};
    state.quality=2;
    child_t child={0};
    int editorPage=0;
    int restoring=0,running=0,done=0,result=0,focus=PLAY,tab=TAB_HOME;
    int filtered=0,sortColumn=0,reverseOrder=0,selected=-1,page=0;
    int rosterResult=0,rosterScroll=0;
    Uint32 rosterSince=0;
    OvaRosterQuery *rosterQuery=NULL;
    OvaServerRoster roster={.phase=-1,.seconds=-1};
    char rosterAddress[48]="";
    unsigned short rosterPort=0;
    char direct[128]="",endpoint[128]="",search[80]="",queryDraft[80]="";
    enum { SERVER_CAPACITY=OVA_MASTER_SERVER_COUNT };
    OvaServerStatus servers[SERVER_CAPACITY]={0};
    const char *addresses[SERVER_CAPACITY];
    int order[SERVER_CAPACITY];
    if(!base||(!portable&&!prefs)) {
        const char *error=base?"Cannot open the launcher settings folder.":"Cannot locate the launcher installation.";
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,"%s",error);
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"OpenVampArena",error,NULL);
        return 1;
    }
    if(!finishLayout(base)) return 1;
    int configLength;
    if(portable) {
        char profile[MAX_OSPATH];
        packagePath(base,"userdata",profile,sizeof(profile));
        if(!ensureDirectory(profile)) {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"OpenVampArena","Cannot create the portable profile folder.",NULL);
            return 1;
        }
        configLength=snprintf(config,sizeof(config),"%s/launcher.toml",profile);
    } else configLength=snprintf(config,sizeof(config),"%slauncher.toml",prefs);
    if(configLength<0||(size_t)configLength>=sizeof(config)) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"OpenVampArena","The launcher settings path is too long.",NULL);
        return 1;
    }
    setupStep_t setup=loadSettings(config,&state)&&!state.setupPending?SETUP_DONE:SETUP_ASSETS;
    int searchEdited=0;
    Q_strncpyz(queryDraft,state.serverSearch,sizeof(queryDraft));
    state.setupPending=setup!=SETUP_DONE;
    uiLanguage=state.language?state.language:systemLanguage();
    char profileDirectory[MAX_OSPATH]="",qlDraft[MAX_OSPATH];
    if(configFolder(base,portable,profileDirectory,sizeof(profileDirectory)))
        loadGameProfile(profileDirectory,&state,1);
    if(!resolveSteam(state.qlPath,install))detectSteam(install);
    Q_strncpyz(qlDraft,install,sizeof(qlDraft));
    SDL_Window *window=SDL_CreateWindow("OpenVampArena " VERSION,SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,LAUNCHER_WIDTH,LAUNCHER_HEIGHT,
        SDL_WINDOW_RESIZABLE|SDL_WINDOW_ALLOW_HIGHDPI);
    if(window)screen=SDL_CreateRenderer(window,-1,SDL_RENDERER_SOFTWARE);
    if(!screen){SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"OpenVampArena",SDL_GetError(),window);return 1;}
    SDL_RenderSetLogicalSize(screen,LAUNCHER_WIDTH,LAUNCHER_HEIGHT);
    SDL_SetWindowMinimumSize(window,731,480);
    loadHeader(&wordmark,base,"logo.bmp");
    loadHeader(&rocket,base,"rocket.bmp");
    loadHeader(&textSource,base,"text.bmp");
    loadHeader(&smallSource,base,"small.bmp");
    refreshFonts();
    if(!wordmark.source||!font||!smallFont){SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"OpenVampArena","Missing launcher artwork in runtime/launcher/assets.",window);return 1;}
    const SDL_Rect consentPanel={170,247,720,202};
    const SDL_Rect consentYes={194,369,215,42};
    const SDL_Rect consentNo={421,369,195,42};
    const SDL_Rect consentBrowse={628,369,238,42};
    int consentFocus=0, invalidFolder=0;
    if(setup==SETUP_ASSETS&&!state.name[0])Q_strncpyz(state.name,"Player",sizeof(state.name));
    int nameChanged=0,nameCursor=(int)strlen(state.name),nameSelection=-1,nameStart=0;
    int nameInkTarget=NAME_FACE, importingConfig=0;
    char nameHex[7]="";
    OvaMasterBrowser *master=OVA_MasterBrowserStart(NULL,0,0);
    OvaMasterResult discovered={0};
    int masterComplete=0,count=0;
    Uint32 interactiveUntil=0;
    ovaQLWorker_t qlWorker={0},profileCopy={0},editor={0};
    assetState_t qlAssets=ASSETS_CHECK;
    const int oaReady=checkOAAssets(base);
    char package[MAX_OSPATH],legacyMaps[MAX_OSPATH];
    packagePath(base,"",package,sizeof(package));
    const char *legacy=NULL;
    if(profileDirectory[0]) {
        Q_strncpyz(legacyMaps,profileDirectory,sizeof(legacyMaps));
        char *leaf=strrchr(legacyMaps,'/');
        if(leaf) {
            Q_strncpyz(leaf+1,"baseoa",sizeof(legacyMaps)-(size_t)(leaf+1-legacyMaps));
            legacy=legacyMaps;
        }
    }
    int wasBusy=0;
    Uint32 nextAssetCheck=0;
    int langOpen=0,langRow=0,menuOpen=0,menuRow=0,checkPending=!state.disableChecks;
#ifdef _WIN32
    loginMode=launcherLoginMode(portable);
#endif
    if(state.startSmall && setup==SETUP_DONE)SDL_MinimizeWindow(window);
    SDL_StartTextInput();
    while(!done) {
        char demo[96]="";
        if(editor.process) {
            const ovaQLWorkerResult_t code=OVA_QLWorkerPoll(&editor);
            if(code==OVA_QL_WORKER_RUNNING) {
                SDL_Event event;
                while(SDL_PollEvent(&event)) { /* modal editor owns input */ }
                SDL_Delay(35);
                continue;
            }
            if((editorPage==EDIT_GRAPHICS || editorPage==EDIT_EFFECTS) && code==OVA_QL_WORKER_BASE_READY) {
                state.quality=0;state.qualityChanged=1;saveSettings(config,&state);
            } else if(editorPage==EDIT_SYMBOLS && code==OVA_QL_WORKER_BASE_READY) {
                char symbols[OVA_NAME_RAW_CAPACITY];
                if(readChoice(profileDirectory,symbols,sizeof(symbols),1))
                    nameChanged|=insertName(state.name,&nameCursor,&nameSelection,symbols);
                focus=FIELD_NAME;
            } else if(editorPage==EDIT_DEMOS && code==OVA_QL_WORKER_BASE_READY) {
                if(!readChoice(profileDirectory,demo,sizeof(demo),0)) {
                    demo[0]=0;
                    Q_strncpyz(status,"Invalid demo selection.",sizeof(status));
                }
            } else if(code!=OVA_QL_WORKER_READY)
                Q_strncpyz(status,"Editor unavailable. Check the desktop runtime and profile.",sizeof(status));
            if(restoring && code==OVA_QL_WORKER_READY) {
                loadSettings(config,&state);
                loadGameProfile(profileDirectory,&state,0);
                uiLanguage=state.language?state.language:systemLanguage();
                char restored[MAX_OSPATH]="";
                if(!resolveSteam(state.qlPath,restored))detectSteam(restored);
                if(strcmp(restored,install)) {
                    OVA_QLWorkerCancel(&qlWorker);
                    Q_strncpyz(install,restored,sizeof(install));
                    Q_strncpyz(qlDraft,restored,sizeof(qlDraft));
                    qlAssets=ASSETS_CHECK;
                }
            }
            editorPage=restoring=0;
            SDL_RaiseWindow(window);
        }
#ifdef _WIN32
        if(!running && !profileCopy.process && !qlWorker.process && launcherShouldExit())break;
#endif
        if(checkPending && !running && setup==SETUP_DONE){
            checkPending=0;
            checkClientUpdates(base,1,portable);
        }
        /* Poll animated controls and asynchronous jobs normally. At rest wake
         * immediately for input/expose, with a bounded wait for external exit. */
        SDL_Event ev;
        int wake=0;
        if(!running&&!wasBusy&&masterComplete&&setup==SETUP_DONE&&tab!=TAB_NAME&&
           !profileCopy.process&&!qlWorker.process&&(!rosterQuery||rosterResult)&&
           SDL_TICKS_PASSED(SDL_GetTicks(),interactiveUntil))
            wake=SDL_WaitEventTimeout(&ev,250);
        const Uint32 now=SDL_GetTicks();
        if(profileCopy.process) {
            const ovaQLWorkerResult_t copied=OVA_QLWorkerPoll(&profileCopy);
            if(copied==OVA_QL_WORKER_READY) {
                statusKind=1;
                if(!nameChanged) {
                    loadGameProfile(profileDirectory,&state,0);
                    nameCursor=(int)strlen(state.name);
                    nameSelection=-1;
                }
                Q_strncpyz(status,importingConfig?"game settings imported.":"Portable profile copy complete. Existing files were kept.",sizeof(status));
            } else if(copied!=OVA_QL_WORKER_RUNNING) {
                statusKind=-1;
                Q_strncpyz(status,importingConfig?
                    (copied==OVA_QL_WORKER_NEEDS_SETUP?"No compatible game configuration was found.":"Could not save the imported configuration."):
                    "Profile copy stopped. Check the old folder and its permissions.",sizeof(status));
            }
        }
        if(setup==SETUP_IMPORTING&&!profileCopy.process) {
            setup=SETUP_NAME;
            tab=TAB_NAME;
            focus=FIELD_NAME;
        }
        if(SDL_TICKS_PASSED(now,nextAssetCheck)) {
            nextAssetCheck=now+100;
            const ovaQLWorkerResult_t result=OVA_QLWorkerPoll(&qlWorker);
            if(result==OVA_QL_WORKER_READY)qlAssets=ASSETS_FULL;
            else if(result==OVA_QL_WORKER_BASE_READY)qlAssets=ASSETS_BASE;
            else if(result==OVA_QL_WORKER_NEEDS_SETUP)qlAssets=qlWorker.verifyOnly?ASSETS_BUILD:ASSETS_ERROR;
            else if(result==OVA_QL_WORKER_FAILED)qlAssets=ASSETS_ERROR;
            else if(result==OVA_QL_WORKER_CANCELED)qlAssets=ASSETS_CHECK;
            if(!running&&state.prepareQL&&install[0]&&!qlWorker.process&&
               (qlAssets==ASSETS_CHECK||qlAssets==ASSETS_BUILD)) {
                if(!OVA_QLWorkerStart(&qlWorker,package,install,legacy,qlAssets==ASSETS_CHECK))qlAssets=ASSETS_ERROR;
            }
        }
        const int qlReady=assetsReady(QL,oaReady,qlAssets,&qlWorker);
        const int playProvider=state.provider;
        const int setupPopup=setup==SETUP_ASSETS||setup==SETUP_CONFIG||setup==SETUP_IMPORTING;
        if(focus==SELECT_QL&&!qlReady)focus=SELECT_OA;
        if(master&&!masterComplete) {
            masterComplete=OVA_MasterBrowserSnapshot(master,&discovered);
            count=0;
            for(unsigned i=0;i<discovered.count&&count<SERVER_CAPACITY;++i) {
                const OvaMasterServer *server=&discovered.servers[i];
                int duplicate=0;
                for(int j=0;j<count;++j) {
                    if(servers[j].port==server->status.port&&!strcmp(addresses[j],server->address)) {
                        duplicate=1;
                        break;
                    }
                }
                if(duplicate)continue;
                addresses[count]=server->address;
                servers[count++]=server->status;
            }
        }
        if(strcmp(state.serverSearch,queryDraft)) {
            Q_strncpyz(state.serverSearch,queryDraft,sizeof(state.serverSearch));
            searchEdited=1;
        }
        if(strcmp(search,queryDraft)) {
            Q_strncpyz(search,queryDraft,sizeof(search));
            page=0;
            selected=-1;
        }
        int visibleCount=0;
        for(int i=0;i<count;++i) {
            const OvaServerStatus *server=&servers[i];
            if(!server->provider)continue;
            if(filtered&&!isFavorite(&state,i,addresses[i],server->port))continue;
            if(*search && !matchesServer(server,search,addresses[i]))continue;
            order[visibleCount++]=i;
        }
        if(sortColumn)for(int i=1;i<visibleCount;++i)for(int j=i;j>0;--j) {
            const int previous=order[j-1],current=order[j];
            if(orderServers(&servers[previous],&servers[current],sortColumn,reverseOrder)<=0)break;
            order[j-1]=current;
            order[j]=previous;
        }
        const int lastPage=visibleCount?(visibleCount-1)/6:0;
        page=SDL_min(page,lastPage);
        if(!master)masterComplete=1;
        const int checking=updateActive()&&!checkCancelled;
        const int preparing=qlWorker.process || (state.prepareQL&&install[0]&&
                            (qlAssets==ASSETS_CHECK||qlAssets==ASSETS_BUILD));
        const char *activity=launcherActivity(profileCopy.process!=0,importingConfig,checking,
                    preparing,assetPhase(QL,oaReady,qlAssets,&qlWorker),!masterComplete);
        // Drain the final batch while still locked. It was queued against
        // the previous frame, before the user saw any enabled controls.
        const int discardInput=wasBusy || activity!=NULL;
        if(discardInput) { menuOpen=langOpen=0;pointerX=pointerY=-1; }
        int activate=-1,editRequest=-1;
        int consentChoice=-1;
        while(wake||SDL_PollEvent(&ev)) {
            wake=0;
            if(ev.type==SDL_WINDOWEVENT && ev.window.event==SDL_WINDOWEVENT_RESIZED &&
               !(SDL_GetWindowFlags(window)&(SDL_WINDOW_MINIMIZED|SDL_WINDOW_MAXIMIZED))) {
                static int lastW=LAUNCHER_WIDTH,lastH=LAUNCHER_HEIGHT;
                int w=ev.window.data1,h=ev.window.data2;
                if(SDL_abs(w-lastW)*LAUNCHER_HEIGHT>=SDL_abs(h-lastH)*LAUNCHER_WIDTH)
                    h=(w*LAUNCHER_HEIGHT+LAUNCHER_WIDTH/2)/LAUNCHER_WIDTH;
                else w=(h*LAUNCHER_WIDTH+LAUNCHER_HEIGHT/2)/LAUNCHER_HEIGHT;
                lastW=w;lastH=h;
                if(w!=ev.window.data1 || h!=ev.window.data2) SDL_SetWindowSize(window,w,h);
            }
            interactiveUntil=now+400;
            if(ev.type==SDL_QUIT){
                if(state.minimizeClose && !running && setup==SETUP_DONE){SDL_MinimizeWindow(window);continue;}
                done=1;break;
            }
            if(running||discardInput||activate>=0)continue;
            if((ev.type==SDL_KEYDOWN && ev.key.keysym.sym==SDLK_F9 && !ev.key.repeat) ||
               (ev.type==SDL_MOUSEBUTTONDOWN && ev.button.button==SDL_BUTTON_LEFT &&
                inside(languageBox,ev.button.x,ev.button.y))) {
                langOpen=!langOpen;langRow=state.language;menuOpen=0;continue;
            }
            if(langOpen) {
                int choice=-1;
                if(ev.type==SDL_WINDOWEVENT && ev.window.event==SDL_WINDOWEVENT_FOCUS_LOST)langOpen=0;
                if(ev.type==SDL_KEYDOWN) {
                    switch(ev.key.keysym.sym) {
                        case SDLK_ESCAPE:langOpen=0;break;
                        case SDLK_DOWN:langRow=(langRow+1)%6;break;
                        case SDLK_UP:langRow=(langRow+5)%6;break;
                        case SDLK_RETURN:case SDLK_KP_ENTER:choice=langRow;break;
                    }
                } else if(ev.type==SDL_MOUSEBUTTONDOWN) {
                    if(ev.button.button==SDL_BUTTON_LEFT)
                        for(int i=0;i<6;i++)if(inside(languageItem(i),ev.button.x,ev.button.y))choice=i;
                    langOpen=0;
                } else if(ev.type==SDL_MOUSEMOTION) {
                    for(int i=0;i<6;i++)if(inside(languageItem(i),ev.motion.x,ev.motion.y))langRow=i;
                }
                if(choice>=0) {
                    settings_t edited=state;
                    edited.language=choice;
                    if(saveSettings(config,&edited)) {
                        state.language=choice;
                        uiLanguage=choice?choice:systemLanguage();
                    } else {
                        statusKind=-1;
                        Q_strncpyz(status,"Could not save launcher settings.",sizeof(status));
                    }
                    langOpen=0;
                }
                continue;
            }
            if(setup==SETUP_DONE) {
                int choose=-1;
                int click=ev.type==SDL_MOUSEBUTTONDOWN && ev.button.button==SDL_BUTTON_LEFT;
                if((click && inside(menuToggle,ev.button.x,ev.button.y)) ||
                   (ev.type==SDL_KEYDOWN && ev.key.keysym.sym==SDLK_F10)){
                    menuOpen=!menuOpen;menuRow=0;continue;
                }
                if(menuOpen){
                    if(ev.type==SDL_WINDOWEVENT && ev.window.event==SDL_WINDOWEVENT_FOCUS_LOST)menuOpen=0;
                    if(ev.type==SDL_KEYDOWN){
                        switch(ev.key.keysym.sym){
                            case SDLK_ESCAPE: menuOpen=0;break;
                            case SDLK_UP: menuRow=(menuRow+MENU_COUNT-1)%MENU_COUNT;break;
                            case SDLK_DOWN: menuRow=(menuRow+1)%MENU_COUNT;break;
                            case SDLK_RETURN: case SDLK_SPACE: if(!ev.key.repeat)choose=menuRow;break;
                        }
                    }
                    if(click || ev.type==SDL_MOUSEMOTION){
                        int x=click?ev.button.x:ev.motion.x,y=click?ev.button.y:ev.motion.y;
                        for(int i=0;i<MENU_COUNT;i++)if(inside(menuItem(i),x,y)){menuRow=i;if(click)choose=i;}
                        if(click && choose<0)menuOpen=0;
                    }
                    if(choose==MENU_EXIT){done=1;break;}
                    if(choose==MENU_CHECK){activate=UPDATE_CLIENT;menuOpen=0;}
#ifdef _WIN32
                    if(choose==MENU_WINDOWS){
                        int mode=1;
                        if(!launcherSetLogin(loginMode==mode?0:mode,portable))
                            Q_strncpyz(status,"Could not save this startup option.",sizeof(status));
                        loginMode=launcherLoginMode(portable);
                    }
#endif
                    if(choose>=0 && choose<=MENU_MINIMIZED){
                        settings_t edited=state;
                        if(choose==MENU_UPDATES)edited.disableChecks=!edited.disableChecks;
                        if(choose==MENU_CLOSE)edited.minimizeClose=!edited.minimizeClose;
                        if(choose==MENU_MINIMIZED)edited.startSmall=!edited.startSmall;
                        if(saveSettings(config,&edited))state=edited;
                        else Q_strncpyz(status,"Could not save launcher preferences.",sizeof(status));
                    }
                    continue;
                }
            }
            if(ev.type==SDL_KEYDOWN || ev.type==SDL_MOUSEBUTTONDOWN)pointerX=pointerY=-1;
            if(ev.type==SDL_MOUSEMOTION) {
                pointerX=ev.motion.x;pointerY=ev.motion.y;
            } else if(ev.type==SDL_WINDOWEVENT &&
                      (ev.window.event==SDL_WINDOWEVENT_LEAVE || ev.window.event==SDL_WINDOWEVENT_FOCUS_LOST || ev.window.event==SDL_WINDOWEVENT_HIDDEN)) {
                pointerX=pointerY=-1;
            } else if(ev.type==SDL_MOUSEWHEEL && rosterResult>0) {
                const int last=SDL_max(0,roster.count-rosterVisibleRows(pointerY));
                rosterScroll=SDL_min(SDL_max(0,rosterScroll-ev.wheel.y),last);
                rosterSince=now-350;
            }
            if(setupPopup) {
                if(setup==SETUP_IMPORTING)continue;
                const int choices=3;
                if(ev.type==SDL_KEYDOWN&&!ev.key.repeat) {
                    const SDL_Keycode key=ev.key.keysym.sym;
                    if(key==SDLK_TAB||key==SDLK_LEFT||key==SDLK_RIGHT) {
                        const int step=key==SDLK_LEFT||(ev.key.keysym.mod&KMOD_SHIFT)?-1:1;
                        consentFocus=(consentFocus+choices+step)%choices;
                    } else if(key==SDLK_ESCAPE)consentChoice=1;
                    else if(key==SDLK_RETURN||key==SDLK_KP_ENTER||key==SDLK_SPACE)consentChoice=consentFocus;
                } else if(ev.type==SDL_MOUSEBUTTONDOWN&&ev.button.button==SDL_BUTTON_LEFT) {
                    if(inside(consentYes,ev.button.x,ev.button.y))consentChoice=0;
                    else if(inside(consentNo,ev.button.x,ev.button.y))consentChoice=1;
                    else if(choices==3&&inside(consentBrowse,ev.button.x,ev.button.y))consentChoice=2;
                }
                if(consentChoice>=0)break;
                continue;
            }
            if(ev.type==SDL_MOUSEBUTTONDOWN && ev.button.button==SDL_BUTTON_LEFT) {
                for(int i=0;i<CONTROL_COUNT;++i)
                    if(visibleControl(i,tab,portable,setup,qlReady) && inside(boxes[i],ev.button.x,ev.button.y))activate=i;
                if(activate==SEARCH) {
                    focus=SEARCH;
                    activate=-1;
                } else if(activate==FIELD_NAME) {
                    // Text events can already be queued behind this click.
                    focus=FIELD_NAME;
                    activate=-1;
                    nameCursor=nameStart+nameOffset(state.name+nameStart,ev.button.x-boxes[FIELD_NAME].x-11);
                    nameSelection=-1;
                } else if(activate==NAME_RGB) {
                    focus=NAME_RGB;
                    activate=-1;
                }
            }
            if(ev.type==SDL_KEYDOWN) {
                const SDL_Keycode key=ev.key.keysym.sym;
                char *field=focus==FIELD_STEAM?qlDraft:focus==DIRECT_IP?direct:focus==SEARCH?queryDraft:NULL;
                size_t size=focus==FIELD_STEAM?sizeof(qlDraft):focus==DIRECT_IP?sizeof(direct):sizeof(search);
                if(focus==FIELD_NAME || focus==NAME_RGB) {
                    const int ctrl=(ev.key.keysym.mod&KMOD_CTRL)!=0;
                    const int shift=(ev.key.keysym.mod&KMOD_SHIFT)!=0;
                    if(key==SDLK_v && ctrl) {
                        char *clip=SDL_GetClipboardText();
                        if(clip && focus==FIELD_NAME)nameChanged|=insertName(state.name,&nameCursor,&nameSelection,clip);
                        else if(clip)appendHex(nameHex,clip);
                        SDL_free(clip);
                    } else if(focus==NAME_RGB && key==SDLK_BACKSPACE)eraseText(nameHex);
                    else if(focus==NAME_RGB && (key==SDLK_RETURN || key==SDLK_KP_ENTER))activate=NAME_RGB;
                    else if(focus==FIELD_NAME) {
                        if(key==SDLK_a && ctrl) {
                            nameSelection=0;
                            nameCursor=(int)strlen(state.name);
                        } else if(key==SDLK_LEFT || key==SDLK_RIGHT || key==SDLK_HOME || key==SDLK_END) {
                            if(shift && nameSelection<0)nameSelection=nameCursor;
                            if(!shift)nameSelection=-1;
                            if(key==SDLK_HOME)nameCursor=0;
                            else if(key==SDLK_END)nameCursor=(int)strlen(state.name);
                            else if(key==SDLK_LEFT)nameCursor=nameBoundary(state.name,nameCursor-1);
                            else nameCursor+=OVA_TextSpan(state.name+nameCursor);
                        } else if(key==SDLK_BACKSPACE || key==SDLK_DELETE) {
                            if(nameSelection<0 || nameSelection==nameCursor)
                                nameSelection=key==SDLK_BACKSPACE?nameBoundary(state.name,nameCursor-1):
                                    nameCursor+OVA_TextSpan(state.name+nameCursor);
                            nameChanged|=insertName(state.name,&nameCursor,&nameSelection,"");
                        }
                    }
                }
                if(key==SDLK_TAB) {
                    int step=(ev.key.keysym.mod&KMOD_SHIFT)?-1:1;
                    do{focus=(focus+CONTROL_COUNT+step)%CONTROL_COUNT;}while(!visibleControl(focus,tab,portable,setup,qlReady));
                }
                if(key==SDLK_ESCAPE)done=1;
                if(!ev.key.repeat&&(key==SDLK_RETURN||key==SDLK_KP_ENTER))activate=focus==DIRECT_IP?JOIN:focus==FIELD_NAME&&setup==SETUP_NAME?SAVE_NAME:focus;
                if(field && key==SDLK_BACKSPACE){eraseText(field);if(focus==FIELD_NAME)nameChanged=1;if(focus==SEARCH && !queryDraft[0])activate=CLEAR_SEARCH;}
                if(field && key==SDLK_v && (ev.key.keysym.mod&KMOD_CTRL)) {
                    char *clip=SDL_GetClipboardText();if(clip){if(focus==DIRECT_IP)selected=-1;appendText(field,size,clip);SDL_free(clip);if(focus==FIELD_NAME)nameChanged=1;if(focus==SEARCH && !queryDraft[0])activate=CLEAR_SEARCH;}
                }
            }
            if(ev.type==SDL_TEXTINPUT) {
                if(focus==DIRECT_IP){selected=-1;appendText(direct,sizeof(direct),ev.text.text);}
                if(focus==SEARCH)appendText(queryDraft,sizeof(queryDraft),ev.text.text);
                if(focus==FIELD_STEAM)appendText(qlDraft,sizeof(qlDraft),ev.text.text);
                else if(focus==FIELD_NAME)nameChanged|=insertName(state.name,&nameCursor,&nameSelection,ev.text.text);
                else if(focus==NAME_RGB)appendHex(nameHex,ev.text.text);
            }
        }
        if(consentChoice>=0&&!done) {
            if(setup==SETUP_ASSETS) {
                if(consentChoice==2 || (consentChoice==0&&(!install[0]||invalidFolder))) {
                    char selected[MAX_OSPATH]="",candidate[MAX_OSPATH]="";
                    if(!browsePath(selected,SELECT_INSTALL_FOLDER,NULL))continue;
                    if(!resolveSelectedInstall(selected,candidate)) {
                        invalidFolder=1;
                        continue;
                    }
                    Q_strncpyz(install,candidate,sizeof(install));
                    Q_strncpyz(qlDraft,candidate,sizeof(qlDraft));
                    if(qlWorker.process)OVA_QLWorkerCancel(&qlWorker);
                    qlAssets=ASSETS_CHECK;
                }
                state.prepareQL=consentChoice!=1;
                if(state.prepareQL)Q_strncpyz(state.qlPath,install,sizeof(state.qlPath));
                state.provider=state.prepareQL?QL:OA;
                setup=SETUP_CONFIG;
                consentFocus=0;
            } else if(consentChoice!=2||browsePath(selectedConfig,SELECT_CONFIG_FILE,install[0]?install:profileDirectory)) {
                if(consentChoice==1) {
                    setup=SETUP_NAME;
                    tab=TAB_NAME;
                    focus=FIELD_NAME;
                } else {
                    setup=SETUP_IMPORTING;
                    activate=IMPORT_QL_CONFIG;
                }
            }
        }
        if(demo[0])activate=PLAY;
        if(activate>=0) {
            if(activate!=SAVE_NAME)statusKind=0;
            focus=activate;
            if(activate>=EDIT_PLAYER && activate<=EDIT_SYMBOLS) {
                /* Present focus and remove hover overlays before starting a modal child. */
                editRequest=activate;
                activate=-1;
            }
            if(activate>=TAB_HOME&&activate<=TAB_NAME)tab=activate;
            if(activate==REFRESH) {
                OVA_MasterBrowserStop(master);
                master=OVA_MasterBrowserStart(NULL,0,0);
                memset(&discovered,0,sizeof(discovered));
                masterComplete=0;count=0;
                selected=-1;
                page=0;
            }
            if(activate==CLEAR_SEARCH) {
                queryDraft[0]=0;
                Q_strncpyz(search,queryDraft,sizeof(search));
                page=0;selected=-1;focus=SEARCH;
                continue; /* Recompute the visible rows before handling a join. */
            }
            if(activate==FILTER){filtered=!filtered;page=0;selected=-1;}
            if(activate==SORT)activate=sortColumn==HEAD_PING?HEAD_MODE:HEAD_PING;
            if(activate>=HEAD_NAME&&activate<=HEAD_PING) {
                reverseOrder=activate==sortColumn&&!reverseOrder;
                sortColumn=activate;
                page=0;
            }
            if(activate==PREV_PAGE&&page>0)--page;
            if(activate==NEXT_PAGE&&page<lastPage)++page;
            if(activate>=ROW_0&&activate<=ROW_5) {
                const int index=page*6+activate-ROW_0;
                if(index<visibleCount) {
                    const int row=order[index];
                    selected=row;
                    direct[0]=0;
                    status[0]=0;
                    if(ev.type==SDL_MOUSEBUTTONDOWN && ev.button.clicks==2)activate=JOIN;
                }
            }
            if(activate==FAVORITE&&selected>=0&&selected<count) {
                if(toggleFavorite(&state,selected,addresses[selected],servers[selected].port))saveSettings(config,&state);
                else Q_strncpyz(status,"The favourites list is full.",sizeof(status));
            }
            int launchProvider=state.provider;
            if(activate==JOIN) {
                char normalized[128];
                const OvaServerStatus *target=joinTarget(selected,direct,count,servers,addresses,normalized);
                const joinPolicy_t policy=joinPolicy(state.provider,target);
                if(policy==NEED_QL) {
                    Q_strncpyz(status,"Select Quake Live on Home to join this server.",sizeof(status));
                    statusKind=-1;
                    continue;
                }
                if(policy==USE_INCLUDED_OA)launchProvider=OA;
                if(selected>=0 && target && target->state==OVA_SERVER_ONLINE) {
                    snprintf(endpoint,sizeof(endpoint),"%s:%u",addresses[selected],target->port);
                    activate=PLAY;
                } else if(selected<0&&normalized[0]) {
                    Q_strncpyz(endpoint,normalized,sizeof(endpoint));
                    activate=PLAY;
                } else Q_strncpyz(status,"Select a responding server or enter a host.",sizeof(status));
            } else if(activate==PLAY)endpoint[0]=0;
            if(activate==IMPORT_PROFILE&&portable&&!profileCopy.process) {
                char source[MAX_OSPATH],destination[MAX_OSPATH];
                packagePath(base,"userdata",destination,sizeof(destination));
                if(browsePath(source,SELECT_PROFILE_FOLDER,NULL)) {
                    statusKind=0;
                    importingConfig=0;
                    if(OVA_PortableProfileCopyStart(&profileCopy,package,source,destination))
                        Q_strncpyz(status,"Copying and verifying the old portable profile...",sizeof(status));
                    else Q_strncpyz(status,"Could not start the portable profile copy.",sizeof(status));
                }
            }
            if(activate==BROWSE_QL_CONFIG&&!profileCopy.process) {
                char source[MAX_OSPATH];
                if(browsePath(source,SELECT_CONFIG_FILE,install[0]?install:profileDirectory)) {
                    Q_strncpyz(selectedConfig,source,sizeof(selectedConfig));
                    status[0]=0;
                    statusKind=0;
                }
            }
            if(activate==IMPORT_QL_CONFIG&&!profileCopy.process) {
                char portableProfile[MAX_OSPATH];
                packagePath(base,"userdata",portableProfile,sizeof(portableProfile));
                importingConfig=1;
                if(OVA_QLConfigImportStart(&profileCopy,package,install[0]?install:NULL,
                                           portable?portableProfile:NULL,selectedConfig[0]?selectedConfig:NULL,rendererCvars[state.renderer])) {
                    statusKind=0;
                    Q_strncpyz(status,"Reading and importing compatible settings...",sizeof(status));
                } else {
                    statusKind=-1;
                    Q_strncpyz(status,"Could not start the configuration import.",sizeof(status));
                }
            }
            if(activate>=NAME_COLOR_0) {
                char code[9]="";
                int waitForHex=0;

                if(activate<=NAME_COLOR_9)
                    nameInkCode(code,sizeof(code),nameInkTarget,activate-NAME_COLOR_0,nameHex);
                else if(activate>=NAME_STEADY)Q_strncpyz(code,nameEffectCodes[activate-NAME_STEADY],sizeof(code));
                else if(activate==NAME_CLEAR_BG)Q_strncpyz(code,"^Z",sizeof(code));
                else if(activate==NAME_CLEAR_STYLE) {
                    OVA_TextPlain(state.name,sizeof(state.name),state.name);
                    nameCursor=(int)strlen(state.name);
                    nameSelection=-1;
                    nameChanged=1;
                } else if(activate==NAME_RGB) {
                    nameInkCode(code,sizeof(code),nameInkTarget,-1,nameHex);
                    waitForHex=!code[0];
                    if(waitForHex)Q_strncpyz(status,"Enter six hexadecimal digits, then press Enter.",sizeof(status));
                } else {
                    nameInkTarget=activate;
                    status[0]=0;
                }

                if(code[0]) {
                    if(nameSelection>=0) {
                        nameCursor=SDL_min(nameCursor,nameSelection);
                        nameSelection=-1;
                    }
                    if(insertName(state.name,&nameCursor,&nameSelection,code)) {
                        nameChanged=1;
                        status[0]=0;
                    } else Q_strncpyz(status,"The player name is too long for this formatting code.",sizeof(status));
                }
                focus=waitForHex?NAME_RGB:FIELD_NAME;
            }
            if(activate==SAVE_NAME&&!profileCopy.process) {
                statusKind=0;
                if(setup!=SETUP_NAME&&!nameChanged)Q_strncpyz(status,"The active profile already has this name.",sizeof(status));
                else if(!OVA_TextValidate(state.name,OVA_NAME_RAW_CAPACITY-1,OVA_NAME_VISIBLE_LIMIT,0))
                    Q_strncpyz(status,"Check the player name, formatting and length.",sizeof(status));
                else if(storeProfileName(profileDirectory,state.name)) {
                    nameChanged=0;
                    state.setupPending=0;
                    if(setup==SETUP_NAME&&!saveSettings(config,&state)) {
                        state.setupPending=1;
                        statusKind=-1;
                        Q_strncpyz(status,"Could not save launcher settings.",sizeof(status));
                    } else {
                        if(setup==SETUP_NAME) {
                            setup=SETUP_DONE;
                            tab=TAB_HOME;
                            focus=PLAY;
                        }
                        statusKind=1;
                        Q_strncpyz(status,"Player name saved to the active profile.",sizeof(status));
                    }
                } else Q_strncpyz(status,"Could not save the player name. Check the profile and name.",sizeof(status));
            }
            if(qualityControl(activate)){
                state.quality=qualityId[activate-QUALITY];
                state.qualityChanged=1;
                char id[12];
                snprintf(id,sizeof(id),"%d",state.quality);
                if(!saveSettings(config,&state)||!storeProfileSetting(profileDirectory,"ova_graphicsPreset",id)) {
                    statusKind=-1;
                    Q_strncpyz(status,"Could not save launcher settings.",sizeof(status));
                }
            }
            if(activate==UPDATE_CLIENT){
                int ok=checkClientUpdates(base,0,portable);
                Q_strncpyz(status,ok?"Checking GitHub releases...":"Could not start the updater.",sizeof(status));
            }
            if(activate==OPEN_CONFIG && (!profileDirectory[0]||!openConfigFolder(profileDirectory)))
                Q_strncpyz(status,"Could not open the active config folder.",sizeof(status));
            if(activate==OPEN_SITE && !openWebsite())
                Q_strncpyz(status,"Could not open the website.",sizeof(status));
            if(activate==SELECT_OA||(activate==SELECT_QL&&qlReady)) {
                state.provider=activate==SELECT_QL?QL:OA;
                status[0]=0;
                saveSettings(config,&state);
            }
            if(activate>=SELECT_VK&&activate<=SELECT_GL1) {
                state.renderer=activate-SELECT_VK;
                state.rendererChanged=1;
                if(!saveSettings(config,&state)||!storeProfileSetting(profileDirectory,"cl_renderer",rendererCvars[state.renderer])) {
                    statusKind=-1;
                    Q_strncpyz(status,"Could not save launcher settings.",sizeof(status));
                }
            }
            if(activate==DETECT_STEAM||activate==BROWSE||activate==FIELD_STEAM) {
                char path[MAX_OSPATH]="",candidate[MAX_OSPATH]="";
                const int automatic=activate==DETECT_STEAM;
                if(automatic)detectSteam(candidate);
                else if(activate==FIELD_STEAM)Q_strncpyz(path,qlDraft,sizeof(path));
                else if(!browsePath(path,SELECT_INSTALL_FOLDER,NULL))path[0]=0;
                if(path[0]&&!resolveSelectedInstall(path,candidate))candidate[0]=0;
                if(candidate[0]) {
                    // Recheck a changed source or a failed cache. Keep existing work for the same source.
                    if(strcmp(install,candidate)||qlAssets==ASSETS_ERROR) {
                        OVA_QLWorkerCancel(&qlWorker);
                        qlAssets=ASSETS_CHECK;
                    }
                    Q_strncpyz(install,candidate,sizeof(install));
                    Q_strncpyz(state.qlPath,candidate,sizeof(state.qlPath));
                    Q_strncpyz(qlDraft,candidate,sizeof(qlDraft));
                    state.prepareQL=1;
                    status[0]=0;
                    if(!saveSettings(config,&state)) {
                        statusKind=-1;
                        Q_strncpyz(status,"Could not save the base game installation path.",sizeof(status));
                    }
                } else if(automatic||path[0]) {
                    statusKind=-1;
                    Q_strncpyz(status,automatic?"Quake Live was not detected. Choose its installation folder.":
                        "The selected folder does not contain Quake Live assets.",sizeof(status));
                }
            }
            if(activate==PLAY) {
                settings_t gameSettings=state;
                gameSettings.provider=launchProvider;
                if(profileCopy.process) {
                    Q_strncpyz(status,"Wait for the portable profile copy to finish.",sizeof(status));
                } else if(!assetsReady(gameSettings.provider,oaReady,qlAssets,&qlWorker)) {
                    Q_strncpyz(status,"The selected assets are not ready.",sizeof(status));
                } else if(nameChanged && !OVA_TextValidate(state.name,OVA_NAME_RAW_CAPACITY-1,OVA_NAME_VISIBLE_LIMIT,0)) {
                    Q_strncpyz(status,"Check the player name, formatting and length.",sizeof(status));
                    tab=TAB_NAME;
                    focus=FIELD_NAME;
                } else if(!allowPlay()) {
                    Q_strncpyz(status,"Finish the update dialog first.",sizeof(status));
                } else if(launch(base,argv+1,argc-1,&gameSettings,install,nameChanged,endpoint,assetReceipt(qlAssets),demo,&child)) {
                    if(gameSettings.provider==OA)OVA_QLWorkerCancel(&qlWorker);
                    running=1;
                    SDL_HideWindow(window);
                } else Q_strncpyz(status,"Unable to launch the game executable.",sizeof(status));
            }
        }
        if(running) {
            const int stateReady=ready(&child);
            if(!stateReady){SDL_Delay(16);continue;}
            if(stateReady) {
                running=0;closeChild(&child);
                if(stateReady>0){
                    state.qualityChanged=state.rendererChanged=0;
                    if(!saveSettings(config,&state))
                        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING,"OpenVampArena",
                            "The game started, but launcher settings could not be saved.",NULL);
                    done=1;
                } else {
                    if(stateReady==-2) {
                        qlAssets=ASSETS_ERROR;
                        tab=TAB_HOME;
                        focus=DETECT_STEAM;
                        Q_strncpyz(status,"Quake Live assets could not be reopened. Use Detect to check them again.",sizeof(status));
                    } else Q_strncpyz(status,"The game could not initialise. Choose a different renderer.",sizeof(status));
                    SDL_ShowWindow(window);
                    SDL_RaiseWindow(window);
                }
            }
        }
        // A job may have started in the dispatch above. Paint the lock
        // immediately rather than waiting for the first progress callback.
        const int loadingAssets=qlWorker.process || (state.prepareQL&&install[0]&&
                                (qlAssets==ASSETS_CHECK||qlAssets==ASSETS_BUILD));
        const int updating=checking || (updateProcess && !checkCancelled);
        activity=launcherActivity(profileCopy.process!=0,importingConfig,updating,
                 loadingAssets,assetPhase(QL,oaReady,qlAssets,&qlWorker),master&&!masterComplete);
        const int progress=loadingAssets&&!updating&&!profileCopy.process&&qlWorker.total>0?
            SDL_min(99,100*qlWorker.done/qlWorker.total):0;
        if(activity && !wasBusy)SDL_StopTextInput();
        if(!activity && wasBusy)SDL_StartTextInput();
        wasBusy=activity!=NULL;
        SDL_SetRenderDrawColor(screen,0,0,0,255);
        SDL_RenderClear(screen);
        refreshFonts();
        drawHeader(&wordmark);
        drawHeader(&rocket);
        text(smallFont,258,44,VERSION,76,207,211,219);
        if(setup==SETUP_ASSETS||setup==SETUP_CONFIG||setup==SETUP_IMPORTING) {
            const int assets=setup==SETUP_ASSETS, importing=setup==SETUP_IMPORTING;
            fill(consentPanel,28,29,36);
            fill((SDL_Rect){consentPanel.x,consentPanel.y,consentPanel.w,3},169,37,66);
            text(font,194,274,assets?"Use Quake Live assets?":"Import your game settings?",671,240,240,243);
            text(smallFont,194,323,assets?(invalidFolder?"No valid installation found. Choose another folder.":
                install[0]?"Quake Live installation detected.":"Choose the Steam library or game folder containing Quake Live."):
                "Import from Quake Live or select a configuration file.",671,192,189,202);
            if(importing)text(smallFont,194,375,status,671,240,240,243);
            else {
                button(consentYes,assets?"Yes, prepare assets":"Import CFG",1,1,consentFocus==0);
                button(consentNo,assets?"No, skip":"Skip import",0,1,consentFocus==1);
                button(consentBrowse,assets?"Choose folder":"Choose CFG file",0,1,consentFocus==2);
                if(SDL_GetMouseFocus()==window) {
                    const char *hint=NULL;
                    if(inside(consentYes,pointerX,pointerY))hint=assets?"Prepare local Quake Live assets. OpenArena stays available.":"Find the latest Quake Live CFG and import compatible settings.";
                    else if(inside(consentNo,pointerX,pointerY))hint=assets?"Use OpenArena now. You can prepare Quake Live assets later.":"Keep your settings. You can import a CFG later on Home.";
                    else if(inside(consentBrowse,pointerX,pointerY))hint=assets?"Select your Steam library or Quake Live folder on another drive.":
                        "Choose a specific configuration file instead of automatic detection.";
                    if(hint) {
                        fill((SDL_Rect){178,421,705,36},33,35,45);
                        text(smallFont,194,430,hint,673,240,240,243);
                    }
                }
            }
            languageMenu(langOpen,langRow,state.language);
            drawActivity(activity,progress,now);
            SDL_RenderPresent(screen);
            SDL_Delay(16);
            continue;
        }
        int hover=-1;
        if(!activity && !running && tab!=TAB_NAME)
            for(int i=0;i<6 && page*6+i<visibleCount;i++)
                if(inside(boxes[ROW_0+i],pointerX,pointerY))hover=order[page*6+i];
        if(hover>=0 && servers[hover].state!=OVA_SERVER_ONLINE)hover=-1;
        if(hover<0 || rosterPort!=servers[hover].port || strcmp(rosterAddress,addresses[hover])) {
            if(rosterQuery) {
                OVA_RosterStop(rosterQuery);
                rosterQuery=NULL;
            }
            rosterPort=hover>=0?servers[hover].port:0;
            Q_strncpyz(rosterAddress,hover>=0?addresses[hover]:"",sizeof(rosterAddress));
            rosterSince=now;
            rosterResult=rosterScroll=0;
        }
        if(hover>=0 && now-rosterSince>=350 && !rosterQuery && !rosterResult) {
            rosterQuery=OVA_RosterStart(rosterAddress,rosterPort);
            if(!rosterQuery)rosterResult=-1;
        }
        if(rosterQuery && !rosterResult)rosterResult=OVA_RosterSnapshot(rosterQuery,&roster);
        if(tab==TAB_NAME)fill((SDL_Rect){20,156,1020,474},25,27,32);
        else {
            fill((SDL_Rect){20,156,388,474},25,27,32);
            fill((SDL_Rect){420,156,620,474},25,27,32);
        }
        if(setup==SETUP_NAME)text(font,PAGE_MARGIN,115,"Player Name",455,240,240,243);
        else {
            button(boxes[TAB_HOME],"Overview",tab==TAB_HOME,1,focus==TAB_HOME);
            button(boxes[TAB_CUSTOM],"Customize",tab==TAB_CUSTOM,1,focus==TAB_CUSTOM);
            button(boxes[TAB_FILES],"Profiles & files",tab==TAB_FILES,1,focus==TAB_FILES);
            button(boxes[TAB_NAME],"Player Name",tab==TAB_NAME,1,focus==TAB_NAME);
            button(boxes[EDIT_DEMOS],"Demos",0,!profileCopy.process,focus==EDIT_DEMOS);
            button(boxes[EDIT_GUIDE],"Cvar Guide",0,!profileCopy.process,focus==EDIT_GUIDE);
            button(boxes[UPDATE_CLIENT],"Update client",0,1,focus==UPDATE_CLIENT);
        }
        if(tab==TAB_NAME) {
            const SDL_Rect field=boxes[FIELD_NAME];
            const int limit=field.w-26;
            const int valid=OVA_TextValidate(state.name,OVA_NAME_RAW_CAPACITY-1,OVA_NAME_VISIBLE_LIMIT,0);

            if(nameCursor<nameStart)nameStart=nameCursor;
            while(nameWidth(state.name+nameStart,nameCursor-nameStart)>limit)
                nameStart+=OVA_TextSpan(state.name+nameStart);
            fill(field,focus==FIELD_NAME?78:37,39,48);
            if(focus==FIELD_NAME && nameSelection>=0) {
                const int first=SDL_max(nameStart,SDL_min(nameCursor,nameSelection));
                const int end=SDL_max(nameCursor,nameSelection);
                const int left=nameWidth(state.name+nameStart,first-nameStart);
                const int width=nameWidth(state.name+first,end-first);
                if(width>0 && left<limit)
                    fill((SDL_Rect){field.x+11+left,field.y+4,SDL_min(width,limit-left),field.h-8},107,48,64);
            }
            text(font,field.x+11,field.y+7,state.name[0]?state.name+nameStart:"Use existing game name",limit,240,240,243);
            if(focus==FIELD_NAME && !(now&512))
                fill((SDL_Rect){field.x+11+nameWidth(state.name+nameStart,nameCursor-nameStart),field.y+8,1,22},245,238,238);
            text(smallFont,PAGE_MARGIN,228,"Preview",160,197,188,195);
            fill((SDL_Rect){PAGE_MARGIN,254,PAGE_WIDTH,52},28,29,36);
            drawNamePreview(state.name,PAGE_MARGIN+11,265,PAGE_WIDTH-35,now);
            for(int i=0;i<10;i++)
                nameColorButton(boxes[NAME_COLOR_0+i],i,focus==NAME_COLOR_0+i);
            button(boxes[NAME_RGB],nameHex[0]?nameHex:"Six-digit RGB",0,1,focus==NAME_RGB);
            button(boxes[NAME_FACE],"Text",nameInkTarget==NAME_FACE,1,focus==NAME_FACE);
            button(boxes[NAME_SHADE],"Shadow",nameInkTarget==NAME_SHADE,1,focus==NAME_SHADE);
            button(boxes[NAME_BACKGROUND],"Background",nameInkTarget==NAME_BACKGROUND,1,focus==NAME_BACKGROUND);
            button(boxes[NAME_CLEAR_BG],"Clear BG",0,1,focus==NAME_CLEAR_BG);
            button(boxes[NAME_CLEAR_STYLE],"Clear Style",0,1,focus==NAME_CLEAR_STYLE);
            button(boxes[EDIT_SYMBOLS],"Unicode",0,1,focus==EDIT_SYMBOLS);
            for(int i=0;i<5;i++)button(boxes[NAME_STEADY+i],nameEffects[i],0,1,focus==NAME_STEADY+i);
            text(smallFont,PAGE_MARGIN,483,valid?"Choose Text, Shadow or Background, then a colour. Styles start at the cursor.":"Use up to 40 visible characters. Style codes count only towards the byte limit.",880,160,159,168);
            button(boxes[SAVE_NAME],setup==SETUP_NAME?"Confirm Player Name":"Save Player Name",2,!profileCopy.process&&(nameChanged||setup==SETUP_NAME)&&valid,focus==SAVE_NAME);
            if(portable&&setup==SETUP_DONE)button(boxes[IMPORT_PROFILE],"Import Portable Profile",0,!profileCopy.process,focus==IMPORT_PROFILE);
        } else if(tab==TAB_HOME) {
            section(37,165,"GAME ASSETS");
            section(37,282,"GRAPHICS PROFILE");
            button(boxes[EDIT_GRAPHICS],"My profiles",0,!profileCopy.process,focus==EDIT_GRAPHICS);
            button(boxes[EDIT_PREVIEW],"Graphics preview",0,!profileCopy.process,focus==EDIT_PREVIEW);
            section(37,477,"RENDERER");
            button(boxes[SELECT_OA],providerNames[OA],playProvider==OA,1,focus==SELECT_OA);
            button(boxes[SELECT_QL],providerNames[QL],playProvider==QL,qlReady,focus==SELECT_QL);
            const char *shown=(focus==FIELD_STEAM||*qlDraft)?qlDraft:"No Quake Live installation found";
            const int width=boxes[FIELD_STEAM].w-15;
            char shortened[MAX_OSPATH];
            if(nameWidth(shown,(int)strlen(shown))>width) {
                const int remaining=width-nameWidth("...",3);
                while(nameWidth(shown,(int)strlen(shown))>remaining)OVA_TextScalar(&shown);
                snprintf(shortened,sizeof(shortened),"...%s",shown);
                shown=shortened;
            }
            inputBox(boxes[FIELD_STEAM],shown,"Quake Live folder",focus==FIELD_STEAM);
            button(boxes[DETECT_STEAM],"Detect",0,1,focus==DETECT_STEAM);
            folderButton(BROWSE,1,focus);
            for(int i=0;i<=GL1;++i)button(boxes[SELECT_VK+i],renderers[i],state.renderer==i,1,focus==SELECT_VK+i);
            qualityButtons(state.quality,focus);
        } else if(tab==TAB_CUSTOM) {
            section(37,172,"PERSONALISE");
            button(boxes[EDIT_PLAYER],"Player",0,!profileCopy.process,focus==EDIT_PLAYER);
            button(boxes[EDIT_WEAPONS],"Weapons",0,!profileCopy.process,focus==EDIT_WEAPONS);
            button(boxes[EDIT_AIM],"Crosshair",0,!profileCopy.process,focus==EDIT_AIM);
            button(boxes[EDIT_HUD],"HUD Editor",0,!profileCopy.process,focus==EDIT_HUD);
            button(boxes[EDIT_EFFECTS],"Effects",0,!profileCopy.process,focus==EDIT_EFFECTS);
            button(boxes[EDIT_INPUT],"Input",0,!profileCopy.process,focus==EDIT_INPUT);
        } else if(tab==TAB_FILES) {
            section(37,172,"Profiles & files");
            button(boxes[EDIT_EXPORT],"Save as...",0,!profileCopy.process,focus==EDIT_EXPORT);
            button(boxes[EDIT_RESTORE],"Load...",0,!profileCopy.process,focus==EDIT_RESTORE);
            button(boxes[EDIT_CONFIG],"CFG",0,!profileCopy.process,focus==EDIT_CONFIG);
            button(boxes[EDIT_AUTOEXEC],"Autoexec",0,!profileCopy.process,focus==EDIT_AUTOEXEC);
            button(boxes[OPEN_CONFIG],"Config folder",0,1,focus==OPEN_CONFIG);
            button(boxes[OPEN_SITE],"OVA Website",0,1,focus==OPEN_SITE);
            section(37,397,"Quake Live");
            button(boxes[IMPORT_QL_CONFIG],profileCopy.process&&importingConfig?"Importing config...":*selectedConfig?"Import selected CFG":"Import CFG",
                   0,!profileCopy.process,focus==IMPORT_QL_CONFIG);
            folderButton(BROWSE_QL_CONFIG,!profileCopy.process,focus);
        }
        if(tab!=TAB_NAME)
            button(boxes[PLAY],"Play",2,!profileCopy.process&&assetsReady(playProvider,oaReady,qlAssets,&qlWorker),focus==PLAY);
        if(tab!=TAB_NAME) {
            inputBox(boxes[SEARCH],queryDraft,"Search servers",focus==SEARCH);
            button(boxes[CLEAR_SEARCH],"X",0,*queryDraft||*search,focus==CLEAR_SEARCH);
            button(boxes[FILTER],filtered?"Favourites":"All servers",filtered,1,focus==FILTER);
            button(boxes[SORT],sortColumn==HEAD_PING?"By ping":sortColumn==HEAD_MODE?"By mode":"Sort",sortColumn!=0,1,focus==SORT);
            button(boxes[REFRESH],"Refresh",0,1,focus==REFRESH);
            fill((SDL_Rect){SERVER_COLUMN-1,211,SERVER_WIDTH+2,286},56,60,69);
            fill((SDL_Rect){SERVER_COLUMN,212,SERVER_WIDTH,32},40,43,50);
            fill((SDL_Rect){SERVER_COLUMN,244,SERVER_WIDTH,252},25,27,32);
            const char *columns[]={"Server","Map","Mode","Players","Ping"};
            for(int h=HEAD_NAME;h<=HEAD_PING;h++) {
                SDL_Rect head=boxes[h];
                if(focus==h||inside(head,pointerX,pointerY))fill(head,60,63,73);
                text(smallFont,head.x+7,216,columns[h-HEAD_NAME],head.w-16,198,204,217);
                if(sortColumn==h)for(int d=0;d<4;d++)
                    fill((SDL_Rect){head.x+head.w-7-d,224+(reverseOrder?3-d:d),1+2*d,1},255,135,109);
            }
            if(!visibleCount) {
                const char *empty=*search?"No matching servers":filtered?"No favourite servers":
                    masterComplete?"No servers found":"Looking for servers...";
                text(smallFont,449,252,empty,520,171,177,189);
            }
            for(int display=0;display<6&&page*6+display<visibleCount;++display) {
                const int i=order[page*6+display];
                const OvaServerStatus *server=&servers[i];
                if(!server->provider)continue;
                const SDL_Rect box=boxes[ROW_0+display];
                const int active=selected==i;
                if(active||focus==ROW_0+display||inside(box,pointerX,pointerY))
                    controlPlate(box,active,1,focus==ROW_0+display);
                const int y=box.y+9;
                char line[175];
                snprintf(line,sizeof(line),"%s%s",isFavorite(&state,i,addresses[i],server->port)?"* ":"",server->hostname);
                const joinPolicy_t policy=joinPolicy(state.provider,server);
                const SDL_Color ink=policy==NEED_QL?(SDL_Color){255,115,111,255}:
                    policy==USE_INCLUDED_OA?(SDL_Color){153,160,172,255}:(SDL_Color){244,244,246,255};
                rawText(smallFont,446,y,line,238,ink.r,ink.g,ink.b);
                if(server->state==OVA_SERVER_ONLINE) {
                    const char *map=serverMapLabel(server->map,line,sizeof(line));
                    rawText(smallFont,690,y,map,106,ink.r,ink.g,ink.b);
                    const char *mode=!strcmp(server->mode,"classic")?"Classic":
                                     !strcmp(server->mode,"vamp")?"Vamp":"Race";
                    snprintf(line,sizeof(line),"%s / %s",!strcmp(server->provider,"ql")?"QL":"OA",mode);
                    rawText(smallFont,801,y,line,87,ink.r,ink.g,ink.b);
                    snprintf(line,sizeof(line),"%d/%d",server->clients,server->max_clients);
                    rawText(smallFont,893,y,line,68,ink.r,ink.g,ink.b);
                    snprintf(line,sizeof(line),"%d ms",server->ping_ms);
                    rawText(smallFont,972,y,line,50,ink.r,ink.g,ink.b);
                } else text(smallFont,690,y,server->state==OVA_SERVER_PENDING?"Checking server":"No response",265,171,177,189);
            }
            button(boxes[FAVORITE],selected>=0&&selected<count&&isFavorite(&state,selected,addresses[selected],servers[selected].port)
                   ?"Unfavourite":"Favourite",0,selected>=0&&selected<count,focus==FAVORITE);
            char normalized[128];
            const OvaServerStatus *target=joinTarget(selected,direct,count,servers,addresses,normalized);
            const joinPolicy_t policy=joinPolicy(state.provider,target);
            if(policy==NEED_QL)
                text(smallFont,565,514,"Select Quake Live on Home to join this server.",lastPage?370:449,255,115,111);
            else if(policy==USE_INCLUDED_OA)
                text(smallFont,565,514,"This match will use OpenArena assets.",lastPage?370:449,180,188,200);
            else if(target && target->state==OVA_SERVER_ONLINE) {
                char detail[120];
                snprintf(detail,sizeof(detail),"%s   /   %s",target->map,target->pure?"Pure":"Open");
                rawText(smallFont,565,514,detail,lastPage?370:449,171,177,189);
            }
            if(lastPage) {
                button(boxes[PREV_PAGE],"<",0,page>0,focus==PREV_PAGE);
                button(boxes[NEXT_PAGE],">",0,page<lastPage,focus==NEXT_PAGE);
            }
            const int joinProvider=policy==USE_INCLUDED_OA?OA:state.provider;
            section(SERVER_COLUMN,548,"CONNECT  /  HOST OR HOST:PORT");
            button(boxes[JOIN],"Join server",2,policy!=NEED_QL&&!profileCopy.process&&
                assetsReady(joinProvider,oaReady,qlAssets,&qlWorker)&&
                ((selected>=0&&target&&target->state==OVA_SERVER_ONLINE)||
                 (selected<0&&normalized[0])),focus==JOIN);
            inputBox(boxes[DIRECT_IP],direct,"Direct address",focus==DIRECT_IP);
        }
        const int progressProvider=state.prepareQL?QL:OA;
        const int readyAssets=assetsReady(progressProvider,oaReady,qlAssets,&qlWorker);
        char phase[160];
        const int pending=progressProvider==QL&&install[0]&&(qlAssets==ASSETS_CHECK||qlAssets==ASSETS_BUILD);
        const int percent=readyAssets?100:pending&&qlWorker.total>0?SDL_min(99,100*qlWorker.done/qlWorker.total):0;
        const char *label=progressProvider==QL&&!install[0]?
            "base game installation missing. Use Detect or choose a folder.":
            assetPhase(progressProvider,oaReady,qlAssets,&qlWorker);
        label=tr(label);
        if(percent)snprintf(phase,sizeof(phase),"%s   %d%%",label,percent);
        else Q_strncpyz(phase,label,sizeof(phase));
        if(!updating && !strcmp(status,"Checking GitHub releases..."))status[0]=0;
        if(pending || checking) {
            fill((SDL_Rect){20,633,1020,3},40,43,50);
            const int length=pending&&percent?1020*percent/100:128;
            const int offset=pending&&percent?0:(int)(now%1800)*(1020-length)/1800;
            fill((SDL_Rect){20+offset,633,length,3},238,83,62);
        }
        text(smallFont,20,*status?639:652,phase,870,readyAssets?145:171,readyAssets?223:177,readyAssets?190:189);
        text(smallFont,20,664,status,870,statusKind<0?235:statusKind>0?160:205,
             statusKind<0?143:statusKind>0?223:204,statusKind<0?151:statusKind>0?177:214);
        if(!activity && editRequest<0 && !langOpen && !menuOpen && !running && !setupPopup && SDL_GetMouseFocus()==window)
            launcherHelp(tab,portable,setup,qlReady,now);
        else launcherHelp(-1,portable,setup,qlReady,now);
        if(editRequest<0 && !langOpen && !menuOpen && hover>=0 && now-rosterSince>=350 && now-rosterSince<8350)
            drawRoster(&servers[hover],&roster,rosterResult,rosterScroll,pointerX,pointerY);
        if(setup==SETUP_DONE)launcherMenu(menuOpen,menuRow,&state,loginMode);
        languageMenu(langOpen,langRow,state.language);
        drawActivity(activity,progress,now);
        SDL_RenderPresent(screen);
        if(editRequest>=0) {
            const char *pages[]={"player","hud","weapons","crosshair","effects","guide","preview","graphics","input","export","restore","config","autoexec","demos","symbols"};
            const char *preset="Custom";
            for(int k=0;k<7;k++)if(qualityId[k]==state.quality)preset=qualityLabels[k];
            const char *provider=state.provider==QL && qlReady && Sys_QLPathReadable(install) ? install : NULL;
            if(editRequest==EDIT_EXPORT&&!saveSettings(config,&state)){
                Q_strncpyz(status,"Could not save launcher settings.",sizeof(status));
                continue;
            }
            editorPage=editRequest;
            restoring=editRequest==EDIT_RESTORE;
            if(!profileCopy.process && !OVA_EditorStart(&editor,package,profileDirectory,
                gameProfileName(profileDirectory),pages[editRequest-EDIT_PLAYER],preset,rendererCvars[state.renderer],provider,provider?assetReceipt(qlAssets):NULL,languageCodes[uiLanguage]))
                Q_strncpyz(status,"Could not open the profile editor.",sizeof(status));
            continue;
        }
        SDL_Delay((SDL_GetWindowFlags(window)&SDL_WINDOW_MINIMIZED)?120:16);
    }
    OVA_RosterStop(rosterQuery);
    allowPlay();
    /* Persist the last edit even when a quit event followed it in this poll.
       Filtering stays in memory while typing. Never write during first setup. */
    if(setup==SETUP_DONE && (searchEdited || strcmp(state.serverSearch,queryDraft))) {
        Q_strncpyz(state.serverSearch,queryDraft,sizeof(state.serverSearch));
        saveSettings(config,&state);
    }
    if(running)closeChild(&child);
    OVA_QLWorkerCancel(&qlWorker);
    OVA_QLWorkerPoll(&qlWorker);
    OVA_QLWorkerCancel(&profileCopy);
    OVA_QLWorkerPoll(&profileCopy);
    OVA_MasterBrowserStop(master);
    SDL_StopTextInput();
    SDL_FreeSurface(textSource.source);
    SDL_FreeSurface(smallSource.source);
    SDL_FreeSurface(wordmark.source);
    SDL_FreeSurface(rocket.source);
    SDL_DestroyRenderer(screen);SDL_DestroyWindow(window);
    SDL_free(base);SDL_free(prefs);
#ifdef _WIN32
    if(SUCCEEDED(com))CoUninitialize();
#endif
    SDL_Quit();
    return result;
}
