# 局域网通信与数据架构

## 范围

每台设备独立运行 Local Team，不依赖云端账号、消息服务器或中继。网络断开时，界面和本机数据仍可用；对端离线时，发送端保留待发送消息，重新发现对端后重试。SQLite 只保存本机数据，不共享数据库文件。

## 模块边界

本表描述目标架构；“状态”标明当前仓库实际实现范围。

| 模块 | 职责 | 依赖方向 | 状态 |
| --- | --- | --- |
| `config` | 本机设置、数据库连接、事务和 schema 初始化 | 不依赖网络、界面 | 已实现 settings、friends 表和事务 |
| `settings` | 应用偏好设置服务 | 依赖 config；UI 只依赖此服务 | 已实现主题和背景图偏好的访问 |
| `identity` | 设备身份、公钥指纹、好友信任 | 依赖 config 持久化接口 | 账号页生成并保存 RSA-4096 密钥；好友凭证校验公钥指纹 |
| `discovery` | LAN 设备发现和端点更新 | 依赖 identity；不代表对端已可信 | Asio UDP 多播心跳已实现 |
| `transport` | TLS 会话、帧解析、超时、重连、限流 | 依赖 Asio 和 OpenSSL | 规划中 |
| `chat` | 会话、消息去重、发送队列、历史同步 | 依赖 identity、transport、repository 接口 | 规划中 |
| `media` | 捕获、编码、协商、加密传输和播放 | 依赖 FFmpeg、transport 的信令接口 | 当前仅实现背景图片解码和 PNG 编码；视频共享规划中 |
| `ui` | 好友、聊天、记忆链接和共享控制 | 只依赖业务服务接口 | 已实现好友列表、搜索、添加和删除；聊天及共享页面规划中 |

业务层不直接持有 SQLite 连接、socket 或 FFmpeg 对象。UI 的偏好设置经 `settings::PreferencesService` 访问 config；设置面板、外观页、主窗口和可复用控件分别位于独立文件。异步回调不访问界面对象；结果通过 UI 事件队列回主线程。

## LAN 发现与信任

好友发现由 `network::FriendsService` 使用 Asio UDP 多播实现。IPv4 使用 `239.255.42.99:39242`，IPv6 使用链路本地组播 `[ff12::4242]:39242`；服务在所有可用多播接口上同时监听并广播。启动时立即广播，之后每 5 秒发送一次；连续 20 秒没有通过签名验证的心跳时显示离线。收到同一签名心跳的双栈副本时只处理一次。

心跳是 UTF-8 JSON，含账号 ID、公钥摘要、昵称、Unix 时间戳和操作名称数组，并使用 RSA-PSS/SHA-256 签名。操作数组目前为空；媒体功能接入后由服务更新活动名称。私钥不进入广播。只处理已保存好友的心跳，验证 RSA-4096 公钥签名及时间戳后才确认好友并刷新在线时间。刚添加、尚未收到有效心跳的好友显示未知。

好友凭证由用户通过其他可信渠道交换完整 SubjectPublicKeyInfo DER Base64 公钥。账号 ID 为该 DER 的 SHA-256 Base64。发现报文不包含对端公钥；当前有效签名用于证明发送方持有已添加公钥对应的私钥。聊天连接、媒体传输和公钥加密交换尚未实现。


## 公共发现

用户可在“常规”设置填写 HTTPS 公共服务器地址。客户端启动时提交账号好友 ID 和本机非回环 IPv4/IPv6 地址；好友关系或地址变化后只更新对应字段，并每 5 秒发送 RSA-PSS/SHA-256 签名心跳。服务器以 20 秒租约维护在线账号，内存中不落盘；账号过期或服务重启后，客户端会重新上传完整状态。

服务器按单向或双向好友关系返回在线对端的已知地址。客户端按账号 ID 缓存地址，后续连接使用这些 IP 直连；服务器只负责地址发现，不转发应用数据。当前仓库尚未实现好友间单播会话，因此此缓存供后续传输层使用。

## 聊天协议

控制连接使用 Asio 异步 TCP 和 TLS 1.3。每帧采用 4 字节网络序长度前缀，后接 UTF-8 JSON 信封；帧长上限 1 MiB。信封包含协议版本、消息类型、请求 ID、消息 ID、发送设备 ID 和负载。未知主版本拒绝，未知可选字段忽略；解析失败、超长帧和速率超限时关闭会话。

