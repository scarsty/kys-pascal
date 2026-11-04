#pragma once
// kys_type.h - 类型定义与全局变量声明
// 对应 kys_type.pas

#include <SDL3/SDL.h>
#include <SDL3_mixer/SDL_mixer.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "kys_runtime.h"

struct TPNGIndex
{
    int16_t Num = 0, Frame = 0, x = 0, y = 0, Loaded = 0, UseGRP = 0;
    SDL_Surface** CurPointer = nullptr;
};

// ---- 函数指针类型 ----
using TPInt1 = void (*)(GameRuntime&, int);

// ---- 全局变量 ----
// 大数组使用extern（定义在kys_type.cpp），其余使用C++17 inline变量

// 程序路径

// MOD系统
// 0-原版; 11-小猪闯江湖, 12-苍龙逐日; 21-天书奇侠, 22-菠萝三国, 23-笑梦游记; 31-再战江湖; 41-PTT; 51-魏征; 71-天书劫; 81-真龙觉醒; 91-问情; 100-其他
inline std::string TitleString = "All Heros in Kam Yung's Stories";
inline std::string VersionStr = "";

// 字体
inline const char* CHINESE_FONT = "resource/chinese.ttf";
inline int CHINESE_FONT_SIZE = 20;
inline const char* ENGLISH_FONT = "resource/eng.ttf";
inline int ENGLISH_FONT_SIZE = 19;
inline int CHNFONT_SPACEWIDTH = 10;

// 屏幕中心
inline int CENTER_X = 400;
inline int CENTER_Y = 225;

// 游戏常数
// 程序中的x,y与修改器所见相反: 所有游戏数据均是先Y后X; 此处使用类似数学右旋坐标系而非计算机左旋坐标系
// 以下3个常数实际并未使用, 不能由ini文件指定

// 调色板
// 默认调色板数据; 第一个色调及顺序变化, 第二个仅色调变化, 第三个不可变
inline uint8_t ACol[769] = { };
inline uint8_t ACol1[769] = { };
inline uint8_t ACol2[769] = { };

// 大地图数据 (extern - 大数组)

// 游戏状态

// 角色/物品/场景/武功/商店 (extern - 大数组, 均远大于原有容量)

// Native file sections follow these packed records, in this order.


// 场景/事件数据 (extern - 巨大数组)
// SData[scene][layer][x][y]: 0-地面, 1-建筑, 2-物品, 3-事件, 4-建筑高度, 5-物品高度

// 战场地图
// BField[layer][x][y]: 0-地面, 1-建筑, 2-人物, 3-可否被选中, 4-攻击范围, 5-未使用, 6-标记第一次移动时不能到达的位置, 7-标记敌人身边

// 列表

// 图像与界面设置
inline int BIG_PNG_TILE = 0;
inline int FULLSCREEN = 0;    // 是否全屏
inline int RESOLUTIONX = 1280;
inline int RESOLUTIONY = 720;
inline int SIMPLE = 1;       // 是否简体
inline int SMOOTH = 1;       // 平滑设置: 0-完全不平滑, 1-仅标准分辨率不平滑, 2-任何时候都使用平滑
inline int WMP_4_PIC = 0;    // 战场人物的静止贴图使用WMP中的图片，否则直接从fight中计算

// SDL运行时对象
inline SDL_Event event = { };
inline bool BattleAutoEscapePressed = false;    // 自动战斗中ESC被按下的标志（防止事件被后续事件覆盖）
inline TTF_Font* ChineseFont = nullptr;
inline TTF_Font* EnglishFont = nullptr;

inline uint32 ScreenFlag = 0;
inline SDL_Surface* screen = nullptr;         // 主画面
inline SDL_Surface* freshscreen = nullptr;    // 用于菜单/事件中快速重画的画面
inline SDL_Window* window = nullptr;
inline SDL_Renderer* render = nullptr;
inline SDL_Texture* screenTex = nullptr;

// 重画场景和战场的图形映像; 实时重画效率较低, 故首先生成映像, 需要时载入
// ImgBBuild仅保存建筑层以方便快速载入
inline SDL_Surface* ImgScene = nullptr;
inline SDL_Surface* ImgSceneBack = nullptr;
inline SDL_Surface* ImgBField = nullptr;
inline SDL_Surface* ImgBBuild = nullptr;
inline std::vector<int16_t> BlockImg;    // 场景和战场的遮挡信息
inline std::vector<int16_t> BlockImg2;
inline TPosition BlockScreen;

inline int MPicAmount = 0, SPicAmount = 0, BPicAmount = 0;
inline int EPicAmount = 0, CPicAmount = 0, FPicAmount = 0, HPicAmount = 0;

// 贴图数据
inline std::vector<uint8_t> MPic, SPic, WPic, EPic, HPic, CPic, TitlePic;
inline std::vector<int> MIdx, SIdx, WIdx, EIdx, HIdx, CIdx, TitleIdx;

inline std::vector<uint8_t> FPic[1000];
inline std::vector<int> FIdx[1000];

