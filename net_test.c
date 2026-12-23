// 两个独立进程跑真实 TCP 和游戏按键逻辑，使用回环地址，不写游戏存档。
#define VIDEO
#include "main.c"
#include <assert.h>
static void pump(void){
    receiveNetwork();
    syncGame();
    Sleep(3);
}
static void waitFor(int target){
    DWORD t=GetTickCount();
    while(state!=target){
        assert(state!=LOST && GetTickCount()-t<8000);
        pump();
    }
}
int main(int argc,char **argv){
    WSADATA w;
    assert(!WSAStartup(MAKEWORD(2,2),&w));
    socketOK=recording=1;
    sound=0;
    menu();
    assert(argc==2);
    if(!strcmp(argv[1],"host")){
        key('H');
        assert(state==PICK);
        ipIndex=ipCount-1;
        key(VK_RETURN);
        assert(state==WAIT);
        waitFor(READY);
        key(VK_RETURN);
        key('S');
        DWORD t=GetTickCount();
        while(!g.p[1].count){ pump(); assert(GetTickCount()-t<4000); }
        for(int i=0;i<4;i++){
            advance();
            for(int j=0;j<25;j++) pump();
        }
        assert(g.p[0].boost<0 && g.p[1].boost>0);
        key(VK_SPACE);
        for(int j=0;j<70;j++) pump();
        key(VK_SPACE);
        while(state==PLAY){ advance(); pump(); }
        assert(wins[0]==1 && g.p[1].len==3);
        Game final=g;
        for(int j=0;j<60;j++) pump();
        key('R');
        while(state==REPLAY){ advance(); for(int j=0;j<10;j++) pump(); }
        assert(!memcmp(&g,&final,sizeof g) && wins[0]==1);
        for(int j=0;j<60;j++) pump();
        key(VK_ESCAPE);
        puts("PASS host: handshake, input, item effects, replay, score");
    }else{
        key('J');
        int ip[]={ '1','2','7',VK_OEM_PERIOD,'0',VK_OEM_PERIOD,'0',VK_OEM_PERIOD,'1' };
        for(unsigned i=0;i<sizeof ip/sizeof ip[0];i++) key(ip[i]);
        key(VK_RETURN);
        waitFor(PLAY);
        key(VK_UP);
        waitFor(PAUSE);
        assert(g.p[0].boost<0 && g.p[1].boost>0);
        waitFor(END);
        assert(wins[0]==1 && g.dead==2 && g.p[1].len==3);
        waitFor(REPLAY);
        waitFor(END);
        assert(wins[0]==1);
        waitFor(LOST);
        puts("PASS guest: synced pause, result, replay and disconnect");
    }
    disconnect(&linkGame);
    WSACleanup();
    return 0;
}
