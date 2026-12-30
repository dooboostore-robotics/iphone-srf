English · [한국어](README_KO.md)

# iphone-srf

**Your iPhone is a motion sensor.** Plug it in, start a free sensor app, and its gyroscope and accelerometer arrive as `imu/data`. [See it on the site](https://dooboostore-robotics.github.io/package/iphone-srf).

![Drawing of how the phone is held, next to its sensor values](docs/images/front/hero.jpg)

*How the phone is held, and what it sends, in the web viewer. Simulated phone.*

| Tried on a real iPhone | Camera and depth | The cable can come out |
|---|---|---|
| Motion at 50 Hz and GPS arrive. What was seen and what is assumed is [written down](#what-is-known-and-what-is-assumed). | Depth and the colored point cloud come over Wi-Fi. The color picture was tested against a stand-in only so far. | It connects again by itself when the phone is back. |

## Try it: without a phone

A test plays the phone and the USB service. The cable comes out, goes back in, and the data goes on:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j 4
SRF_TEST_FILTER=sensor_stream_node_comes_back ./build/iphone_srf_tests
```

```text
running 18 tests
[ OK ] sensor_stream_node_comes_back_after_an_unplug
all tests passed (1 ran)
```

[Getting started](#getting-started) lists what to install first. With your phone, continue at [On the phone](#on-the-phone).

## What is inside

iPhone driver for [srf](https://github.com/dooboostore-robotics/srf), the ROS 2–style C++ robotics framework: plug the phone in with a USB cable, start a sensor app on it, and its gyroscope and accelerometer arrive as `imu/data` — and, if you turn them on, its camera, depth and point cloud too. You need neither ROS 2 nor the app's own driver.

## Supported apps

| App | Made by | App Store | Node | State |
|---|---|---|---|---|
| **SensorStream, powered by ROS 2** | Martijn Habers | [id6764622202](https://apps.apple.com/app/id6764622202) (free) | `iphone_srf::SensorStreamNode` | IMU and GPS work on a real iPhone (no lidar, 2026-12-23). Depth and the point cloud come from an iPhone 11 Pro Max [over Wi-Fi](#over-wi-fi). The color picture did not arrive over USB and is tested against a stand-in only. |

Do not mix it up with **Sensor-Stream** by Yerim Lab (id6783206955): a different app that does not work with this driver.

What was measured on it and what is still assumed: [What is known and what is assumed](#what-is-known-and-what-is-assumed).

It ships the layers you need on a robot:

| Layer | Class | What it does |
|---|---|---|
| **Node** | `iphone_srf::SensorStreamNode` | **The one thing to create.** Reads the app's messages, publishes the data you enabled and its health. Configured through srf parameters. |
| Message parser | `iphone_srf::sensor_stream` | Pure functions (no USB): the bytes of one app message in, one srf message out. Every size is checked. Unit-tested. |
| USB port | `iphone_srf::UsbPort` | Any app: asks usbmuxd (the system's iPhone USB service) for the phone, opens the app's port on its own thread, reconnects after an unplug. |
| Wi-Fi port | `iphone_srf::WifiPort` | Any app: waits on a TCP port of this computer for the phone to connect. |
| RGB-D node | `iphone_srf::RgbdNode` | For nodes that want raw images: the jpeg as `rgb8`, the depth image (or the cloud turned back into one) as `16UC1`, and their `camera_info`. |
| Clock | `iphone_srf::ClockOffset` | Any app: maps the phone's timestamps onto this computer's clock. Unit-tested. |

## Flow

```mermaid
flowchart LR
    A["SensorStream app<br/>on the iPhone"] -->|USB cable| M["usbmuxd"]
    M --> N["SensorStreamNode"]
    N -->|imu/data| E["ekf<br/>visual_odometry"]
    N -->|"color · depth · pointcloud<br/>gps/fix (when enabled)"| U["your nodes"]
    N -->|diagnostics| V["viewer panel<br/>what is wrong"]
    V -->|"enable_*"| N
```

Parts, threads, one session from plug to unplug and the states: [architecture](docs/architecture.md). The bytes on the cable: [messages](docs/messages.md). Rates and errors seen on a real iPhone: [Measured](#measured).

## On the phone

1. Install the app, plug the phone in, unlock it and tap **Trust**.
2. In the app, **Settings › Network › USB**. The port must be the node's `port` (2345). Without a cable: see [Over Wi-Fi](#over-wi-fi).
3. On the **Dashboard**, turn on the sensors you want.
4. Tap **Start Streaming**, and keep the app open.

(From the app's store page; menu names may differ between versions.)

### Over Wi-Fi

Set the node parameter `connection` to `wifi`. The direction is the other way round: the node waits on `wifi_port` (5678) and the phone connects to it. In the app choose Wi-Fi under **Settings › Network**, enter the address of this computer (the node says it on `diagnostics` and in the log) and the port, and tap **Start Streaming**. Phone and computer must be on the same network.

- Nothing is encrypted, and any device on the network can connect to the port: only on a network you trust.
- The phone may connect first and send later: the node keeps a quiet phone, until it has left the network (noticed after 11 s) or is quiet for 3 s while another connection waits at the port.
- When the node closes the connection the app does not come back by itself (waited 20 s): tap **Start Streaming** again. So `max_delay` does nothing here.
- Measured on one iPhone 11 Pro Max with Wi-Fi 6 (5 GHz, 80 MHz) for 30 s: depth 640 × 360 at 30 Hz and the IMU at 50 Hz, 13.8 MB/s, no gaps, at most 0.054 s later than the fastest message. Color and point cloud were not measured.

## Topics

| Data | Topic (default) | Type | Frame | Rate | Phone | Published |
|---|---|---|---|---|---|---|
| IMU | `imu/data` | `Imu` | `imu_link` | as set in the app | any | **by default** |
| Color camera | `color_image/compressed` | `Image`, encoding `jpeg` | `color_image` | up to 30 Hz | any | `enable_color` |
| Depth | `depth_image` | `Image`, encoding `16UC1`, 256×192 | sent by the phone | up to 30 Hz | back camera: with LiDAR only (iPhone 12 Pro and later Pro models) | `enable_depth` |
| Point cloud | `pointcloud` | `PointCloud2` | sent by the phone | not documented | not documented | `enable_pointcloud` |
| GPS | `gps/fix` | `NavSatFix` | sent by the phone | not documented | any | `enable_gps` (off by default: it tells where you are) |
| [Touches](#touches) | `touch` | `String`, JSON | | 50 Hz | any, also none: pressed in a viewer | `enable_touch` |

The topic names are those of the app's own ROS 2 driver; the rates and the depth size are from its store page. Everything can run at once: the IMU keeps its pace next to 30 Hz of color and depth (tested with the stand-in; a real cable is slower). Turn off what you do not use in the app as well, it only takes cable time.

The acceleration includes gravity, as ROS expects (REP 145): about 9.8 m/s² upwards at rest. The covariances of the IMU are left at zero (unknown), those of the GPS are the phone's; without an orientation from the phone, `orientation_covariance[0]` is -1 and so is `linear_acceleration_covariance[0]`: gravity could not be added. No camera intrinsics are sent, so none are published.

## The RGB-D node

`RgbdNode` (`rgbd`) gives what `SensorStreamNode` publishes the way an RGB-D camera does, for example to `gaussian_splatting` of srf-point-cloud-reconstruction:

| | Topic (default) | Type | |
|---|---|---|---|
| in | `color_image/compressed` | `Image` `jpeg` | |
| in | `depth_image`, `pointcloud` | `Image` `16UC1`, `PointCloud2` | the app sends one of them. The cloud is used while no depth image comes |
| out | `camera/color/image_raw`, `camera/color/camera_info` | `Image` `rgb8`, `CameraInfo` | decoded only while somebody subscribes |
| out | `camera/depth/image_rect_raw`, `camera/depth/camera_info` | `Image` `16UC1` (mm), `CameraInfo` | after the picture taken within 20 ms of it; without one it is left out |

Parameters, all read-only: `color_topic`, `depth_topic`, `pointcloud_topic`, `output` (`camera`), and the lens of the depth image, which the app does not send and has no default: `width`, `height`, `fx`, `fy`, `cx`, `cy`. An iPhone 11 Pro Max (front camera): 640, 360, 435.662, 435.662, 319.56, 180.15, computed from five of its point clouds. Color is taken to come from the same lens; laid over one point cloud it was about 1 px off (640 px wide).

## Getting started

Copy the blocks in order — no iPhone needed. Steps 3 to 6 and the CMake project of step 7 were run on Ubuntu 24.04 (GCC 13, CMake 3.28); macOS has not been tried yet.

### 1. Prerequisites

CMake 3.25 or newer, a C++20 compiler, git, zlib, zstd and libsodium (for srf-engine), and libjpeg (for `color_decimation`). The driver itself uses only POSIX sockets: no libusbmuxd, no protobuf.

- **Ubuntu** — the packages `build-essential`, `cmake`, `git`, `zlib1g-dev`, `libzstd-dev`, `libsodium-dev`, `libjpeg-dev`, and `usbmuxd` for the phone. usbmuxd starts by itself when an iPhone is plugged in and stops when it is unplugged.
- **macOS** — the Xcode Command Line Tools, CMake, `zstd` and `jpeg-turbo`. usbmuxd is part of the system.

### 2. Get the source

```bash
git clone https://github.com/dooboostore-robotics/iphone-srf.git && cd iphone-srf
```

### 3. Configure

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
```

The driver needs [srf-engine](https://github.com/dooboostore-robotics/srf-engine). If a checkout sits next to this repo (`../srf-engine`, or `-DSRF_ENGINE_DIR=/path`) it is used; otherwise the first configure downloads it from GitHub (`-DSRF_ENGINE_GIT_TAG=main`), so it needs network access.

### 4. Build

```bash
cmake --build build -j 4
```

### 5. Test

```bash
ctest --test-dir build --output-on-failure
```

You should see `100% tests passed, 0 tests failed out of 1` (`iphone_srf_tests`: USB port, clock, message parser, node).

### 6. Try it

```bash
SRF_TEST_FILTER=sensor_stream_node ./build/iphone_srf_tests
```

This runs `SensorStreamNode` against a stand-in usbmuxd ([simulator/include/iphone_srf/simulator/fake_usbmuxd.hpp](simulator/include/iphone_srf/simulator/fake_usbmuxd.hpp)) and checks that it asks for the phone, connects to the app's port, publishes the IMU alone by default and the rest when enabled, switches topics while it runs, drops messages whose size does not fit, comes back after an unplug, and says what to do when the app is not listening or sends nothing. You should see sixteen `[ OK ] sensor_stream_node_…` lines and `all tests passed (16 ran)`. With a phone, follow [On the phone](#on-the-phone) and create the node as shown in [Use it in your srf project](#use-it-in-your-srf-project).

### 7. Use it in your project

With CMake's FetchContent — nothing to clone by hand (srf-engine comes along unless your project already has `srf_engine::srf_engine`):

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

Or add it as a git submodule next to srf-engine and use `add_subdirectory`, engine first (what [srf-examples](https://github.com/dooboostore-robotics/srf-examples) does).

`GIT_TAG main` follows the latest commit; pin a commit hash for reproducible builds. The code to create the node is in the next section.

### 8. Troubleshooting

The node says what is wrong in the log and on `diagnostics` (and so in the viewer panel):

| Message | What to do |
|---|---|
| `usbmuxd is not running - …` | No iPhone is plugged in, or (Linux) the `usbmuxd` package is missing. |
| `no iPhone on USB - …` | Unlock the phone and tap Trust. Use a data cable, not a charge-only one. |
| `no app is listening on port 2345 of the iPhone - …` | Open the app, choose USB and tap Start Streaming. The port in the app and the `port` parameter must be the same. |
| `connected, but the app sends nothing any more - tap Start Streaming in the app again …` | The cable was out, or streaming was stopped in the app. Tap **Start Streaming** again; see [Unplugged and plugged in again](#unplugged-and-plugged-in-again). |
| `connected, but the app sends nothing - …` | Turn on a sensor in the Dashboard and tap Start Streaming. |
| `the app is connected but sends nothing - connecting once more` | Nothing yet: the node tries a new connection by itself, once. If data still does not come, tap Start Streaming. |
| `… (lost 12 s ago, trying every second)` | Data came before; the text in front says what is missing now. |
| `connected, but no imu data - …` (or color, depth, pointcloud) | Turn that sensor on in the app's Dashboard, or [switch it off](#switching-topics-on-and-off) in the node. |
| `connected, everything is off` | Not a fault: all topics are switched off in the node. |
| `messages with an unexpected form are dropped (bad_messages)` | The app sends something this driver does not expect, for example depth with other than 2 bytes a pixel. Please open an issue with the app version and the iPhone model. |
| `the app closed the connection or does not answer any more` | Check that the app is still open and streaming and that the cable is in. The node tries again every second. |
| `unknown data on the app's port` | Another app listens on this port. |
| `usbmuxd closed the connection` | Unplug the phone and plug it in again. |

Building:

- **`CMake 3.25 or higher is required`** — your CMake is too old (Ubuntu 22.04 ships 3.22). Install a newer one from [Kitware's APT repository](https://apt.kitware.com/).
- **The first configure hangs or fails at `srf_engine`** — it is cloning srf-engine from GitHub. Check the network, or clone it yourself next to this repo and configure again.

## Use it in your srf project

Add the library to your build as in [Getting started › 7](#7-use-it-in-your-project), then create the node:

```cpp
#include "iphone_srf/nodes/sensor_stream/sensor_stream_node.hpp"

iphone_srf::SensorStreamNode phone(context);  // imu/data and diagnostics, until it is destroyed

// or with depth as well:
// iphone_srf::SensorStreamNode phone(context, "sensor_stream", {{"enable_depth", true}});
```

| Node parameter | Default | Meaning |
|---|---|---|
| `enable_imu` | `true` | Publish the IMU. Changeable at run time |
| `enable_color` / `enable_depth` / `enable_pointcloud` / `enable_gps` | `false` | Publish the color camera / depth / point cloud / position. Changeable at run time |
| `enable_touch` | `false` | Publish what is pressed in a viewer on `touch` — see [Touches](#touches). Works without a phone too. Changeable at run time |
| `prefix` | none | Goes in front of every topic (`iphone_left` → `iphone_left/imu/data`) and, with `_`, of every frame (`iphone_left_imu_link`): one node per phone — see [Several phones](#several-phones) (read-only) |
| `imu_topic` / `color_topic` / `depth_topic` / `pointcloud_topic` / `gps_topic` | see [Topics](#topics) | Topic names (read-only) |
| `touch_topic` | `touch` | The viewers send to `<touch_topic>_input` (read-only) |
| `imu_frame` | `imu_link` | Frame of the IMU (read-only) |
| `port` | `2345` | The app's USB port (read-only) |
| `usbmuxd_socket` | `/var/run/usbmuxd` | Where usbmuxd listens, the same on Linux and macOS (read-only) |
| `connection` | `usb` | `usb` or `wifi` (read-only) |
| `wifi_port` | `5678` | With `wifi`: the port of this computer that the phone connects to (read-only) |
| `color_decimation` | `1` | 1, 2, 4 or 8: publish the picture at 1/N of its width and height. Changeable at run time |
| `pointcloud_decimation` | `1` | Publish every Nth point. Changeable at run time |
| `max_delay` | `0` s | USB: when the data comes later than this, connect again and go on with the newest (0 = off). A phone that is given more to send than the cable carries queues it, later and later. Changeable at run time |
| `diagnostics_period` / `data_timeout` | `1.0` / `1.0` s | Health report interval; without data for this long (GPS: 10 s more) the status is a warning. Changeable at run time |
| `diagnostics_name` | `prefix`, or `iPhone` without one | Name in the `diagnostics` status. Changeable at run time |

The node publishes its health on `diagnostics` once a second: state, waiting, reconnects, connected, connection (`usb`, or `wifi` and its port), imu_rate · color_rate · depth_rate · pointcloud_rate · gps_rate · touch_rate (Hz, or `off`), bad_messages, sample_age (s), clock_offset (s: `header.stamp` minus the phone's own time), angular_speed (°/s), acceleration (the length of the vector).

`SensorStreamNode` has states ([lifecycle](https://github.com/dooboostore-robotics/srf-engine/blob/main/docs/lifecycle.md)): `active` with the first data of the phone, `inactive` while there is no connection, and `active` again when the data is back. `sensor_stream/change_state` with `deactivate` stops all its topics and keeps the connection, `cleanup` closes it; a node a person deactivated stays off until a person activates it. No app needs to do anything. Touches from a viewer need no phone: they go on without one, and stop when a person deactivates the active node or cleans it up.

### Several phones

One node per phone, each with its `prefix` and, over Wi-Fi, its own port (put it into the app of that phone):

```cpp
iphone_srf::SensorStreamNode left(context, "iphone_left/sensor_stream", {{"prefix", "iphone_left"}, {"connection", "wifi"}, {"wifi_port", 5678}});
iphone_srf::SensorStreamNode right(context, "iphone_right/sensor_stream", {{"prefix", "iphone_right"}, {"connection", "wifi"}, {"wifi_port", 5679}});
```

The viewer plugins expect the node to be called `<prefix>/sensor_stream`. Over USB only one phone can be used: the first one on a cable that usbmuxd lists. Example: srf-examples' `examples/iphone-slam`.

### Touches

The app cannot send touches, so a viewer (web, Qt) has the phone's screen to press, with the mouse or with several fingers. The node publishes what is pressed on `touch`, 50 times a second, also while nobody presses. It is a `std_msgs/String` with JSON:

```json
{"header": {"stamp": 12.5}, "width": 390, "height": 844, "points": [{"id": 0, "x": 120, "y": 300}]}
```

`x` and `y` lie in the area `width` × `height`, from the top left; `id` stays the same while the finger is down; `[]` = not touched. In C++: `iphone_srf::Touch::from_json` (`iphone_srf/touch.hpp`).
Viewers send the same to `touch_input`, with `source` (any text that names the viewer) instead of the header, and repeat it every 0.1 s while pressed. The viewer that pressed first has the screen until it lets go; one that is silent for 0.5 s is taken as gone and its fingers are taken away.

### Switching topics on and off

Each topic can be switched while the node runs, through its standard parameter service `<node>/set_parameters`. Data that is off is not decoded either. The connection stays, so data that is switched on again comes at once, and nothing is reported as a fault.

- In a viewer: the buttons of the iPhone panel (web, Qt) or `1` to `6` and Enter on the iPhone screen (terminal) — see [Viewer plugins](#viewer-plugins).
- From code, on the same machine or another one:

```cpp
#include "srf_engine/msgs.hpp"
#include "srf_engine/parameter_rpc.hpp"

using namespace srf_engine::msgs::rcl_interfaces;
SetParametersRequest request;
request.parameters.push_back({"enable_depth", srf_engine::parameter_value_message(true)});
context.services().call<SetParametersRequest, SetParametersResponse>("sensor_stream/set_parameters", request);
```

- From a terminal, with the [srf](https://github.com/dooboostore-robotics/srf) command: `srf param set sensor_stream enable_depth true`.

### With an EKF

The node publishes **no TF**. The EKF of [srf-localization](https://github.com/dooboostore-robotics/srf-localization) reads `imu/data` and publishes `odom → base_footprint`. As usual with robot_localization, the wheels give the speeds and the IMU the turn rate:

```cpp
#include "srf_localization/nodes/ekf_node.hpp"

std::vector<bool> wheels(15, false), gyro(15, false);
wheels[6] = wheels[11] = true;  // vx, vyaw
gyro[11] = true;                // vyaw
srf_localization::EkfNode ekf(context, "ekf_filter_node",
                              {{"odom0", std::string("odom")}, {"odom0_config", wheels}, {"imu0", std::string("imu/data")}, {"imu0_config", gyro}});
```

- The EKF needs something that measures motion next to the IMU (`odom0`): a phone alone gives no position.
- `EkfNode` uses the turn rate about the IMU's z axis as it comes and does not look at `imu_link`. Fix the phone so that its z axis points up (screen up).
- Everything else that uses the data by its frame needs the fixed transform from the robot to `imu_link`. It is yours to give, for example as a fixed joint in the URDF.

### Time stamps

The phone stamps everything with its own clock. The node maps that onto this computer's clock with the fastest IMU messages it has seen (transfer only ever adds delay) and lets the offset creep up by 0.1 ms per second to follow clock drift. Images take longer on the cable, so they use the IMU's offset and set it only when the IMU is off or silent. What is left in is the shortest delay on the cable.

### Unplugged and plugged in again

The node connects again by itself, every second. **The app may need a tap**: on a real iPhone (2026-12-23) the connection came back after a replug, but no data arrived until **Start Streaming** was tapped again. The node cannot tap it for you: the app's own ROS 2 driver sends nothing to the phone either, so no such request is known. What it does: after 5 s of heartbeats alone it replaces the connection once, in case that is enough (not tried on a phone yet), and then says to tap Start Streaming. Data that comes back is published at once.

`diagnostics` has `state` (`starting`, `streaming`, `lost`, `stopped` = everything is switched off), `waiting` (s since the last data) and `reconnects`; after a loss the message is `ok (reconnected: 1)`.

## Protocol

phone app → usbmuxd → [PeerTalk](https://github.com/rsms/peertalk) frames → protobuf → srf topics

The app has no protocol document. The port, the framing and the message fields were learned by reading the source of its ROS 2 driver, [sensorstream_driver](https://github.com/martijnhabers/sensorstream_driver); no code was copied from it.

## What is known and what is assumed

Values are passed on as they come, except the acceleration of the IMU. Check the right-hand column with your phone before you rely on it.

| | From the source of the app's ROS 2 driver | Assumed, or not known |
|---|---|---|
| IMU | Acceleration, angular velocity and orientation (x y z w) are separate fields | Measured on a real iPhone: turn rates in rad/s about the phone's axes (x right, y to its top, z out of the screen), which match the change of the orientation within 1 %; the orientation has z up. **The app sends the acceleration in g, with the opposite sign and without gravity**; the node turns it into m/s² with gravity. The sign was seen along y and vertically; x is taken to be the same. 50 Hz. The orientation's heading is arbitrary |
| Color | The driver passes the bytes on as JPEG, in the frame `color_image` | Which way up the picture is |
| Depth | 2 bytes a pixel, published as `16UC1`, in the frame the phone names | **Unit**: taken to be millimetres, as ROS and srf expect of `16UC1`. Little endian, rows from the top. 0 = no measurement |
| Point cloud | The same fields as `sensor_msgs/PointCloud2` | Which fields it has, unit (metres) and axes |
| Clock | One timestamp per message, in nanoseconds | Measured on a real iPhone: the IMU's stamps are the time of day (seconds since 1970), at most 19 ms from the laptop's. Not known: that all sensors use the same clock. An image or a GPS fix whose stamp does not fit the IMU's clock gets its arrival time |
| GPS | Status, latitude, longitude, altitude, covariance and its type, as `sensor_msgs/NavSatFix` | How often it comes, and whether the altitude is above the ellipsoid as its comment says |

This driver drops what does not fit: depth whose length is not width × height × 2, color that is not a JPEG, points whose fields or rows do not fit the data, positions that are not on Earth, and messages without a timestamp.

## Measured

One iPhone on the USB port of a laptop, 2026-12-23. The first three rows are three hand-held walks of 63, 75 and 72 s, as the node's own `diagnostics` reported them. Not measured yet on a robot.

| What | Result |
|---|---|
| IMU rate | 50.1 Hz on average, 50 to 51 Hz in each of the 210 one-second reports |
| The phone's clock against the laptop's | 0 to 19 ms apart |
| Change of `clock_offset` within one walk | 0.4, 2.3 and 2.2 ms |
| Constant error of the gyroscope, phone still on a desk | 0.03 to 0.40·10⁻³ rad/s (averages over 10 s, two recordings, also after switching the phone off and on) |

Only one phone was used. Not measured: the delay on the cable, how often GPS comes, CPU load, and the rate and MB/s of color, depth and point cloud.

## Viewer plugins

![iPhone tab of the web viewer: graphs of acceleration, turning speed, orientation and message rate, the way the phone is held, and the status panel](docs/images/iphone-view.png)

*The web plugin with two phones (made-up data). An arrow folds a phone, a box stops receiving.*

Optional plugins for the [srf-viz](https://github.com/dooboostore-robotics/srf-viz) viewers. They use only topics and the parameter service, never the device, so they work from a viewer on another machine. "no data" when nothing arrived for 3 s.

- **Main tab** (web, Qt) — live graphs on one time axis (10, 30 or 60 s, with a pause button): acceleration, turning speed and orientation (x red, y green, z blue), messages per second of each kind of data, and the GPS error once there is a fix. Gaps in the data stay open. Point at a graph, or press ← →, to read the values at that moment. Above them the color picture, the depth (blue near, red far) and the phone's attitude; the box at each says whether this page receives it, without switching it off for others. Pictures are received only while the tab is to be seen. Next to them the phone's screen can be pressed ([Touches](#touches)); it shows what is pressed in other viewers too. When there is nothing to draw, the tab says why and what to do.
- **Right panel** (web, Qt) — status: level and message, rates, turning speed, acceleration, bad messages, sample age, clock offset, position. Then the settings: which topics to read (a list of those the robot has, or type one; kept for the next time) and an on/off switch for each kind of data (the node's `enable_*` parameters).
- **Terminal** — one screen with the same status (without the position) and switches, no graphs.

| Viewer | Library (`viz/`) | Register in the viewer's main | Plugin id |
|---|---|---|---|
| Qt | `iphone_srf::viz_qt` (`viz/qt/iphone_srf_qt_plugin.hpp`) | `iphone_srf::viz::register_qt_plugin(registry);` | `iphone` (tab and dock "iPhone") |
| Terminal | `iphone_srf::viz_tui` (`viz/tui/iphone_plugin.hpp`) | `registry.add("iphone", [] { return std::make_unique<iphone_srf::viz::IphoneTuiPlugin>(); });` | `iphone` (main menu → "iPhone" screen) |
| Web | `iphone_srf::viz_web` (`viz/web/iphone_srf_web_plugin.hpp`) | `iphone_srf::viz::register_web_plugin(registry);` | `iphone` (tab and panel "iPhone") |

Without more they show the one phone without a `prefix`. For several, give the list of prefixes, the same in all three: `register_web_plugin(registry, {{.prefix = "iphone_left"}, {.prefix = "iphone_right"}})` (`viz/core/iphone_options.hpp`). The tab then shows the phones side by side and the panel one group for each. The arrow at a name folds that phone in both; a folded phone's pictures and IMU are not received. The web viewer keeps what is folded or not received in the address. The terminal shows one screen with a menu line for each phone. The web plugin's `configure()` adds this repo's `artifacts/viz/web` (holding `iphone_srf.js`, built from `viz/web/front/*.ts`) to the gateway's static folders, so the app needs no copy of the JS.

Each library is built only where its srf-viz target exists (`srf_viz::qt`, `srf_viz::tui`, `srf_viz::web`). An app viewer adds `viz/` itself — adding it more than once is safe:

```cmake
add_subdirectory(<path>/iphone-srf/viz ${CMAKE_CURRENT_BINARY_DIR}/iphone_srf_viz)
target_link_libraries(my_viz_web PRIVATE iphone_srf::viz_web)   # or iphone_srf::viz_qt · iphone_srf::viz_tui
```

This repo's own `CMakeLists.txt` also ends with `add_subdirectory(viz)`, which builds the plugins when srf-viz was added before the driver. Example: srf-examples' `examples/rgbd-slam`.

## Simulator

`simulator/` has a phone for [srf-simulator](https://github.com/dooboostore-robotics/srf-simulator): `iphone_srf::simulator::SimulatedSensorStream`. It is fixed to a robot of the simulation and sends its IMU the way the app does (protobuf through a fake usbmuxd), so the real `SensorStreamNode` connects to it: protocol, clock mapping, reconnects and switches are the real ones. It sends the IMU, and a GPS fix each second.

```cmake
add_subdirectory(<path>/iphone-srf/simulator ${CMAKE_CURRENT_BINARY_DIR}/iphone_srf_simulator)  # after srf-simulator
target_link_libraries(my_simulator PRIVATE iphone_srf::simulator)
```

```cpp
#include "iphone_srf/nodes/sensor_stream/sensor_stream_node.hpp"
#include "iphone_srf/simulator/simulated_sensor_stream.hpp"

iphone_srf::simulator::SimulatedSensorStreamOptions options;
options.phone.rpy = {1.5708, 0.0, 1.5708};      // how it is mounted, seen from the robot's base (rad)
iphone_srf::simulator::SimulatedSensorStream phone(options);  // must outlive the simulator
simulator.add_plugin(phone);                    // or phone.attach(...) a CameraMount
iphone_srf::SensorStreamNode node(context, "sensor_stream", {{"usbmuxd_socket", phone.usbmuxd_socket()}});
```

| What | Value | Where from |
|---|---|---|
| Turn rate, acceleration | from the robot's true pose at the place of the phone, interpolated to the time of each reading | — |
| Rate | 100 Hz (`options.phone.rate`); the real app sent 50 Hz | assumed |
| White noise | 8.0·10⁻⁵ rad/s/√Hz, 1.4·10⁻³ m/s²/√Hz | Bosch BMI160, still for 111 hours: [TUM VI](https://arxiv.org/abs/1804.06120) |
| Bias walk | 2.2·10⁻⁶ rad/s²/√Hz, 8.6·10⁻⁵ m/s³/√Hz | the same |
| Bias at the start | σ 0.002 rad/s, 0.05 m/s² | assumed |
| The phone's clock | starts at 5000 s, 20 ppm fast | assumed |
| Delay | 3 ms + jitter (σ 2 ms), but never less than one simulation step (10 ms) | assumed |
| Acceleration | in g, opposite in sign, without gravity | as measured on a real iPhone |
| Orientation | true tilt, heading from an arbitrary start | assumed |
| GPS | the robot's true position around `options.gps_origin` (45° N 10° E, 100 m; x is east), with an error that wanders within about a minute: σ 3 m across, 6 m up | assumed: open sky |

All of these are options (`options.phone`: srf-simulator's `sensors/phone_imu.hpp`); `noisy = false` switches the noise off. The same seed gives the same values. The stamps of `imu/data` were a constant 10 ms late from 0.3 to 5 times real time (measured then, 2026-12-22); at 20 times, a hiccup of the computer of 50 ms is a whole second for the node and can throw single stamps off. `simulator/` is built only where srf-simulator has that header.

## Adding another app

Give it its own folder next to `nodes/sensor_stream/` — `include/iphone_srf/nodes/<app>/`, `src/nodes/<app>/`, `tests/<app>/` — with a parser of its messages (pure functions) and a node. Let the node hold a `UsbPort` for the connection and a `ClockOffset` for the stamps. Then add a line to [Supported apps](#supported-apps).

## Layout

```
include/iphone_srf/  usb_port.hpp  clock_offset.hpp       any app
                     nodes/sensor_stream/                 one folder per app: sensor_stream_node.hpp  sensor_stream_protocol.hpp
src/                 the same
tests/               test_usb_port.cpp  sensor_stream/
simulator/                 simulated phone for srf-simulator, and the fake (fake_usbmuxd.hpp) the tests use — see "Simulator"
viz/                 viewer plugins: core/ qt/ tui/ web/ — see "Viewer plugins"
```

## License

MIT — see [LICENSE](LICENSE).
