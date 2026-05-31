# ChatServer 服务模块与踩坑记录

> 本次迭代覆盖：新增 `ChatServer` HTTP 服务层，将 `ChatSDK` 封装成可通过 HTTP 调用的后端服务；支持会话创建、会话列表、模型列表、删除会话、历史消息查询、普通消息发送、流式消息发送，并在服务器启动时注册路由规则和挂载前端静态资源目录。

---

## 一、概览

| 维度       | 内容                                                         |
| ---------- | ------------------------------------------------------------ |
| 主要目标   | 在 SDK 之上新增 HTTP 服务层，方便前端页面或其他客户端通过 REST 接口调用 ChatSDK |
| 涉及模块   | `ChatServer/ChatServer.h`、`ChatServer/ChatServer.cpp`       |
| 核心类     | `ai_chat_server::ChatServer`、`ai_chat_server::ServerConfig` |
| 第三方依赖 | `cpp-httplib`、`jsoncpp`、`ai_chat_sdk`、`spdlog` 日志封装   |
| 构建方式   | C++17，依赖已安装 / 可包含的 `ai_chat_sdk` 头文件与库        |
| 静态资源   | 源码目录为 `ChatServer/www`；运行时直接挂载该目录             |

当前设计中，`ChatServer` 负责把 HTTP 请求转换为 `ChatSDK` 调用，再统一转换成 JSON 响应：

1. `_chatSDK`：SDK 统一入口，负责模型初始化、会话管理和消息发送；
2. `_chatServer`：`httplib::Server` 实例，负责 HTTP 路由、静态资源与监听端口；
3. `_config`：服务启动参数、模型参数和各模型 API Key；
4. `_isRunning`：记录服务当前运行状态。

---

## 二、新增 / 修改清单

### 1. 新增服务配置 `ServerConfig`

- [ChatServer/ChatServer.h](../ChatServer/ChatServer.h)
  - 新增 `ServerConfig`，用于统一配置：
    1. HTTP 服务地址：`_host`、`_port`；
    2. 日志级别：`_logLevel`；
    3. 模型公共参数：`temperature`、`max_tokens`；
    4. 云端模型 API Key：`_deepseekAPIKey`、`_chatGPTAPIKey`、`_geminiAPIKey`；
    5. Ollama 本地模型信息：`_ollamaModelName`、`_ollamaModelDesc`、`_ollamaEndpoint`。

### 2. 新增 `ChatServer` 类

- [ChatServer/ChatServer.h](../ChatServer/ChatServer.h)
  - 对外提供：
    1. `start()`：启动 HTTP 服务；
    2. `stop()`：停止 HTTP 服务；
    3. `isRunning()`：查询服务状态。
  - 内部提供：
    1. `buildResponse()`：统一构造 JSON 响应；
    2. `setHttpRoutes()`：统一注册 HTTP 路由；
    3. 一组 `handleXXX` 请求处理函数，对接 `ChatSDK` 能力。

### 3. 构造函数初始化 SDK 与模型

- [ChatServer/ChatServer.cpp](../ChatServer/ChatServer.cpp)
  - 构造函数保存传入的 `_config`。
  - 根据 `ServerConfig` 构造四类模型配置：
    1. `deepseek-chat`；
    2. `gpt-4o-mini`；
    3. `gemini-2.5-flash`；
    4. Ollama 本地模型。
  - 创建 `_chatSDK` 并调用 `initModels(configs)`。
  - 创建 `_chatServer`，为后续路由注册和监听端口做准备。

### 4. 启动与停止服务

- `start()`：
  - 检查服务是否已经运行；
  - 检查 `_chatServer` 是否初始化成功；
  - 调用 `setHttpRoutes()` 注册 HTTP 路由；
  - 查找并调用 `set_mount_point("/", staticFilesDir)` 挂载静态资源目录；
  - 先 `bind_to_port()` 绑定地址和端口，成功后再标记 `_isRunning = true`；
  - 使用独立线程调用 `listen_after_bind()`，避免阻塞主线程。

- `stop()`：
  - 检查服务是否正在运行；
  - 调用 `_chatServer->stop()` 结束监听；
  - 更新 `_isRunning = false`。

### 5. 新增 HTTP API

当前注册的路由如下：

