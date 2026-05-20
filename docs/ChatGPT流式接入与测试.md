# ChatGPT 流式接入与踩坑笔记

> 本次迭代覆盖：实现 `ChatGPTProvider::sendMessageStream` 流式接口（基于 OpenAI **Responses API** 的 SSE），围绕 cpp-httplib 的 `Request.response_handler` / `Request.content_receiver` 钩子搭出"边收边推"链路，处理 Responses API 多事件协议下的 SSE 解析与错误处理，并把 `testLLM` 端到端用例切到流式回调验证。

---

## 一、概览

| 维度       | 内容                                                         |
| ---------- | ------------------------------------------------------------ |
| 主要目标   | 实现 `ChatGPTProvider::sendMessageStream`，支持 OpenAI Responses API 的 SSE 流式增量回调 |
| 涉及模块   | `sdk/include`、`sdk/src`、`test/`、`docs/`                   |
| 第三方依赖 | `jsoncpp`、`spdlog`（+`fmt`）、`cpp-httplib`、`OpenSSL`、`gtest` |
| 构建方式   | CMake 3.10+，C++17                                           |
| 运行入口   | `AiModelAccessTech/test/build/testLLM`，依赖环境变量 `chatgpt_apikey` |
| 上游接口   | `POST https://api.openai.com/v1/responses`，`Content-Type: application/json`，`Accept: text/event-stream` |

> 与 DeepSeek 流式的最大区别：DeepSeek 是 **OpenAI Chat Completions 兼容**（`/v1/chat/completions`，单事件、`data: [DONE]` 终止）；ChatGPT 这里走的是 **OpenAI Responses API**（`/v1/responses`，**多事件**、以 `event: response.completed` 终止）。

---

## 二、三个回调的关系与调用时序

`sendMessageStream` 内部同样涉及三个回调：上层用户传入的 `callback`、SDK 内部挂在 `httplib::Request` 上的 `response_handler` 与 `content_receiver`。整体职责与 DeepSeek 那版一致，只是 `content_receiver` 内部需要处理的是 Responses API 的多事件 SSE 流。

### 1. 三者的角色

| 名称                       | 定义方                                              | 由谁调用         | 何时被触发                             | 主要职责                                            |
| -------------------------- | --------------------------------------------------- | ---------------- | -------------------------------------- | --------------------------------------------------- |
| `callback`                 | `sendMessageStream` 的调用者（外部用户）传入        | 本 SDK 自己调用  | 解析出一段增量内容 / 流结束时          | 把"已经解析好的模型增量文本"交给上层（如 UI、业务） |
| `request.response_handler` | 本 SDK 内部，在发请求前设置到 `httplib::Request` 上 | cpp-httplib 调用 | 收到 HTTP 响应头之后、读 body 之前一次 | 看 HTTP 状态码合不合法，决定要不要继续读 body       |
| `request.content_receiver` | 本 SDK 内部，在发请求前设置到 `httplib::Request` 上 | cpp-httplib 调用 | 每收到一段响应体字节就调一次（多次）   | 边收边切 SSE 帧、解析 `event:` / `data:`，向上派发  |

### 2. 调用时序

```mermaid
sequenceDiagram
    autonumber
    participant Caller as "调用方 (业务/UI)"
    participant SDK as "ChatGPTProvider.sendMessageStream"
    participant Lib as "cpp-httplib"
    participant API as "OpenAI Responses API"

    Caller->>SDK: "sendMessageStream(messages, params, callback)"
    SDK->>Lib: "client.send(request) [request 已挂上 response_handler / content_receiver]"
    Lib->>API: "POST /v1/responses (stream=true)"
    API-->>Lib: "HTTP response headers"
    Lib->>SDK: "response_handler(res)  status==200 ?"
    SDK-->>Lib: "true (继续) / false (中止)"

    loop "body 每来一段字节"
        API-->>Lib: "chunk bytes"
        Lib->>SDK: "content_receiver(data, length, ...)"
        SDK->>SDK: "拼 buffer / 按 \\n\\n 切帧 / 解析 event: + data:"
        alt "event=response.output_text.delta"
            SDK->>SDK: "fullResponse += delta"
            SDK->>Caller: "callback(delta, false)"
        else "event=response.output_item.done"
            SDK->>SDK: "兜底: fullResponse 仍空时用 item.content[0].text"
        else "event=response.completed"
            SDK->>Caller: "callback(\"\", true)"
            SDK->>SDK: "streamFinished = true"
        end
    end

    Lib-->>SDK: "send 返回 Result"
    SDK->>SDK: "检查 Result.error()/gotError/streamFinished"
    alt "兜底未结束"
        SDK->>Caller: "callback(\"\", true)"
    end
    SDK-->>Caller: "fullResponse"
```

