#include "game.h"

#include <stddef.h>
#include <string.h>

/* ==================== 基础函数 ==================== */

static const int dx[4] = {0, 1, 0, -1};
static const int dy[4] = {-1, 0, 1, 0};

static Point invalid_point(void)
{
    Point p = {-1, -1};
    return p;
}

int point_equal(Point a, Point b)
{
    return a.x == b.x && a.y == b.y;
}

int game_in_bounds(const Game *game, Point p)
{
    return game != NULL &&
           p.x >= 0 && p.x < game->width &&
           p.y >= 0 && p.y < game->height;
}

int game_is_wall(const Game *game, Point p)
{
    if (!game_in_bounds(game, p))
        return 1;
    return game->walls[p.y][p.x] != 0;
}

int game_is_snake(const Game *game, Point p)
{
    if (!game_in_bounds(game, p))
        return 0;
    return game->occupied[p.y][p.x] != 0;
}

/* ==================== 蛇身与循环队列 ==================== */

void snake_clear(Snake *snake)
{
    if (snake == NULL)
        return;
    snake->tail = 0;
    snake->length = 0;
    snake->direction = DIR_RIGHT;
}

int snake_push_head(Snake *snake, Point p)
{
    int index;

    if (snake == NULL || snake->length >= GAME_MAX_CELLS)
        return 0;

    /* 新蛇头的位置正好是队尾后面的第一个空位。 */
    index = (snake->tail + snake->length) % GAME_MAX_CELLS;
    snake->body[index] = p;
    snake->length++;
    return 1;
}

int snake_pop_tail(Snake *snake, Point *removed)
{
    if (snake == NULL || snake->length == 0)
        return 0;

    if (removed != NULL)
        *removed = snake->body[snake->tail];

    /* 不搬动数组中的其他元素，只移动队列起始下标。 */
    snake->tail = (snake->tail + 1) % GAME_MAX_CELLS;
    snake->length--;
    return 1;
}

Point snake_get(const Snake *snake, int index)
{
    if (snake == NULL || index < 0 || index >= snake->length)
        return invalid_point();

    return snake->body[(snake->tail + index) % GAME_MAX_CELLS];
}

Point snake_head(const Snake *snake)
{
    if (snake == NULL)
        return invalid_point();

    return snake_get(snake, snake->length - 1);
}

Point snake_tail(const Snake *snake)
{
    return snake_get(snake, 0);
}

/* ==================== 食物生成 ==================== */

/* Xorshift32：不依赖全局 rand()，方便 AI 进行可重复测试。 */
static uint32_t next_random(Game *game)
{
    uint32_t x = game->rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    game->rng_state = x;
    return x;
}

int game_spawn_food(Game *game)
{
    int x, y;
    int free_count = 0;
    int selected;

    if (game == NULL)
        return 0;

    /* 统计所有可放食物的格子，避免地图接近填满时无限重试。 */
    for (y = 0; y < game->height; y++) {
        for (x = 0; x < game->width; x++) {
            if (!game->walls[y][x] && !game->occupied[y][x])
                free_count++;
        }
    }

    game->has_food = 0;
    game->food = invalid_point();

    if (free_count == 0)
        return 0;

    /* 随机选中第 selected 个空格。 */
    selected = (int)(next_random(game) % (uint32_t)free_count);

    for (y = 0; y < game->height; y++) {
        for (x = 0; x < game->width; x++) {
            if (!game->walls[y][x] && !game->occupied[y][x]) {
                if (selected == 0) {
                    game->food = (Point){x, y};
                    game->has_food = 1;
                    return 1;
                }
                selected--;
            }
        }
    }

    return 0;
}

/* ==================== 初始化及重置 ==================== */

/*
 * 尝试在指定蛇头位置沿指定方向放置初始蛇。
 * 先完整检查所有格子，再写入队列。
 */
static int place_snake(Game *game, Point head, Direction direction)
{
    int i;
    Point p;

    for (i = 0; i < GAME_INITIAL_LENGTH; i++) {
        p.x = head.x - i * dx[direction];
        p.y = head.y - i * dy[direction];
        if (game_is_wall(game, p))
            return 0;
    }

    /* 从尾到头入队。 */
    for (i = GAME_INITIAL_LENGTH - 1; i >= 0; i--) {
        p.x = head.x - i * dx[direction];
        p.y = head.y - i * dy[direction];
        snake_push_head(&game->snake, p);
        game->occupied[p.y][p.x] = 1;
    }

    game->snake.direction = direction;
    return 1;
}

