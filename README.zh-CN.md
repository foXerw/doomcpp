# doomcpp

[English](README.md) · **简体中文**

doomcpp 是用 C++17 编写的经典 DOOM（1993）引擎实现。项目通过 SDL2 处理窗口、输入和音频，由 CPU 读取 WAD 地图和纹理数据，绘制墙面、地板、天花板和精灵。

项目支持 **Freedoom 第一阶段（Phase 1）** 的全部 36 张地图。游戏逻辑以 35 Hz 更新，两个逻辑帧之间通过摄像机插值平滑画面。想了解实现原理，可以从 [18 章中文开发指南](docs/guide/00-目录.md) 开始。

## Windows 快速开始

安装 Git、Visual Studio 2022（勾选 **使用 C++ 的桌面开发**）和 CMake 3.20 或更高版本。以下命令在 PowerShell 中运行。首次配置时会下载 doctest。

```powershell
git clone https://github.com/foXerw/doomcpp.git
cd doomcpp
New-Item -ItemType Directory -Force assets
```

### 准备游戏资源

下载 [Freedoom 第一阶段](https://freedoom.github.io/download.html)，将压缩包中的 **`freedoom1.wad`** 解压到仓库的 `assets/freedoom1.wad`。仓库不附带游戏资源。建议在配置 CMake 之前放好文件，这样 CTest 会自动注册地图和运行时测试。如果已经配置过，放好文件后重新执行配置命令即可。

### 编译与运行

使用 [vcpkg](https://github.com/microsoft/vcpkg) 安装 SDL2。已有 vcpkg 的用户可以跳过克隆和初始化步骤，并将下方的 `C:/vcpkg` 换成实际安装路径。

```powershell
git clone https://github.com/microsoft/vcpkg.git C:/vcpkg
C:/vcpkg/bootstrap-vcpkg.bat
C:/vcpkg/vcpkg.exe install sdl2:x64-windows
```

在仓库根目录执行以下命令。程序从当前工作目录查找 `assets/`。

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake
cmake --build build --config Release
./build/Release/doomcpp.exe
```

在标题画面按 **Enter** 开始。若想从 E1M2 开始并关闭声音，可以运行

```powershell
./build/Release/doomcpp.exe --warp E1M2 --nosound
```

## 操作说明

| 按键 | 功能 |
| --- | --- |
| W / S 或 ↑ / ↓ | 前进 / 后退 |
| A / D | 向左 / 向右平移 |
| ← / → | 左转 / 右转 |
| Shift | 奔跑 |
| F2 | 切换鼠标捕获和水平转向 |
| F11 | 切换无边框全屏 |
| F12 | 将游戏画面和相机信息保存到 `screenshots/`（同名 .bmp 和 .txt 文件） |
| 空格 | 开门、操作开关、使用出口 |
| Ctrl | 射击 |
| 1–8 | 切换武器 |
| G | 抛出桶，用于物理测试 |
| F5 / F9 | 快速存档 / 读取 `doomcpp-quicksave.dat` |
| Enter | 开始游戏、继续关卡或死亡后重试 |
| Esc | 退出 |

窗口可以自由缩放。320×200 的画面和状态栏按 8:5 比例居中显示，多余区域留黑。切出窗口时，游戏暂停模拟并释放鼠标。切回后按 F2 可重新捕获鼠标。

`--warp E#M#` 指定起始关卡。若资源包包含标题画面，仍需按 Enter 开始。`--nosound` 关闭声音。`--no-interpolation` 直接显示当前逻辑帧的视角。默认开启的摄像机插值最多会增加一个逻辑帧（约 29 毫秒）的显示延迟。

## 功能与开发历程

| 阶段 | 已完成功能 |
| --- | --- |
| P0 | 项目框架、定点数学、随机数和 SDL2 窗口 |
| P1 | WAD 文件头、数据块目录和缓存 |
| P2a | 地图加载与二维自动地图 |
| P2b | BSP 遍历和三维墙面投影 |
| P3a | 通过 PLAYPAL、PNAMES、贴片和 TEXTURE1/2 合成墙面纹理 |
| P3b | 地板与天花板可见区域、动态纹理、天空和距离明暗 |
| P3c | BLOCKMAP 碰撞检测与视点高度 |
| P3d | 地平线接缝、天空填充、楼梯视点与诊断工具 |
| P3.5 | BAM 角度查表与定点碰撞计算 |
| P3.5d | 上层墙面、纵向纹理方向和平面缝隙修复 |
| P4 | 精灵缓存、投影、透明遮罩、旋转与镜像 |
| P5a | 逻辑更新、动态对象与物理模拟 |
| P5b | 战斗、伤害、物品拾取和状态栏 |
| P6a | 门、电梯、移动地板与天花板、传送、开关和触发器 |
| P6b | 敌人视野、追踪、攻击、内斗与首领事件 |
| P7 | 战役流程、关卡结算、音效、MIDI 音乐和存档 |
| P8 | 渲染、碰撞与资源检查，危险地面、光照和物品补全 |
| P9 | 后期地图、统一地图线动作分发、特殊动作 61/112 和可达性诊断 |

### 实现说明

- **渲染**。 `r_bsp`、`r_plane` 和 `r_things` 使用浮点数，移动与碰撞采用 16.16 定点数。渲染器支持多贴片纹理合成、SKY1 天空、逐像素精灵遮挡，并在帧间复用深度和平面缓冲区。
- **移动与地图**。移动包含惯性、摩擦、沿墙滑动、视角起伏和击退。地板升降时，角色脚下的支撑高度随之更新。支持挤压伤害、跨线传送（125/126）、危险地面和动态灯光。防辐射服可以延长危险地面的伤害间隔。
- **敌人**。 `src/play/p_enemy.cpp` 负责视线判断、唤醒、追踪、绕障、攻击、受伤后切换目标和首领事件。最后一个首领死亡后，E1M8 和 E4M8 会降低标签为 666 的地板，E2M8 和 E3M8 则直接结束关卡。
- **战役流程**。支持普通与隐藏出口、跨关保留物品、钥匙卡、背包、护甲和强化道具。M9 返回 M4，M8 推进到下一章，E4M8 结束战役。结算页显示击杀、物品和秘密区域的完成比例。快速存档保存物品栏、活动对象、目标关系、移动机关、区域高度和秘密区域状态。
- **音频**。八通道 SDL 混音器处理 67 个带 DMX 文件头的 Freedoom 音效。内置合成器播放关卡、结算和胜利画面的 MIDI 音乐。

## 测试

单元测试使用自制数据，无需 WAD。配置 CMake 时若存在 `assets/freedoom1.wad`，CTest 还会注册运行时、AI、战役、音频测试和地图检查。

```powershell
ctest --test-dir build -C Release --output-on-failure
```

### 渲染回归测试

```powershell
ctest --test-dir build -C Release --output-on-failure -R 'Splitting a wall|moving opening|single convex room|Floor texels|Moving sprites|Reused view buffers|Recycled plane columns'
```

测试在 81 个视角下对比完整墙面和分段墙面，在 72 个旋转角度下对比整行与分段绘制的地板。还会检查动态开口、精灵遮挡、无分割节点的房间、视口缩放、光照变化和缓存复用。

安装 Freedoom 资源后，可单独运行动态视角检查。

```powershell
ctest --test-dir build -C Release --output-on-failure -R motion_audit
```

`--motionaudit` 在 36 张地图上各运行 150 个逻辑步，保留真实透明度并关闭补缝。如果存在未绘制像素或路线未完成，检查就会失败，并报告地图和问题最严重的步数（从 0 开始）。`--renderaudit` 则将透明像素强制绘制为不透明，以便单独排查几何缺口。这两项检查都不代表已完成整场战役的通关验证。

## 诊断工具

以下示例在仓库根目录运行。图像命令会写入指定路径，若要保留旧截图，请更换文件名。

### 运行时、AI、战役和音频冒烟测试

```powershell
./build/Release/doomcpp.exe --smoketest assets/freedoom1.wad
./build/Release/doomcpp.exe --aittest assets/freedoom1.wad
./build/Release/doomcpp.exe --campaigntest assets/freedoom1.wad
./build/Release/doomcpp.exe --soundtest assets/freedoom1.wad
```

### 标题、关卡、精灵和结算画面截图

```powershell
./build/Release/doomcpp.exe --dumptitle assets/freedoom1.wad dumptitle.bmp
./build/Release/doomcpp.exe --dumpframe-map assets/freedoom1.wad E1M2 dumpframe-map.bmp
./build/Release/doomcpp.exe --dumpmobs assets/freedoom1.wad prefix_ 150
./build/Release/doomcpp.exe --dumpintermission assets/freedoom1.wad dumpintermission.bmp
```

### 画面覆盖、碰撞和资源检查

```powershell
./build/Release/doomcpp.exe --gapscan assets/freedoom1.wad
./build/Release/doomcpp.exe --gapscan-map assets/freedoom1.wad E3M7 240 -1280 -64 gapscan-map.bmp
./build/Release/doomcpp.exe --motionaudit assets/freedoom1.wad
./build/Release/doomcpp.exe --renderaudit assets/freedoom1.wad --poses 40 --angles 6
./build/Release/doomcpp.exe --clipaudit assets/freedoom1.wad --seeds 25 --steps 150
./build/Release/doomcpp.exe --assetaudit assets/freedoom1.wad
```

### 屏幕列追踪、合成墙面纹理和原始贴片

```powershell
./build/Release/doomcpp.exe --colprobe assets/freedoom1.wad E1M6 120 960 -512 187
./build/Release/doomcpp.exe --dumptex assets/freedoom1.wad AQTRIM05 dumptex.bmp
./build/Release/doomcpp.exe --dumppatch assets/freedoom1.wad STBAR dumppatch.bmp
```

`--dumpframe-map` 和 `--gapscan` 可在末尾追加角度（单位为度），再按需追加 X、Y 坐标。`--colprobe` 依次接收地图名、角度、X、Y 和屏幕列号。`--reachtest` 与 `--solvetest` 用于辅助分析地图可达性和通关路径。

## 开发指南

[中文开发指南](docs/guide/00-目录.md) 共 18 章，结合伪代码、设计取舍和项目实例介绍各子系统。想了解测试方法，可以先看[第 16 章《验证方法论》](docs/guide/16-验证方法论.md)。想了解项目如何迭代，可以阅读[第 18 章《开发流程》](docs/guide/18-开发流程.md)。

## 已知限制

- MIDI 合成器近似还原乐器音色，未模拟 OPL/DMX。
- 标题画面没有章节、难度、选项或读档菜单。状态栏头像为静态，结算界面使用黑色背景和状态栏字体。
- 敌人直接追踪目标，遇障碍时尝试向左右偏转 45° 或 90°，受阻时可以开门。
- 部分地图线动作仍未完整实现，包括静音挤压机关、阶梯生成、灯光标签和与门联动的区域灯光（1/2/4/15/16）。阶梯目前将各标记区域升高 8 个单位。动作 48 和 123 的含义尚未确定，未按传送处理。
- 动态装饰物只显示首帧，尚未实现传送雾效。危险地面的伤害值和灯光周期由本项目自行设定。
- 垂直方向采用自动瞄准，鼠标仅控制水平转向。

## 许可证

GPL-3.0。本引擎是 id Software 于 1997 年发布的 GPL 版 DOOM 源代码的衍生作品。详见 [LICENSE](LICENSE)。
