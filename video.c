// 可选的演示录制工具。编译时按 README 链接游戏和网络模块。
// 将窗口绘制函数复用到离屏画布，不需要控制鼠标或键盘。
#define VIDEO
#include "main.c"
#include <assert.h>
static FILE *stream;
static int count;
static void scene(int seconds,const wchar_t *caption){
    for(int i=0;i<seconds*6;i++){
        if(state==PLAY || state==REPLAY) advance();
        draw();
        box(0,598,1000,62,0,BG);
        label(30,610,21,WHITE,caption);
        GdiFlush();
        if(count==0 || count==660){
            char filename[32];
            sprintf(filename,"frame%d.raw",count);
            FILE *f=fopen(filename,"wb");
            fwrite(pixels,4,660000,f);
            fclose(f);
        }
        assert(fwrite(pixels,4,660000,stream)==660000);
        count++;
    }
}
int main(void){
    recording=1;
    canvas();
    menu();
    stream=_popen("ffmpeg -loglevel error -y -f rawvideo -pix_fmt bgra -s 1000x660 -r 6 -i - -c:v libx264 -threads 3 -preset veryfast -crf 16 -pix_fmt yuv420p -movflags +faststart Demo.mp4","wb");
    assert(stream);
    scene(6,L"第 19 题    /    贪吃蛇双人对战与 AI 蛇    ·    程序自动演示");
    key('2');scene(4,L"按 1、2、3 切换模式，左侧预览会随选择改变。");
    key('3');scene(4,L"AI 演示中，绿色圆点标记通往食物的路径。");
    key('1');key(VK_RETURN);
    scene(2,L"01    单人挑战    /    向右前进，吃下第一颗普通果。");
    key(VK_SPACE);
    scene(6,L"按空格暂停。得分增加 1，长度变为 5，移动间隔从 180 降至 175 毫秒。");
    key(VK_SPACE);key(VK_DOWN);scene(1,L"按下方向键转弯。");
    key(VK_LEFT);scene(3,L"继续向左，撞墙会结束本局。");
    scene(4,L"结算时按 R 回放，按 Enter 重新开始，按 Esc 返回菜单。");
    key('R');scene(6,L"回放复用开局状态和每一步方向，复现吃果、转弯与碰撞。");
    key(VK_ESCAPE); key(VK_RIGHT);
    scene(4,L"02    无界穿越    /    地图首行 WRAP 表示边界相连。");
    key(VK_RETURN);scene(8,L"观察右边界，蛇头从右侧离开后，会从左侧重新出现。");
    key(VK_ESCAPE);key(VK_LEFT);key('2');
    scene(5,L"03    双人对战    /    绿色 P1 用 WASD，蓝色 P2 用方向键。");
    key(VK_RETURN);scene(2,L"两边都不转向，蛇头同时进入同一格。");
    assert(g.dead==3);
    scene(5,L"两条蛇同时死亡，局分仍为 0 比 0，平局重赛。");
    key(VK_RETURN);key('S');key(VK_UP);
    scene(1,L"绿蛇按 S 吃到慢，蓝蛇按 ↑ 吃到快。各自变速 20 步。");
    assert(g.p[0].boost<0 && g.p[1].boost>0);
    key(VK_SPACE);
    scene(4,L"快缩短移动间隔，慢延长移动间隔。主菜单按 I 可关闭道具。");
    key(VK_SPACE);
    scene(2,L"绿蛇拿到剪，蓝蛇缩短至 3 节。");
    assert(g.p[1].len==3);
    assert(wins[0]==1);
    scene(4,L"P2 先撞上边界，P1 赢得第一局。");
    key(VK_RETURN);key('S');key(VK_UP);scene(3,L"下一局重新生成蛇身，保留局分。");
    assert(wins[0]==2);
    scene(5,L"P1 先拿到两胜，整场结束。正式游戏会把每局战绩写入 history.txt。");
    key(VK_ESCAPE);key(VK_RIGHT);key(VK_RIGHT);key('3');
    scene(5,L"04    障碍花园    /    灰色方块由地图文件中的井号生成。");
    key(VK_RETURN);
    scene(8,L"AI 每步执行一次广度优先搜索，优先寻找距离最近的可达食物。");
    scene(8,L"金色奖励果值 5 分。右下方的进度条表示剩余时间。");
    key('V');scene(6,L"按 V 隐藏规划路径，蛇仍然自主移动。");
    key('V');scene(8,L"再次按 V 显示路径。搜索时跳过墙、障碍和蛇身。");
    scene(8,L"每个格子只入队一次，记录它来自哪个格子，就能从食物倒推路线。");
    scene(8,L"如果找不到食物，AI 比较各方向能到达的空格数，优先走向大空间。");
    scene(6,L"右侧显示步数和长度，可用测试程序进行批量统计。");
    key(VK_ESCAPE);key('T');
    scene(8,L"05    百局赛    /    寻食策略对战谨慎策略，每两局交换出生位置。");
    scene(6,L"谨慎策略额外检查下一步的活动空间。两条蛇同时死亡记为平局。");
    key(VK_ESCAPE);key(VK_RIGHT);key('1');
    scene(6,L"06    自定义地图    /    用文本编辑器打开 maps/custom.txt。");
    scene(6,L"保留 20 行，每行 30 格。英文句点是空地，井号是障碍，避开出生点。");
    key(VK_RETURN);scene(4,L"每次开局重新加载。这里蛇头撞到了自定义的竖墙。");
    key(VK_ESCAPE);key('3');key(VK_LEFT);key(VK_RETURN);
    scene(10,L"验收复测可运行 test.bat，查看障碍地图 20 局的步数和平均值。");
    scene(8,L"演示使用固定种子与脚本输入，按每秒 6 步展示。实际游戏会随长度加速。");
    scene(7,L"按 Esc 返回主菜单。选择模式与地图后，按 Enter 即可开始新一局。");
    key(VK_ESCAPE);
    WSADATA w;
    assert(!WSAStartup(MAKEWORD(2,2),&w));
    socketOK=1;
    key('H'); ipIndex=ipCount-1;
    scene(6,L"07    联机    /    主机按 H，Tab 选局域网地址，回车建房。127.0.0.1 仅供本机测试。");
    key(VK_ESCAPE); key('J');
    strcpy(address,"127.0.0.1");
    scene(6,L"客机按 J，输入主机的局域网 IPv4 后回车。双方连接后由主机按回车开局。");
    key(VK_ESCAPE);
    WSACleanup();
    fprintf(stderr,"%d frames\n",count);
    return _pclose(stream);
}
