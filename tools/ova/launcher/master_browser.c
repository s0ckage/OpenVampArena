/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET MasterSocket;
#define MASTER_INVALID INVALID_SOCKET
#define MASTER_CLOSE closesocket
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int MasterSocket;
#define MASTER_INVALID (-1)
#define MASTER_CLOSE close
#endif
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "master_browser.h"

/* Same public, gametype-aware directories as the game browser. */
#define DEFAULT_MASTER_HOST "directory.ioquake3.org"
#define ALTERNATE_MASTER_HOST "master.maverickservers.com"
#define DEFAULT_MASTER_PORT 27950
#define DEFAULT_MASTER_PROTOCOL 68
#define MASTER_WAIT_MS 1200u
#define PROBE_WAIT_MS 950u
#define DISCOVERY_WAIT_MS 3500u
#define PACKET_SIZE 1400
#define MAX_CANDIDATES 64

typedef struct {
    struct sockaddr_in endpoint;
    char challenge[40];
    Uint32 sent;
    int answered;
} Candidate;

struct OvaMasterBrowser {
    SDL_mutex *lock;
    SDL_atomic_t canceled, refs;
    unsigned short port;
    int protocol, complete;
    Uint32 started;
    char host[254];
    OvaMasterResult result;
};

/* A stuck OS DNS lookup cannot accumulate detached query workers on refresh. */
static SDL_atomic_t worker_active;

static void release(OvaMasterBrowser *browser)
{
    if (SDL_AtomicDecRef(&browser->refs)) {
        SDL_DestroyMutex(browser->lock);
        free(browser);
    }
}

static int is_public(const unsigned char *ip)
{
    return ip[0]!=0 && ip[0]!=10 && ip[0]!=127 && ip[0]<224 &&
           !(ip[0]==100 && ip[1]>=64 && ip[1]<=127) &&
           !(ip[0]==169 && ip[1]==254) &&
           !(ip[0]==172 && ip[1]>=16 && ip[1]<=31) &&
           !(ip[0]==192 && (ip[1]==168 || ip[1]==0 ||
                           (ip[1]==88 && ip[2]==99))) &&
           !(ip[0]==198 && (ip[1]==18 || ip[1]==19 || (ip[1]==51 && ip[2]==100))) &&
           !(ip[0]==203 && ip[1]==0 && ip[2]==113);
}

static int same_endpoint(const struct sockaddr_in *a, const struct sockaddr_in *b)
{
    return a->sin_family==AF_INET && b->sin_family==AF_INET &&
           a->sin_addr.s_addr==b->sin_addr.s_addr && a->sin_port==b->sin_port;
}

static void consume_directory(const unsigned char *bytes, size_t size, Candidate *candidates,
                              unsigned *count, int *received)
{
    static const unsigned char prefix[]="\xff\xff\xff\xffgetserversResponse";
    size_t cursor=sizeof(prefix)-1;
    size_t start=cursor;
    if (size<=cursor || memcmp(bytes,prefix,cursor)) return;
    /* Validate the entire datagram before storing any endpoints. */
    while (cursor<size) {
        size_t remaining=size-cursor;
        /* dpmaster pads EOT to a seven-byte record. */
        if (remaining>=4 && remaining<=7 && !memcmp(bytes+cursor,"\\EOT",4) &&
            !memcmp(bytes+cursor+4,"\0\0\0",remaining-4)) break;
        if (remaining<7 || bytes[cursor]!='\\') return;
        cursor+=7;
    }
    *received=1;
    for (size_t offset=start; offset<cursor && *count<MAX_CANDIDATES; offset+=7) {
        const unsigned char *ip=bytes+offset+1;
        const unsigned char *port=ip+4;
        struct sockaddr_in address={0};
        unsigned index;
        if (!is_public(ip) || !(port[0] || port[1])) continue;
        address.sin_family=AF_INET;
        memcpy(&address.sin_addr.s_addr,ip,4);
        memcpy(&address.sin_port,port,2);
        for (index=0; index<*count; ++index)
            if (same_endpoint(&address,&candidates[index].endpoint)) break;
        if (index==*count) candidates[(*count)++].endpoint=address;
    }
}

static int decimal(const char *in, int maximum)
{
    int value=0;
    if (!*in) return -1;
    for (; *in; ++in) {
        if (*in<'0' || *in>'9') return -1;
        value=value*10+(*in-'0');
        if (value>maximum) return -1;
    }
    return value;
}