int game_reset(Game *game, uint32_t seed)
{
    int x, y, d;
    int placed = 0;
    const Direction directions[4] = {
        DIR_RIGHT, DIR_DOWN, DIR_LEFT, DIR_UP
    };

    if (game == NULL ||
        game->width <= 0 || game->width > GAME_MAX_WIDTH ||
        game->height <= 0 || game->height > GAME_MAX_HEIGHT)
        return 0;

    snake_clear(&game->snake);
    memset(game->occupied, 0, sizeof(game->occupied));
    game->score = 0;
    game->delay_ms = GAME_INITIAL_DELAY;
    game->status = GAME_RUNNING;
    game->has_food = 0;
    game->food = invalid_point();
    /* Xorshift 的初始状态不能为 0。 */
    game->rng_state = seed != 0 ? seed : UINT32_C(2463534242);

    /* 优先放在地图中央，面向右方。 */
    placed = place_snake(game,
                         (Point){game->width / 2, game->height / 2},
                         DIR_RIGHT);

    /* 中央被墙挡住时，搜索其他能容纳初始蛇的位置和方向。 */
    for (y = 0; y < game->height && !placed; y++) {
        for (x = 0; x < game->width && !placed; x++) {
            for (d = 0; d < 4 && !placed; d++)
                placed = place_snake(game, (Point){x, y}, directions[d]);
        }
    }

    if (!placed) {
        game->status = GAME_LOST;
        return 0;
    }

    /* 极小地图可能在初始化时就被蛇填满。 */
    if (!game_spawn_food(game))
        game->status = GAME_WON;

    return 1;
}

int game_init(Game *game, int width, int height,
              const unsigned char *map, uint32_t seed)
{
    int x, y;

    if (game == NULL || width <= 0 || width > GAME_MAX_WIDTH ||
        height <= 0 || height > GAME_MAX_HEIGHT)
        return 0;

    memset(game, 0, sizeof(*game));
    game->width = width;
    game->height = height;

    if (map != NULL) {
        for (y = 0; y < height; y++) {
            for (x = 0; x < width; x++)
                game->walls[y][x] = map[y * width + x] != 0;
        }
    }

    return game_reset(game, seed);
}

/* ==================== 移动与碰撞检测 ==================== */

/* 禁止蛇立即掉头。无效指令等价于保持当前方向。 */
static Direction effective_direction(const Snake *snake, Direction requested)
{
    Direction current = snake->direction;

    if (requested < DIR_UP || requested > DIR_LEFT)
        return current;

    if (snake->length > 1 &&
        (current + 2) % 4 == (int)requested)
        return current;

    return requested;
}

Point game_next_head(const Game *game, Direction requested)
{
    Point p;
    Direction direction;

    if (game == NULL || game->snake.length == 0)
        return invalid_point();

    p = snake_head(&game->snake);
    direction = effective_direction(&game->snake, requested);
    p.x += dx[direction];
    p.y += dy[direction];

    return p;
}

static int will_grow(const Game *game, Point next)
{
    return game->has_food && point_equal(next, game->food);
}

static StepResult check_collision(const Game *game, Point next)
{
    if (game_is_wall(game, next))
        return STEP_HIT_WALL;

    if (game_is_snake(game, next)) {
        /*
         * 一般移动时蛇尾会离开原来的格子，
         * 因此移动到旧蛇尾是允许的。
         * 吃食物时蛇尾不移动，不能使用该例外。
         */
        if (!will_grow(game, next) &&
            point_equal(next, snake_tail(&game->snake)))
            return STEP_MOVED;

        return STEP_HIT_BODY;
    }

    return STEP_MOVED;
}

int game_can_move(const Game *game, Direction requested)
{
    if (game == NULL || game->status != GAME_RUNNING ||
        game->snake.length == 0)
        return 0;

    return check_collision(game, game_next_head(game, requested))
           == STEP_MOVED;
}

/* 每吃一个食物就加速，达到最小间隔后不再加速。 */
static void increase_speed(Game *game)
{
    game->delay_ms -= GAME_SPEED_UP;
    if (game->delay_ms < GAME_MIN_DELAY)
        game->delay_ms = GAME_MIN_DELAY;
}

StepResult game_step(Game *game, Direction requested)
{
    Point next, old_tail;
    StepResult collision;
    int grow;

    if (game == NULL || game->status != GAME_RUNNING ||
        game->snake.length == 0)
        return STEP_STOPPED;

    next = game_next_head(game, requested);
    collision = check_collision(game, next);

    /* 先检测，再修改蛇身，避免碰撞后破坏现场。 */
    if (collision != STEP_MOVED) {
        game->status = GAME_LOST;
        return collision;
    }

    grow = will_grow(game, next);
    game->snake.direction = effective_direction(&game->snake, requested);

    if (!grow) {
        /* 普通移动：先删除蛇尾，再加入新蛇头，长度保持不变。 */
        snake_pop_tail(&game->snake, &old_tail);
        game->occupied[old_tail.y][old_tail.x] = 0;
    }

    /* 增长时不删除蛇尾，只加入新蛇头，长度增加 1。 */
    snake_push_head(&game->snake, next);
    game->occupied[next.y][next.x] = 1;

    if (grow) {
        game->score += GAME_FOOD_SCORE;
        increase_speed(game);

        if (!game_spawn_food(game)) {
            game->status = GAME_WON;
            return STEP_WON;
        }

        return STEP_ATE;
    }

    return STEP_MOVED;
}
