/* Optional server-side DB-IP country table.  No IP is ever sent to clients.
 * Fixed records permit bounded binary search without loading the database into
 * QVM memory. Missing, stale, IPv6 or malformed input deliberately yields XX. */
#define OVA097_GEO_HEADER 16
#define OVA097_GEO_RECORD 12
static int ova097GeoState,ova097GeoCount;
static unsigned int OVA097_GeoU32(const unsigned char *p) {
    return (unsigned int)p[0]|((unsigned int)p[1]<<8)|((unsigned int)p[2]<<16)|((unsigned int)p[3]<<24);
}
static int OVA097_GeoOpen(fileHandle_t *file) {
    unsigned char header[OVA097_GEO_HEADER];int size;
    *file=0;size=trap_FS_FOpenFile("geoip/ova_ipv4.bin",file,FS_READ);
    if(!*file)return 0;
    if(size<OVA097_GEO_HEADER){trap_FS_FCloseFile(*file);*file=0;return 0;}
    trap_FS_Read(header,sizeof(header),*file);
    if(Q_strncmp((const char *)header,"OVA97GEO",8)||OVA097_GeoU32(header+8)!=1){trap_FS_FCloseFile(*file);*file=0;return 0;}
    ova097GeoCount=(int)OVA097_GeoU32(header+12);
    if(ova097GeoCount<1||(size-OVA097_GEO_HEADER)%OVA097_GEO_RECORD || ova097GeoCount!=(size-OVA097_GEO_HEADER)/OVA097_GEO_RECORD){trap_FS_FCloseFile(*file);*file=0;return 0;}
    return 1;
}
static int OVA097_ParseIpv4(const char *text,unsigned int *address) {
    unsigned int value=0,part=0;int section=0,digits=0;
    if(!text||!address||!Q_stricmp(text,"localhost"))return 0;
    while(*text&&*text!=':') {
        if(*text>='0'&&*text<='9'){part=part*10+(unsigned int)(*text-'0');if(part>255||++digits>3)return 0;}
        else if(*text=='.'&&digits&&section<3){value=(value<<8)|part;part=0;digits=0;section++;}
        else return 0;text++;
    }
    if(section!=3||!digits)return 0;*address=(value<<8)|part;return 1;
}
static void OVA097_GeoCountry(const char *ip,char out[3]) {
    fileHandle_t file=0;unsigned char row[OVA097_GEO_RECORD];unsigned int address,start,end;
    int low=0,high,mid;out[0]='X';out[1]='X';out[2]=0;
    if (ip && !Q_stricmp(ip, "localhost")) {
        char region[8];
        trap_Cvar_VariableStringBuffer("ova_localHostCountry", region, sizeof(region));
        if (strlen(region)==2 && OVA097_CountrySupported(region)) Q_strncpyz(out,region,3);
        return;
    }
    if(!OVA097_ParseIpv4(ip,&address))return;
    if(ova097GeoState<0)return;
    if(!OVA097_GeoOpen(&file)){ova097GeoState=-1;return;}
    high=ova097GeoCount-1;
    while(low<=high){
        mid=low+(high-low)/2;
        if(trap_FS_Seek(file,OVA097_GEO_HEADER+(long)mid*OVA097_GEO_RECORD,FS_SEEK_SET)<0)break;
        trap_FS_Read(row,sizeof(row),file);
        start=OVA097_GeoU32(row);end=OVA097_GeoU32(row+4);
        if(address<start)high=mid-1;else if(address>end)low=mid+1;
        else {out[0]=(char)row[8];out[1]=(char)row[9];if(!OVA097_CountrySupported(out)){out[0]='X';out[1]='X';}break;}
    }
    trap_FS_FCloseFile(file);
}
static void OVA097_AnnounceConnection(gentity_t *ent) {
    const char *country;
    if(!ent||!ent->client)return;
    country=Q_stricmp(ent->client->pers.ovaGeoCountry,"XX")?ent->client->pers.ovaGeoCountry:"Unknown";
    if (trap_Cvar_VariableIntegerValue("dedicated"))
        G_Printf("%s^7 connected (%s)\n",ent->client->pers.ovaPlainName,country);
    G_SendAdmissionNotice(va("printChat \"%s^7 connected (%s)\n\"",ent->client->pers.ovaPlainName,country));
}
