#include "game.h"
const char *maps[4]={"maps/classic.txt","maps/wrap.txt","maps/garden.txt","maps/custom.txt"};

// 循环队列从头到尾编号。取余让下标在数组两端循环。
int at(const Snake *s,int i){
    return s->cell[(s->first+i)%N];
}

int nextCell(int id,int dir,int wrap){
    int dx[]={1,0,-1,0},dy[]={0,1,0,-1};
    int x=id%W+dx[dir],y=id/W+dy[dir];
    if(wrap) return (y+H)%H*W+(x+W)%W;
    if(x<0||y<0||x>=W||y>=H) return -1;
    return y*W+x;
}

// 在所有空位里抽取一个。即使棋盘满了也不会死循环。
static int randomCell(Game *g){
    unsigned char used[N];
    int freeList[N],count=0;
    memcpy(used,g->wall,N);
    if(g->items)
        for(int j=0;j<6;j++) if(g->item[j]>=0) used[g->item[j]]=1;
    for(int i=0;i<g->players;i++){
        Snake *s=&g->p[i];
        for(int j=0;j<s->len;j++) used[at(s,j)]=1;
    }
    for(int i=0;i<N;i++)
        if(!used[i] && i!=g->food && i!=g->gold) freeList[count++]=i;
    if(!count) return -1;
    g->seed=g->seed*1664525u+1013904223u;
    return freeList[(g->seed>>8)%count];
}

int load(Game *g,int map,int players,uint32_t seed){
    memset(g,0,sizeof *g);
    g->players=players;
    g->seed=seed;
    g->gold=g->food=-1;
    FILE *f=fopen(maps[map],"r");
    if(!f) return 0;
    char line[128];
    for(int y=-1;y<H;y++){
        if(!fgets(line,sizeof line,f)) goto bad;
        line[strcspn(line,"\r\n")]=0;
        if(y==-1){
            g->wrap=!strcmp(line,"WRAP");
            if(!g->wrap && strcmp(line,"WALL")) goto bad;
        }else{
            if(strlen(line)!=W || strspn(line,".#")!=W) goto bad;
            for(int x=0;x<W;x++) g->wall[y*W+x]=(line[x]=='#');
        }
    }
    if(fgets(line,sizeof line,f)) goto bad;
    fclose(f);
    for(int i=0;i<players;i++){
        Snake *s=&g->p[i];
        s->dir=i?LEFT:RIGHT;
        s->len=4;
        for(int j=0;j<4;j++){
            s->cell[j]=9*W+(i?24+j:6-j);
            if(g->wall[s->cell[j]]) return 0;
        }
    }
    g->food=randomCell(g);
    return g->food>=0;
bad:
    fclose(f);
    return 0;
}

void turn(Snake *s,int dir){
    int last=s->count?s->keys[s->count-1]:s->dir;
    if(dir>=0 && dir<4 && s->count<2 && dir%2!=last%2)
        s->keys[s->count++]=dir;
}

// 开局在双方附近各放一套道具。自定义地图挡住预设位置时改抽空格。
void addItems(Game *g){
    const int spots[]={7*W+6,11*W+6,13*W+6,7*W+24,11*W+24,13*W+24};
    if(g->players!=2) return;
    g->items=1;
    for(int j=0;j<6;j++) g->item[j]=-1;
    for(int j=0;j<6;j++){
        int id=spots[j],blocked=g->wall[id] || id==g->food;
        for(int k=0;k<j;k++) if(g->item[k]==id) blocked=1;
        g->item[j]=blocked?randomCell(g):id;
    }
}

int interval(const Game *g,int i){
    int len=g->p[0].len;
    if(g->players==2 && g->p[1].len>len) len=g->p[1].len;
    int ms=180-5*(len-4);
    if(ms<70) ms=70;
    if(g->p[i].boost>0) return ms*2/3;
    if(g->p[i].boost<0) return ms*3/2;
    return ms;
}