| 方法   | 路径                           | 处理函数                   | 说明                   |
| ------ | ------------------------------ | -------------------------- | ---------------------- |
| POST   | `/api/session`                 | `handleCreateSession`      | 创建会话               |
| GET    | `/api/sessions`                | `handleGetSessionList`     | 获取会话列表           |
| GET    | `/api/models`                  | `handleGetModelList`       | 获取可用模型列表       |
| DELETE | `/api/session/([^/]+)`         | `handleDeleteSession`      | 删除指定会话           |
| GET    | `/api/session/([^/]+)/history` | `handleGetHistoryMessages` | 获取指定会话历史消息   |
| POST   | `/api/message`                 | `handleSendMessage`        | 普通消息发送，全量返回 |
| POST   | `/api/message/async`           | `handleSendMessageStream`  | 流式消息发送，SSE 返回 |

其中两个带 `session_id` 的接口使用 `cpp-httplib` 正则路由，`req.matches[1]` 对应捕获到的会话 ID。

### 6. 普通 JSON 响应

`buildResponse(message, success, data)` 统一响应格式：

```json
{
  "success": true,
  "message": "xxx",
  "data": {}
}
```

如果 `data` 为空，则不输出 `data` 字段。这样可以让成功 / 失败响应格式保持一致。

### 7. 流式响应

`handleSendMessageStream()` 使用 `set_chunked_content_provider("text/event-stream", ...)` 返回 SSE 格式数据：

```text
data: "增量内容"

data: [DONE]
```

这段实现里有两个关键回调：

#### `set_chunked_content_provider`

`set_chunked_content_provider` 是 `cpp-httplib` 提供的分块响应接口。普通 JSON 接口可以用 `res.set_content()` 一次性写完整响应体；流式接口不能等模型全部返回后再写，而是要边收到模型增量，边把数据推给客户端，所以这里使用 chunked content provider。

当前代码的形式如下：

```cpp
res.set_chunked_content_provider(
    "text/event-stream",
    [this, sessionId, message](size_t offset, httplib::DataSink& sink) {
        // 通过 sink.write(...) 持续写出 SSE 数据
        // 通过 sink.done() 主动结束响应流
        return true;
    });
```

参数含义：

| 参数                      | 说明                                                         |
| ------------------------- | ------------------------------------------------------------ |
| `"text/event-stream"`     | 响应体类型，告诉客户端这是 SSE 流式响应                      |
| `size_t offset`           | 当前响应流的写入偏移 / 调用上下文；本实现不依赖它，所以没有使用 |
| `httplib::DataSink& sink` | `cpp-httplib` 提供的写出通道，通过 `sink.write()` 推送数据，通过 `sink.done()` 结束响应 |

返回值含义：

| 返回值  | 说明                                                         |
| ------- | ------------------------------------------------------------ |
| `true`  | 当前 content provider 执行成功，数据已经通过 `sink.write()` 写出，结束时由 `sink.done()` 收尾 |
| `false` | 通知 `cpp-httplib` 本次生成响应失败 / 中止；当前实现没有走这个分支，而是在失败兜底里主动写 `event: error` 并 `sink.done()` |

#### `writeChunk`

`writeChunk` 是传给 `ChatSDK::sendMessageStream()` 的业务回调。SDK 每收到一段模型增量内容，就调用一次这个函数；模型流结束时，再用 `isLast=true` 通知服务层收尾。

当前代码的形式如下：

```cpp
auto writeChunk = [&](const std::string& chunk, bool isLast) {
    std::string sseData = "data: " + Json::valueToQuotedString(chunk.c_str()) + "\n\n";
    sink.write(sseData.c_str(), sseData.size());

    if(isLast)
    {
        std::string doneData = "data: [DONE]\n\n";
        sink.write(doneData.c_str(), doneData.size());
        sink.done();
    }
};
```

参数含义：

| 参数     | 说明                                                         |
| -------- | ------------------------------------------------------------ |
| `chunk`  | 模型返回的一段增量文本。可能是普通文本，也可能在结束回调中为空字符串 |
| `isLast` | 是否为最后一次回调。`false` 表示继续输出增量，`true` 表示模型流已经结束 |

主要职责：

1. 把普通文本增量转换成 SSE 帧：`data: "xxx"\n\n`；
2. 使用 `Json::valueToQuotedString()` 包装文本，避免换行、引号等特殊字符破坏 SSE 数据格式；
3. 调用 `sink.write()` 立即把这一段数据写给客户端；
4. 当 `isLast=true` 时，额外发送 `data: [DONE]\n\n`；
5. 最后调用 `sink.done()`，明确告诉 `cpp-httplib` 本次流式响应结束。

