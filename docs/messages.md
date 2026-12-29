English · [한국어](messages_KO.md)

# Messages on the cable

> **Summary**: What goes between this driver and the phone: requests to usbmuxd, then PeerTalk frames, each with one protobuf message of the SensorStream app. Learned from the source of the app's ROS 2 driver and from a real iPhone; the app has no protocol document. The parser is `sensor_stream_protocol.hpp`, the frames are read in `sensor_stream_node.cpp`, usbmuxd in `usb_port.cpp`.

## 1. usbmuxd

A Unix socket (`usbmuxd_socket`). A request and its reply have the same form, little endian:

| Bytes | Field | Value |
|---|---|---|
| 0–3 | size | with this header; a reply over 1 MiB is refused |
| 4–7 | version | 1 = property list |
| 8–11 | type | 8 = request |
| 12–15 | tag | 1 |
| 16– | property list (XML) | the keys below, and `ProgName`, `ClientVersionString`, `kLibUSBMuxVersion` = 3 |

| `MessageType` | Keys | Reply |
|---|---|---|
| `ListDevices` | | the phones; the `DeviceID` of the first one whose `ConnectionType` is `USB` is used |
| `Connect` | `DeviceID`, `PortNumber` (bytes swapped: 2345 → 10505) | `Number`: 0 = connected, anything else = no app listens there |

After a successful `Connect` the same socket carries the app's bytes.

## 2. PeerTalk frame

Big endian. Only the phone sends.

| Bytes | Field | Value |
|---|---|---|
| 0–3 | version | not checked |
| 4–7 | type | 200 = data, 201 = heartbeat; others are skipped |
| 8–11 | tag | not used |
| 12–15 | size | of the payload; over 64 MiB = not this app, the connection is closed |
| 16–19 | length | type 200 only: of the message |
| 20– | message | one `SensorMessage` |

## 2b. Chunks over Wi-Fi

With `connection` `wifi` there is no usbmuxd and no PeerTalk frame: the phone opens a TCP connection to `wifi_port` and sends each message in chunks. Big endian:

| Bytes | Field | Value |
|---|---|---|
| 0–3 | message id | the same for all chunks of one message; chunks of several messages may be mixed |
| 4–7 | number | of the chunk, from 0. Anything but the next one closes the connection |
| 8 | last | 1 = the message is complete |
| 9–12 | size | of the bytes that follow; a message over 64 MiB closes the connection |

## 3. SensorMessage

Protobuf. One message carries one kind of data; the field number tells which.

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

The boxes on the right are what the node publishes. In every table below field 1 is the time in ns on the phone's clock (varint); a message without it is dropped. Names are ours, the numbers are the app's.

### 1 — IMU → `sensor_msgs/Imu`

| Field | Name | Type | Unit | Meaning |
|---|---|---|---|---|
| 1 | stamp | varint | ns | |
| 2 | acceleration | 3 floats (1 x, 2 y, 3 z) | g | opposite sign, without gravity |
| 3 | angular velocity | 3 floats | rad/s | about the phone's axes |
| 4 | orientation | 4 floats (1 x, 2 y, 3 z, 4 w) | | phone → world, z up, heading arbitrary |

`linear_acceleration` = gravity turned into the phone's axes (9.80665 m/s² upwards) − 9.80665 × field 2. Without field 4 gravity stays out, and `orientation_covariance[0]` and `linear_acceleration_covariance[0]` are -1.

### 2 — color → `sensor_msgs/CompressedImage`

| Field | Name | Type | Unit | Meaning |
|---|---|---|---|---|
| 1 | stamp | varint | ns | |
| 5 | data | bytes | | a JPEG; width and height are read from it |

Published as srf's `Image` with the encoding `jpeg`. The frame is always `color_image` (with a `prefix`, `<prefix>_color_image`).

### 3 — depth → `sensor_msgs/Image`

| Field | Name | Type | Unit | Meaning |
|---|---|---|---|---|
| 1 | stamp | varint | ns | |
| 2 | width | varint | pixels | |
| 3 | height | varint | pixels | |
| 5 | data | bytes | taken to be mm | 2 bytes a pixel, little endian; must be width × height × 2 |
| 6 | frame | string | | |

### 4 — GPS → `sensor_msgs/NavSatFix`

| Field | Name | Type | Unit | Meaning |
|---|---|---|---|---|
| 1 | stamp | varint | ns | |
| 2 | frame | string | | |
| 3 | status | 1 status, 2 service (varints) | | as `NavSatStatus` |
| 4 | latitude | double | ° | −90 … 90, else dropped |
| 5 | longitude | double | ° | −180 … 180, else dropped |
| 6 | altitude | double | m | |
| 7 | covariance | 9 doubles | m² | not 9 usable numbers → unknown |
| 8 | covariance type | varint | | 0 to 3, as in the ROS message |

### 5 — point cloud → `sensor_msgs/PointCloud2`

| Field | Name | Type | Unit | Meaning |
|---|---|---|---|---|
| 1 | stamp | varint | ns | |
| 2 | frame | string | | |
| 3 | height | varint | | |
| 4 | width | varint | | |
| 5 | fields (repeated) | 1 name, 2 offset, 3 datatype, 4 count | bytes (offset) | as `PointField`; the app sends `rgb` as `UINT32` (6), published as `FLOAT32` (7) like ROS does, same bytes |
| 6 | is_bigendian | varint | | |
| 7 | point_step | varint | bytes | |
| 8 | row_step | varint | bytes | |
| 9 | data | bytes | | must be row_step × height |
| 10 | is_dense | varint | | |