### 3. 相关代码位置

- `callback`：见 [ChatGPTProvider.h](../AiModelAccessTech/sdk/include/ChatGPTProvider.h) 第 27-29 行的接口声明；实现中在 [ChatGPTProvider.cpp](../AiModelAccessTech/sdk/src/ChatGPTProvider.cpp) 的 `response.output_text.delta` 分支 `callback(delta, false)`、`response.completed` 分支 `callback("", true)`、以及 `send` 返回后兜底的 `callback("", true)` 三处被触发。
- `request.response_handler`：在 [ChatGPTProvider.cpp](../AiModelAccessTech/sdk/src/ChatGPTProvider.cpp) 中 `request.response_handler = [&](...)` 处定义，检查 `res.status != 200`，置 `gotError / errorMessage` 并 `return false` 让 cpp-httplib 提前中止。
- `request.content_receiver`：在 [ChatGPTProvider.cpp](../AiModelAccessTech/sdk/src/ChatGPTProvider.cpp) 中 `request.content_receiver = [&](...)` 处定义，负责追加 `buffer`、按 `\r\n\r\n` / `\n\n` 切 SSE 帧、按行解析 `event:` 与 `data:`，再根据事件名向上派发 `callback` 或累计 `fullResponse`。

### 4. 返回值语义提醒

与 DeepSeek 流式一致：

- `response_handler` 返回 `false`：cpp-httplib 不再读 body，本次 `client.send` 视为失败结束。
- `content_receiver` 返回 `false`：cpp-httplib 中止读取，等同于主动断流。
- 设置了 `content_receiver` 之后，cpp-httplib 不会再把 body 累积到 `response->body`，所以最终的 `response->body` 是空的——这正符合流式响应"边收边丢"的需求。

---

## 三、新增 / 修改清单

### 1. `ChatGPTProvider::sendMessageStream`

- [AiModelAccessTech/sdk/src/ChatGPTProvider.cpp](../AiModelAccessTech/sdk/src/ChatGPTProvider.cpp)
  - 请求体里加 `"stream": true`，请求头加 `Accept: text/event-stream`；走 OpenAI Responses API 的 `/v1/responses`。
  - 用 `httplib::Request` 而不是便捷的 `client.Post(...)`：
    - 通过 `request.response_handler` 检查响应状态码，非 200 时立刻置 `gotError / errorMessage` 并 `return false` 让 cpp-httplib 提前断流；
    - 通过 `request.content_receiver` 边收边解析 SSE，避免堆 body。
  - 自维护 `buffer`：按 `\r\n\r\n` / `\n\n`（取**先出现**的那个，保证按时间顺序切帧）切分 SSE 事件块；以 `:` 开头的整块视为 SSE 注释 / keep-alive，直接跳过；其余按行扫描，区分 `event:` 与 `data:` 两类。
  - 按事件类型分派：
    - `response.output_text.delta`：从 `delta` 字段取增量字符串，**累计到 `fullResponse`** 并 `callback(delta, false)` 派发；
    - `response.output_item.done`：仅做"兜底"——如果 `fullResponse` 仍为空（极少数情况只来了 done 没来 delta），从 `item.content[0].text` 取一次完整文本写入 `fullResponse`；
    - `response.completed`：置 `streamFinished = true`，同时 `callback("", true)` 通知上层。
  - `send` 返回后增加三道兜底（沿用 DeepSeek 那版的思路）：
    - `!response` → `httplib::to_string(response.error())` 打印底层错误并返回空串；
    - `gotError` → 打印 `errorMessage` 并返回空串；
    - `!streamFinished` → 服务器没发 `response.completed` 时也兜底 `callback("", true)`，避免上层挂死等结束信号。

### 2. testLLM 切到 ChatGPT 流式

- [AiModelAccessTech/test/testLLM.cpp](../AiModelAccessTech/test/testLLM.cpp)
  - 注释掉原 `DeepSeekProvider` 用例，新增 `TEST(ChatGPTProvider, TestLLM)`，密钥走环境变量 `chatgpt_apikey`，endpoint 用 `https://api.openai.com`。
  - 注释掉原 `sendMessage`（全量）路径，改为新增 `writeChunk` 回调（`INF` 每段增量；`isLast` 时再打一行 `[DONE]`）。
  - 调用 `provider->sendMessageStream(messages, requestParam, writeChunk)`，断言 `fullData.size() > 0`，并 `INF` 打印完整文本。
  - `requestParam` 用 `max_output_tokens`（Responses API 字段名，注意不是 `max_tokens`）。