整体处理流程：

1. 解析请求体，读取 `session_id` 和 `message`；
2. 设置 `Cache-Control: no-cache` 和 `Connection: keep-alive`；
3. 通过 `ChatSDK::sendMessageStream()` 接收模型增量回调；
4. 每段增量转成 SSE `data: ...\n\n` 立即写入 `DataSink`；
5. 收到最终回调后发送 `[DONE]` 并 `sink.done()`；
6. 如果 SDK 没有正常结束流，则主动发送 `event: error` 并结束连接，避免客户端一直等待。

```mermaid
sequenceDiagram
    autonumber
    participant Client as "客户端"
    participant Server as "ChatServer"
    participant Httplib as "cpp-httplib"
    participant SDK as "ChatSDK"
    participant Sink as "DataSink"

    Client->>Server: "POST /api/message/async"
    Server->>Server: "解析 JSON，读取 session_id 和 message"
    Server->>Server: "设置 status=200 与 SSE 响应头"
    Server->>Httplib: "set_chunked_content_provider(text/event-stream, provider)"
    Httplib->>Server: "调用 provider(offset, sink)"
    Server->>Server: "定义 writeChunk(chunk, isLast)"
    Server->>Sink: "writeChunk(\"\", false) 先发送空帧"
    Server->>SDK: "sendMessageStream(sessionId, message, writeChunk)"

    loop "模型持续返回增量"
        SDK->>Server: "writeChunk(chunk, false)"
        Server->>Server: "转换为 data: JSON字符串"
        Server->>Sink: "sink.write(sseData)"
        Sink-->>Client: "SSE data 帧"
    end

    alt "模型正常结束"
        SDK->>Server: "writeChunk(\"\", true)"
        Server->>Sink: "sink.write(data: [DONE])"
        Server->>Sink: "sink.done()"
        Sink-->>Client: "结束 SSE 响应"
    else "SDK 未正常结束"
        Server->>Sink: "sink.write(event: error)"
        Server->>Sink: "sink.done()"
        Sink-->>Client: "错误事件并结束响应"
    end
```

---

## 三、调用链路说明

### 1. 服务启动链路

```mermaid
flowchart TD
    Start["ChatServer::start()"]
    CheckRunning["检查 _isRunning"]
    CheckServer["检查 _chatServer 是否初始化"]
    Routes["setHttpRoutes() 注册接口路由"]
    StaticFiles["set_mount_point() 挂载静态资源目录"]
    BindPort["bind_to_port() 绑定 host 和 port"]
    MarkRunning["设置 _isRunning=true"]
    Thread["启动后台线程"]
    Listen["listen_after_bind() 进入监听"]
    StopState["监听结束后设置 _isRunning=false"]

    Start --> CheckRunning
    CheckRunning --> CheckServer
    CheckServer --> Routes
    Routes --> StaticFiles
    StaticFiles --> BindPort
    BindPort --> MarkRunning
    MarkRunning --> Thread
    Thread --> Listen
    Listen --> StopState
```

### 2. 创建会话链路

```mermaid
sequenceDiagram
    autonumber
    participant Client as "客户端"
    participant Server as "ChatServer"
    participant SDK as "ChatSDK"

    Client->>Server: "POST /api/session"
    Server->>Server: "解析请求 JSON，读取 model"
    Server->>SDK: "createSession(model)"
    SDK-->>Server: "sessionId"
    Server->>Server: "buildResponse(create session success)"
    Server-->>Client: "JSON: session_id + model"
```

请求体示例：

```json
{
  "model": "deepseek-chat"
}
```

响应体示例：

```json
{
  "success": true,
  "message": "create session success",
  "data": {
    "session_id": "xxx",
    "model": "deepseek-chat"
  }
}
```

### 3. 普通消息链路

```mermaid
sequenceDiagram
    autonumber
    participant Client as "客户端"
    participant Server as "ChatServer"
    participant SDK as "ChatSDK"
    participant Provider as "模型 Provider"

    Client->>Server: "POST /api/message"
    Server->>Server: "解析 session_id 和 message"
    Server->>SDK: "sendMessage(sessionId, message)"
    SDK->>Provider: "发送完整请求"
    Provider-->>SDK: "完整 assistant 回复"
    SDK-->>Server: "assistantMessage"
    Server->>Server: "buildResponse(send message success)"
    Server-->>Client: "JSON: response"
```

请求体示例：

```json
{
  "session_id": "xxx",
  "message": "你好"
}
```