消息由 `ChatService` 暴露 `send(conversation, body)`、`history(conversation, cursor, limit)`、`subscribe(events)` 和 `retry_pending(peer)`。服务返回消息 ID 和发送状态，不向 UI 暴露传输细节。

- 消息以不可变 ID 去重；重试保持原 ID。
- 接收方先在一个短事务中持久化，再回送 durable ACK；ACK 仅表示已写入接收方本机。
- 发送方分别记录 queued、sent、delivered、read 状态；状态定义和权限不混用。
- 一对一及小型群组由设备间直连扇出。每个发送端维护本机序号；历史排序以服务端时间、发送端 ID 和序号形成稳定顺序，不声称全局强一致。
- 离线消息只由发送端本机队列保管并重试。发送设备长期离线时，不承诺云端式代存或跨设备同步。

## 业务接口契约

业务 API 使用稳定 ID、值类型和 `std::expected` 错误；不传递 SQLite 行 ID、socket 或 FFmpeg 指针。

- `FriendService`：`invite(identity)`、`accept(invite_id)`、`remove(peer_id)`、`list()`。好友状态包括 pending、accepted、blocked；移除好友不删除历史消息。
- `MemoryLinkService`：`create(owner_id, target, label)`、`update(link_id, target, label)`、`remove(link_id)`、`list(owner_id, cursor)`。链接指向业务对象的稳定 ID，不能依赖显示名称或数据库行号。
- `ChatService`：`create_direct(peer_id)`、`create_group(peer_ids)`、`send(conversation_id, body)`、`history(conversation_id, cursor, limit)`、`subscribe(events)`、`retry_pending(peer_id)`。发送返回稳定消息 ID；分页游标不暴露 SQL。
- `VideoShareService`：`request(peer_id, source)`、`accept(session_id)`、`reject(session_id)`、`stop(session_id)`、`subscribe(events)`。状态至少包含 requesting、active、stopping、ended、failed；每个 session 绑定明确的发送端、接收端和媒体能力。
- 异步操作支持取消；超时、断连和拒绝作为明确结果返回。事件携带业务 ID 和单调递增的本地序号，UI 可检测丢失并重新查询快照。

## 视频共享

接收端必须明确接受；发送端持续显示共享状态，用户可随时停止。`source` 限定为用户明确选择的屏幕或窗口。

- FFmpeg 负责屏幕/窗口采集、像素格式转换、低延迟编码和解码。协商宽高、帧率、码率及编码能力；带宽下降时降低帧率或码率。
- 控制信令通过已认证的 TLS 聊天连接。媒体走独立的加密实时媒体通道，优先采用 WebRTC/DTLS-SRTP；仅提供 LAN host candidate，不使用公网 STUN/TURN。
- 媒体通道作为 `MediaTransport` 接口实现，避免把视频帧塞进聊天 TCP 流。后续选择具体 WebRTC 库时再加入 vcpkg 依赖和实现。
- 视频帧、音频帧和临时编码块不进 SQLite。若后续增加录制/文件共享，先定义明确的文件生命周期、配额和用户确认，再新增存储实现。

## 持久化与事务

当前数据库创建 `settings(key, value)` 和好友 `friends(id, public_key, nickname, added_at, confirmed_at, last_seen_at, online_since)` 表，启动时直接创建当前表结构，不保留 schema 版本或旧结构转换逻辑。配置值为 UTF-8 文本，由调用方负责业务序列化。启动参数 `-u` 或 `-user` 选择本机账号目录；无参数时使用 `main`。每个账号的数据库、头像、背景和缓存均位于 Qt `AppLocalDataLocation/<用户名>/`，不同账号互相隔离。同一账号允许多个进程同时打开，由 SQLite WAL 和忙等待处理并发写入。

`Store` 提供 `open`、`get`、`set`、`erase`、`begin_transaction`；`Transaction` 提供相同的读写操作及 `commit`/`rollback`。事务持有连接互斥锁，析构时回滚。所有 SQL 使用预编译语句和绑定参数；存储错误通过 `std::expected` 返回。

SQLite 使用 WAL 和 `synchronous=FULL`。当前单连接由互斥锁串行访问；将来增加只读连接后，WAL 可支持本机读写并发，写操作仍由 SQLite 串行化。网络服务通过 storage executor 排队写入，事务保持短小，不在事务中等待网络或用户输入。

记忆链接、会话、消息、投递状态和共享记录在对应业务功能开始实现时再设计表结构与 repository。RSA 私钥按用户要求以明文写入所属账号的 SQLite 数据库；好友公钥、确认时间和在线时间保存在该账号的 `friends` 表中。
