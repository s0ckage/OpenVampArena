/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET QuerySocket;
#define INVALID_QUERY_SOCKET INVALID_SOCKET
#define CLOSE_QUERY_SOCKET closesocket
#else
#include <arpa/inet.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int QuerySocket;
#define INVALID_QUERY_SOCKET (-1)
#define CLOSE_QUERY_SOCKET close
#endif
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "server_browser.h"

#define QUERY_TIMEOUT_MS 1200u
#define QUERY_POLL_MS 25u
#define MAX_INFO_DATAGRAM 1400

void OVA_ServerDisplayName(char *out,unsigned capacity,const char *value)
{
    unsigned used=0;
    for (unsigned i=0;value[i] && used+1<capacity;i++) {
        const unsigned char c=(unsigned char)value[i];
        if (c=='^' && value[i+1]>='0' && value[i+1]<='9') {
            i++;
            continue;
        }
        if (c<32 || c==127) continue;
        out[used++]=(char)c;
    }
    out[used]=0;
}

struct OvaRosterQuery {
    SDL_mutex *lock;
    SDL_Thread *worker;
    SDL_atomic_t cancel;
    int result;
    unsigned short port;
    char address[48];
    OvaServerRoster roster;
};

static int rosterNumber(char **cursor,int minimum,int maximum,int *out)
{
    char *end;
    long value;
    if (**cursor==' ') ++*cursor;
    if (**cursor!='-' && (**cursor<'0' || **cursor>'9')) return 0;
    value=strtol(*cursor,&end,10);
    if (value<minimum || value>maximum || (*end!=' ' && *end)) return 0;
    *out=(int)value;
    *cursor=end;
    return 1;
}

static int readRosterPage(char *packet,const char *challenge,int first,OvaServerRoster *roster,int *next)
{
    static const char extended[]="\xff\xff\xff\xffovaRosterResponse\n";
    static const char legacy[]="\xff\xff\xff\xffstatusResponse\n";
    int detailed=0, previous=first-1;
    char *header,*lines;

    if (!strncmp(packet,extended,sizeof(extended)-1)) {
        detailed=1;
        header=packet+sizeof(extended)-1;
    } else if (!first && !strncmp(packet,legacy,sizeof(legacy)-1)) {
        header=packet+sizeof(legacy)-1;
    } else return 0;
    lines=strchr(header,'\n');
    if (!lines) return 0;
    *lines++=0;
    *next=-1;
    if (detailed) {
        const size_t n=strlen(challenge);
        int page;
        if (strncmp(header,challenge,n) || header[n]!=' ') return 0;
        header+=n;
        if (!rosterNumber(&header,0,OVA_ROSTER_CAPACITY-1,&page) || page!=first ||
            !rosterNumber(&header,-1,OVA_ROSTER_CAPACITY-1,next) || (*next!=-1 && *next<=first) ||
            !rosterNumber(&header,0,2,&roster->phase) ||
            !rosterNumber(&header,0,8640000,&roster->seconds) || *header) return 0;
    } else {
        const char *key="\\challenge\\";
        const char *echo=strstr(header,key);
        const size_t n=strlen(challenge);
        if (!echo) return 0;
        echo+=strlen(key);
        if (strncmp(echo,challenge,n) || (echo[n] && echo[n]!='\\')) return 0;
    }
    while (*lines && roster->count<OVA_ROSTER_CAPACITY) {
        OvaServerPlayer player={0};
        char *cursor=lines,*end=strchr(lines,'\n'),*quote;
        int field=-1;
        if (!end) return 0;
        *end=0;
        lines=end+1;
        player.team=player.frags=player.deaths=player.seconds=-1;
        if (detailed) {
            if (!rosterNumber(&cursor,first,OVA_ROSTER_CAPACITY-1,&field) || field<=previous ||
                (*next>=0 && field>=*next) || !rosterNumber(&cursor,0,3,&player.team)) return 0;
            previous=field;
        }
        if (!rosterNumber(&cursor,-1000000,1000000,&player.score)) return 0;
        if (detailed) {
            if (!rosterNumber(&cursor,-1,1000000,&player.frags) ||
                !rosterNumber(&cursor,0,1000000,&player.deaths) ||
                !rosterNumber(&cursor,0,8640000,&player.seconds)) return 0;
        } else if (!rosterNumber(&cursor,-1,9999,&field)) return 0;
        if (cursor[0]!=' ' || cursor[1]!='"') return 0;
        cursor+=2;
        quote=strrchr(cursor,'"');
        if (!quote || quote[1]) return 0;
        *quote=0;
        OVA_ServerDisplayName(player.name,sizeof(player.name),cursor);
        roster->players[roster->count++]=player;
    }
    return 1;
}