static int verify_game_info(char *packet, size_t len, const Candidate *candidate,
                            int protocol, OvaMasterServer *server)
{
    static const unsigned char prefix[]="\xff\xff\xff\xffinfoResponse\n";
    char *field, *values[10]={0};
    static const char *keys[]={"challenge","game","ova_assets","ova_mode","protocol",
                               "hostname","mapname","clients","sv_maxclients","pure"};
    if (len<=sizeof(prefix)-1 || memcmp(packet,prefix,sizeof(prefix)-1)) return 0;
    if (packet[len-1]==0) --len;
    if (memchr(packet+sizeof(prefix)-1,0,len-(sizeof(prefix)-1))) return 0;
    packet[len]=0;
    field=packet+sizeof(prefix)-1;
    if (*field++!='\\') return 0;
    while (field) {
        char *key=field, *value;
        char *end=strchr(key,'\\');
        if (!end || end==key) return 0;
        *end=0;
        value=end+1;
        field=strchr(value,'\\');
        if (field) *field++=0;
        for (unsigned i=0; i<sizeof(keys)/sizeof(keys[0]); ++i) {
            if (strcmp(key,keys[i])) continue;
            if (values[i] || !*value) return 0;
            values[i]=value;
            break;
        }
    }
    for (unsigned i=0; i<sizeof(values)/sizeof(values[0]); ++i)
        if (!values[i]) return 0;
    if (strcmp(values[0],candidate->challenge) || strcmp(values[1],"openvamparena") ||
        (strcmp(values[2],"oa") && strcmp(values[2],"ql")) ||
        (strcmp(values[3],"vamp") && strcmp(values[3],"classic") && strcmp(values[3],"race")) ||
        decimal(values[4],999)!=protocol) return 0;
    for (const char *c=values[6]; *c; ++c)
        if (!((*c>='a' && *c<='z') || (*c>='A' && *c<='Z') ||
              (*c>='0' && *c<='9') || *c=='.' || *c=='_' || *c=='-')) return 0;
    if (strlen(values[6])>=sizeof(server->status.map)) return 0;
    server->status.clients=decimal(values[7],1024);
    server->status.max_clients=decimal(values[8],1024);
    server->status.pure=decimal(values[9],1);
    if (server->status.clients<0 || server->status.max_clients<1 ||
        server->status.clients>server->status.max_clients || server->status.pure<0) return 0;
    if (!inet_ntop(AF_INET,&candidate->endpoint.sin_addr,server->address,sizeof(server->address))) return 0;
    memcpy(server->provider,values[2],3);
    memcpy(server->mode,values[3],strlen(values[3])+1);
    memcpy(server->status.map,values[6],strlen(values[6])+1);
    server->status.provider=!strcmp(server->provider,"oa") ? "oa" : "ql";
    server->status.mode=!strcmp(server->mode,"vamp") ? "vamp" :
                        !strcmp(server->mode,"classic") ? "classic" : "race";
    OVA_ServerDisplayName(server->status.hostname,sizeof(server->status.hostname),values[5]);
    server->status.port=ntohs(candidate->endpoint.sin_port);
    server->status.ping_ms=(int)(SDL_GetTicks()-candidate->sent);
    server->status.state=OVA_SERVER_ONLINE;
    return 1;
}

static int receive(MasterSocket fd, char *packet, struct sockaddr_in *source)
{
    fd_set reads;
    struct timeval timeout={0,25000};
#ifdef _WIN32
    const int nfds=0;
    int length=sizeof(*source);
#else
    const int nfds=fd+1;
    socklen_t length=sizeof(*source);
#endif
    FD_ZERO(&reads);
    FD_SET(fd,&reads);
    if (select(nfds,&reads,NULL,NULL,&timeout)<=0) return 0;
    return (int)recvfrom(fd,packet,PACKET_SIZE+1,0,(struct sockaddr *)source,&length);
}

