/* Cache identity follows the same VFS precedence/pure rules as BSP loading.
 * Use the regular PK3 checksum, not the session-seeded pure checksum. Loose
 * development maps deliberately retain only the existing in-memory cache. */
int OVA_FS_RaceCacheKey(const char *filename,int *checksum) {
    searchpath_t *search;fileInPack_t *file;long hash;int i,n;FILE *loose;
    if(!fs_searchpaths || !filename || !checksum)return 0;
    n=(int)strlen(filename);
    if(n<10 || n>=MAX_QPATH || strncmp(filename,"maps/",5) ||
       Q_stricmp(filename+n-4,".bsp") || strstr(filename,".."))return 0;
    for(i=0;i<n;i++)if(!((filename[i]>='a' && filename[i]<='z') ||
        (filename[i]>='A' && filename[i]<='Z') ||
        (filename[i]>='0' && filename[i]<='9') || filename[i]=='/' ||
        filename[i]=='_' || filename[i]=='-' || filename[i]=='.'))return 0;
    for(search=fs_searchpaths;search;search=search->next) {
        if(search->pack) {
            if(!FS_PakIsPure(search->pack))continue;
            hash=FS_HashFileName(filename,search->pack->hashSize);
            for(file=search->pack->hashTable[hash];file;file=file->next)
                if(!FS_FilenameCompare(file->name,filename)) {
                    *checksum=search->pack->checksum;return 1;
                }
        } else if(search->dir && !fs_numServerPaks) {
            loose=Sys_FOpen(FS_BuildOSPath(search->dir->path,search->dir->gamedir,filename),"rb");
            if(loose){fclose(loose);return 0;}
        }
    }
    return 0;
}
/* UI imports may access capability-cache files only, never player records. */
int OVA_FS_RaceCacheRead(const char *path,void *buffer,int capacity) {
    if(!path || strncmp(path,"race-cache/",11))return -1;
    return OVA_FS_RecordRead(path,buffer,capacity);
}
int OVA_FS_RaceCacheWrite(const char *path,const void *buffer,int size) {
    if(!path || strncmp(path,"race-cache/",11))return 0;
    return OVA_FS_RecordWrite(path,buffer,size);
}
