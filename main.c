#define WIN32_LEAN_AND_MEAN
#include "net.h"
#include <windows.h>
#include <mmsystem.h>
#include <time.h>
#include "game.h"

// 窗口只负责传递输入、计时、绘制和文件读写。
enum { MENU, PLAY, PAUSE, END, CUP, REPLAY, PICK, JOIN, WAIT, READY, LOST };
static int state,mode,map,valid,high,wins[2],sound=1,show=1,stats[3],saveError;
static Game g;
static int path[N],length;
static DWORD last;
static const wchar_t *names[]={L"单人挑战",L"双人对战",L"AI 演示"};
static const wchar_t *levels[]={L"经典围墙",L"无界穿越",L"障碍花园",L"自定义图"};
static wchar_t message[64];
static HDC dc;
static void *pixels;
static HFONT fonts[64];
static int recording;
static Link linkGame;
static int useItems=1,ipIndex,ipCount,socketOK,eventId;
static char ips[16][16],address[16];
static const wchar_t *notice;
static DWORD pulse;
static int guest(void){ return linkGame.role==GUEST; }
static void lost(const wchar_t *why){
    disconnect(&linkGame);
    state=LOST;
    notice=why;
}
static void syncGame(void);


// 回放只保留开局快照与每一步的方向，食物由快照中的随机种子复现。
static Game initial;
static unsigned char moves[60000][2];
static int frames,cursor,complete;
static void preview(void){
    valid=load(&g,map,mode==DUEL?2:1,15);
    if(valid && mode==DUEL && useItems) addItems(&g);
    length=0;
    if(valid && mode==DEMO) plan(&g,0,0,path,&length);
}
static void menu(void){
    disconnect(&linkGame);
    state=MENU;
    preview();
}
static void start(int reset){
    valid=load(&g,map,mode==DUEL?2:1,recording?583:GetTickCount());
    if(!valid){ menu(); return; }
    if(mode==DUEL && useItems) addItems(&g);
    if(reset) wins[0]=wins[1]=0;
    initial=g;
    frames=length=complete=0;
    state=PLAY;
    last=GetTickCount();
}

static void save(void){
    if(recording) return;
    if(mode==SOLO && g.p[0].score>high){
        high=g.p[0].score;
        FILE *f=fopen("high.txt","w");
        if(!f){ saveError=1; return; }
        fprintf(f,"%d\n",high);
        if(fclose(f)) saveError=1;
    }
    if(mode==DUEL){
        FILE *f=fopen("history.txt","a");
        if(!f){ saveError=1; return; }
        time_t t=time(NULL);
        char date[32];
        strftime(date,sizeof date,"%Y-%m-%d %H:%M:%S",localtime(&t));
        fprintf(f,"%s  %s  points %d-%d  wins %d-%d  %s\n",date,maps[map],
                g.p[0].score,g.p[1].score,wins[0],wins[1],wins[0]==2||wins[1]==2?"FINAL":"ROUND");
        if(fclose(f)) saveError=1;
    }
}