inline std::vector<SDL_Surface*> MPNGTile, SPNGTile, BPNGTile, EPNGTile, CPNGTile, TitlePNGTile;
inline std::vector<SDL_Surface*> FPNGTile[1000];

inline SDL_Surface* MSurface = nullptr;
inline SDL_Surface* SSurface = nullptr;
inline std::vector<SDL_Surface*> HeadSurface;    // 用于画头像
inline std::vector<SDL_Surface*> BHead;
inline std::vector<SDL_Surface*> ItemSurface;

inline std::map<int, SDL_Surface*> fonts;

// 音频
inline int VOLUME = 30, VOLUMEWAV = 30, SOUND3D = 1;    // 音乐音量, 音效音量, 是否启用3D音效
inline std::vector<MIX_Audio*> Music;
inline std::vector<MIX_Audio*> ESound;
inline std::vector<MIX_Audio*> ASound;
inline int StartMusic = 16;
inline int NowMusic = -1;            // 正在播放的音乐

// 事件变量

// 场景动画
inline int SCENEAMI = 2;            // 场景内动态效果处理方式: 0-关闭, 1-打开, 2-用另一线程处理

// 云
inline int CLOUD_AMOUNT = 60;    // 云的数量
inline std::vector<TCloud> Cloud;

// 系统设置
inline int WALK_SPEED = 10, WALK_SPEED2 = 10, BATTLE_SPEED = 10;    // 行走时的主延时, 如果觉得行走速度慢可以修改这里
inline int MMAPAMI = 1;                                             // 主地图动态效果
inline int SHOW_SUBSCENE_NAME = 0;                                  // 主地图是否显示当前子场景名称
inline int SHOW_BATTLE_HP = 1;                                      // 战斗时是否显示头顶血条
inline int NIGHT_EFFECT = 0;                                        // 是否使用白昼和黑夜效果
inline int EXIT_GAME = 1;                                           // 退出时的提问方式
inline int EXPAND_GROUND = 1;

// 标题/开场位置
inline TPosition TitlePosition = { };
inline TPosition OpenPicPosition = { -1, -1 };

// SDL同步
inline SDL_Mutex* mutex = nullptr;
inline uint32 ChangeColorList[2][21] = { };    // 替换色表, 无用
inline bool AskingQuit = false;                // 是否正在提问退出
inline int BeginTime = 0;                      // 游戏开始时间, 单位为分钟, 0~1439
inline double NowTime = 0;
inline bool LoadingScene = false;    // 是否正在载入场景

// 行走/场景状态
inline int gotoevent = -1;
inline int SaveNum = 0;                                  // 存档号, 未使用

// 战斗
// Brole[n]: 0-人物序号, 1-敌我, 2/3-坐标, 4-面对方向, 5-是否仍在战场, 6-可移动步数, 7-是否行动完毕, 8-贴图(未使用), 9-头上显示数字, 13-已获得经验, 14-是否自动战斗

// 寻路

// 物品列表
inline int16_t ItemList[501] = { };    // 物品显示使用的列表

// 扩展地面
extern int16_t ExGround[64][64];    // 用来使场景边缘的显示效果改善
inline int ImageWidth = 0, ImageHeight = 0;

// 手柄
inline uint32 JOY_RETURN = 0, JOY_ESCAPE = 0;
inline uint32 JOY_LEFT = 0, JOY_RIGHT = 0, JOY_UP = 0, JOY_DOWN = 0;
inline uint32 JOY_MOUSE_LEFT = 0, JOY_AXIS_DELAY = 0;

// 触控/手机
inline int CellPhone = 0;
inline int ScreenRotate = 0;
inline int FingerCount = 0;      // 双指操作计数
inline uint32 FingerTick = 0;    // 双指操作间隔
inline bool FreeWalking = false;
inline bool BattleSelecting = false;    // 是否处于战场上选择

// 虚拟按键（手机模式）
inline int ShowVirtualKey = 0;
inline uint32 VirtualKeyValue = 0;
//inline int VirtualKeyUState = 0, VirtualKeyDState = 0, VirtualKeyLState = 0, VirtualKeyRState = 0, VirtualKeyAState = 0, VirtualKeyBState = 0;    //0: 无按键, 1: 经过, 2: 按下
inline int VirtualCrossX = 150, VirtualCrossY = 250;
inline int VirtualKeySize = 60;
inline int VirtualAX = 0, VirtualAY = 0;
inline int VirtualBX = 0, VirtualBY = 0;
inline SDL_Surface* VirtualKeyU = nullptr;    // 虚拟按键图像
inline SDL_Surface* VirtualKeyD = nullptr;
inline SDL_Surface* VirtualKeyL = nullptr;
inline SDL_Surface* VirtualKeyR = nullptr;
inline SDL_Surface* VirtualKeyA = nullptr;
inline SDL_Surface* VirtualKeyB = nullptr;

// 其他系统变量
inline int RENDERER = 0;
inline int TouchWalk = 1;
inline int SkipTalk = 0;

// 色值蒙版
constexpr uint32 RMask = 0xFF0000;
constexpr uint32 GMask = 0xFF00;
constexpr uint32 BMask = 0xFF;
constexpr uint32 AMask = 0xFF000000;
