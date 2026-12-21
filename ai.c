#include "game.h"

// BFS：先入队的格子先展开。prev 既记录来路，也标记是否访问过。
// 返回搜索到的格子数量。target 记录第一个找到的食物。
static int search(const Game *g,int start,const unsigned char blocked[],
                  int prev[],int *target){
    int queue[N],front=0,back=0;
    for(int i=0;i<N;i++) prev[i]=-1;
    queue[back++]=start;
    prev[start]=start;
    while(front<back){
        int id=queue[front++];
        if(target && (id==g->food || id==g->gold)){
            *target=id;
            break;
        }
        for(int d=0;d<4;d++){
            int next=nextCell(id,d,g->wrap);
            if(next<0 || blocked[next] || prev[next]!=-1) continue;
            prev[next]=id;
            queue[back++]=next;
        }
    }
    return back;
}

int plan(const Game *g,int who,int cautious,int *path,int *length){
    const Snake *s=&g->p[who];
    int head=at(s,0),prev[N],goal=-1;
    unsigned char blocked[N];
    memcpy(blocked,g->wall,N);
    for(int k=0;k<g->players;k++){
        const Snake *other=&g->p[k];
        for(int j=0;j<other->len;j++) blocked[at(other,j)]=1;
    }
    search(g,head,blocked,prev,&goal);
    *length=0;
    // 从食物反推到起点，数组最后一个元素就是下一步。
    if(goal>=0){
        for(int id=goal;id!=head;id=prev[id]) path[(*length)++]=id;
        if(!cautious){
            for(int d=0;d<4;d++)
                if(nextCell(head,d,g->wrap)==path[*length-1]) return d;
        }
    }
    // 找不到食物时比较各方向可达面积。谨慎策略还会检查第一步的空间。
    int best=-1,dir=s->dir;
    for(int d=0;d<4;d++){
        int id=nextCell(head,d,g->wrap);
        int tail=at(s,s->len-1);
        if(id<0 || (blocked[id] && id!=tail)) continue;
        if(id!=g->food && id!=g->gold) blocked[tail]=0;
        int area=search(g,id,blocked,prev,NULL);
        blocked[tail]=1;
        if(*length && id==path[*length-1] && area>s->len) return d;
        if(area>best){
            best=area;
            dir=d;
        }
    }
    *length=0;
    if(best>=0) path[(*length)++]=nextCell(head,dir,g->wrap);
    return dir;
}

// 每对比赛交换出生点，保持食物初始种子相同。
int tournament(int map,int *result){
    memset(result,0,3*sizeof(int));
    for(int n=0;n<100;n++){
        Game g;
        if(!load(&g,map,2,1234+n/2)) return 0;
        while(!g.dead && !g.full && g.steps<600){
            for(int i=0;i<2;i++){
                int path[N],len;
                turn(&g.p[i],plan(&g,i,i^(n%2),path,&len));
            }
            tick(&g);
        }
        int winner=2;
        if(g.dead==1) winner=1;
        else if(g.dead==2) winner=0;
        else if(!g.dead && g.p[0].score!=g.p[1].score)
            winner=g.p[1].score>g.p[0].score;
        if(winner!=2) winner^=n%2;
        result[winner]++;
    }
    return 1;
}
