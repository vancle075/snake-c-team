#pragma once
#include <winsock2.h>
#include "game.h"

enum { OFF, LISTENING, CONNECTING, LINKED, PORT=39119 };
enum { HOST=1, GUEST=2, HELLO=4, PING, HOLD };
typedef struct {
    unsigned version;
    int state,map,wins[2],soundEvent;
    Game game;
} Snapshot;
typedef struct {
    SOCKET fd;
    int status,role,received,sent,pending;
    DWORD heard;
    unsigned char rx[sizeof(Snapshot)],tx[sizeof(Snapshot)];
} Link;
int addresses(char list[][16]);
int connectGame(Link *n,int role,const char *ip);
void disconnect(Link *n);
int pollGame(Link *n,Snapshot *board,int *input);
int publish(Link *n,const Snapshot *board);
int command(Link *n,unsigned char input);