static int run(void *opaque)
{
    OvaMasterBrowser *browser=opaque;
    MasterSocket fd=MASTER_INVALID;
    struct addrinfo hints={0}, *resolved=NULL;
    struct sockaddr_in directories[2]={{0}};
    const char *hosts[2]={browser->host,ALTERNATE_MASTER_HOST};
    const int modes[2]={2,8}; /* race, elimination */
    unsigned active=0;
    Candidate candidates[MAX_CANDIDATES]={0};
    OvaMasterResult result={0};
    char packet[PACKET_SIZE+1];
    Uint32 start;
    unsigned count=0, pending;
#ifdef _WIN32
    WSADATA winsock;
    int winsock_ready=WSAStartup(MAKEWORD(2,2),&winsock)==0;
    if (!winsock_ready) goto finished;
#endif
    hints.ai_family=AF_INET;
    hints.ai_socktype=SOCK_DGRAM;
    fd=socket(AF_INET,SOCK_DGRAM,0);
    if (fd==MASTER_INVALID) goto finished;
#ifndef _WIN32
    if (fd>=FD_SETSIZE) goto finished;
#endif
    for (unsigned h=0; h<2; ++h) {
        if (h && strcmp(browser->host,DEFAULT_MASTER_HOST)) break;
        if (SDL_AtomicGet(&browser->canceled)) goto finished;
        if (getaddrinfo(hosts[h],NULL,&hints,&resolved)!=0) {
            resolved=NULL;
            continue;
        }
        if (resolved && resolved->ai_addrlen>=sizeof(directories[0])) {
            struct sockaddr_in *master=&directories[active++];
            memcpy(master,resolved->ai_addr,sizeof(*master));
            master->sin_port=htons(browser->port);
            for (unsigned m=0;m<2;m++) {
                int length=snprintf(packet,sizeof(packet),"\xff\xff\xff\xffgetservers %d empty full gametype=%d",
                                    browser->protocol,modes[m]);
                sendto(fd,packet,length,0,(const struct sockaddr *)master,sizeof(*master));
            }
        }
        if (resolved) freeaddrinfo(resolved);
        resolved=NULL;
    }
    if (!active) goto finished;
    start=SDL_GetTicks();
    /* Each directory returns a separate EOT for each mode. Do not treat
     * the first terminator as the end of all outstanding requests. */
    while (!SDL_AtomicGet(&browser->canceled) && SDL_GetTicks()-start<MASTER_WAIT_MS &&
           count<MAX_CANDIDATES) {
        struct sockaddr_in source={0};
        int length=receive(fd,packet,&source);
        if (length<=0 || length>PACKET_SIZE) continue;
        for (unsigned h=0; h<active; ++h) {
            if (!same_endpoint(&source,&directories[h])) continue;
            consume_directory((unsigned char *)packet,(size_t)length,candidates,&count,
                              &result.received_directory);
            break;
        }
    }
    if (SDL_AtomicGet(&browser->canceled)) goto finished;
    for (unsigned i=0; i<count; ++i) {
        Candidate *candidate=&candidates[i];
        int length;
        snprintf(candidate->challenge,sizeof(candidate->challenge),"ovam%llx-%u",
                 (unsigned long long)SDL_GetPerformanceCounter(),i);
        length=snprintf(packet,sizeof(packet),"\xff\xff\xff\xffgetinfo %s",candidate->challenge);
        candidate->sent=SDL_GetTicks();
        sendto(fd,packet,length,0,(const struct sockaddr *)&candidate->endpoint,sizeof(candidate->endpoint));
    }
    start=SDL_GetTicks();
    pending=count;
    while (pending && result.count<OVA_MASTER_SERVER_COUNT && !SDL_AtomicGet(&browser->canceled) &&
           SDL_GetTicks()-start<PROBE_WAIT_MS) {
        struct sockaddr_in source={0};
        int length=receive(fd,packet,&source);
        if (length<=0 || length>PACKET_SIZE) continue;
        for (unsigned i=0; i<count; ++i) {
            Candidate *candidate=&candidates[i];
            if (candidate->answered || !same_endpoint(&source,&candidate->endpoint)) continue;
            if (verify_game_info(packet,(size_t)length,candidate,browser->protocol,&result.servers[result.count])) {
                candidate->answered=1;
                --pending;
                ++result.count;
            }
            break;
        }
    }
finished:
    if (resolved) freeaddrinfo(resolved);
    if (fd!=MASTER_INVALID) MASTER_CLOSE(fd);
#ifdef _WIN32
    if (winsock_ready) WSACleanup();
#endif
    SDL_LockMutex(browser->lock);
    if (!SDL_AtomicGet(&browser->canceled)) browser->result=result;
    SDL_AtomicSet(&worker_active,0);
    browser->complete=1;
    SDL_UnlockMutex(browser->lock);
    release(browser);
    return 0;
}

OvaMasterBrowser *OVA_MasterBrowserStart(const char *master, unsigned short port, int protocol)
{
    OvaMasterBrowser *browser;
    SDL_Thread *thread;
    if (!master || !*master) master=DEFAULT_MASTER_HOST;
    if (!protocol) protocol=DEFAULT_MASTER_PROTOCOL;
    if (strlen(master)>=sizeof(browser->host) || protocol<1 || protocol>999 ||
        !SDL_AtomicCAS(&worker_active,0,1)) return NULL;
    browser=calloc(1,sizeof(*browser));
    if (browser) {
        browser->lock=SDL_CreateMutex();
        if (browser->lock) {
            memcpy(browser->host,master,strlen(master)+1);
            browser->port=port ? port : DEFAULT_MASTER_PORT;
            browser->protocol=protocol;
            browser->started=SDL_GetTicks();
            SDL_AtomicSet(&browser->refs,2);
            thread=SDL_CreateThread(run,"OVA master status",browser);
            if (thread) {
                SDL_DetachThread(thread);
                return browser;
            }
            SDL_DestroyMutex(browser->lock);
        }
        free(browser);
    }
    SDL_AtomicSet(&worker_active,0);
    return NULL;
}

int OVA_MasterBrowserSnapshot(OvaMasterBrowser *browser, OvaMasterResult *out)
{
    int complete;
    if (!browser || !out) return 0;
    SDL_LockMutex(browser->lock);
    if (!browser->complete && SDL_GetTicks()-browser->started>=DISCOVERY_WAIT_MS) {
        SDL_AtomicSet(&browser->canceled,1);
        browser->complete=1;
    }
    memcpy(out,&browser->result,sizeof(*out));
    complete=browser->complete;
    SDL_UnlockMutex(browser->lock);
    return complete;
}

void OVA_MasterBrowserStop(OvaMasterBrowser *browser)
{
    if (!browser) return;
    SDL_AtomicSet(&browser->canceled,1);
    release(browser);
}
