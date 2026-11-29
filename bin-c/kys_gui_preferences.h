#pragma once
#include "kys_records.h"
#include <string>
namespace kysppc
{
struct GuiPreferences
{
    std::string title = "All Heros in Kam Yung's Stories";
    std::string version = "";
    const char* chineseFontPath = "resource/chinese.ttf";
    int chineseFontSize = 20;
    const char* englishFontPath = "resource/eng.ttf";
    int englishFontSize = 19;
    int chineseFontSpaceWidth = 10;
    int centerX = 400;
    int centerY = 225;
    int bigPngTile = 0;
    int fullscreen = 0;    // 是否全屏
    int resolutionX = 1280;
    int resolutionY = 720;
    int simple = 1;       // 是否简体
    int smooth = 1;       // 平滑设置: 0-完全不平滑, 1-仅标准分辨率不平滑, 2-任何时候都使用平滑
    int wmp4Pic = 0;    // 战场人物的静止贴图使用WMP中的图片，否则直接从fight中计算
    uint32 screenFlag = 0;
    int volume = 30, soundVolume = 30, sound3D = 1;    // 音乐音量, 音效音量, 是否启用3D音效
    int startMusic = 16;
    int sceneAnimationMode = 2;            // 0: off; legacy modes 1/2 use the session frame clock
    int cloudAmount = 60;    // 云的数量
    int walkSpeed = 10, walkSpeed2 = 10, battleSpeed = 10;    // 行走时的主延时, 如果觉得行走速度慢可以修改这里
    int worldAnimationEnabled = 1;                                             // 主地图动态效果
    int showSubsceneName = 0;                                  // 主地图是否显示当前子场景名称
    int showBattleHp = 1;                                      // 战斗时是否显示头顶血条
    int nightEffect = 0;                                        // 是否使用白昼和黑夜效果
    int exitGame = 1;                                           // 退出时的提问方式
    int expandGround = 1;
    TPosition titlePosition = { };
    TPosition openPicPosition = { -1, -1 };
    int beginTime = 0;                      // 游戏开始时间, 单位为分钟, 0~1439
    double nowTime = 0;
    bool loadingScene = false;    // 是否正在载入场景
    int saveNum = 0;                                  // 存档号, 未使用
    int cellPhone = 0;
    int screenRotate = 0;
    int showVirtualKey = 0;
    int virtualCrossX = 150, virtualCrossY = 250;
    int virtualKeySize = 60;
    int virtualAx = 0, virtualAy = 0;
    int virtualBx = 0, virtualBy = 0;
    int rendererDriverIndex = 0;
    int touchWalk = 1;
    int skipTalk = 0;
};
}
