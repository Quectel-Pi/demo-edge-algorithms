# Driver Monitoring System (DMS)

This project is built on the **Quectel PI M2 (RK3576)** and integrates the RK3576 driver monitoring algorithm package (DMSEngine with four NPU models). The application captures the cabin camera stream, runs per-frame inference, and presents driver state, head pose, alert level and alert history in the UI.

The **algorithm** and the **demo logic** are kept apart: only dms_algorithm.cpp touches the algorithm SDK, while frames and behaviour flags are exposed through plain interfaces, so other detectors or cloud pipelines can be integrated later.

![UI preview](assets/dms.png)

## 🎯 Features
* **Eight behaviour states**: occlusion, seat away, phone use, smoking, face mask, distraction, eyes closed and yawning, reported by the SDK per frame
* **Three alert levels**: each state maps to low / medium / high; the DRIVER STATE card shows the most severe state and today's alert count
* **Layered alert effects**: level 1 breathes a yellow halo around the state card, level 2 washes the whole screen in light yellow at a low frequency, level 3 flashes the screen red
* **Two-stage debouncing**: a temporal filter in the state layer plus a confirmation latch in the display layer, so classifier jitter cannot make the effects flicker
* **Head pose**: three bidirectional sliders for Yaw / Pitch / Roll, the centre line is 0° and ±90° is full scale; when the SDK omits the head pose the last valid reading is kept
* **Alert history**: 24-slot viewport, each bar carries the posture tag and the level, drag to browse all alerts of the day, automatic left scroll once full
* **Posture page**: the POSTURE button opens at any time, lists every posture with its level, provides a BACK button and adapts to both themes
* **Day / night theme**: automatic at 06:00 / 18:00, or manual with the DAY / NIGHT pills; the manual choice holds until the next boundary
* **Scenery animation**: lane dashes scroll and the car bobs after START, both freeze in place when detection stops
* **Night lamps**: a warm yellow lamp with a wide road pool at one end, a red lamp with a small pool at the other
* **Start / stop control**: START begins detection, pressing it again pauses inference (the picture keeps running), EXIT releases the camera and algorithm resources

## ⚙️ How It Works
1. **Capture**: the capture thread opens the first usable camera device, reads frames continuously and publishes them to a single-slot FrameHub
2. **Inference**: the algorithm thread takes the newest frame, calls DMSEngine::inference and sends PersonStatus_t and DMSResult_t back through resultReady; the GUI thread never blocks on inference
3. **Stabilising**: behaviour flags first pass a temporal filter (level 2/3 states plus smoking and yawning), then the display latch makes the caption, history bar and glow appear in the same frame
4. **Lifecycle**: clicking **START** opens the engine switch, clicking again parks the detector (frames are dropped, the UI keeps refreshing), **EXIT** joins the threads and calls DMSEngine::uinit

## 📋 System Requirements
* Hardware: **Quectel PI M2 (RK3576)** + USB camera + display
* OS: **Debian 13 (aarch64)**
* Dependencies: **RK3576 DMS SDK** (bundles the OpenCV headers and runtime library)
* The algorithm package and its licence are **not included** in this repository; obtain it from the algorithm vendor and place it under the project root as sdk/

## 🚀 Installation & Running
**1. Prepare the algorithm package**
The project expects the following layout:

```text
sdk/
├── include/DMSEngine.h
├── lib/libdms_v2.so  libopencv_world.so  librknnrt.so
│      libauthorization.so  libfile_decryption.so
└── model/rknn/RK3576/yolo11n_q_3576_enc.rknn  call_q_3576_enc.rknn
faceland_q_3576_enc.rknn  head_q_3576_enc.rknn
```

**2. Install the build environment**

```bash
bash scripts/download_toolchain.sh        # detects and installs or upgrades dependencies as needed
```

The script checks every item and only installs what is missing or too old:

| Dependency | Detection | Action |
| --- | --- | --- |
| g++ / make | command present + C++17 compile probe | install build-essential when missing or C++17 is unsupported |
| cmake | cmake --version ≥ 3.16 | upgrade when too old |
| Qt 6 Widgets | pkg-config --modversion Qt6Widgets ≥ 6.2 | install or upgrade qt6-base-dev when missing or too old |
| xcb platform plugin | dpkg-query for libxcb-cursor0 | install when missing |
| Common tools | curl / tar / libssl-dev / libcurl4-openssl-dev / xz-utils | install when missing |
| Cross toolchain | check Linaro GCC 13 on x86_64 hosts | download and extract when missing |