static int rosterWorker(void *opaque)
{
    OvaRosterQuery *query=opaque;
    QuerySocket sock=INVALID_QUERY_SOCKET;
    struct sockaddr_in peer={0};
    OvaServerRoster result={.phase=-1,.seconds=-1};
    int outcome=-1,first=0;
    #ifdef _WIN32
    WSADATA winsock;
    int ready=WSAStartup(MAKEWORD(2,2),&winsock)==0;
    if (!ready) goto done;
    #endif
    peer.sin_family=AF_INET;
    peer.sin_port=htons(query->port);
    if (inet_pton(AF_INET,query->address,&peer.sin_addr)!=1) goto done;
    sock=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    if (sock==INVALID_QUERY_SOCKET) goto done;
    #ifndef _WIN32
    if (sock>=FD_SETSIZE) goto done;
    #endif
    if (connect(sock,(const struct sockaddr *)&peer,sizeof(peer))!=0) goto done;
    for (int page=0; page<9 && first>=0 && !SDL_AtomicGet(&query->cancel);page++) {
        char request[104],challenge[42],packet[MAX_INFO_DATAGRAM+1];
        int next=-1,received,accepted=0;
        Uint32 started=SDL_GetTicks();
        snprintf(challenge,sizeof(challenge),"ova-roster-%llx-%d",(unsigned long long)SDL_GetPerformanceCounter(),page);
        snprintf(request,sizeof(request),"\xff\xff\xff\xffgetstatus %s ovaRoster1 %d",challenge,first);
        if (send(sock,request,(int)strlen(request),0)<0) break;
        while (!SDL_AtomicGet(&query->cancel) && SDL_GetTicks()-started<QUERY_TIMEOUT_MS) {
            fd_set reads;
            struct timeval delay={0,QUERY_POLL_MS*1000};
            FD_ZERO(&reads);
            FD_SET(sock,&reads);
            #ifdef _WIN32
            if (select(0,&reads,NULL,NULL,&delay)<=0) continue;
            #else
            if (select(sock+1,&reads,NULL,NULL,&delay)<=0) continue;
            #endif
            received=(int)recv(sock,packet,sizeof(packet),0);
            if (received<1 || received>MAX_INFO_DATAGRAM) continue;
            if (packet[received-1]==0)received--;
            if (memchr(packet,0,(size_t)received))continue;
            packet[received]=0;
            OvaServerRoster trial=result;
            if (!readRosterPage(packet,challenge,first,&trial,&next)) continue;
            result=trial;
            accepted=1;
            break;
        }
        if (!accepted)break;
        first=next;
        if (first<0)outcome=1;
    }
done:
    if (sock!=INVALID_QUERY_SOCKET)CLOSE_QUERY_SOCKET(sock);
    #ifdef _WIN32
    if (ready)WSACleanup();
    #endif
    SDL_LockMutex(query->lock);
    query->roster=result;
    query->result=outcome;
    SDL_UnlockMutex(query->lock);
    return 0;
}

OvaRosterQuery *OVA_RosterStart(const char *address,unsigned short port)
{
    OvaRosterQuery *query=calloc(1,sizeof(*query));
    if (!query)return NULL;
    snprintf(query->address,sizeof(query->address),"%s",address);
    query->port=port;
    query->lock=SDL_CreateMutex();
    if (query->lock)query->worker=SDL_CreateThread(rosterWorker,"OVA player roster",query);
    if (!query->worker) {
        OVA_RosterStop(query);
        return NULL;
    }
    return query;
}

int OVA_RosterSnapshot(OvaRosterQuery *query,OvaServerRoster *out)
{
    int result;
    if (!query)return -1;
    SDL_LockMutex(query->lock);
    result=query->result;
    if (result>0)*out=query->roster;
    SDL_UnlockMutex(query->lock);
    return result;
}

void OVA_RosterStop(OvaRosterQuery *query)
{
    if (!query)return;
    SDL_AtomicSet(&query->cancel,1);
    if (query->worker)SDL_WaitThread(query->worker,NULL);
    if (query->lock)SDL_DestroyMutex(query->lock);
    free(query);
}
