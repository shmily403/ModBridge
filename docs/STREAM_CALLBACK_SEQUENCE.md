# `sendMessageStream` 调用时序

记录 `DeepSeekProvider::sendMessageStream` 中三个回调（用户传入的 `callback`、`request.response_handler`、`request.content_receiver`）的协作时序。

## 三者的角色

| 名称 | 定义方 | 由谁调用 | 何时被触发 | 主要职责 |
|---|---|---|---|---|
| `callback` | `sendMessageStream` 的调用者（外部用户）传入 | 本 SDK 自己调用 | 解析出一段增量内容 / 流结束时 | 把"已经解析好的模型增量文本"交给上层（如 UI、业务） |
| `request.response_handler` | 本 SDK 内部，在发请求前设置到 `httplib::Request` 上 | cpp-httplib 调用 | 收到 HTTP 响应头之后、读 body 之前一次 | 看 HTTP 状态码合不合法，决定要不要继续读 body |
| `request.content_receiver` | 本 SDK 内部，在发请求前设置到 `httplib::Request` 上 | cpp-httplib 调用 | 每收到一段响应体字节就调一次（多次） | 边收边处理 SSE 字节流，解析后通过 `callback` 转交 |

`response_handler` 和 `content_receiver` 是 cpp-httplib 的钩子，处理的是"原始 HTTP 响应"层面的事；`callback` 是本 SDK 给上层用户的接口，处理的是"模型增量内容"这一应用层抽象。

## 时序图

```mermaid
sequenceDiagram
    autonumber
    participant Caller as "调用方 (业务/UI)"
    participant SDK as "DeepSeekProvider.sendMessageStream"
    participant Lib as "cpp-httplib"
    participant API as "DeepSeek API"

    Caller->>SDK: "sendMessageStream(messages, params, callback)"
    SDK->>Lib: "client.send(request) [request 已挂上 response_handler / content_receiver]"
    Lib->>API: "POST /v1/chat/completions"
    API-->>Lib: "HTTP response headers"
    Lib->>SDK: "response_handler(res)  status==200 ?"
    SDK-->>Lib: "true (继续) / false (中止)"

    loop "body 每来一段字节"
        API-->>Lib: "chunk bytes"
        Lib->>SDK: "content_receiver(data, length, ...)"
        SDK->>SDK: "拼 buffer / 按 \\n\\n 切帧 / 解析 JSON"
        alt "解析出 delta"
            SDK->>Caller: "callback(delta, false)"
        else "收到 [DONE]"
            SDK->>Caller: "callback(\"\", true)"
            SDK-->>Lib: "true (主动结束)"
        end
    end

    Lib-->>SDK: "send 返回 Result"
    SDK->>SDK: "检查 Result.error()/gotError/streamFinished"
    alt "兜底未结束"
        SDK->>Caller: "callback(\"\", true)"
    end
    SDK-->>Caller: "fullResponse"
```

## 相关代码位置

- `callback`：见 [DeepSeekProvider.h](../AiModelAccessTech/sdk/include/DeepSeekProvider.h) 第 25-27 行的接口声明；实现中分别在 [DeepSeekProvider.cpp](../AiModelAccessTech/sdk/src/DeepSeekProvider.cpp) 的 `callback(replyContent, false)`、收到 `[DONE]` 时的 `callback("", true)`、以及 `send` 返回后兜底的 `callback("", true)` 三处被触发。
- `request.response_handler`：在 [DeepSeekProvider.cpp](../AiModelAccessTech/sdk/src/DeepSeekProvider.cpp) 中 `request.response_handler = [&](...)` 处定义，检查 `res.status != 200`，置 `gotError / errorMessage` 并 `return false` 让 cpp-httplib 提前中止。
- `request.content_receiver`：在 [DeepSeekProvider.cpp](../AiModelAccessTech/sdk/src/DeepSeekProvider.cpp) 中 `request.content_receiver = [&](...)` 处定义，负责追加 `buffer`、按 `\r\n\r\n` / `\n\n` 切 SSE 帧、解析 JSON 并向上派发 `callback`。

## 返回值语义提醒

- `response_handler` 返回 `false`：cpp-httplib 不再读 body，本次 `client.send` 视为失败结束。
- `content_receiver` 返回 `false`：cpp-httplib 中止读取，等同于主动断流。
- 设置了 `content_receiver` 之后，cpp-httplib 不会再把 body 累积到 `response->body`，所以最终的 `response->body` 是空的，这正符合流式响应"边收边丢"的需求。
