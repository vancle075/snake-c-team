#define WIN32_LEAN_AND_MEAN
#include "net.h"
#include <ws2tcpip.h>
#include <iphlpapi.h>

#define VERSION 0x534e1902u
// 只接受私网、链路本地和本机回环 IPv4。
static int localIP(struct in_addr ip){
    unsigned a=ntohl(ip.s_addr);
    return a>>24==10 || a>>20==0xac1 || a>>16==0xc0a8 ||
           a>>16==0xa9fe || a==0x7f000001;
}
int addresses(char list[][16]){
    ULONG bytes=0;
    int count=0;
    if(GetIpAddrTable(NULL,&bytes,FALSE)==ERROR_INSUFFICIENT_BUFFER){
        MIB_IPADDRTABLE *table=malloc(bytes);
        if(table && !GetIpAddrTable(table,&bytes,FALSE)){
            for(DWORD i=0;i<table->dwNumEntries && count<15;i++){
                struct in_addr ip;
                ip.s_addr=table->table[i].dwAddr;
                if(localIP(ip) && ntohl(ip.s_addr)!=0x7f000001)
                    strcpy(list[count++],inet_ntoa(ip));
            }
        }
        free(table);
    }
    strcpy(list[count++],"127.0.0.1");
    return count;
}
void disconnect(Link *n){
    if(n->status) closesocket(n->fd);
    memset(n,0,sizeof *n);
}
static int configure(SOCKET fd){
    u_long on=1;
    int yes=1;
    setsockopt(fd,IPPROTO_TCP,TCP_NODELAY,(const char*)&yes,sizeof yes);
    return !ioctlsocket(fd,FIONBIO,&on);
}
int connectGame(Link *n,int role,const char *ip){
    disconnect(n);
    struct sockaddr_in addr={0};
    addr.sin_family=AF_INET;
    addr.sin_port=htons(PORT);
    if(inet_pton(AF_INET,ip,&addr.sin_addr)!=1 || !localIP(addr.sin_addr)) return 0;
    n->fd=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if(n->fd==INVALID_SOCKET) return 0;
    n->role=role;
    n->status=role==HOST?LISTENING:CONNECTING;
    n->heard=GetTickCount();
    if(!configure(n->fd)) goto fail;
    if(role==HOST){
        if(bind(n->fd,(struct sockaddr*)&addr,sizeof addr) || listen(n->fd,1)) goto fail;
    }else if(connect(n->fd,(struct sockaddr*)&addr,sizeof addr) &&
             WSAGetLastError()!=WSAEWOULDBLOCK) goto fail;
    return 1;
fail:
    disconnect(n);
    return 0;
}

// 保留尚未发送的字节。窗口定时器继续发送，避免阻塞界面。
static int flush(Link *n){
    while(n->sent<n->pending){
        int r=send(n->fd,(char*)n->tx+n->sent,n->pending-n->sent,0);
        if(r==SOCKET_ERROR && WSAGetLastError()==WSAEWOULDBLOCK) return 1;
        if(r<=0) return 0;
        n->sent+=r;
    }
    n->sent=n->pending=0;
    return 1;
}
int command(Link *n,unsigned char input){
    if(n->status!=LINKED || n->role!=GUEST || n->pending>=64) return 0;
    n->tx[n->pending++]=input;
    return flush(n);
}
int publish(Link *n,const Snapshot *board){
    if(n->status!=LINKED || n->role!=HOST) return 0;
    if(n->pending) return 1; // 待旧帧发完，再发送下一份最新状态
    Snapshot packet=*board;
    packet.version=VERSION;
    memcpy(n->tx,&packet,sizeof packet);
    n->pending=sizeof packet;
    return flush(n);
}
// 两端使用同版本 Windows 程序。接收后检查所有绘图会用到的下标。
static int validSnapshot(const Snapshot *p){
    const Game *g=&p->game;
    if(p->version!=VERSION || p->map<0 || p->map>=4 || g->players!=2 ||
       g->ttl>5000 || g->ttl< -500 || g->dead<0 || g->dead>3) return 0;
    for(int i=0;i<2;i++){
        const Snake *s=&g->p[i];
        if(s->first<0 || s->first>=N || s->len<3 || s->len>N ||
           s->dir<0 || s->dir>3 || s->boost< -20 || s->boost>20 ||
           p->wins[i]<0 || p->wins[i]>2) return 0;
        for(int j=0;j<s->len;j++)
            if(at(s,j)<0 || at(s,j)>=N) return 0;
    }
    return 1;
}

// 返回 -1 表示断开，0 表示暂无完整消息，1 表示收到一条指令或状态。
int pollGame(Link *n,Snapshot *board,int *input){
    if(!n->status) return 0;
    if(n->status==LISTENING){
        struct sockaddr_in peer;
        int len=sizeof peer;
        SOCKET fd=accept(n->fd,(struct sockaddr*)&peer,&len);
        if(fd==INVALID_SOCKET) return WSAGetLastError()==WSAEWOULDBLOCK?0:-1;
        if(!localIP(peer.sin_addr) || !configure(fd)){ closesocket(fd); return 0; }
        closesocket(n->fd);
        n->fd=fd;
        n->status=LINKED;
        n->heard=GetTickCount();
    }
    if(GetTickCount()-n->heard>10000) return -1;
    if(n->status==CONNECTING){
        fd_set good,bad;
        FD_ZERO(&good); FD_SET(n->fd,&good); bad=good;
        struct timeval t={0};
        int rc=select(0,NULL,&good,&bad,&t);
        if(rc<0 || FD_ISSET(n->fd,&bad)) return -1;
        if(!rc) return 0;
        n->status=LINKED;
        if(!command(n,HELLO)) return -1;
    }
    if(!flush(n)) return -1;
    int size=n->role==HOST?1:(int)sizeof *board;
    int r=recv(n->fd,(char*)n->rx+n->received,size-n->received,0);
    if(r==SOCKET_ERROR && WSAGetLastError()==WSAEWOULDBLOCK) return 0;
    if(r<=0) return -1;
    n->received+=r;
    if(n->received<size) return 0;
    n->received=0;
    n->heard=GetTickCount();
    if(n->role==HOST){
        *input=n->rx[0];
        if(*input>HOLD) return -1;
    }else{
        memcpy(board,n->rx,sizeof *board);
        if(!validSnapshot(board)) return -1;
    }
    return 1;
}