// 两个倒计时，共用一条时间线。只移动本次到期的蛇，同时到期则统一判定。
int delay(const Game *g){
    int a=g->p[0].wait;
    if(g->players==2 && g->p[1].wait<a) a=g->p[1].wait;
    return a?a:interval(g,0);
}

// 一步分三段：先预测所有蛇头，再统一判死，最后移动。
// dead 的第 0 位和第 1 位分别记录两条蛇是否死亡。
int tick(Game *g){
    int dest[2]={0},grow[2]={0},moving[2]={0},ate=0,ms=delay(g);
    // 先检查截止时间，避免跨过第 5 秒后仍能吃到金果。
    if(g->gold>=0 && (g->ttl-=ms)<=0) g->gold=-1;
    for(int i=0;i<g->players;i++){
        Snake *s=&g->p[i];
        if(s->wait>0) s->wait-=ms;
        moving[i]=s->wait==0;
        dest[i]=at(s,0);
        if(!moving[i]) continue;
        if(s->count){
            s->dir=s->keys[0];
            s->keys[0]=s->keys[1];
            s->count--;
        }
        dest[i]=nextCell(at(s,0),s->dir,g->wrap);
        grow[i]=dest[i]>=0 && (dest[i]==g->food || dest[i]==g->gold);
    }
    if(g->players==2 && moving[0] && moving[1] && dest[0]>=0 && dest[0]==dest[1]) g->dead=3;
    for(int i=0;i<g->players;i++){
        if(!moving[i]) continue;
        if(dest[i]<0 || g->wall[dest[i]]) g->dead|=1<<i;
        for(int k=0;k<g->players;k++){
            Snake *s=&g->p[k];
            // 不吃食物时，尾格会在同一步腾空。
            for(int j=0;j<s->len-moving[k]+grow[k];j++)
                if(dest[i]==at(s,j)) g->dead|=1<<i;
        }
    }
    if(g->dead) return 0;
    for(int i=0;i<g->players;i++){
        Snake *s=&g->p[i];
        if(!moving[i]) continue;
        if(s->boost) s->boost+=s->boost>0?-1:1;
        s->first=(s->first+N-1)%N;
        s->cell[s->first]=dest[i];
        if(grow[i]){
            s->len++;
            ate=1;
            if(dest[i]==g->gold){
                s->score+=5;
                g->gold=-1;
            }else{
                s->score++;
                g->food=-1;
            }
        }
    }
    // 先完成双方的移动，再缩短对手，避免玩家顺序影响碰撞。
    if(g->items){
        int cut[2]={0};
        for(int i=0;i<2;i++) if(moving[i]){
            for(int j=0;j<6;j++) if(dest[i]==g->item[j]){
                g->item[j]=-1;
                if(j%3==0) g->p[i].boost=20;
                if(j%3==1) g->p[i].boost=-20;
                if(j%3==2) cut[1-i]=1;
                ate=1;
            }
        }
        for(int i=0;i<2;i++) if(cut[i]){
            Snake *s=&g->p[i];
            s->len=s->len>5?s->len-2:3;
        }
    }
    for(int i=0;i<g->players;i++)
        if(moving[i]) g->p[i].wait=interval(g,i);
    g->steps++;
    // 接近满图时优先给普通果让位。
    if(g->items && g->food<0){
        for(int j=5;j>=0 && g->food<0;j--){
            g->food=randomCell(g);
            if(g->food<0) g->item[j]=-1;
        }
    }
    if(g->food<0) g->food=randomCell(g);
    if(g->food<0 && g->gold<0) g->full=1;
    if(g->steps%45==0 && g->food>=0 && g->gold<0){
        g->gold=randomCell(g);
        g->ttl=5000;
    }
    if(g->items && !g->full)
        for(int j=0;j<6;j++) if(g->item[j]<0) g->item[j]=randomCell(g);
    return ate;
}

