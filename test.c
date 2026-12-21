#include "game.h"
#include <assert.h>
int main(void){
    Game g;
    for(int i=0;i<4;i++) assert(load(&g,i,2,42));
    // 自定义图允许同学自行编辑，不限定障碍位置。
    assert(load(&g,2,2,42) && g.wall[4*W+4] && !g.wrap);
    assert(nextCell(0,UP,1)==N-W && nextCell(0,LEFT,0)==-1);
    load(&g,0,2,1);
    for(int i=0;i<9;i++) tick(&g);
    assert(g.dead==3);
    load(&g,0,2,2);
    turn(&g.p[0],UP);
    turn(&g.p[1],DOWN);
    tick(&g);
    assert(at(&g.p[0],0)==8*W+6 && at(&g.p[1],0)==10*W+24);
    load(&g,0,2,3);
    for(int j=0;j<4;j++) g.p[0].cell[j]=(8-j)*W+25;
    g.p[0].dir=DOWN;
    tick(&g);
    assert(g.dead==1);
    load(&g,0,1,4);
    g.food=9*W+7;
    tick(&g);
    assert(g.p[0].score==1 && g.p[0].len==5 && delay(&g)==175);
    g.gold=9*W+8;
    g.food=0;
    g.ttl=5000;
    tick(&g);
    assert(g.p[0].score==6);
    for(int i=0;i<3;i++){ turn(&g.p[0],DOWN+i); tick(&g); }
    assert(g.dead==1);
    load(&g,1,1,5);
    g.gold=0; g.ttl=5000; g.food=1;
    for(int i=0;i<27;i++) tick(&g);
    assert(g.gold==0);
    tick(&g);
    assert(g.gold==-1);
    puts("PASS: maps, wrap, head clash, inputs, body, growth, speed, bonus, self, timeout");
    int total=0;
    for(int n=1;n<=20;n++){
        assert(load(&g,2,1,n));
        while(!g.dead && !g.full && g.steps<3000){
            int path[N],len;
            turn(&g.p[0],plan(&g,0,0,path,&len));
            tick(&g);
        }
        printf("seed %2d   steps %4d   score %3d\n",n,g.steps,g.p[0].score);
        total+=g.steps;
    }
    printf("mean steps = %.2f (cap 3000)\n",total/20.0);
    assert(total>1200);
    int r[3];
    assert(tournament(2,r));
    printf("100 rounds: BFS %d, cautious %d, draws %d\n",r[0],r[1],r[2]);
}

