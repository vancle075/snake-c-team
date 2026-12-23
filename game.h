#pragma once
#include <stdio.h>
#include <string.h>
#include <stdint.h>
enum { W=30,H=20,N=W*H };
enum { SOLO, DUEL, DEMO };
enum { RIGHT, DOWN, LEFT, UP };
// 棋盘上的 (x,y) 用一个整数 y*W+x 表示。
typedef struct {
    int cell[N];      // 从 first 开始，按顺序存蛇头到蛇尾
    int first,len;    // 蛇头下标、当前长度
    int dir,score;    // 移动方向、得分
    int wait,boost; // 距下次移动的毫秒数，正数加速、负数减速，绝对值为剩余步数
    int keys[2],count; // 本条蛇单独缓存的转向和待处理个数
} Snake;
typedef struct {
    Snake p[2];
    unsigned char wall[N];
    int wrap,players;  // 是否穿墙、蛇的数量
    int food,gold,ttl; // 普通果位置、金果位置、剩余毫秒数
    int steps,dead,full; // 成功移动次数、死亡标记、是否填满
    int items,item[6]; // 每种道具各两枚，下标对 3 取余得到种类
    uint32_t seed;
} Game;
extern const char *maps[4];
int nextCell(int id,int dir,int wrap);
int load(Game *g,int map,int players,uint32_t seed);
int at(const Snake *s,int i);
void turn(Snake *s,int dir);
int tick(Game *g);
void addItems(Game *g);
int interval(const Game *g,int i);
int delay(const Game *g);
int plan(const Game *g,int who,int cautious,int *path,int *length);
int tournament(int map,int *result);