### 4. 流式消息链路

```mermaid
sequenceDiagram
    autonumber
    participant Client as "客户端"
    participant Server as "ChatServer"
    participant SDK as "ChatSDK"
    participant Provider as "模型 Provider"
    participant Sink as "DataSink"

    Client->>Server: "POST /api/message/async"
    Server->>Server: "解析 session_id 和 message"
    Server->>Server: "set_chunked_content_provider()"
    Server->>SDK: "sendMessageStream(sessionId, message, writeChunk)"
    SDK->>Provider: "发送流式请求"

    loop "模型增量返回"
        Provider-->>SDK: "chunk"
        SDK->>Server: "writeChunk(chunk, false)"
        Server->>Sink: "sink.write(data: chunk)"
        Sink-->>Client: "SSE data 帧"
    end

    Provider-->>SDK: "流结束"
    SDK->>Server: "writeChunk(\"\", true)"
    Server->>Sink: "sink.write(data: [DONE])"
    Server->>Sink: "sink.done()"
    Sink-->>Client: "SSE 响应结束"
```

---

## 四、踩坑记录

每条按「现象 → 原因 → 修复 → 经验」整理。

### 坑 1：`_chatSDK` 没有初始化就直接调用

- **现象**：构造函数中直接调用 `_chatSDK->initModels(configs)`，运行时可能空指针崩溃。
- **原因**：头文件中 `_chatSDK` 默认是 `nullptr`，但构造函数里忘记先创建 `ChatSDK` 实例。
- **修复**：在调用 `initModels` 前增加：

```cpp
_chatSDK = std::make_shared<ai_chat_sdk::ChatSDK>();
```

- **经验**：成员变量如果默认是智能指针空值，第一次使用前必须明确完成构造；尤其是服务层这种组合多个模块的类，初始化顺序要按依赖关系排好。

### 坑 2：启动成功状态设置过早

- **现象**：端口绑定失败时，服务仍可能打印启动成功，`isRunning()` 也可能返回 true。
- **原因**：旧逻辑在线程中直接 `listen(host, port)`，外层不等待绑定结果就设置 `_isRunning = true`。
- **修复**：
  - 先调用 `bind_to_port()`；
  - 绑定成功后再设置 `_isRunning = true`；
  - 后台线程中调用 `listen_after_bind()`；
  - 监听结束后恢复 `_isRunning = false`。
- **经验**：服务启动状态不应只表示「启动函数被调用」，而应尽量表示「端口绑定和监听准备已经成功」。

### 坑 3：SSE 响应类型写成 `application/json`

- **现象**：流式接口返回的是 SSE 格式，但响应类型写成了 JSON，客户端按 SSE 消费时语义不一致。
- **原因**：`data: ...\n\n` 是 `text/event-stream` 协议格式，不是普通 JSON 响应。
- **修复**：

```cpp
res.set_chunked_content_provider("text/event-stream", ...);
```

- **经验**：接口返回格式不只看内容是否含 JSON 字符串，还要看传输协议。SSE 应使用 `text/event-stream`。

### 坑 4：流式接口失败时可能不结束连接

- **现象**：如果 `ChatSDK::sendMessageStream()` 失败，并且没有触发 `isLast=true` 回调，客户端可能一直等待。
- **原因**：旧逻辑只在 `isLast` 分支里调用 `sink.done()`。
- **修复**：增加 `streamFinished` 标记，如果 SDK 调用返回后仍未结束，则主动发送错误事件并 `sink.done()`。
- **经验**：流式接口必须保证所有路径最终都会结束响应；否则浏览器或前端请求会一直处于 pending 状态。

### 坑 5：动态路由写成 `${session_id}`

- **现象**：`DELETE /api/session/xxx` 和 `GET /api/session/xxx/history` 匹配不到对应处理函数。
- **原因**：`cpp-httplib` 路由参数不是 `"/api/session/${session_id}"` 这种写法；路由字符串会按正则匹配，`${session_id}` 不会自动变成路径参数。
- **修复**：改成正则捕获：

```cpp
_chatServer->Delete(R"(/api/session/([^/]+))", ...);
_chatServer->Get(R"(/api/session/([^/]+)/history)", ...);
```

这样 `req.matches[1]` 就是捕获到的 `session_id`。

- **经验**：使用 `req.matches` 时，路由必须显式写捕获组；不要把其他 Web 框架的 `:id` / `{id}` / `${id}` 习惯套到 `cpp-httplib`。