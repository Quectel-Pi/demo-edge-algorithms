# 驾驶员监控（DMS）

本项目基于 **Quectel PI M2（RK3576）** 开发，集成 RK3576 驾驶员监控算法包（DMSEngine 与 4 个 NPU 模型）。程序采集舱内摄像头画面，逐帧送入算法推理，界面展示驾驶员状态、头部姿态、告警等级与告警历史。

工程将**算法**与**演示逻辑**分开：只有 dms_algorithm.cpp 接触算法 SDK，画面与行为标志均以接口形式暴露，后续可接入其他检测器或云端链路。

![UI 预览](assets/dms.png)

## 🎯 功能特点
* **八类行为状态**：遮挡、离座、打电话、抽烟、口罩、分心、闭眼、哈欠，由 SDK 逐帧给出
* **三级告警**：每个状态映射为低 / 中 / 高等级，DRIVER STATE 卡片显示当前最严重状态与当日告警计数
* **分层告警光效**：1 级在状态卡片外呼吸黄色光晕，2 级整屏淡黄低频呼吸，3 级整屏红色闪烁
* **两级去抖**：状态层时间滤波 + 显示层确认锁存，分类器抖动不会让光效反复闪烁
* **头部姿态**：Yaw / Pitch / Roll 三条双向滑条，中线为 0°，±90° 满格；SDK 偶尔不返回头姿时保留上一次有效读数
* **告警历史**：24 格视口，柱内显示姿态缩写与等级，可拖动浏览当天全部记录，满格后自动左移
* **姿态子页面**：POSTURE 按钮任何时候都可点开，列出全部姿态与对应等级，带 BACK 返回键，适配日夜主题
* **日夜主题**：06:00 / 18:00 自动切换，也可用 DAY / NIGHT 胶囊手动切换，手动选择保持到下一个边界
* **场景动画**：按下 START 后车道虚线滚动、车身上下起伏，停止检测时冻结在当前相位
* **夜间车灯**：一端暖黄色车灯配大范围路面光池，另一端红色车灯配小范围光池
* **启停控制**：START 开始检测，再次按下暂停推理（画面继续），EXIT 释放摄像头与算法资源

## ⚙️ 工作原理
1. **采集**：采集线程打开第一个可用的摄像头设备，持续取帧并发布到单槽 FrameHub
2. **推理**：算法线程取最新帧调用 DMSEngine::inference，通过 resultReady 把 PersonStatus_t 与 DMSResult_t 发回界面；GUI 线程不阻塞在推理上
3. **稳定化**：行为标志先经过时间滤波（2/3 级状态及抽烟、哈欠），再由显示层锁存决定状态文字、柱形条与光效同帧出现
4. **生命周期**：点击 **START** 打开引擎开关，再次点击进入驻车状态（丢帧、界面保持刷新），**EXIT** 结束线程并调用 DMSEngine::uinit

## 📋 系统要求
* 硬件：**Quectel PI M2（RK3576）** + USB摄像头 + 显示器
* 系统：**Debian 13（aarch64）**
* 依赖：**RK3576 DMS SDK**（自带 OpenCV 头文件与运行库）
* 本仓库**不包含**算法包及其授权文件，请自行向算法供应方获取后放到工程根目录的 sdk/

## 🚀 安装与运行
**1. 准备算法包**
工程要求如下目录结构：

```text
sdk/
├── include/DMSEngine.h
├── lib/libdms_v2.so  libopencv_world.so  librknnrt.so
│      libauthorization.so  libfile_decryption.so
└── model/rknn/RK3576/yolo11n_q_3576_enc.rknn  call_q_3576_enc.rknn
faceland_q_3576_enc.rknn  head_q_3576_enc.rknn
```

**2. 安装编译环境**

```bash
bash scripts/download_toolchain.sh        # 自动检测并按需安装/升级依赖
```

脚本逐项检测，只安装缺失或版本过低的部分：

| 依赖 | 检测方式 | 处理 |
| --- | --- | --- |
| g++ / make | 命令存在 + C++17 编译探测 | 缺失或不支持 C++17 时安装 build-essential |
| cmake | cmake --version ≥ 3.16 | 版本过低则升级 |
| Qt 6 Widgets | pkg-config --modversion Qt6Widgets ≥ 6.2 | 缺失或过低则安装 / 升级 qt6-base-dev |
| xcb 平台插件 | dpkg-query 查询 libxcb-cursor0 | 缺失则安装 |
| 通用工具 | curl / tar / libssl-dev / libcurl4-openssl-dev / xz-utils | 缺失则安装 |
| 交叉工具链 | x86_64 主机检查 Linaro GCC 13 | 缺失则下载并解压 |

在板端（aarch64）执行即可完成全部依赖准备。

