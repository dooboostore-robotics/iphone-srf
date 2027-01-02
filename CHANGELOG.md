# Changelog

All notable changes to this project are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and this project adheres to
[Semantic Versioning](https://semver.org/spec/v2.0.0.html). No version has been released yet.

## [Unreleased]

IMU and GPS tried on a real iPhone (2026-12-23); color, depth and point cloud only against a stand-in usbmuxd.

### Added

- Touches: `enable_touch` publishes what is pressed on the phone's screen in a viewer (web, Qt; mouse or several fingers) on `touch`, as JSON with the size of the area.
- Several phones: `prefix` of `SensorStreamNode` (topics, frames, status name) and a list of prefixes for the viewer plugins. The iPhone tab shows the phones side by side; an arrow folds a phone, a box stops receiving its color, depth or IMU on this page.
- The iPhone tab shows the depth.
- `diagnostics` has `connection` (`usb`, or `wifi` and its port).

### Changed

- The texts of the viewer plugins are in `configs/lang/` (were in `artifacts/lang/`). A plugin gives the folder to the viewer (`add_lang` of srf-viz), so they are read at start and not built in.
- Terminal: the tab calls through `ServiceService` (needs the srf-viz with `core/services/`).
- Web: the panel and the tab are classes, one a file, given as `export default` (`SrfViz.PluginDefinition` of srf-viz); the elements are `<iphone-srf-tab>`, `<iphone-srf-panel>` and `<iphone-srf-view>`. They look and work as before. New: a finger that is down on the screen of the phone is lifted when the tab is left.
- The touch pad of the web tab is `<srf-touch-pad>` of srf-viz, shared with browser-srf (was `<srf-iphone-touch>` here).
- `SensorStreamNode` is a `LifecycleNode` (srf-engine): active with the first data of the phone, inactive while there is no connection, and it can be switched off with `sensor_stream/change_state`. It starts by itself as before.
- **Breaking**: the folder `sim/` is `simulator/` (`iphone_srf/simulator/`, target `iphone_srf::simulator`, namespace `simulator`).
- **Breaking**: `register_web_plugin`, `register_qt_plugin` and `IphoneTuiPlugin` take a list of `IphoneOptions` instead of the names of the status, the node and the topics.
- The web plugin is written in TypeScript with SWC (`viz/web/front/*.ts`) and built into one file, `artifacts/viz/web/iphone_srf.js`, served as `/iphone_srf.js` (was `/plugins/iphone.js`). It looks and works as before, and needs a srf-viz that serves `/swc.js`.
- The texts of the viewer plugins are in `artifacts/lang/`, one file per language, and shown in the language of the viewer (see "Texts in other languages" of srf-engine).
- Terminal viewer: the menu key of the iPhone screen is `y` (`u` is the drone teleop of srf-viz).

### Fixed

- Wi-Fi: a phone that connected and did not send within 3 s was hung up on, and the app does not connect again by itself. A quiet phone stays connected now (seen on two real iPhones: Start Streaming came 18 s and 73 s after the connection).
- Qt: the switches of the streams do not hold up the window while the robot does not answer.
- `pointcloud`: the field `rgb` is `FLOAT32` as in ROS (the app calls the same bytes `UINT32`), so that maps made from it are no longer gray.
- With a phone that macOS knows over Wi-Fi in the list, the one on the cable is used.
- `imu/data`: the acceleration was 9.8 times too small, had the opposite sign and lacked gravity. The app sends g the way Core Motion does (measured on a real iPhone); it is now m/s² with gravity (REP 145). `imu_gravity_removed` of srf-localization's `visual_odometry` is no longer needed for the iPhone. The simulated phone sends what the real one sends; its option `gravity` is gone.
- `SensorStreamNode` no longer reports "the app closed the connection…" on `diagnostics` and in the log while it is being destroyed.

### Added

- `RgbdNode`: the pictures as `rgb8` and `16UC1` with `camera_info`, for nodes that want raw images such as `gaussian_splatting`.
- Wi-Fi: `connection` `wifi` waits on `wifi_port` for the phone (`WifiPort`; `UsbPort` and it share `PhonePort`).
- `color_decimation`, `pointcloud_decimation`, and `max_delay` (skip to the newest data when the cable is full); `delay` and `skips` in `diagnostics`. Needs libjpeg.
- After an unplug: `diagnostics` has `state`, `waiting` and `reconnects`, says how long ago the data was lost, and tells the user to tap Start Streaming when the app is connected but sends nothing (it used to say "no imu data - turn it on in the app"). The node replaces such a silent connection once by itself.
- GPS: `gps/fix` (`NavSatFix`), off until `enable_gps` is set, as it tells where you are; `gps_rate` in `diagnostics`. Needs an srf-engine with `NavSatFix`. The simulated phone sends fixes too.
- Viewers (web, Qt): a main tab "iPhone" with live graphs of the IMU, of messages per second and of the GPS error, the phone's attitude and its picture. The right panel keeps status, position and settings, and the topics to read can be picked there.
- `iphone_srf::SensorStreamNode` (app: SensorStream by Martijn Habers): publishes the IMU (`imu/data`) and, when enabled, color (`color_image/compressed`), depth (`depth_image`) and the point cloud (`pointcloud`), and its health on `diagnostics`. Each topic can be switched at run time (`enable_*` through `<node>/set_parameters`). Publishes no TF.
- `iphone_srf::sensor_stream`: pure parser of the app's protobuf messages, without libprotobuf; drops sizes that do not fit the data.
- `UsbPort`: usbmuxd client for any app's port, on its own thread; reconnects after an unplug and says in words what is missing. `ClockOffset`: the phone's timestamps on this computer's clock.
- One folder per supported app: `nodes/sensor_stream/`.
- `clock_offset` in `diagnostics`: `header.stamp` minus the phone's own time.
- Simulated phone for srf-simulator (`sim/`, `iphone_srf::sim::SimulatedSensorStream`): its IMU from the robot's true motion, sent through a fake usbmuxd to the real node. The tests use the same fake.
- Viewer plugins for srf-viz (`viz/`): Qt `iphone_srf::viz_qt`, terminal `iphone_srf::viz_tui` and web `iphone_srf::viz_web` (`plugins/iphone.js`) — the state of the phone and a switch per topic; built only where the srf-viz targets exist.
- One-step build: when srf-engine is not next to the repo, CMake fetches it from GitHub (`SRF_ENGINE_GIT_TAG`, default `main`).
- Tests (`iphone_srf_tests`): USB port, clock, parser and node against a stand-in usbmuxd.