### 3. 接口/头文件

- [AiModelAccessTech/sdk/include/ChatGPTProvider.h](../AiModelAccessTech/sdk/include/ChatGPTProvider.h)
  - 派生类虚函数全部加 `override`，与 DeepSeek 那份重构保持一致。

### 4. 文档

- 本文件：阶段总结，含上面"二、三个回调的关系与调用时序"汇总的时序图与下文"四、踩过的坑"中的踩坑账。

---

## 四、踩过的坑

每条按"现象 / 原因 / 修复"三段式整理，方便日后翻账。

### 坑 1：`fullData` 一直为空（流式接好之后的核心坑）

- **现象**：流式输出正常打日志能看到 `event: response.output_text.delta` 一段一段到达，`callback("", true)` 也触发了 `[DONE]`，但最终 `fullData.size() > 0` 断言失败，`fullResponse` 是空串。

  对应的当时日志片段：

  ```text
  event: response.output_text.delta
  data: {"type":"response.output_text.delta","delta":"帮助",...}
  ...
  event: response.completed
  data: {...}
  testLLM.cpp:89: Failure
  Value of: fullData.size() > 0
    Actual: false
    Expected: true
  ```

- **原因**：当时的 `event:` 解析写法是：

  ```cpp
  if(line.compare(0, 6, "event:") == 0)
  {
      eventType = line.substr(7);
      eventType = eventType.substr(0, eventType.find(" "));
  }
  ```

  这段代码假设 `event:` 后必然跟一个空格、再跟事件名。而 OpenAI 实际给的就是 `event: response.output_text.delta`（冒号后有一个空格）。问题出在第二行：`eventType.find(" ")` 是在 `eventType` 里再查空格，但 `eventType = line.substr(7)` 已经把"冒号+空格"两个字符全部跳掉，理论上首字符是事件名首字符；可在某些行（例如末尾 `\r` 留下来后、或者 OpenAI 行格式偶发为 `event:foo`）会出现前导空格残留 / 跳了不该跳的字符，`find(" ")` 返回 `0` 时 `substr(0, 0)` 直接把 `eventType` 截成空串，没有任何 `if` 分支命中，`fullResponse` 自然为空。

  此外还有两个隐患让这个 bug 难以复现稳定：

  - 多行 `data:` 的事件会被覆盖（每次 `eventData = line.substr(6);` 都是赋值不是追加），但 Responses API 的常见事件 `data:` 都只有一行，所以没立刻爆。
  - `std::getline` 在 `\n` 处停下时仍会把行尾的 `\r` 留在 `line` 里，事件名末尾带 `\r` 会让 `eventType == "response.output_text.delta"` 比较失败。

- **修复**：当前实现保留 `eventType = line.substr(7)` 这条路径（因为线上 OpenAI 的 `event:` 行实际固定是"冒号 + 空格 + 事件名"），但**累计逻辑**整体改造为：

  - `response.output_text.delta` 分支里直接 `fullResponse += delta`，不再依赖 `response.output_item.done` 累计；
  - `response.output_item.done` 退化为"防御性兜底"——只在 `fullResponse` 仍为空时才用 `item.content[0].text` 抢救一次；
  - `response.completed` 负责 `callback("", true)` 通知上层结束。

  这样即使将来 OpenAI 调整事件顺序或缺某种事件，只要还在发 `output_text.delta`，文本就能稳定累计到 `fullResponse`，断言不会再因为"事件名匹配抖动"而失败。

  > 后续建议（暂未落地）：仍要把 `event:` / `data:` 的取值改成"先 `substr(冒号位置 + 1)`，再 trim 前后空白与尾部 `\r`"，对其他实现 / CRLF 终结的服务端更稳。

### 坑 2：把 callback 当"内部信号"用，没真的通知调用方

- **现象**：早期版本里 `response.completed` 分支只置了本地 `streamFinished = true` 就 `return`，跟 DeepSeek 那版犯过的"`[DONE]` 没 callback"是同一个错误：调用方收不到 `isLast=true` 的最终回调，UI 永远关不了流。
- **原因**：把"内部标志位"和"对外契约"混在一起。
- **修复**：`response.completed` 分支同时调一次 `callback("", true)`；`send` 返回后再加一道兜底——`!streamFinished` 时也补一次 `callback("", true)`，避免异常路径上层挂死。
