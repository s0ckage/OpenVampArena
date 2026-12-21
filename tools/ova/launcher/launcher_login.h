/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Per-user, opt-in login actions. No service or elevated rights. */
#ifndef LAUNCHER_LOGIN_H
#define LAUNCHER_LOGIN_H
#ifdef _WIN32
#include <wchar.h>

#define LAUNCH_RUN_KEY L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"
static HANDLE launcherUpdateReady;
static int launcherCommand(wchar_t *out, int mode, int portable) {
    wchar_t path[1024];
    DWORD size=GetModuleFileNameW(NULL,path,1024);
    if(!size || size>=1024)return 0;
    int n=swprintf(out,1100,L"\"%ls\" %ls%ls",path,
                   mode==2?L"--login-steam":L"--login-windows",portable?L" --portable":L"");
    return n>0 && n<1100;
}
static int launcherLoginMode(int portable) {
    wchar_t command[1100], expected[1100];
    DWORD size=sizeof(command);
    if(RegGetValueW(HKEY_CURRENT_USER,LAUNCH_RUN_KEY,LAUNCH_APP,RRF_RT_REG_SZ,NULL,command,&size)!=ERROR_SUCCESS)return 0;
    for(int i=1;i<=2;i++)
        if(launcherCommand(expected,i,portable) && !_wcsicmp(command,expected))return i;
    return 0;
}
static int launcherSetLogin(int mode,int portable) {
    HKEY key;
    wchar_t command[1100];
    if(mode && (!launcherCommand(command,mode,portable) || wcslen(command)>=260))return 0;
    if(RegCreateKeyExW(HKEY_CURRENT_USER,LAUNCH_RUN_KEY,0,NULL,0,KEY_SET_VALUE,NULL,&key,NULL)!=ERROR_SUCCESS)return 0;
    LONG rc=mode?RegSetValueExW(key,LAUNCH_APP,0,REG_SZ,(const BYTE*)command,(DWORD)((wcslen(command)+1)*sizeof(wchar_t)))
                :RegDeleteValueW(key,LAUNCH_APP);
    RegCloseKey(key);
    return rc==ERROR_SUCCESS || (!mode && rc==ERROR_FILE_NOT_FOUND);
}
static int launcherSteamRunning(void) {
    DWORD pid=0,size=sizeof(pid);
    if(RegGetValueW(HKEY_CURRENT_USER,L"Software\\Valve\\Steam\\ActiveProcess",L"pid",RRF_RT_REG_DWORD,NULL,&pid,&size)!=ERROR_SUCCESS || !pid)return 0;
    HANDLE steam=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!steam)return 0;
    wchar_t file[1024];
    size=1024;
    int ok=QueryFullProcessImageNameW(steam,0,file,&size) && size>10 && !_wcsicmp(file+size-10,L"\\steam.exe");
    CloseHandle(steam);
    return ok;
}
static int launcherLogin(int steam, int portable) {
    /* Wait only at login, with a registry notification instead of polling Steam. */
    if(steam){
        HKEY valve,run;
        if(RegOpenKeyExW(HKEY_CURRENT_USER,L"Software\\Valve",0,KEY_NOTIFY,&valve)!=ERROR_SUCCESS)return 0;
        if(RegOpenKeyExW(HKEY_CURRENT_USER,LAUNCH_RUN_KEY,0,KEY_NOTIFY,&run)!=ERROR_SUCCESS){
            RegCloseKey(valve);return 0;
        }
        HANDLE events[2]={CreateEventW(NULL,FALSE,FALSE,NULL),CreateEventW(NULL,FALSE,FALSE,NULL)};
        DWORD wake=2;
        while(events[0] && events[1]){
            if(wake!=1 && RegNotifyChangeKeyValue(valve,TRUE,REG_NOTIFY_CHANGE_LAST_SET|REG_NOTIFY_CHANGE_NAME,events[0],TRUE)!=ERROR_SUCCESS)break;
            if(wake!=0 && RegNotifyChangeKeyValue(run,FALSE,REG_NOTIFY_CHANGE_LAST_SET,events[1],TRUE)!=ERROR_SUCCESS)break;
            if(launcherLoginMode(portable)!=2 || launcherSteamRunning())break;
            wake=WaitForMultipleObjects(2,events,FALSE,INFINITE);
            if(wake>1)break;
        }
        RegCloseKey(valve);RegCloseKey(run);
        for(int i=0;i<2;i++)if(events[i])CloseHandle(events[i]);
        if(!launcherSteamRunning())return 0;
    }
    return launcherLoginMode(portable)==(steam?2:1);
}
static int launcherSession(int login) {
    HANDLE opened=CreateMutexW(NULL,FALSE,L"Local\\" LAUNCH_APP L".Launcher");
    if(login && opened && GetLastError()==ERROR_ALREADY_EXISTS){CloseHandle(opened);return 0;}
    wchar_t name[96];
    swprintf(name,96,L"Local\\%ls.Update.%lu",LAUNCH_APP,(unsigned long)GetCurrentProcessId());
    launcherUpdateReady=CreateEventW(NULL,TRUE,FALSE,name);
    return 1;
}
static int launcherShouldExit(void) {
    return launcherUpdateReady && WaitForSingleObject(launcherUpdateReady,0)==WAIT_OBJECT_0;
}
#endif
#endif