OpenCV 无需单独安装：算法包已自带 sdk/include/opencv2 头文件与 sdk/lib/libopencv_world.so，CMake 直接链接该库。

**3. 构建**

```bash
bash scripts/build.sh
```

**4. 运行**

```bash
bash scripts/run.sh
```

run.sh 会自动完成运行环境准备：
* 导出授权文件路径，缺失时创建 .runtime/ 目录
* 仅在需要时修复 build/ 与 .runtime/ 属主，只需输入一次 sudo 密码
* 检查摄像头访问权限，缺少 video 组时给出明确提示
* 设置 LD_LIBRARY_PATH 指向 sdk/lib 并启动程序

**摄像头权限**（采集报权限不足时）：将当前用户加入 video 组并重新登录。

```bash
sudo usermod -aG video "$USER"
```

## 🎛️ 使用说明
1. **启动**：运行 bash scripts/run.sh，窗口打开后引擎在后台加载
2. **开始检测**：点击 **START**，状态文字从 PARKED 切换为实时状态，场景开始运动，逐帧判定告警
3. **查看姿态等级**：任何时候点击 **POSTURE** 打开等级映射页，点击 **BACK** 返回
4. **切换主题**：点击摄像头卡片下方的 **DAY** / **NIGHT**，选择保持到下一个 06:00 或 18:00 边界
5. **浏览历史**：拖动 ALERT HISTORY 图表查看当天更早的告警
6. **暂停检测**：再次点击 **START**，推理暂停但画面继续
7. **退出**：点击 **EXIT**

## 🔧 配置参数
* **检测阈值**（在 src/dms_algorithm.cpp 中修改）：set_param(yolo_conf, yolo_iou, call_conf, call_iou, headpose_conf, headpose_iou)，当前为 0.30 / 0.35 / 0.35 / 0.40 / 0.25 / 0.35
* **判定窗口**：set_judge_param(JudgmentParams_t)；界面层另外对 2/3 级状态、抽烟与哈欠做 400 ms 时间滤波
* **告警等级**：src/main_window.cpp 中的 kStateLevel，按 SDK 位序为 {3, 3, 3, 1, 1, 2, 3, 1}
* **环境变量**：DMS_AUTH_CODE（授权码）、DMS_APP_ID（应用 ID）、DMS_LICENSE_FILE（授权文件路径，必须位于工程内部）
* **光效参数**：脉冲幅度与周期是 AlertGlow::paintEvent 与告警定时器 lambda 中的常量，可按需微调

## 📁 项目结构

```text
DMS_Driver_Monitor/                        # 项目根目录
├── CMakeLists.txt                         # 构建配置
├── README.md
├── README_zh.md
├── assets/
│   ├── dms.png                            # UI 预览图
│   ├── bg_day.png                         # 白天背景（整图贴片）
│   ├── bg_night.png                       # 夜间背景
│   ├── car_day.png                        # 白天车辆贴图
│   └── car_night.png                      # 夜间车辆贴图
├── sdk/                                   # 算法包（需自行获取）
│   ├── include/                           # DMSEngine.h
│   ├── lib/                               # libdms_v2.so 等运行库
│   └── model/rknn/RK3576/                 # 4 个加密 RKNN 模型
├── src/
│   ├── main.cpp                           # 入口
│   ├── camera_worker.*                    # 摄像头采集与 FrameHub
│   ├── dms_algorithm.*                    # 算法封装（唯一接入算法包模块）
│   └── main_window.*                      # 界面
└── scripts/
    ├── download_toolchain.sh              # 交叉工具链安装
    ├── build.sh                           # 编译
    └── run.sh                             # 运行
```

## ❓ 常见问题
* **界面空白**：必须保持原生绝对定位渲染路径，回退到 QGraphicsView 在 RK3576 的 xcb 平台上不会绘制任何内容
* **编译 OOM**：确认 build.sh 中仍是 --parallel 1；必要时删除 build/ 重新编译
* **更新后报未声明标识符**：main_window.cpp 与 main_window.h 必须同时替换
* **摄像头打不开**：确认摄像头已连接、当前用户在 video 组、设备未被其他进程占用
* **初始化报授权失败**：确认首次授权时网络可达、授权码与应用 ID 正确、.runtime/ 可写
* **背景或车辆不显示**：贴图从 assets/ 加载，run.sh 以工程根目录为工作目录启动，请保持该目录与 build/ 同级
* **Qt 提示缺少 xcb 平台插件**：安装 libxcb-cursor0
* **头部姿态显示 --**：SDK 部分帧不返回头姿，界面会保留上一次读数 1.5 s，超时后才回落为 --

## 📬 报告问题
如在使用过程中遇到问题，欢迎在移远官方论坛提交技术咨询，我们的技术支持团队将及时为您解答。欢迎提交 Issue 和 Pull Request 来改进此项目。
