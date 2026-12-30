[English](README.md) · 한국어

# iphone-srf

**아이폰이 움직임 센서가 된다.** 케이블로 꽂고 무료 센서 앱을 켜면 자이로와 가속도가 `imu/data`로 들어온다. [소개 페이지](https://dooboostore-robotics.github.io/package/iphone-srf).

![폰을 쥔 모양을 그린 그림과 센서 값](docs/images/front/hero.jpg)

*폰을 어떻게 쥐었는지와 폰이 보내는 값을 웹 뷰어로 본 것. 시뮬레이션 폰이다.*

| 진짜 아이폰으로 해 봤다 | 카메라와 깊이 | 케이블이 빠져도 |
|---|---|---|
| 움직임이 50 Hz로, GPS도 들어온다. 본 것과 짐작한 것을 [나눠 적었다](#아는-것과-짐작한-것). | 깊이와 색 있는 점구름이 와이파이로 온다. 컬러 영상은 아직 대역으로만 시험했다. | 폰이 돌아오면 스스로 다시 붙는다. |

## 해 보기: 폰 없이

시험 프로그램이 폰과 USB 서비스 노릇을 한다. 케이블이 빠졌다가 다시 꽂히고, 데이터가 이어진다:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j 4
SRF_TEST_FILTER=sensor_stream_node_comes_back ./build/iphone_srf_tests
```

```text
running 18 tests
[ OK ] sensor_stream_node_comes_back_after_an_unplug
all tests passed (1 ran)
```

먼저 깔 것은 [시작하기](#시작하기)에 있다. 폰이 있으면 [폰에서 할 일](#폰에서-할-일)로 간다.

## 무엇이 들어 있나

ROS 2 스타일의 C++ 로보틱스 프레임워크 [srf](https://github.com/dooboostore-robotics/srf) 용 아이폰 드라이버다. 아이폰을 USB 케이블로 꽂고 센서 앱을 켜면 자이로 · 가속도가 `imu/data` 로 들어오고, 켜면 카메라 · 깊이 · 점구름도 들어온다. ROS 2 도, 앱의 드라이버도 필요 없다.

## 지원 앱

| 앱 | 만든 사람 | App Store | 노드 | 상태 |
|---|---|---|---|---|
| **SensorStream, powered by ROS 2** | Martijn Habers | [id6764622202](https://apps.apple.com/app/id6764622202) (무료) | `iphone_srf::SensorStreamNode` | 진짜 아이폰 (라이다 없는 기종, 2026-12-23) 에서 IMU 와 GPS 가 된다. 깊이와 점구름은 iPhone 11 Pro Max 에서 [와이파이로](#와이파이로) 온다. 컬러 영상은 USB 로 오지 않았고, 폰을 대신하는 가짜로만 시험했다. |

Yerim Lab 의 **Sensor-Stream** (id6783206955) 과 헷갈리지 말 것: 이름만 비슷한 다른 앱이고, 이 드라이버로는 되지 않는다.

그 폰에서 잰 것과 아직 짐작인 것: [아는 것과 짐작한 것](#아는-것과-짐작한-것).

로봇에서 필요한 계층을 모두 담고 있다:

| 계층 | 클래스 | 하는 일 |
|---|---|---|
| **노드** | `iphone_srf::SensorStreamNode` | **직접 만드는 건 이것 하나뿐이다.** 앱의 메시지를 읽어 켠 데이터와 자기 상태를 낸다. srf 파라미터로 설정한다. |
| 메시지 파서 | `iphone_srf::sensor_stream` | 순수 함수 (USB 없음): 앱 메시지 하나의 바이트를 넣으면 srf 메시지 하나가 나온다. 크기를 모두 검사한다. 단위 테스트가 있다. |
| USB 포트 | `iphone_srf::UsbPort` | 앱과 상관없음: usbmuxd (시스템의 아이폰 USB 서비스) 에 폰을 물어 앱의 포트를 자기 스레드에서 열고, 케이블이 빠지면 다시 연결한다. |
| 와이파이 포트 | `iphone_srf::WifiPort` | 어떤 앱이든: 이 컴퓨터의 TCP 포트에서 폰이 붙기를 기다린다. |
| RGB-D 노드 | `iphone_srf::RgbdNode` | 날 영상을 원하는 노드용: jpeg 는 `rgb8` 로, 깊이 영상 (없으면 점 구름을 되돌린 것) 은 `16UC1` 로, 그 `camera_info` 와 함께 낸다. |
| 시계 | `iphone_srf::ClockOffset` | 앱과 상관없음: 폰의 시각을 이 컴퓨터의 시계로 옮긴다. 단위 테스트가 있다. |

## 흐름

```mermaid
flowchart LR
    A["아이폰의<br/>SensorStream 앱"] -->|USB 케이블| M["usbmuxd"]
    M --> N["SensorStreamNode"]
    N -->|imu/data| E["ekf<br/>visual_odometry"]
    N -->|"컬러 · 깊이 · 점구름<br/>gps/fix (켰을 때)"| U["내 노드"]
    N -->|diagnostics| V["뷰어 패널<br/>무엇이 문제인지"]
    V -->|"enable_*"| N
```

짜임 · 스레드 · 꽂아서 뽑을 때까지 · 상태: [architecture](docs/architecture_KO.md). 케이블 위의 바이트: [messages](docs/messages_KO.md). 진짜 아이폰에서 본 빠르기와 오차: [잰 값](#잰-값).

## 폰에서 할 일

1. 앱을 설치하고, 폰을 꽂아 잠금을 풀고 **신뢰** 를 누른다.
2. 앱의 **Settings › Network › USB** 를 고른다. 포트는 노드의 `port` (2345) 와 같아야 한다. 케이블 없이: [와이파이로](#와이파이로).
3. **Dashboard** 에서 쓸 센서를 켠다.
4. **Start Streaming** 을 누르고 앱을 열어 둔다.

(앱의 스토어 설명에서 옮긴 것이다. 메뉴 이름은 버전마다 다를 수 있다.)

### 와이파이로

노드의 `connection` 을 `wifi` 로 준다. 방향이 반대다: 노드가 `wifi_port` (5678) 에서 기다리고 폰이 붙는다. 앱의 **Settings › Network** 에서 와이파이를 고르고, 이 컴퓨터의 주소 (노드가 `diagnostics` 와 로그에 적는다) 와 포트를 넣고 **Start Streaming** 을 누른다. 폰과 컴퓨터가 같은 네트워크에 있어야 한다.

- 암호화되지 않고, 같은 네트워크의 아무 기기나 이 포트에 붙을 수 있다: 믿는 네트워크에서만 쓴다.
- 폰은 먼저 붙고 나중에 보내도 된다: 노드는 조용한 폰을 끊지 않는다. 폰이 네트워크를 떠나거나 (11 초 뒤에 안다) 같은 포트에 새 연결이 기다리는데 3 초 동안 조용하면 끊는다.
- 노드가 연결을 끊으면 앱이 스스로 다시 붙지 않는다 (20 초 기다렸다): **Start Streaming** 을 다시 누른다. 그래서 `max_delay` 는 여기서 아무 일도 하지 않는다.
- iPhone 11 Pro Max 하나, Wi-Fi 6 (5 GHz, 80 MHz) 로 30 초 잰 값: 깊이 640 × 360 30 Hz 와 IMU 50 Hz, 13.8 MB/s, 끊김 없음, 가장 빠른 메시지보다 늦어야 0.054 초. 컬러와 점구름은 재지 않았다.

## 토픽

| 데이터 | 토픽 (기본값) | 타입 | 프레임 | 빠르기 | 필요한 기종 | 내는 때 |
|---|---|---|---|---|---|---|
| IMU | `imu/data` | `Imu` | `imu_link` | 앱에서 정한 대로 | 모두 | **기본** |
| 컬러 카메라 | `color_image/compressed` | `Image`, encoding `jpeg` | `color_image` | 30 Hz 까지 | 모두 | `enable_color` |
| 깊이 | `depth_image` | `Image`, encoding `16UC1`, 256×192 | 폰이 보낸 이름 | 30 Hz 까지 | 뒤쪽 카메라: 라이다가 있는 아이폰만 (iPhone 12 Pro 부터의 Pro 기종) | `enable_depth` |
| 점구름 | `pointcloud` | `PointCloud2` | 폰이 보낸 이름 | 적혀 있지 않음 | 적혀 있지 않음 | `enable_pointcloud` |
| GPS | `gps/fix` | `NavSatFix` | 폰이 보낸 이름 | 적혀 있지 않음 | 모두 | `enable_gps` (기본으로 꺼짐: 어디 있는지 드러난다) |
| [터치](#터치) | `touch` | `String`, JSON | | 50 Hz | 모두, 없어도 됨: 뷰어에서 누른다 | `enable_touch` |

토픽 이름은 앱의 ROS 2 드라이버와 같고, 빠르기와 깊이 크기는 앱의 스토어 설명에 있는 것이다. 모두 같이 켜도 된다: 컬러 · 깊이를 30 Hz 로 받아도 IMU 는 제 빠르기로 온다 (가짜로 시험함, 진짜 케이블은 더 느리다). 안 쓰는 것은 앱에서도 꺼 두는 것이 좋다. 케이블 시간만 차지한다.

가속도에는 ROS 의 약속 (REP 145) 대로 중력이 들어 있다: 가만히 두면 위쪽으로 약 9.8 m/s². IMU 의 공분산은 0 (모름) 으로 두고, GPS 의 것은 폰이 보낸 그대로다. 폰이 방향을 보내지 않으면 `orientation_covariance[0]` 과 `linear_acceleration_covariance[0]` 이 -1 이다: 중력을 넣지 못했다는 뜻이다. 앱이 카메라 내부값을 보내지 않으므로 내지 않는다.

## RGB-D 노드

`RgbdNode` (`rgbd`) 는 `SensorStreamNode` 가 내는 것을 RGB-D 카메라처럼 바꿔 낸다. 예: srf-point-cloud-reconstruction 의 `gaussian_splatting`:

| | 토픽 (기본값) | 타입 | |
|---|---|---|---|
| 입력 | `color_image/compressed` | `Image` `jpeg` | |
| 입력 | `depth_image`, `pointcloud` | `Image` `16UC1`, `PointCloud2` | 앱은 둘 중 하나를 보낸다. 깊이 영상이 안 오는 동안 점 구름을 쓴다 |
| 출력 | `camera/color/image_raw`, `camera/color/camera_info` | `Image` `rgb8`, `CameraInfo` | 구독자가 있을 때만 푼다 |
| 출력 | `camera/depth/image_rect_raw`, `camera/depth/camera_info` | `Image` `16UC1` (mm), `CameraInfo` | 20 ms 안에 찍은 사진 다음에 낸다. 짝이 없으면 내지 않는다 |

파라미터는 모두 읽기 전용: `color_topic`, `depth_topic`, `pointcloud_topic`, `output` (`camera`), 그리고 앱이 보내지 않아 기본값이 없는 깊이 영상의 렌즈 값 `width`, `height`, `fx`, `fy`, `cx`, `cy`. iPhone 11 Pro Max 전면 카메라: 640, 360, 435.662, 435.662, 319.56, 180.15 (점 구름 다섯 장에서 구했다). 색도 같은 렌즈로 본다: 점 구름 한 장에 겹치면 약 1 px 어긋났다 (가로 640 px 기준).

## 시작하기

블록을 순서대로 복사해 실행한다 — 아이폰은 없어도 된다. 3 ~ 6 단계와 7 단계의 CMake 프로젝트는 Ubuntu 24.04 (GCC 13, CMake 3.28) 에서 실행해 확인했다. macOS 는 아직 해 보지 않았다.

### 1. 준비물

CMake 3.25 이상, C++20 컴파일러, git, zlib · zstd · libsodium (srf-engine 용), libjpeg (`color_decimation` 용). 드라이버 자체는 POSIX 소켓만 쓴다: libusbmuxd 도 protobuf 도 필요 없다.

- **Ubuntu** — 패키지 `build-essential`, `cmake`, `git`, `zlib1g-dev`, `libzstd-dev`, `libsodium-dev`, `libjpeg-dev`, 그리고 폰을 위한 `usbmuxd`. usbmuxd 는 아이폰을 꽂으면 스스로 뜨고 뽑으면 꺼진다.
- **macOS** — Xcode Command Line Tools, CMake, `zstd`, `jpeg-turbo`. usbmuxd 는 시스템에 들어 있다.

### 2. 소스 받기

```bash
git clone https://github.com/dooboostore-robotics/iphone-srf.git && cd iphone-srf
```

### 3. 구성 (configure)

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
```

이 드라이버는 [srf-engine](https://github.com/dooboostore-robotics/srf-engine) 이 필요하다. 이 저장소 옆에 체크아웃이 있으면 (`../srf-engine`, 또는 `-DSRF_ENGINE_DIR=/path`) 그걸 쓰고, 없으면 첫 configure 때 GitHub 에서 받아오므로 (`-DSRF_ENGINE_GIT_TAG=main`) 네트워크 연결이 필요하다.

### 4. 빌드

```bash
cmake --build build -j 4
```

### 5. 테스트

```bash
ctest --test-dir build --output-on-failure
```

`100% tests passed, 0 tests failed out of 1` 이 나와야 한다 (`iphone_srf_tests`: USB 포트, 시계, 메시지 파서, 노드).

### 6. 실행해 보기

```bash
SRF_TEST_FILTER=sensor_stream_node ./build/iphone_srf_tests
```

`SensorStreamNode` 를 가짜 usbmuxd ([simulator/include/iphone_srf/simulator/fake_usbmuxd.hpp](simulator/include/iphone_srf/simulator/fake_usbmuxd.hpp)) 에 연결해 돌린다. 폰을 물어보는지, 앱의 포트에 붙는지, 기본은 IMU 만 내고 켠 것은 마저 내는지, 도는 동안 켜고 꺼지는지, 크기가 안 맞는 메시지를 버리는지, 뽑았다 꽂으면 돌아오는지, 앱이 듣고 있지 않거나 아무것도 보내지 않을 때 할 일을 알려 주는지 확인한다. `[ OK ] sensor_stream_node_…` 열여섯 줄과 `all tests passed (16 ran)` 이 나와야 한다. 폰이 있으면 [폰에서 할 일](#폰에서-할-일)을 따라 하고, [srf 프로젝트에서 사용하기](#srf-프로젝트에서-사용하기)에 나온 대로 노드를 만든다.

### 7. 내 프로젝트에서 사용하기

CMake FetchContent 를 쓰면 손으로 clone 할 것이 없다 (프로젝트에 이미 `srf_engine::srf_engine` 이 없으면 srf-engine 도 함께 받아온다):

```cmake
cmake_minimum_required(VERSION 3.25)
project(my_robot LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)

include(FetchContent)
FetchContent_Declare(iphone_srf GIT_REPOSITORY https://github.com/dooboostore-robotics/iphone-srf.git GIT_TAG main GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(iphone_srf)

add_executable(my_robot main.cpp)
target_link_libraries(my_robot PRIVATE iphone_srf::iphone_srf)
```

또는 srf-engine 옆에 git submodule 로 넣고 engine 부터 `add_subdirectory` 한다 ([srf-examples](https://github.com/dooboostore-robotics/srf-examples) 가 쓰는 방식).

`GIT_TAG main` 은 최신 커밋을 따라간다. 재현 가능한 빌드가 필요하면 커밋 해시로 고정한다. 노드를 만드는 코드는 다음 섹션에 있다.

### 8. 문제 해결

무엇이 잘못됐는지는 노드가 로그와 `diagnostics` (뷰어 패널) 에 적는다:

| 문구 | 할 일 |
|---|---|
| `usbmuxd is not running - …` | 꽂힌 아이폰이 없거나, (Linux) `usbmuxd` 패키지가 없다. |
| `no iPhone on USB - …` | 잠금을 풀고 신뢰를 누른다. 충전 전용이 아닌 데이터 케이블을 쓴다. |
| `no app is listening on port 2345 of the iPhone - …` | 앱을 열어 USB 를 고르고 Start Streaming 을 누른다. 앱의 포트와 `port` 파라미터가 같아야 한다. |
| `connected, but the app sends nothing any more - tap Start Streaming in the app again …` | 케이블이 빠졌었거나 앱에서 스트리밍을 멈췄다. **Start Streaming** 을 다시 누른다. [뽑았다 다시 꽂기](#뽑았다-다시-꽂기) 참고. |
| `connected, but the app sends nothing - …` | Dashboard 에서 센서를 켜고 Start Streaming 을 누른다. |
| `the app is connected but sends nothing - connecting once more` | 아직 할 일이 없다: 노드가 연결을 한 번 새로 맺어 본다. 그래도 데이터가 안 오면 Start Streaming 을 누른다. |
| `… (lost 12 s ago, trying every second)` | 전에는 데이터가 왔다. 지금 무엇이 없는지는 앞의 글에 있다. |
| `connected, but no imu data - …` (또는 color, depth, pointcloud) | 앱의 Dashboard 에서 그 센서를 켜거나, 노드에서 그 토픽을 [끈다](#토픽-켜고-끄기). |
| `connected, everything is off` | 고장이 아니다: 노드에서 토픽을 모두 껐다. |
| `messages with an unexpected form are dropped (bad_messages)` | 앱이 이 드라이버가 모르는 꼴로 보낸다 (예: 픽셀에 2 바이트가 아닌 깊이). 앱 버전과 아이폰 기종을 적어 issue 를 연다. |
| `the app closed the connection or does not answer any more` | 앱이 열려 스트리밍 중인지, 케이블이 꽂혀 있는지 본다. 노드가 1초마다 다시 시도한다. |
| `unknown data on the app's port` | 다른 앱이 이 포트를 쓰고 있다. |
| `usbmuxd closed the connection` | 폰을 뽑았다 다시 꽂는다. |

빌드:

- **`CMake 3.25 or higher is required`** — CMake 가 너무 오래됐다 (Ubuntu 22.04 기본은 3.22). [Kitware APT 저장소](https://apt.kitware.com/)에서 새 버전을 설치한다.
- **첫 configure 가 `srf_engine` 에서 멈추거나 실패함** — GitHub 에서 srf-engine 을 clone 하는 중이다. 네트워크를 확인하거나, 이 저장소 옆에 직접 clone 한 뒤 다시 configure 한다.

## srf 프로젝트에서 사용하기

[시작하기 › 7](#7-내-프로젝트에서-사용하기) 처럼 라이브러리를 빌드에 추가한 뒤 노드를 만든다:

```cpp
#include "iphone_srf/nodes/sensor_stream/sensor_stream_node.hpp"

iphone_srf::SensorStreamNode phone(context);  // 소멸될 때까지 imu/data 와 diagnostics

// 깊이도 받으려면:
// iphone_srf::SensorStreamNode phone(context, "sensor_stream", {{"enable_depth", true}});
```

| 노드 파라미터 | 기본값 | 의미 |
|---|---|---|
| `enable_imu` | `true` | IMU 를 낸다. 실행 중 변경 가능 |
| `enable_color` / `enable_depth` / `enable_pointcloud` / `enable_gps` | `false` | 컬러 카메라 / 깊이 / 점구름 / 위치를 낸다. 실행 중 변경 가능 |
| `enable_touch` | `false` | 뷰어에서 누른 것을 `touch` 로 낸다 — [터치](#터치) 참고. 폰이 없어도 된다. 실행 중 변경 가능 |
| `prefix` | 없음 | 모든 토픽 앞에 (`iphone_left` → `iphone_left/imu/data`), 그리고 `_` 를 붙여 모든 프레임 앞에 (`iphone_left_imu_link`) 붙는다: 폰마다 노드 하나 — [폰 여러 대](#폰-여러-대) 참고 (읽기 전용) |
| `imu_topic` / `color_topic` / `depth_topic` / `pointcloud_topic` / `gps_topic` | [토픽](#토픽) 표 | 토픽 이름 (읽기 전용) |
| `touch_topic` | `touch` | 뷰어는 `<touch_topic>_input` 으로 보낸다 (읽기 전용) |
| `imu_frame` | `imu_link` | IMU 의 프레임 (읽기 전용) |
| `port` | `2345` | 앱의 USB 포트 (읽기 전용) |
| `usbmuxd_socket` | `/var/run/usbmuxd` | usbmuxd 가 듣는 곳, Linux 와 macOS 가 같다 (읽기 전용) |
| `connection` | `usb` | `usb` 나 `wifi` (읽기 전용) |
| `wifi_port` | `5678` | `wifi` 일 때 폰이 붙을 이 컴퓨터의 포트 (읽기 전용) |
| `color_decimation` | `1` | 1 · 2 · 4 · 8: 사진의 가로 · 세로를 1/N 로 줄여 낸다. 실행 중에 바꿀 수 있다 |
| `pointcloud_decimation` | `1` | N 점마다 하나만 낸다. 실행 중에 바꿀 수 있다 |
| `max_delay` | `0` s | USB: 데이터가 이보다 늦으면 다시 붙어 최신 것부터 받는다 (0 = 끔). 케이블이 못 나르는 만큼 보내면 폰이 쌓아 두어 점점 늦어진다. 실행 중에 바꿀 수 있다 |
| `diagnostics_period` / `data_timeout` | `1.0` / `1.0` s | 상태 보고 간격. 이만큼 (GPS 는 10초 더) 데이터가 없으면 상태가 경고다. 실행 중 변경 가능 |
| `diagnostics_name` | `prefix`, 없으면 `iPhone` | `diagnostics` 상태에 쓰이는 이름. 실행 중 변경 가능 |

노드는 자기 상태를 1초마다 `diagnostics` 로 낸다: state, waiting, reconnects, connected, connection (`usb`, 또는 `wifi` 와 포트), imu_rate · color_rate · depth_rate · pointcloud_rate · gps_rate · touch_rate (Hz, 끄면 `off`), bad_messages, sample_age (s), clock_offset (s: `header.stamp` 에서 폰의 원래 시각을 뺀 것), angular_speed (°/s), acceleration (벡터의 길이).

`SensorStreamNode` 에는 상태가 있다 ([lifecycle](https://github.com/dooboostore-robotics/srf-engine/blob/main/docs/lifecycle_KO.md)): 휴대폰의 데이터가 처음 오면 `active`, 연결이 없는 동안 `inactive`, 다시 오면 다시 `active` 다. `sensor_stream/change_state` 에 `deactivate` 를 주면 연결을 둔 채 토픽을 모두 멈추고, `cleanup` 은 연결을 닫는다. 사람이 끈 노드는 사람이 켤 때까지 꺼져 있다. 앱이 할 일은 없다. 화면에서 누른 터치는 폰이 없어도 되므로 폰이 빠져도 계속 나가고, 사람이 켜져 있는 노드를 끄거나 (`deactivate`) 정리하면 (`cleanup`) 멈춘다.

### 폰 여러 대

폰마다 노드 하나를 두고, 저마다 `prefix` 와 (와이파이면) 자기 포트를 준다. 그 폰의 앱에도 그 포트를 넣는다:

```cpp
iphone_srf::SensorStreamNode left(context, "iphone_left/sensor_stream", {{"prefix", "iphone_left"}, {"connection", "wifi"}, {"wifi_port", 5678}});
iphone_srf::SensorStreamNode right(context, "iphone_right/sensor_stream", {{"prefix", "iphone_right"}, {"connection", "wifi"}, {"wifi_port", 5679}});
```

뷰어 플러그인은 노드 이름이 `<prefix>/sensor_stream` 이라고 본다. USB 로는 한 대만 쓸 수 있다: usbmuxd 가 첫째로 알려 주는 폰이다. 예: srf-examples 의 `examples/iphone-slam`.

### 터치

앱은 터치를 보내지 못한다. 그래서 뷰어 (웹, Qt) 에 누를 수 있는 폰 화면이 있다: 마우스나 여러 손가락으로 누른다. 노드는 눌린 것을 `touch` 로 1초에 50번 내고, 아무도 안 눌러도 계속 낸다. JSON 이 든 `std_msgs/String` 이다:

```json
{"header": {"stamp": 12.5}, "width": 390, "height": 844, "points": [{"id": 0, "x": 120, "y": 300}]}
```

`x` · `y` 는 `width` × `height` 영역 안의 자리 (왼쪽 위가 0), `id` 는 손가락을 댄 동안 그대로, `[]` 는 안 눌림이다. C++ 에서는 `iphone_srf::Touch::from_json` (`iphone_srf/touch.hpp`).
뷰어는 같은 것을 header 대신 `source` (어느 뷰어인지 알리는 아무 글) 를 넣어 `touch_input` 으로 보내고, 누르는 동안 0.1초마다 되풀이한다. 먼저 누른 뷰어가 뗄 때까지 화면을 갖는다. 0.5초 동안 말이 없으면 사라진 것으로 보고 손가락을 뗀다.

### 토픽 켜고 끄기

토픽 하나하나를 노드가 도는 동안 표준 파라미터 서비스 `<node>/set_parameters` 로 켜고 끌 수 있다. 끈 데이터는 해석도 하지 않는다. 연결은 그대로라 다시 켜면 바로 나오고, 끈 것을 고장으로 알리지 않는다.

- 뷰어에서: iPhone 패널의 버튼 (웹, Qt) 이나 iPhone 화면의 `1` ~ `6` 와 Enter (터미널) — [뷰어 플러그인](#뷰어-플러그인) 참고.
- 코드에서 (같은 머신이든 다른 머신이든):

```cpp
#include "srf_engine/msgs.hpp"
#include "srf_engine/parameter_rpc.hpp"

using namespace srf_engine::msgs::rcl_interfaces;
SetParametersRequest request;
request.parameters.push_back({"enable_depth", srf_engine::parameter_value_message(true)});
context.services().call<SetParametersRequest, SetParametersResponse>("sensor_stream/set_parameters", request);
```

- 터미널에서 [srf](https://github.com/dooboostore-robotics/srf) 명령으로: `srf param set sensor_stream enable_depth true`.

### EKF 와 잇기

노드는 **TF 를 내지 않는다**. [srf-localization](https://github.com/dooboostore-robotics/srf-localization) 의 EKF 가 `imu/data` 를 읽어 `odom → base_footprint` 를 낸다. robot_localization 에서 늘 하듯, 바퀴에서 속도를, IMU 에서 회전 속도를 받는다:

```cpp
#include "srf_localization/nodes/ekf_node.hpp"

std::vector<bool> wheels(15, false), gyro(15, false);
wheels[6] = wheels[11] = true;  // vx, vyaw
gyro[11] = true;                // vyaw
srf_localization::EkfNode ekf(context, "ekf_filter_node",
                              {{"odom0", std::string("odom")}, {"odom0_config", wheels}, {"imu0", std::string("imu/data")}, {"imu0_config", gyro}});
```

- EKF 에는 IMU 말고 움직임을 재는 것 (`odom0`) 이 있어야 한다. 폰만으로는 위치가 나오지 않는다.
- `EkfNode` 는 IMU 의 z 축 회전 속도를 온 그대로 쓰고 `imu_link` 를 보지 않는다. 폰의 z 축이 위를 보게 붙여야 한다 (화면이 위를 보게).
- 프레임을 보고 데이터를 쓰는 다른 곳에는 로봇에서 `imu_link` 까지의 고정 TF 가 필요하다. 쓰는 쪽이 준다 (예: URDF 의 고정 관절).

### 시각

폰은 모든 데이터에 자기 시계의 시각을 찍는다. 노드는 지금까지 가장 빨리 온 IMU 메시지로 그 시각을 이 컴퓨터의 시계로 옮기고 (전송은 늦어지기만 하므로), 시계가 서로 어긋나는 것을 따라가도록 차이를 1초에 0.1 ms 까지 늘린다. 영상은 케이블에서 더 오래 걸리므로 IMU 가 맞춘 차이를 쓰기만 하고, IMU 가 꺼졌거나 오지 않을 때만 직접 맞춘다. 케이블의 가장 짧은 지연만큼은 남는다.

### 뽑았다 다시 꽂기

노드는 1초마다 스스로 다시 연결한다. **앱에서는 한 번 눌러야 할 수 있다**: 진짜 아이폰에서 (2026-12-23) 다시 꽂자 연결은 돌아왔지만, **Start Streaming** 을 다시 누를 때까지 데이터가 오지 않았다. 노드가 대신 누를 수는 없다: 앱의 ROS 2 드라이버도 폰으로 아무것도 보내지 않아서, 그런 요청은 알려진 것이 없다. 노드가 하는 일: 5초 동안 heartbeat 만 오면 연결을 한 번 새로 맺어 보고 (폰에서는 아직 해 보지 않았다), 그래도 안 오면 Start Streaming 을 누르라고 알린다. 데이터가 돌아오면 바로 낸다.

`diagnostics` 에 `state` (`starting`, `streaming`, `lost`, `stopped` = 모두 꺼 둠), `waiting` (마지막 데이터 뒤로 몇 초), `reconnects` 가 있고, 끊겼다 돌아오면 메시지가 `ok (reconnected: 1)` 이다.

## 프로토콜

폰 앱 → usbmuxd → [PeerTalk](https://github.com/rsms/peertalk) 프레임 → protobuf → srf 토픽

앱에는 프로토콜 문서가 없다. 포트 · 프레임 · 메시지 필드는 앱의 ROS 2 드라이버 [sensorstream_driver](https://github.com/martijnhabers/sensorstream_driver) 의 소스를 읽어 알아냈고, 그 코드를 베끼지는 않았다.

## 아는 것과 짐작한 것

IMU 의 가속도 말고는 값을 온 그대로 넘긴다. 오른쪽 칸은 자기 폰으로 확인하고 써야 한다.

| | 앱의 ROS 2 드라이버 소스에서 확인 | 짐작이거나 모르는 것 |
|---|---|---|
| IMU | 가속도 · 각속도 · 방향 (x y z w) 이 따로 온다 | 진짜 아이폰에서 쟀다: 각속도는 폰의 축 (x 오른쪽, y 폰의 위쪽, z 화면 밖) 둘레의 rad/s 이고, 방향의 변화와 1 % 안으로 맞는다. 방향은 z 가 위다. **앱은 가속도를 g 단위로, 부호를 반대로, 중력을 빼고 보낸다.** 노드가 중력이 든 m/s² 로 바꾼다. 부호는 y 와 위아래에서 봤고 x 도 같다고 본다. 50 Hz. 방향의 yaw 는 기준이 없다 |
| 컬러 | 드라이버가 바이트를 JPEG 로 그대로, 프레임 `color_image` 로 낸다 | 그림의 위쪽이 어디인지 |
| 깊이 | 픽셀에 2 바이트, `16UC1` 로, 폰이 보낸 프레임 이름으로 낸다 | **단위**: 밀리미터로 본다 (ROS 와 srf 의 `16UC1` 약속). little endian, 위 줄부터, 0 = 못 잼 |
| 점구름 | `sensor_msgs/PointCloud2` 와 같은 필드 | 어떤 필드가 있는지, 단위 (미터), 축 |
| 시계 | 메시지마다 나노초 시각 하나 | 진짜 아이폰에서 쟀다: IMU 의 시각은 지금 시각 (1970 년부터 센 초) 이고 노트북과 많아야 19 ms 달랐다. 센서가 모두 같은 시계를 쓰는지는 모른다. IMU 의 시계와 안 맞는 영상과 GPS 위치에는 도착한 시각을 적는다 |
| GPS | 상태, 위도, 경도, 고도, 공분산과 그 종류를 `sensor_msgs/NavSatFix` 처럼 보낸다 | 얼마나 자주 오는지, 고도가 그 주석대로 타원체 위인지 |

맞지 않는 것은 버린다: 길이가 너비 × 높이 × 2 가 아닌 깊이, JPEG 가 아닌 컬러, 필드나 줄이 데이터와 안 맞는 점구름, 지구에 없는 위치, 시각이 없는 메시지.

## 잰 값

아이폰 한 대를 노트북의 USB 에 꽂아 2026-12-23 에 쟀다. 앞의 세 줄은 손에 들고 걸은 세 번 (63 · 75 · 72 초) 동안 노드의 `diagnostics` 가 알린 값이다. 로봇에서는 아직 재지 않았다.

| 무엇 | 결과 |
|---|---|
| IMU 빠르기 | 평균 50.1 Hz, 1초마다 나온 보고 210 개가 모두 50 ~ 51 Hz |
| 폰의 시계와 노트북 시계의 차이 | 0 ~ 19 ms |
| 한 번 걷는 동안 `clock_offset` 이 변한 폭 | 0.4 · 2.3 · 2.2 ms |
| 책상에 가만히 둔 폰의 자이로에 남는 일정한 오차 | 0.03 ~ 0.40·10⁻³ rad/s (10초 평균, 녹화 둘, 폰을 껐다 켠 뒤도 같음) |

폰은 한 대뿐이다. 재지 않은 것: 케이블의 지연, GPS 가 오는 간격, CPU, 컬러 · 깊이 · 점구름의 빠르기와 MB/s.

## 뷰어 플러그인

![웹 뷰어의 iPhone 탭: 가속도 · 도는 빠르기 · 방향 · 초당 횟수 그래프, 폰이 놓인 모습, 상태 패널](docs/images/iphone-view.png)

*폰 두 대를 보는 웹 플러그인 (지어낸 데이터). 화살표는 폰을 접고, 네모 칸은 받기를 멈춘다.*

[srf-viz](https://github.com/dooboostore-robotics/srf-viz) 뷰어용 선택 플러그인이다. 토픽과 파라미터 서비스만 쓰고 장치에는 손대지 않으므로, 다른 머신의 뷰어에서도 동작한다. 3초 동안 아무것도 오지 않으면 "no data" 로 표시한다.

- **메인 탭** (웹, Qt) — 시간 축 하나를 같이 쓰는 실시간 그래프다 (10 · 30 · 60 초, 멈춤 단추): 가속도, 도는 빠르기, 방향 (x 빨강, y 초록, z 파랑), 데이터마다 초당 횟수, 그리고 위치가 잡히면 GPS 오차. 데이터가 빈 곳은 잇지 않고 비워 둔다. 그래프에 마우스를 대거나 ← → 를 누르면 그때의 값을 읽는다. 위에는 색 영상, 깊이 (가까우면 파랑, 멀면 빨강), 폰의 지금 자세가 나온다. 저마다 붙은 네모 칸은 이 화면이 그것을 받을지를 정하고, 다른 화면의 것은 끄지 않는다. 영상은 탭이 보이는 동안만 받는다. 그 옆에는 누를 수 있는 폰 화면이 있고 ([터치](#터치)), 다른 뷰어에서 누른 것도 보인다. 그릴 것이 없으면 왜 없는지와 할 일을 알려 준다.
- **오른쪽 패널** (웹, Qt) — 상태: 레벨과 메시지, 초당 횟수, 도는 빠르기, 가속도, 깨진 메시지 수, 값의 나이, 시계 차이, 위치. 그 아래 설정: 읽을 토픽 (로봇이 내는 것 가운데 고르거나 직접 적는다. 다음에도 남는다) 과 데이터마다 켜고 끄는 스위치 (노드의 `enable_*` 파라미터).
- **터미널** — 같은 상태 (위치는 빼고) 와 스위치가 있는 화면 하나. 그래프는 없다.

| 뷰어 | 라이브러리 (`viz/`) | 뷰어 main 에서 등록 | Plugin id |
|---|---|---|---|
| Qt | `iphone_srf::viz_qt` (`viz/qt/iphone_srf_qt_plugin.hpp`) | `iphone_srf::viz::register_qt_plugin(registry);` | `iphone` (탭과 dock "iPhone") |
| 터미널 | `iphone_srf::viz_tui` (`viz/tui/iphone_plugin.hpp`) | `registry.add("iphone", [] { return std::make_unique<iphone_srf::viz::IphoneTuiPlugin>(); });` | `iphone` (메인 메뉴 → "iPhone" 화면) |
| 웹 | `iphone_srf::viz_web` (`viz/web/iphone_srf_web_plugin.hpp`) | `iphone_srf::viz::register_web_plugin(registry);` | `iphone` (탭과 panel "iPhone") |

아무것도 안 주면 `prefix` 없는 폰 한 대를 보인다. 여럿이면 셋 모두에 같은 prefix 목록을 준다: `register_web_plugin(registry, {{.prefix = "iphone_left"}, {.prefix = "iphone_right"}})` (`viz/core/iphone_options.hpp`). 그러면 탭에는 폰들이 나란히, 패널에는 폰마다 한 묶음씩 나온다. 이름 옆 화살표를 누르면 그 폰이 양쪽에서 함께 접히고, 접힌 폰의 영상과 IMU 는 받지 않는다. 웹 뷰어는 접은 것과 안 받는 것을 주소에 남긴다. 터미널은 화면 하나에 폰마다 메뉴 한 줄이다. 웹 플러그인의 `configure()` 가 이 저장소의 `artifacts/viz/web` (`viz/web/front/*.ts` 로 지은 `iphone_srf.js` 가 들어 있음) 를 gateway 의 정적 폴더에 추가하므로, 앱에 JS 를 복사할 필요가 없다.

각 라이브러리는 해당 srf-viz target (`srf_viz::qt`, `srf_viz::tui`, `srf_viz::web`) 이 있을 때만 빌드된다. 앱 뷰어가 직접 `viz/` 를 추가한다 — 여러 번 추가해도 안전하다:

```cmake
add_subdirectory(<path>/iphone-srf/viz ${CMAKE_CURRENT_BINARY_DIR}/iphone_srf_viz)
target_link_libraries(my_viz_web PRIVATE iphone_srf::viz_web)   # 또는 iphone_srf::viz_qt · iphone_srf::viz_tui
```

이 저장소의 `CMakeLists.txt` 도 마지막에 `add_subdirectory(viz)` 가 있어서, srf-viz 가 드라이버보다 먼저 추가돼 있으면 플러그인을 빌드한다. 예: srf-examples 의 `examples/rgbd-slam`.

## 시뮬레이터

`simulator/` 에는 [srf-simulator](https://github.com/dooboostore-robotics/srf-simulator) 용 폰 `iphone_srf::simulator::SimulatedSensorStream` 이 있다. 시뮬레이션의 로봇에 붙어 앱과 같은 방식으로 IMU 를 보내므로 (가짜 usbmuxd 를 거친 protobuf) 진짜 `SensorStreamNode` 가 거기에 연결한다: 프로토콜 · 시계 맞추기 · 다시 연결하기 · 켜고 끄기가 모두 진짜와 같다. IMU 와, 1초마다 GPS 위치를 보낸다.

```cmake
add_subdirectory(<path>/iphone-srf/simulator ${CMAKE_CURRENT_BINARY_DIR}/iphone_srf_simulator)  # srf-simulator 다음에
target_link_libraries(my_simulator PRIVATE iphone_srf::simulator)
```

```cpp
#include "iphone_srf/nodes/sensor_stream/sensor_stream_node.hpp"
#include "iphone_srf/simulator/simulated_sensor_stream.hpp"

iphone_srf::simulator::SimulatedSensorStreamOptions options;
options.phone.rpy = {1.5708, 0.0, 1.5708};      // 로봇의 기준에서 본 붙인 각도 (rad)
iphone_srf::simulator::SimulatedSensorStream phone(options);  // 시뮬레이터보다 오래 살아야 한다
simulator.add_plugin(phone);                    // 또는 phone.attach(...) 로 CameraMount 에
iphone_srf::SensorStreamNode node(context, "sensor_stream", {{"usbmuxd_socket", phone.usbmuxd_socket()}});
```

| 무엇 | 값 | 출처 |
|---|---|---|
| 회전 속도 · 가속도 | 폰이 붙은 자리의 참 자세에서, 값마다 잰 시각으로 보간 | — |
| 빠르기 | 100 Hz (`options.phone.rate`), 진짜 앱은 50 Hz 로 보냈음 | 가정 |
| 흰 잡음 | 8.0·10⁻⁵ rad/s/√Hz, 1.4·10⁻³ m/s²/√Hz | Bosch BMI160 을 111 시간 가만히 두고 잰 값: [TUM VI](https://arxiv.org/abs/1804.06120) |
| 바이어스의 흔들림 | 2.2·10⁻⁶ rad/s²/√Hz, 8.6·10⁻⁵ m/s³/√Hz | 같음 |
| 시작 바이어스 | σ 0.002 rad/s, 0.05 m/s² | 가정 |
| 폰의 시계 | 5000 초에서 시작, 20 ppm 빠름 | 가정 |
| 지연 | 3 ms + 흔들림 (σ 2 ms), 다만 시뮬레이션 한 걸음 (10 ms) 보다 짧지 않음 | 가정 |
| 가속도 | g 단위, 부호 반대, 중력 없음 | 진짜 아이폰에서 잰 대로 |
| 방향 | 기울기는 참값, 방위는 아무 데서나 시작 | 가정 |
| GPS | 로봇의 참 위치를 `options.gps_origin` (북위 45°, 동경 10°, 100 m. x 가 동쪽) 둘레에 놓은 것. 오차는 1분쯤에 걸쳐 떠돈다: 옆으로 σ 3 m, 위로 6 m | 가정: 하늘이 트인 곳 |

모두 옵션이다 (`options.phone`: srf-simulator 의 `sensors/phone_imu.hpp`). `noisy = false` 면 잡음이 꺼진다. seed 가 같으면 값도 같다. `imu/data` 의 시각은 0.3 배속에서 5 배속까지 늘 10 ms 늦었다 (2026-12-22 에 잰 값). 20 배속에서는 컴퓨터가 50 ms 만 멈칫해도 노드에게는 1 초라 시각 하나가 튈 수 있다. `simulator/` 은 srf-simulator 에 그 헤더가 있을 때만 빌드된다.

## 다른 앱 붙이기

`nodes/sensor_stream/` 옆에 그 앱의 폴더를 만든다 — `include/iphone_srf/nodes/<앱>/`, `src/nodes/<앱>/`, `tests/<앱>/` — 그 안에 메시지 파서 (순수 함수) 와 노드를 둔다. 연결은 `UsbPort`, 시각은 `ClockOffset` 을 노드가 들고 쓴다. 그리고 [지원 앱](#지원-앱) 표에 한 줄을 더한다.

## 디렉터리 구조

```
include/iphone_srf/  usb_port.hpp  clock_offset.hpp       앱과 상관없는 것
                     nodes/sensor_stream/                 앱마다 폴더 하나: sensor_stream_node.hpp  sensor_stream_protocol.hpp
src/                 같은 짜임
tests/               test_usb_port.cpp  sensor_stream/
simulator/                 srf-simulator 용 가짜 폰, 테스트도 쓰는 대역 (fake_usbmuxd.hpp) — "시뮬레이터" 참고
viz/                 뷰어 플러그인: core/ qt/ tui/ web/ — "뷰어 플러그인" 참고
```

## 라이선스

MIT — [LICENSE](LICENSE) 참고.