// 用两段不同频率的波形合成短音效，异步播放不阻塞输入。
static void effect(int death){
    static unsigned char wav[2][44+2000];
    if(!sound || recording) return;
    unsigned char *b=wav[death];
    if(!b[0]){
        memcpy(b,"RIFF\0\0\0\0WAVEfmt \x10\0\0\0\1\0\1\0\x40\x1f\0\0\x40\x1f\0\0\1\0\10\0data",40);
        int size=death?2000:800,total=size+36;
        memcpy(b+4,&total,4);
        memcpy(b+40,&size,4);
        for(int i=0;i<size;i++){
            int half=death?18+i/100:(i<400?6:4);
            b[44+i]=128+(i/half%2?1:-1)*30*(size-i)/size;
        }
    }
    PlaySoundA((LPCSTR)b,NULL,SND_MEMORY|SND_ASYNC|SND_NODEFAULT);
}
static void finish(void){
    state=END;
    if(g.dead){ effect(1); eventId++; }
    if(mode==DUEL){
        int winner=g.dead==1?1:g.dead==2?0:-1;
        if(g.full && g.p[0].score!=g.p[1].score) winner=g.p[1].score>g.p[0].score;
        if(winner<0) wcscpy(message,L"平局 · 本局重赛");
        else{
            wins[winner]++;
            swprintf(message,64,L"P%d  %ls",winner+1,wins[winner]==2?L"赢得整场":L"拿下本局");
        }
    }else wcscpy(message,g.full?L"填满地图！":L"本局结束");
    save();
}
static void advance(void){
    if(state==REPLAY){
        for(int i=0;i<g.players;i++) g.p[i].dir=moves[cursor][i];
        tick(&g);
        if(++cursor==frames) state=END;
        return;
    }
    if(mode==DEMO) turn(&g.p[0],plan(&g,0,0,path,&length));
    int ate=tick(&g);
    if(frames<60000){
        for(int i=0;i<g.players;i++) moves[frames][i]=(unsigned char)g.p[i].dir;
        frames++;
        complete=g.dead||g.full;
    }
    if(g.dead || g.full) finish();
    else if(ate){ effect(0); eventId++; }
    if(mode==DEMO && !g.dead && !g.full) plan(&g,0,0,path,&length);
}
// 主机是唯一的裁判。客机只发送键码，绘制收到的快照。
static void receiveNetwork(void){
    Snapshot snap;
    int input=0;
    for(int j=0;j<16;j++){
        int rc=pollGame(&linkGame,&snap,&input);
        if(rc<0){ lost(L"连接中断或超时，请检查 IP 和网络"); return; }
        if(!rc) break;
        if(guest()){
            if(snap.state!=READY && snap.state!=PLAY && snap.state!=PAUSE &&
               snap.state!=REPLAY && snap.state!=END){
                lost(L"对方版本不兼容"); return;
            }
            if(state!=WAIT && snap.soundEvent!=eventId) effect(snap.game.dead!=0);
            eventId=snap.soundEvent;
            g=snap.game;
            map=snap.map;
            state=snap.state;
            memcpy(wins,snap.wins,sizeof wins);
            if(state==END){
                int win=g.dead==1?1:g.dead==2?0:-1;
                if(g.full && g.p[0].score!=g.p[1].score) win=g.p[1].score>g.p[0].score;
                if(win<0) wcscpy(message,L"平局 · 本局重赛");
                else swprintf(message,64,L"P%d  %ls",win+1,wins[win]==2?L"赢得整场":L"拿下本局");
            }
        }else{
            if(input==HELLO && state==WAIT){ state=READY; pulse=0; }
            if(input<4 && state==PLAY) turn(&g.p[1],input);
            if(input==HOLD && state==PLAY) state=PAUSE;
        }
    }
}
static void syncGame(void){
    if(linkGame.status!=LINKED || GetTickCount()-pulse<40) return;
    pulse=GetTickCount();
    if(guest()){
        if(!command(&linkGame,PING)) lost(L"主机已断开");
    }else if(state!=WAIT){
        Snapshot snap={0};
        snap.state=state;
        snap.map=map;
        snap.game=g;
        snap.soundEvent=eventId;
        memcpy(snap.wins,wins,sizeof wins);
        if(!publish(&linkGame,&snap)) lost(L"客机已断开");
    }
}
static void key(int k){
    if(k==VK_ESCAPE){ menu(); return; }
    if(k=='M'){ sound=!sound; return; }
    if(k=='V'){ show=!show; return; }
    if(state==PICK || state==JOIN){
        if(state==PICK && k==VK_TAB) ipIndex=(ipIndex+1)%ipCount;
        if(state==JOIN){
            size_t len=strlen(address);
            if(k==VK_BACK && len) address[len-1]=0;
            if(k==VK_OEM_PERIOD || k==VK_DECIMAL) k='.';
            else if(k>=VK_NUMPAD0 && k<=VK_NUMPAD9) k=k-VK_NUMPAD0+'0';
            else if(k=='.') k=0;
            if(((k>='0' && k<='9') || k=='.') && len<15){
                address[len]=(char)k;
                address[len+1]=0;
            }
        }
        if(k==VK_RETURN){
            int host=state==PICK;
            if(connectGame(&linkGame,host?HOST:GUEST,host?ips[ipIndex]:address)){
                state=WAIT;
                pulse=0;
            }else lost(host?L"建房失败，请检查网卡及端口 39119":L"加入失败，请检查主机的局域网 IPv4");
        }
        return;
    }
    if(guest()){
        if(state==PLAY){
            int keys[]={VK_RIGHT,VK_DOWN,VK_LEFT,VK_UP};
            for(int i=0;i<4;i++) if(k==keys[i] && !command(&linkGame,i))
                lost(L"发送按键失败");
        }
        return;
    }
    if(state==READY && k==VK_RETURN){ start(1); return; }
    if(state==MENU){
        if(k=='I') useItems=!useItems;
        if(k=='H' || k=='J'){
            if(!socketOK){ lost(L"Windows 网络初始化失败"); return; }
            mode=DUEL;
            preview();
            if(k=='H' && !valid) return;
            wins[0]=wins[1]=0;
            ipIndex=0;
            ipCount=addresses(ips);
            state=k=='H'?PICK:JOIN;
            return;
        }
        if(k==VK_UP) mode=(mode+2)%3;
        if(k==VK_DOWN) mode=(mode+1)%3;
        if(k>='1' && k<='3') mode=k-'1';
        if(k==VK_LEFT) map=(map+3)%4;
        if(k==VK_RIGHT) map=(map+1)%4;
        preview();
        if(k==VK_RETURN) start(1);
        if(k=='T' && valid){
            if(tournament(map,stats)) state=CUP;
            else valid=0;
        }
    }else if(state==END){
        if(k==VK_RETURN) start(wins[0]==2||wins[1]==2);
        if(k=='R' && complete){
            state=REPLAY;
            cursor=length=0;
            g=initial;
            last=GetTickCount();
        }
    }else if(state==PLAY || state==PAUSE){
        if(k==VK_SPACE){
            state=state==PLAY?PAUSE:PLAY;
            last=GetTickCount();
        }else if(state==PLAY && mode!=DEMO){
            int arrows[]={VK_RIGHT,VK_DOWN,VK_LEFT,VK_UP};
            int letters[]={'D','S','A','W'};
            for(int d=0;d<4;d++){
                if(!linkGame.role && k==arrows[d]) turn(&g.p[mode==DUEL],d);
                if(k==letters[d] && mode==DUEL) turn(&g.p[0],d);
            }
        }
    }
}

