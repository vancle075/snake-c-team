#ifndef GAME_H
#define GAME_H

#include <stdint.h>

/* 棋盘大小上限，可按项目需要统一修改。坐标从 0 开始。 */
#define GAME_MAX_WIDTH  64
#define GAME_MAX_HEIGHT 64
#define GAME_MAX_CELLS (GAME_MAX_WIDTH * GAME_MAX_HEIGHT)

#define GAME_INITIAL_LENGTH 3
#define GAME_FOOD_SCORE 10
#define GAME_INITIAL_DELAY 180  /* 初始移动间隔，单位为毫秒 */
#define GAME_MIN_DELAY 60
#define GAME_SPEED_UP 8        /* 每吃一次食物，间隔减少的毫秒数 */

typedef struct {
    int x; /* 列：向右增大 */
    int y; /* 行：向下增大 */
} Point;

typedef enum {
    DIR_KEEP = -1, /* 不改变当前方向 */
    DIR_UP = 0,
    DIR_RIGHT,
    DIR_DOWN,
    DIR_LEFT
} Direction;

/*
 * 循环队列：tail 指向蛇尾，length 表示有效元素个数。
 * 蛇头下标 = (tail + length - 1) % GAME_MAX_CELLS。
 * 从蛇尾到蛇头依次排列，允许队列首尾环绕。
 */
typedef struct {
    Point body[GAME_MAX_CELLS];
    int tail;
    int length;
    Direction direction;
} Snake;

typedef enum {
    GAME_RUNNING,
    GAME_LOST,
    GAME_WON
} GameStatus;

typedef enum {
    STEP_STOPPED,   /* 游戏已结束，本次没有移动 */
    STEP_MOVED,
    STEP_ATE,
    STEP_HIT_WALL,  /* 撞边界或地图障碍物 */
    STEP_HIT_BODY,
    STEP_WON        /* 吃完最后一个空格上的食物 */
} StepResult;

/* 游戏核心状态。地图与占用数组均按 [y][x] 访问。 */
typedef struct {
    int width;
    int height;
    Snake snake;
    unsigned char walls[GAME_MAX_HEIGHT][GAME_MAX_WIDTH];
    unsigned char occupied[GAME_MAX_HEIGHT][GAME_MAX_WIDTH];
    Point food;         /* 不存在食物时为 {-1, -1} */
    int has_food;
    int score;
    int delay_ms;
    GameStatus status;
    uint32_t rng_state; /* 独立随机数状态，方便复现实验 */
} Game;

/* ==================== 循环队列接口 ==================== */

/* 以下函数也可用于双人模式中独立维护两条蛇。 */
void snake_clear(Snake *snake);
int snake_push_head(Snake *snake, Point p);
int snake_pop_tail(Snake *snake, Point *removed);
Point snake_get(const Snake *snake, int index); /* 0 为蛇尾 */
Point snake_head(const Snake *snake);
Point snake_tail(const Snake *snake);

/* ==================== 单人游戏核心接口 ==================== */

/*
 * 初始化游戏，成功返回 1，失败返回 0。
 * map: 长度为 width * height 的一维地图（按行排列）。
 *      0 表示可通行，非 0 表示障碍物；NULL 表示空地图。
 * seed: 随机种子，相同配置和种子可复现食物序列。
 * 地图文件解析由 main.c 或单独的地图模块负责。
 */
int game_init(Game *game, int width, int height,
              const unsigned char *map, uint32_t seed);

/* 保留当前地图，重置蛇、食物、分数及速度；成功返回 1。 */
int game_reset(Game *game, uint32_t seed);

/* 每调用一次推进一个游戏逻辑帧；计时、键盘与绘制由外部完成。 */
StepResult game_step(Game *game, Direction requested);

/* 重新生成食物，只选择非障碍物、非蛇身的格子。成功返回 1。 */
int game_spawn_food(Game *game);

/* ==================== 状态查询（供 AI 和界面使用） ==================== */

int point_equal(Point a, Point b);
int game_in_bounds(const Game *game, Point p);
int game_is_wall(const Game *game, Point p); /* 越界也视为墙 */
int game_is_snake(const Game *game, Point p);
Point game_next_head(const Game *game, Direction requested);

/*
 * 判断下一步是否安全，不修改游戏状态。
 * 与 game_step 一样忽略非法方向及直接反向指令。
 * 不增长时允许蛇头移动到即将移走的蛇尾格。
 */
int game_can_move(const Game *game, Direction requested);

#endif
