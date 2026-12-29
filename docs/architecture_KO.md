[English](architecture.md) · 한국어

# 구조

> **요약**: 노드 하나, USB 연결을 맡는 스레드 하나. 스레드는 앱의 메시지를 읽어 srf 메시지로 바꿔 내고, 타이머가 1 초에 한 번 상태를 알린다. 쓰는 법은 [README](../README_KO.md), 바이트는 [메시지](messages_KO.md) 에 있다.

## 부분

```mermaid
flowchart LR
    M["usbmuxd"] <-->|"Unix socket"| U["UsbPort<br/>잇기 · 다시 잇기"]
    subgraph N["SensorStreamNode"]
        U --> F["read_frames<br/>PeerTalk 프레임"]
        F --> P["sensor_stream<br/>protobuf → srf 메시지"]
        P --> C["ClockOffset<br/>폰 시각 → 이 컴퓨터 시각"]
        H["상태 타이머"]
    end
    C -->|"imu/data, …"| T["토픽"]
    H -->|diagnostics| T
```

| 부분 | 코드 | 하는 일 |
|---|---|---|
| 노드 | `nodes/sensor_stream/sensor_stream_node.*` | 파라미터, 프레임, 토픽, 상태 |
| 파서 | `nodes/sensor_stream/sensor_stream_protocol.*` | 순수 함수. 크기를 모두 확인한다 |
| USB | `usb_port.*` | 어느 앱에나: usbmuxd 에 폰을 묻고, 앱의 포트를 열고, 연결이 끝나면 1 초 뒤에 다시 해 본다 |
| 시계 | `clock_offset.*` | 어느 앱에나: 폰 시각 → 이 컴퓨터 시각 |
| 시뮬 폰 | `simulator/` | 가짜 usbmuxd 를 거쳐 같은 바이트를 말한다 |
| 뷰어 | `viz/` | 웹 · Qt · 터미널 플러그인. 토픽과 파라미터 서비스만 쓴다 |

## 스레드

- **USB 스레드** (`UsbPort`): 잇고, 읽고, 해석하고, 낸다. 멈춰야 하는지 보려고 적어도 0.2 초마다 깬다.
- **노드의 strand**: 상태 타이머.
- **파라미터**: 바꾸는 일은 서비스를 부른 스레드에서 돈다.

셋이 함께 쓰는 셈 값은 mutex 하나가 지킨다. 소멸자는 노드를 먼저 닫고 그다음 USB 스레드를 기다리므로, 끊기는 연결을 고장으로 알리지 않는다.

## 흐름

```mermaid
sequenceDiagram
    participant A as 아이폰의 앱
    participant M as usbmuxd
    participant U as USB 스레드
    participant T as 토픽
    loop 될 때까지 1 초마다
        U->>M: ListDevices
        M-->>U: 첫 DeviceID, 또는 아이폰 없음
        U->>M: 2345 포트로 Connect
        M-->>U: 0 = 이어짐, 아니면 듣는 앱이 없음
    end
    loop 데이터가 오는 동안
        A->>U: 프레임 200: 메시지 하나
        alt 켜져 있고 메시지가 온전함
            U->>T: 발행, 스탬프는 이 컴퓨터 시각
        else 꺼져 있음
            U->>U: 풀지 않는다
        else 깨짐
            U->>U: bad_messages + 1
        end
        A->>U: 프레임 201: 살아 있다는 신호
    end
    Note over A,U: 케이블이 빠짐, 또는 3 초 동안 바이트 없음
    U->>M: 1 초 뒤 처음부터 다시
    opt 끊긴 뒤 5 초 넘게 살아 있다는 신호만 옴
        U->>M: 새 연결, 한 번
        Note over T: diagnostics: 앱에서 Start Streaming 을 다시 누르세요
    end
```

스탬프: 가장 빨리 온 메시지가 두 시계의 차이를 정한다. 이 차이는 1 초에 0.1 ms 까지 천천히 늘 수 있고, 폰의 시계가 1 초 넘게 뒤로 가거나 새로 연결됐을 때만 처음부터 다시 잰다: 늦게 온 메시지는 옛 시각 그대로다. 차이는 IMU 만 정하고 나머지는 그것을 쓴다. 1 초 동안 IMU 메시지가 없을 때만 예외다. 그 시계에 맞지 않는 스탬프는 도착한 시각으로 바꾼다.

## 상태

노드는 `LifecycleNode` 다: 연결되어 휴대폰의 데이터가 처음 오면 `active`, 연결이 없으면 `inactive`, 사람이 끄면 켤 때까지 `inactive`. 연결은 있는데 조용해지면 `active` 그대로이고 `diagnostics` 가 경고한다.

`diagnostics` 의 `state`:

```mermaid
stateDiagram-v2
    [*] --> starting
    starting --> streaming: 첫 데이터
    streaming --> lost: 안 이어짐, 또는 data_timeout 동안 데이터 없음
    lost --> streaming: 다시 데이터, 새 연결이면 reconnects + 1
    streaming --> stopped: 이어져 있고 토픽을 모두 끔
    stopped --> streaming: 토픽을 하나 켬
    stopped --> lost: 안 이어짐
```

| 상태 | Level | 뜻 |
|---|---|---|
| `starting` | 안 이어졌으면 오류 (2), 아니면 경고 (1) | 노드를 만든 뒤 아직 데이터가 없다 |
| `streaming` | 정상 (0), 한 종류가 안 오거나 깨진 메시지가 있으면 경고 (1) | 데이터가 온다 |
| `lost` | 안 이어졌으면 오류 (2), 아니면 경고 (1) | 전에는 데이터가 왔다. `waiting` 이 얼마 동안 안 왔는지 알린다 |
| `stopped` | 정상 (0) | 일부러: 이어져 있고 모든 토픽이 꺼져 있다 (어느 상태에서든) |

## 메시지

폰에서 오는 바이트: [메시지](messages_KO.md). 이 저장소는 srf 메시지를 정의하지 않는다: [srf-engine](https://github.com/dooboostore-robotics/srf-engine) 의 `Imu`, `Image`, `PointCloud2`, `NavSatFix`, `DiagnosticArray` 를 내고, 필드는 ROS 2 메시지와 같다.