// 绘制到内存位图，再一次性显示，避免窗口闪烁。
#define BG RGB(12,19,30)
#define PANEL RGB(23,34,50)
#define MINT RGB(105,244,178)
#define CORAL RGB(255,123,101)
#define GOLD RGB(255,208,81)
#define WHITE RGB(240,247,255)
#define DIM RGB(157,177,201)
#define BLUE RGB(113,181,255)
static void box(int x,int y,int w,int h,int r,COLORREF c){
    SetDCBrushColor(dc,c);
    RoundRect(dc,x,y,x+w+1,y+h+1,r,r);
}
static void label(int x,int y,int size,COLORREF color,const wchar_t *fmt,...){
    wchar_t buf[160];
    va_list args;
    va_start(args,fmt);
    vswprintf(buf,160,fmt,args);
    va_end(args);
    if(!fonts[size]) fonts[size]=CreateFontW(-size,0,0,0,size>=19?700:400,0,0,0,
        DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Microsoft YaHei UI");
    SelectObject(dc,fonts[size]);
    SetTextColor(dc,color);
    TextOutW(dc,x,y,buf,(int)wcslen(buf));
}
static void canvas(void){
    BITMAPINFO info={0};
    info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth=1000;
    info.bmiHeader.biHeight=-660;
    info.bmiHeader.biPlanes=1;
    info.bmiHeader.biBitCount=32;
    dc=CreateCompatibleDC(NULL);
    SelectObject(dc,CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,NULL,0));
    SelectObject(dc,GetStockObject(DC_BRUSH));
    SelectObject(dc,GetStockObject(NULL_PEN));
    SetBkMode(dc,TRANSPARENT);
}
static void snake(int x,int y,int dir,COLORREF color){
    box(x+1,y+1,22,22,12,color);
    for(int i=-1;i<=1;i+=2){
        int a=dir%2?i*5:dir==RIGHT?4:-4;
        int b=dir%2?(dir==DOWN?4:-4):i*5;
        box(x+10+a,y+10+b,5,5,5,BG);
    }
}
static void board(void){
    box(28,100,728,488,14,g.wrap?BLUE:RGB(55,75,96));
    for(int i=0;i<N;i++){
        int x=32+i%W*24,y=104+i/W*24;
        box(x,y,24,24,0,(i+i/W)%2?RGB(22,36,49):RGB(25,40,54));
        if(g.wall[i]){
            box(x+1,y+1,22,22,6,RGB(75,95,119));
            box(x+4,y+3,16,3,3,RGB(113,134,155));
        }
        if(g.items) for(int j=0;j<6;j++) if(g.item[j]==i){
            const COLORREF colors[]={MINT,BLUE,RGB(233,157,255)};
            box(x+1,y+1,22,22,6,colors[j%3]);
            label(x+4,y+1,16,BG,L"%ls",j%3==0?L"快":j%3==1?L"慢":L"剪");
        }
        if(i==g.food || i==g.gold){
            box(x+3,y+4,18,18,18,i==g.food?CORAL:GOLD);
            box(x+8,y+7,5,5,5,WHITE);
            box(x+12,y+1,7,4,4,MINT);
        }
    }
    if(mode==DEMO && show){
        for(int j=1;j<length;j++)
            box(41+path[j]%W*24,113+path[j]/W*24,6,6,6,MINT);
    }
    for(int i=0;i<g.players;i++){
        Snake *s=&g.p[i];
        for(int j=s->len-1;j>=0;j--){
            int id=at(s,j),x=32+id%W*24,y=104+id/W*24;
            if(!j) snake(x,y,s->dir,i?BLUE:MINT);
            else box(x+1,y+1,22,22,8,i?RGB(70,139,225):RGB(52,188,143));
        }
    }
}
static void draw(void){
    box(0,0,1000,660,0,BG);
    snake(30,35,RIGHT,MINT);
    label(66,19,36,WHITE,L"贪吃蛇");
    label(200,35,17,MINT,L"S N A K E    /    1 9");
    label(490,34,19,WHITE,L"%ls    /    %ls",names[mode],levels[map]);
    label(795,34,17,DIM,L"M  音效%ls",sound?L"开":L"关");
    label(901,34,17,MINT,state>=PICK?L"联机":state==MENU?L"菜单":state==REPLAY?L"回放":state==PAUSE?L"暂停":state==PLAY?L"进行中":L"结算");
    board();
    box(776,100,196,488,18,PANEL);
    if(state>=PICK){
        box(72,186,645,302,24,BG);
        label(100,213,28,MINT,state==PICK?L"创建房间":state==JOIN?L"加入房间":
              state==READY?L"双方已连接":state==LOST?L"联机提示":L"正在连接");
        if(state==LOST) label(100,285,22,CORAL,L"%ls",notice);
        else {
            const char *ip=(state==JOIN || guest())?address:ips[ipIndex];
            label(100,274,28,WHITE,L"%hs%ls",ip,state==JOIN?L"_":L"");
            label(100,342,19,WHITE,state==PICK?L"Tab 切换本机 IP，选择与队友同网段的地址，回车建房":
                state==JOIN?L"输入主机显示的 IPv4，退格删除，回车连接":
                state==READY?(guest()?L"等待主机开始，使用方向键控制蓝蛇":L"按 Enter 开始，使用 WASD 控制绿蛇"):
                guest()?L"正在连接主机…":L"等待队友按 J 输入以上地址…");
            label(100,390,17,DIM,L"TCP 39119    127.0.0.1 仅供本机双开测试");
        }
        label(100,435,17,DIM,L"Esc  退出房间");
        label(794,145,20,MINT,L"主机  P1");
        label(794,190,19,WHITE,L"W A S D");
        label(794,270,20,BLUE,L"客机  P2");
        label(794,315,19,WHITE,L"方向键");
        label(794,410,16,DIM,L"主机控制开局、");
        label(794,444,16,DIM,L"暂停和回放");
    }else if(state==MENU){
        label(794,119,16,DIM,L"选择模式    ↑ ↓");
        for(int i=0;i<3;i++){
            int y=155+58*i;
            box(790,y,168,48,12,i==mode?MINT:RGB(35,50,70));
            label(807,y+10,20,i==mode?BG:WHITE,L"%d    %ls",i+1,names[i]);
        }
        label(794,346,16,DIM,L"选择地图    ← →");
        label(794,382,21,WHITE,L"‹    %ls    ›",levels[map]);
        label(794,437,16,DIM,L"单人最高分    %d",high);
        box(790,477,168,52,12,MINT);
        label(805,490,19,BG,L"开始    Enter");
        label(801,548,16,BLUE,L"T    AI 百局赛");
        if(valid){
            box(170,173,444,94,20,BG);
            label(196,185,28,MINT,names[mode]);
            label(196,231,17,WHITE,mode==SOLO?L"方向键移动，吃下果实后加速成长":mode==DUEL?L"P1 用 WASD，P2 用方向键，先赢两局获胜":L"自动寻找食物，按 V 切换规划路径");
        }else label(95,318,22,CORAL,L"地图加载失败，请检查文件、尺寸和出生点");
    }else{
        label(795,122,17,MINT,mode==DUEL?L"P1  /  WASD":L"当前得分");
        label(794,152,42,WHITE,L"%03d",g.p[0].score);
        label(795,228,17,BLUE,mode==DUEL?L"P2  /  方向键":mode==DEMO?L"规划路径  V":L"单人最高分");
        if(mode==DEMO) label(795,264,24,WHITE,show?L"显示":L"隐藏");
        else label(794,256,38,WHITE,L"%03d",mode==DUEL?g.p[1].score:high);
        if(mode==DUEL) label(795,332,20,WHITE,L"局分   %d  :  %d",wins[0],wins[1]);
        else label(795,332,20,WHITE,L"长度    %d",g.p[0].len);
        label(795,382,17,DIM,L"步数    %d",g.steps);
        label(795,421,17,DIM,L"下一步  %d ms",delay(&g));
        label(795,481,18,CORAL,L"●  普通果   +1");
        label(795,524,18,GOLD,L"●  金果      +5");
        if(g.gold>=0) box(795,562,g.ttl*150/5000,5,4,GOLD);
    }
    if(state==PAUSE || state==END || state==CUP){
        box(157,248,470,184,20,BG);
        label(186,272,30,MINT,state==PAUSE?L"已暂停":state==CUP?L"AI 百局赛":message);
        if(state==CUP) label(186,329,19,WHITE,L"寻食 %d 胜    谨慎 %d 胜    平局 %d",stats[0],stats[1],stats[2]);
        else if(state==END) label(186,329,19,WHITE,guest()?L"等待主机选择下一局或回放":L"Enter  %ls     %ls",mode==DUEL && wins[0]<2 && wins[1]<2?L"下一局":L"再来一次",complete?L"R  回放本局":L"");
        else label(186,329,19,WHITE,guest()?L"等待主机继续":L"空格继续游戏");
        label(186,378,17,DIM,L"Esc   返回菜单");
    }
    if(state==MENU){
        label(32,609,18,WHITE,L"H  创建房间      J  加入房间      I  双人道具%ls      Enter  开始",useItems?L"开":L"关");
    }else if(state>=PICK){
        label(32,610,17,DIM,L"请使用同一版本，连接可信局域网");
    }else if(mode==DUEL && state!=CUP){
        label(32,599,17,DIM,L"%ls    Esc  菜单    %ls",guest()?L"客机 P2  方向键":linkGame.role?L"主机 P1  WASD":L"本地双人",
              g.items?L"快 / 慢  自身变速 20 步      剪  对手减 2 节，最短 3 节":L"道具关闭");
        for(int i=0;i<2;i++){
            int b=g.p[i].boost;
            label(32+i*335,628,17,i?BLUE:MINT,L"P%d   %d 节    %d ms    %ls %d",i+1,g.p[i].len,interval(&g,i),b>0?L"加速剩余":b<0?L"减速剩余":L"道具剩余",abs(b));
        }
        if(saveError) label(735,628,16,CORAL,L"战绩写入失败");
    }else label(32,610,17,saveError?CORAL:DIM,saveError?L"存档写入失败，请检查目录权限":state==MENU?L"数字键选择模式     /     左右切换地图     /     Enter 开始":L"空格  暂停或继续       Esc  菜单       M  音效       V  AI 路径");
}