Running it on the board (aarch64) prepares every dependency.

OpenCV does not need a separate installation: the algorithm package already ships the sdk/include/opencv2 headers and sdk/lib/libopencv_world.so, and CMake links that library directly.

**3. Build**

```bash
bash scripts/build.sh
```

**4. Run**

```bash
bash scripts/run.sh
```

run.sh prepares the runtime automatically:
* exports the licence file path and creates .runtime/ when it is missing
* repairs ownership of build/ and .runtime/ only when needed, asking for the sudo password once
* checks camera access and gives a clear hint when the video group is required
* sets LD_LIBRARY_PATH to sdk/lib and starts the binary

**Camera permission** (when capture reports insufficient permission): add the current user to the video group and log in again.

```bash
sudo usermod -aG video "$USER"
```

## 🎛️ Usage
1. **Launch**: run bash scripts/run.sh; the window opens while the engine loads in the background
2. **Start detection**: click **START**; the caption switches from PARKED to the live state, the scenery starts moving and alerts are judged per frame
3. **Inspect posture levels**: click **POSTURE** at any time to open the level mapping page, click **BACK** to return
4. **Switch theme**: click **DAY** / **NIGHT** under the camera card; the choice holds until the next 06:00 or 18:00 boundary
5. **Browse history**: drag the ALERT HISTORY chart to review earlier alerts of the day
6. **Pause detection**: click **START** again; inference pauses while the picture keeps running
7. **Exit**: click **EXIT**

## 🔧 Configuration
* **Detection thresholds** (edit src/dms_algorithm.cpp): set_param(yolo_conf, yolo_iou, call_conf, call_iou, headpose_conf, headpose_iou), currently 0.30 / 0.35 / 0.35 / 0.40 / 0.25 / 0.35
* **Judgement windows**: set_judge_param(JudgmentParams_t); the UI layer additionally applies a 400 ms temporal filter to level 2/3 states, smoking and yawning
* **Alert levels**: kStateLevel in src/main_window.cpp, in SDK bit order {3, 3, 3, 1, 1, 2, 3, 1}
* **Environment variables**: DMS_AUTH_CODE (auth code), DMS_APP_ID (application id), DMS_LICENSE_FILE (licence file path, must stay inside the project)
* **Effect parameters**: pulse amplitude and period are constants in AlertGlow::paintEvent and in the alert timer lambda; tune them as needed

## 📁 Project Structure

```text
DMS_Driver_Monitor/                        # project root
├── CMakeLists.txt                         # build configuration
├── README.md
├── README_zh.md
├── assets/
│   ├── dms.png                            # UI preview
│   ├── bg_day.png                         # day background (single sprite)
│   ├── bg_night.png                       # night background
│   ├── car_day.png                        # day vehicle sprite
│   └── car_night.png                      # night vehicle sprite
├── sdk/                                   # algorithm package (obtain separately)
│   ├── include/                           # DMSEngine.h
│   ├── lib/                               # libdms_v2.so and other runtime libraries
│   └── model/rknn/RK3576/                 # four encrypted RKNN models
├── src/
│   ├── main.cpp                           # entry point
│   ├── camera_worker.*                    # camera capture and FrameHub
│   ├── dms_algorithm.*                    # algorithm wrapper (the only SDK integration)
│   └── main_window.*                      # dashboard
└── scripts/
    ├── download_toolchain.sh              # dependency and cross toolchain setup
    ├── build.sh                           # build
    └── run.sh                             # run
```

## ❓ FAQ
* **Blank window**: keep the native absolute-positioning render path; falling back to QGraphicsView renders nothing on the RK3576 xcb platform
* **Build runs out of memory**: keep --parallel 1 in build.sh and delete build/ before rebuilding if needed
* **Undeclared identifier after an update**: main_window.cpp and main_window.h must be replaced together
* **Camera cannot be opened**: check that the camera is connected, that the user is in the video group and that no other process holds the device
* **Initialisation fails with a licence error**: confirm network access for the first activation, the correct auth code and application id, and that .runtime/ is writable
* **Background or vehicle is missing**: the sprites are loaded from assets/; run.sh starts from the project root, so keep that folder next to build/
* **Qt reports a missing xcb platform plugin**: install libxcb-cursor0
* **Head pose shows --**: the SDK omits the head pose on some frames; the card keeps the last reading for 1.5 s and only then falls back to --

## 📬 Report Issues
If you encounter any problem while using this project, feel free to submit a technical inquiry on the Quectel official forum, and our technical support team will respond promptly. Issues and Pull Requests that improve this project are welcome.
