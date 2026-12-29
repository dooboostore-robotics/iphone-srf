English · [한국어](architecture_KO.md)

# Architecture

> **Summary**: One node, one thread for the USB connection. The thread reads the app's messages, turns them into srf messages and publishes them; a timer reports the health once a second. How to use it is in the [README](../README.md), the bytes are in [messages](messages.md).

## Parts

```mermaid
flowchart LR
    M["usbmuxd"] <-->|"Unix socket"| U["UsbPort<br/>connect · reconnect"]
    subgraph N["SensorStreamNode"]
        U --> F["read_frames<br/>PeerTalk frames"]
        F --> P["sensor_stream<br/>protobuf → srf message"]
        P --> C["ClockOffset<br/>phone time → local time"]
        H["health timer"]
    end
    C -->|"imu/data, …"| T["topics"]
    H -->|diagnostics| T
```

| Part | Code | What it does |
|---|---|---|
| node | `nodes/sensor_stream/sensor_stream_node.*` | Parameters, frames, topics, health |
| parser | `nodes/sensor_stream/sensor_stream_protocol.*` | Pure functions; every size is checked |
| USB | `usb_port.*` | Any app: asks usbmuxd for the phone, opens the app's port, tries again a second after the connection ended |
| clock | `clock_offset.*` | Any app: phone time → local time |
| simulated phone | `simulator/` | Speaks the same bytes through a fake usbmuxd |
| viewers | `viz/` | Web, Qt and terminal plugins; only topics and the parameter service |

## Threads

- **USB thread** (`UsbPort`): connects, reads, parses and publishes. It wakes at least every 0.2 s to see whether it should stop.
- **Node's strand**: the health timer.
- **Parameters**: a change runs on the thread that called the service.

One mutex guards the counters that all three use. The destructor shuts the node down first and joins the USB thread then, so the closing connection is not reported as a fault.

## Flow

```mermaid
sequenceDiagram
    participant A as app on the iPhone
    participant M as usbmuxd
    participant U as USB thread
    participant T as topics
    loop every second until it works
        U->>M: ListDevices
        M-->>U: first DeviceID, or no iPhone
        U->>M: Connect to port 2345
        M-->>U: 0 = connected, else no app is listening
    end
    loop while streaming
        A->>U: frame 200: one message
        alt switched on, message whole
            U->>T: publish, stamp in local time
        else switched off
            U->>U: not decoded
        else broken
            U->>U: bad_messages + 1
        end
        A->>U: frame 201: heartbeat
    end
    Note over A,U: cable out, or 3 s without a byte
    U->>M: again from the start, 1 s later
    opt after a loss only heartbeats come for more than 5 s
        U->>M: a new connection, once
        Note over T: diagnostics: tap Start Streaming in the app again
    end
```

The stamp: the message that came fastest gives the offset between the two clocks. It may creep up by 0.1 ms per second, and only a clock that goes back by more than 1 s, or a new connection, starts over: a message that comes late keeps its old time. Only the IMU sets it; the others use it, unless no IMU message came for a second. A stamp that does not fit that clock is replaced by the arrival time.

## States

The node itself is a `LifecycleNode`: `active` from the first data of the phone on a connection, `inactive` while there is no connection, and `inactive` for as long as a person switched it off. A connection that falls silent stays `active`; `diagnostics` warns.

`state` in `diagnostics`:

```mermaid
stateDiagram-v2
    [*] --> starting
    starting --> streaming: first data
    streaming --> lost: not connected, or no data for data_timeout
    lost --> streaming: data again, reconnects + 1 on a new connection
    streaming --> stopped: connected, all topics switched off
    stopped --> streaming: a topic switched on
    stopped --> lost: not connected
```

| State | Level | Meaning |
|---|---|---|
| `starting` | error (2) while not connected, else warning (1) | No data yet since the node was created |
| `streaming` | ok (0), or warning (1) when one kind is missing or messages are broken | Data comes |
| `lost` | error (2) while not connected, else warning (1) | Data came before; `waiting` says for how long none came |
| `stopped` | ok (0) | On purpose: connected and every topic is off (from any state) |

## Messages

The bytes from the phone: [messages](messages.md). This repository defines no srf message: it publishes `Imu`, `Image`, `PointCloud2`, `NavSatFix` and `DiagnosticArray` of [srf-engine](https://github.com/dooboostore-robotics/srf-engine), which have the fields of the ROS 2 messages.