#ifndef VIDEO
static LRESULT CALLBACK windowProc(HWND hwnd,UINT msg,WPARAM w,LPARAM l){
    switch(msg){
    case WM_KEYDOWN:
        if(!(l&(1L<<30))) key((int)w);
        InvalidateRect(hwnd,NULL,FALSE);
        return 0;
    case WM_LBUTTONDOWN:
        if(state==MENU){
            RECT r;
            GetClientRect(hwnd,&r);
            int x=LOWORD(l)*1000/r.right,y=HIWORD(l)*660/r.bottom;
            if(x>=790 && x<=958){
                if(y>=155 && y<329) key('1'+(y-155)/58);
                if(y>=365 && y<425) key(x<875?VK_LEFT:VK_RIGHT);
                if(y>=477 && y<=529) key(VK_RETURN);
                if(y>=538 && y<585) key('T');
                InvalidateRect(hwnd,NULL,FALSE);
            }
        }
        return 0;
    case WM_KILLFOCUS:
        if(guest() && state==PLAY){ command(&linkGame,HOLD); return 0; }
        if(state==PLAY){ state=PAUSE; InvalidateRect(hwnd,NULL,FALSE); }
        return 0;
    case WM_TIMER:
        if(linkGame.status){
            receiveNetwork();
            syncGame();
            InvalidateRect(hwnd,NULL,FALSE);
            if(guest()) return 0;
        }
        if(state==PLAY || state==REPLAY){
            DWORD now=GetTickCount();
            if(now-last>=(DWORD)delay(&g)){
                last+=delay(&g);
                if(now-last>500) last=now;
                advance();
                InvalidateRect(hwnd,NULL,FALSE);
            }
        }
        return 0;
    case WM_PAINT:{
        PAINTSTRUCT ps;
        HDC out=BeginPaint(hwnd,&ps);
        RECT r;
        GetClientRect(hwnd,&r);
        draw();
        SetStretchBltMode(out,HALFTONE);
        StretchBlt(out,0,0,r.right,r.bottom,dc,0,0,1000,660,SRCCOPY);
        EndPaint(hwnd,&ps);
        return 0;
    }
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd,msg,w,l);
}
int WINAPI WinMain(HINSTANCE inst,HINSTANCE prev,LPSTR args,int showCmd){
    (void)prev; (void)args;
    wchar_t file[MAX_PATH];
    if(GetModuleFileNameW(NULL,file,MAX_PATH)<MAX_PATH){
        wchar_t *end=wcsrchr(file,L'\\');
        if(end){ *end=0; SetCurrentDirectoryW(file); }
    }
    FILE *f=fopen("high.txt","r");
    if(f){
        if(fscanf(f,"%d",&high)!=1 || high<0 || high>5*N) high=0;
        fclose(f);
    }
    WSADATA wsa;
    socketOK=WSAStartup(MAKEWORD(2,2),&wsa)==0;
    canvas();
    menu();
    WNDCLASSW wc={0};
    wc.hInstance=inst;
    wc.lpfnWndProc=windowProc;
    wc.lpszClassName=L"Snake19";
    wc.hCursor=LoadCursor(NULL,IDC_ARROW);
    RegisterClassW(&wc);
    DWORD style=WS_OVERLAPPEDWINDOW;
    RECT r={0,0,1000,660};
    AdjustWindowRect(&r,style,FALSE);
    HWND hwnd=CreateWindowW(wc.lpszClassName,L"贪吃蛇   /   SNAKE 19",style,
         CW_USEDEFAULT,CW_USEDEFAULT,r.right-r.left,r.bottom-r.top,NULL,NULL,inst,NULL);
    if(!hwnd) return 1;
    ShowWindow(hwnd,showCmd);
    SetTimer(hwnd,1,12,NULL);
    MSG msg;
    while(GetMessageW(&msg,NULL,0,0)>0){
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    disconnect(&linkGame);
    if(socketOK) WSACleanup();
    return 0;
}
#endif
