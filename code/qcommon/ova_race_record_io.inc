/* Local Race capability cache and shared record-path validation.
 * No VFS/PK3/basepath fallback. Dedicated record I/O runs in the archive worker. */
#include <errno.h>
#ifdef _WIN32
#include <windows.h>
#include <io.h>
#include <fcntl.h>
#include <sys/stat.h>
#else
#include <unistd.h>
#include <fcntl.h>
#endif
/* General FS_CreatePath deliberately raises ERR_FATAL on mkdir failure.
 * A record-store permission/disk error must instead leave the server alive. */
static int OVA_RecordCreatePath(const char *filename) {
    char path[MAX_OSPATH],*p;
    Q_strncpyz(path,filename,sizeof(path));FS_ReplaceSeparators(path);
    p=strchr(path,PATH_SEP);if(p)p++;
    for(;p && *p;p++)if(*p==PATH_SEP) {
        *p=0;if(!Sys_Mkdir(path))return 0;*p=PATH_SEP;
    }
    return 1;
}
qboolean OVA_FS_ValidRecordPath(const char *path) {
    int i,n;
    if(!path || (strncmp(path,"race-records/",13) && strncmp(path,"race-cache/",11)))return qfalse;
    n=(int)strlen(path);
    if(n<18 || n>220 || strstr(path,"..") || strstr(path,"//"))return qfalse;
    for(i=0;i<n;i++)if(!((path[i]>='a' && path[i]<='z') ||
        (path[i]>='0' && path[i]<='9') || path[i]=='/' || path[i]=='-' ||
        path[i]=='_' || path[i]=='.'))return qfalse;
    return !strcmp(path+n-4,".rec") || !strcmp(path+n-4,".bak");
}
int OVA_FS_RecordRead(const char *path,void *buffer,int capacity) {
    FILE *f;long size;int got;
    if(!OVA_FS_ValidRecordPath(path) || !buffer || capacity<1 || capacity>4096 ||
       strlen(fs_homepath->string)+strlen(fs_gamedir)+strlen(path)+3>=MAX_OSPATH)return -1;
    f=Sys_FOpen(FS_BuildOSPath(fs_homepath->string,fs_gamedir,path),"rb");
    if(!f)return 0;
    if(fseek(f,0,SEEK_END) || (size=ftell(f))<1 || size>capacity || fseek(f,0,SEEK_SET)) {
        fclose(f);return -1;
    }
    got=(int)fread(buffer,1,size,f);fclose(f);
    return got==size?got:-1;
}
int OVA_FS_RecordWrite(const char *path,const void *buffer,int size) {
    char dest[MAX_OSPATH],tmp[MAX_OSPATH];FILE *f;int ok;
    if(!OVA_FS_ValidRecordPath(path) || !buffer || size<1 || size>4096)return 0;
    if(strlen(fs_homepath->string)+strlen(fs_gamedir)+strlen(path)+3>=sizeof(dest))return 0;
    Q_strncpyz(dest,FS_BuildOSPath(fs_homepath->string,fs_gamedir,path),sizeof(dest));
    if(strlen(dest)+5>=sizeof(tmp))return 0;
    Com_sprintf(tmp,sizeof(tmp),"%s.tmp",dest);
    if(!OVA_RecordCreatePath(tmp))return 0;
    f=Sys_FOpen(tmp,"wb");if(!f)return 0;
    ok=fwrite(buffer,1,size,f)==(size_t)size && fflush(f)==0;
#ifdef _WIN32
    if(ok)ok=_commit(_fileno(f))==0;
#else
    if(ok)ok=fsync(fileno(f))==0;
#endif
    if(fclose(f))ok=0;
    if(!ok){remove(tmp);return 0;}
#ifdef _WIN32
    ok=MoveFileExA(tmp,dest,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
    ok=rename(tmp,dest)==0;
    if(ok) {
        char parent[MAX_OSPATH],*slash;int dir;
        Q_strncpyz(parent,tmp,sizeof(parent));slash=strrchr(parent,'/');
        if(slash){*slash=0;dir=open(parent,O_RDONLY|O_DIRECTORY);if(dir>=0){ok=fsync(dir)==0;close(dir);}else ok=0;}
    }
#endif
    if(!ok)remove(tmp);
    return ok;
}
