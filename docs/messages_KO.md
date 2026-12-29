[English](messages.md) · 한국어

# 케이블로 오가는 메시지

> **요약**: 이 드라이버와 폰 사이에 오가는 것: usbmuxd 에 보내는 요청, 그다음 PeerTalk 프레임, 프레임마다 SensorStream 앱의 protobuf 메시지 하나. 앱의 ROS 2 드라이버 소스와 진짜 아이폰에서 알아낸 것이다. 앱에는 프로토콜 문서가 없다. 파서는 `sensor_stream_protocol.hpp` 이고, 프레임은 `sensor_stream_node.cpp`, usbmuxd 는 `usb_port.cpp` 에서 읽는다.

## 1. usbmuxd

Unix 소켓 (`usbmuxd_socket`) 이다. 요청과 답의 꼴이 같고 little endian 이다:

| 바이트 | 칸 | 값 |
|---|---|---|
| 0–3 | 크기 | 이 머리까지 넣은 크기. 1 MiB 를 넘는 답은 거절한다 |
| 4–7 | 버전 | 1 = property list |
| 8–11 | 타입 | 8 = 요청 |
| 12–15 | tag | 1 |
| 16– | property list (XML) | 아래의 키, 그리고 `ProgName`, `ClientVersionString`, `kLibUSBMuxVersion` = 3 |

| `MessageType` | 키 | 답 |
|---|---|---|
| `ListDevices` | | 폰들. 첫 `DeviceID` 를 쓴다 |
| `Connect` | `DeviceID`, `PortNumber` (바이트를 뒤집는다: 2345 → 10505) | `Number`: 0 = 이어짐, 그 밖 = 거기서 듣는 앱이 없음 |

`Connect` 가 되면 같은 소켓으로 앱의 바이트가 온다.

## 2. PeerTalk 프레임

Big endian. 폰만 보낸다.

| 바이트 | 칸 | 값 |
|---|---|---|
| 0–3 | 버전 | 안 본다 |
| 4–7 | 타입 | 200 = 데이터, 201 = 살아 있다는 신호. 나머지는 건너뛴다 |
| 8–11 | tag | 안 쓴다 |
| 12–15 | 크기 | 내용물의 크기. 64 MiB 를 넘으면 이 앱이 아니라고 보고 연결을 끊는다 |
| 16–19 | 길이 | 타입 200 만: 메시지의 길이 |
| 20– | 메시지 | `SensorMessage` 하나 |

## 2b. 와이파이의 조각

`connection` 이 `wifi` 면 usbmuxd 도 PeerTalk 프레임도 없다: 폰이 `wifi_port` 로 TCP 연결을 열고 메시지를 조각으로 나누어 보낸다. big endian:

| 바이트 | 필드 | 값 |
|---|---|---|
| 0–3 | 메시지 번호 | 한 메시지의 조각은 모두 같다. 여러 메시지의 조각이 섞여 올 수 있다 |
| 4–7 | 차례 | 조각의 차례, 0 부터. 다음 차례가 아니면 연결을 닫는다 |
| 8 | 끝 | 1 = 메시지가 다 왔다 |
| 9–12 | 크기 | 뒤따르는 바이트 수. 메시지가 64 MiB 를 넘으면 연결을 닫는다 |

## 3. SensorMessage

Protobuf 다. 메시지 하나에 한 종류의 데이터가 들고, 필드 번호가 종류를 알린다.

```mermaid
classDiagram
    class SensorMessage {
        1 imu
        2 color
        3 depth
        4 gps
        5 point_cloud
    }
    SensorMessage --> Imu : enable_imu
    SensorMessage --> Image : enable_color, enable_depth
    SensorMessage --> NavSatFix : enable_gps
    SensorMessage --> PointCloud2 : enable_pointcloud
```

오른쪽 상자들은 노드가 내는 것이다. 아래 모든 표에서 필드 1 은 폰 시계의 시각 (ns, varint) 이고, 그것이 없는 메시지는 버린다. 이름은 우리가 붙였고 번호는 앱의 것이다.

### 1 — IMU → `sensor_msgs/Imu`

| 필드 | 이름 | 타입 | 단위 | 뜻 |
|---|---|---|---|---|
| 1 | 스탬프 | varint | ns | |
| 2 | 가속도 | float 3 개 (1 x, 2 y, 3 z) | g | 부호가 반대, 중력 없음 |
| 3 | 각속도 | float 3 개 | rad/s | 폰의 축을 따라 |
| 4 | 자세 | float 4 개 (1 x, 2 y, 3 z, 4 w) | | 폰 → 세상, z 가 위, 방향의 기준은 없음 |

`linear_acceleration` = 폰의 축으로 돌린 중력 (위로 9.80665 m/s²) − 9.80665 × 필드 2. 필드 4 가 없으면 중력을 넣지 않고, `orientation_covariance[0]` 과 `linear_acceleration_covariance[0]` 이 -1 이다.

### 2 — 색 영상 → `sensor_msgs/CompressedImage`

| 필드 | 이름 | 타입 | 단위 | 뜻 |
|---|---|---|---|---|
| 1 | 스탬프 | varint | ns | |
| 5 | 데이터 | bytes | | JPEG. 가로와 세로는 거기서 읽는다 |

srf 의 `Image` 로, 인코딩 `jpeg` 로 낸다. 프레임은 늘 `color_image` 다 (`prefix` 가 있으면 `<prefix>_color_image`).

### 3 — 깊이 → `sensor_msgs/Image`

| 필드 | 이름 | 타입 | 단위 | 뜻 |
|---|---|---|---|---|
| 1 | 스탬프 | varint | ns | |
| 2 | 가로 | varint | 화소 | |
| 3 | 세로 | varint | 화소 | |
| 5 | 데이터 | bytes | mm 로 본다 | 화소마다 2 바이트, little endian. 가로 × 세로 × 2 여야 한다 |
| 6 | 프레임 | string | | |

### 4 — GPS → `sensor_msgs/NavSatFix`

| 필드 | 이름 | 타입 | 단위 | 뜻 |
|---|---|---|---|---|
| 1 | 스탬프 | varint | ns | |
| 2 | 프레임 | string | | |
| 3 | 상태 | 1 status, 2 service (varint) | | `NavSatStatus` 와 같다 |
| 4 | 위도 | double | ° | −90 … 90, 아니면 버린다 |
| 5 | 경도 | double | ° | −180 … 180, 아니면 버린다 |
| 6 | 고도 | double | m | |
| 7 | 공분산 | double 9 개 | m² | 쓸 수 있는 수 9 개가 아니면 → 모름 |
| 8 | 공분산 종류 | varint | | 0 에서 3, ROS 메시지와 같다 |

### 5 — 점구름 → `sensor_msgs/PointCloud2`

| 필드 | 이름 | 타입 | 단위 | 뜻 |
|---|---|---|---|---|
| 1 | 스탬프 | varint | ns | |
| 2 | 프레임 | string | | |
| 3 | height | varint | | |
| 4 | width | varint | | |
| 5 | fields (여러 번) | 1 name, 2 offset, 3 datatype, 4 count | 바이트 (offset) | `PointField` 와 같다. 앱은 `rgb` 를 `UINT32` (6) 로 보내고, ROS 처럼 `FLOAT32` (7) 로 바꿔 낸다 (바이트는 같다) |
| 6 | is_bigendian | varint | | |
| 7 | point_step | varint | 바이트 | |
| 8 | row_step | varint | 바이트 | |
| 9 | data | bytes | | row_step × height 여야 한다 |
| 10 | is_dense | varint | | |
