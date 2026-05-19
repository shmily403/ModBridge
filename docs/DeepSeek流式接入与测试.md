# DeepSeek 流式接入与踩坑笔记

> 本次迭代覆盖：实现 `DeepSeekProvider::sendMessageStream` 流式接口（基于 SSE），围绕 cpp-httplib 的 `Request.response_handler` / `Request.content_receiver` 钩子搭出"边收边推"链路，修复一连串 SSE 解析与错误处理的 bug，并把 `testLLM` 端到端用例切到流式回调验证。

---

## 一、概览

| 维度       | 内容                                                         |
| ---------- | ------------------------------------------------------------ |
| 主要目标   | 实现 `DeepSeekProvider::sendMessageStream`，支持 SSE 流式增量回调 |
| 涉及模块   | `sdk/include`、`sdk/src`、`test/`、`docs/`                   |
| 第三方依赖 | `jsoncpp`、`spdlog`（+`fmt`）、`cpp-httplib`、`OpenSSL`、`gtest` |
| 构建方式   | CMake 3.10+，C++17                                           |
| 运行入口   | `AiModelAccessTech/test/build/testLLM`，依赖环境变量 `deepseek_apikey` |

---

## 二、三个回调的关系与调用时序

`sendMessageStream` 内部涉及三个回调：上层用户传入的 `callback`、本 SDK 设置到 `httplib::Request` 上的 `response_handler` 与 `content_receiver`。后两者是 cpp-httplib 的钩子，处理"原始 HTTP 响应"层面的事；`callback` 是 SDK 对外的接口，处理的是"模型增量内容"这一应用层抽象。

### 1. 三者的角色

| 名称                       | 定义方                                              | 由谁调用         | 何时被触发                             | 主要职责                                            |
| -------------------------- | --------------------------------------------------- | ---------------- | -------------------------------------- | --------------------------------------------------- |
| `callback`                 | `sendMessageStream` 的调用者（外部用户）传入        | 本 SDK 自己调用  | 解析出一段增量内容 / 流结束时          | 把"已经解析好的模型增量文本"交给上层（如 UI、业务） |
| `request.response_handler` | 本 SDK 内部，在发请求前设置到 `httplib::Request` 上 | cpp-httplib 调用 | 收到 HTTP 响应头之后、读 body 之前一次 | 看 HTTP 状态码合不合法，决定要不要继续读 body       |
| `request.content_receiver` | 本 SDK 内部，在发请求前设置到 `httplib::Request` 上 | cpp-httplib 调用 | 每收到一段响应体字节就调一次（多次）   | 边收边处理 SSE 字节流，解析后通过 `callback` 转交   |

### 2. 调用时序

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

### 3. 相关代码位置

- `callback`：见 [DeepSeekProvider.h](../AiModelAccessTech/sdk/include/DeepSeekProvider.h) 第 25-27 行的接口声明；实现中分别在 [DeepSeekProvider.cpp](../AiModelAccessTech/sdk/src/DeepSeekProvider.cpp) 的 `callback(replyContent, false)`、收到 `[DONE]` 时的 `callback("", true)`、以及 `send` 返回后兜底的 `callback("", true)` 三处被触发。
- `request.response_handler`：在 [DeepSeekProvider.cpp](../AiModelAccessTech/sdk/src/DeepSeekProvider.cpp) 中 `request.response_handler = [&](...)` 处定义，检查 `res.status != 200`，置 `gotError / errorMessage` 并 `return false` 让 cpp-httplib 提前中止。
- `request.content_receiver`：在 [DeepSeekProvider.cpp](../AiModelAccessTech/sdk/src/DeepSeekProvider.cpp) 中 `request.content_receiver = [&](...)` 处定义，负责追加 `buffer`、按 `\r\n\r\n` / `\n\n` 切 SSE 帧、解析 JSON 并向上派发 `callback`。

### 4. 返回值语义提醒

- `response_handler` 返回 `false`：cpp-httplib 不再读 body，本次 `client.send` 视为失败结束。
- `content_receiver` 返回 `false`：cpp-httplib 中止读取，等同于主动断流。
- 设置了 `content_receiver` 之后，cpp-httplib 不会再把 body 累积到 `response->body`，所以最终的 `response->body` 是空的，这正符合流式响应"边收边丢"的需求。

---

## 三、新增 / 修改清单

### 1. `DeepSeekProvider::sendMessageStream`

- [AiModelAccessTech/sdk/src/DeepSeekProvider.cpp](../AiModelAccessTech/sdk/src/DeepSeekProvider.cpp)
  - 在请求体里加 `"stream": true`，请求头加 `Accept: text/event-stream`。
  - 用 `httplib::Request` 而不是便捷的 `client.Post(...)`：
    - 通过 `request.response_handler` 检查响应状态码，非 200 时立刻置 `gotError / errorMessage` 并 `return false` 让 cpp-httplib 提前断流；
    - 通过 `request.content_receiver` 边收边解析 SSE，碰到完整帧再向上派发，避免堆 body。
  - 自维护 `buffer`：按 `\r\n\r\n` / `\n\n`（取**先出现**的那个，保证按时间顺序切帧）切分 SSE 帧；以 `:` 开头的行视为 SSE 注释 / keep-alive，直接跳过；以 `data: ` 开头的行剥前缀做 JSON 反序列化，提取 `choices[0].delta.content` 后通过 `callback(delta, false)` 派发，并累积到 `fullResponse`。
  - 收到 `data: [DONE]` 时置 `streamFinished = true` 并 `callback("", true)` 通知上层。
  - `send` 返回后增加三道兜底：
    - `!response` → `httplib::to_string(response.error())` 打印底层错误并返回空串；
    - `gotError` → 打印 `errorMessage` 并返回空串；
    - `!streamFinished` → 服务器没发 `[DONE]` 时也兜底 `callback("", true)`，避免上层挂死等结束信号。

### 2. testLLM 切到流式

- [AiModelAccessTech/test/testLLM.cpp](../AiModelAccessTech/test/testLLM.cpp)
  - 注释掉原 `sendMessage` 路径，新增 `writeChunk` 回调（`INF` 每段增量；`isLast` 时再打一行 `[DONE]`）。
  - 调用 `provider->sendMessageStream(messages, requestParam, writeChunk)`，断言 `fullData.size() > 0`。
  - 密钥继续走环境变量 `deepseek_apikey`，没有硬编码。

### 3. 接口/头文件 / 命名收敛

- [AiModelAccessTech/sdk/include/DeepSeekProvider.h](../AiModelAccessTech/sdk/include/DeepSeekProvider.h)
  - 补 `#pragma once`，避免被多次包含。
- [AiModelAccessTech/sdk/include/common.h](../AiModelAccessTech/sdk/include/common.h)
  - `Config::_maxToken` 重命名为 `_max_tokens`，与 DeepSeek/OpenAI 兼容 API 的字段命名风格保持一致。
- [AiModelAccessTech/sdk/src/DeepSeekProvider.cpp](../AiModelAccessTech/sdk/src/DeepSeekProvider.cpp)
  - `requestBody["maxTokens"]` 改为 `requestBody["max_tokens"]`（`sendMessage` 和 `sendMessageStream` 各一处）。
  - `requestParam` 接受的键名也由 `maxToken` 统一改为 `max_tokens`，与请求体字段对齐。

### 4. 文档

- 本文件：阶段总结，含上面"二、三个回调的关系与调用时序"汇总的时序图与下文"四、踩过的坑"中的踩坑账。

---

## 四、踩过的坑

每条按"现象 / 原因 / 修复"三段式整理，方便日后翻账。

### 坑 1：以为 `client.send(request)` 是非阻塞的

- **现象**：原注释写"一旦 Request 对象中设置了 content_receiver 回调函数，send 函数会立即返回"。如果当真，下面 `return fullResponse;` 几乎不可能拿到累计内容，而且 `content_receiver` 还引用了 `fullResponse / callback` 等局部变量。
- **原因**：把"边收边回调"和"调用立即返回"搞混了。cpp-httplib 的 `client.send` 仍然是同步阻塞调用，`content_receiver` 是它在**同一线程**内"每收到一段 body 字节就调一次"的回调；阻塞结束的标志是请求完成、失败或回调主动返回 `false` 中止。
- **修复**：注释改写成"`send` 仍然阻塞直到请求完成/失败/被回调中止，但响应体会以分块方式交给回调处理"。

### 坑 2：SSE 跳过条件写反了

- **现象**：原条件 `if (chunk.empty() || chunk[0] != ':') continue;` —— 凡是不以 `:` 开头的都被跳过，结果所有 `data: ...` 帧都进不了下面的解析分支，回调一次都不触发。
- **原因**：SSE 规范里以 `:` 开头的整行是**注释 / keep-alive**，要跳过的是这种；正常数据行以 `data:` 开头。
- **修复**：条件反转为 `chunk[0] == ':'`，并把注释改为"以 `:` 开头的是 SSE 注释 / keep-alive 行, 跳过"。

### 坑 3：SSE chunk 切分把分隔符也切了进来

- **现象**：原写法 `chunk = buffer.substr(0, pos + 2); buffer = buffer.substr(pos + 2);`。每帧 chunk 里都带着尾巴 `\n\n`，于是 `modelData == "[DONE]"` 永远 false，`streamFinished` 拿不到；JSON 行虽然 jsoncpp 能容忍尾部空白，但语义不干净。
- **原因**：`pos` 是分隔符的起点，`pos + 2` 是分隔符**之后**第一个字符的位置；想要让 chunk 只含一帧内容，第一刀应该砍在 `pos`，第二刀（剥掉分隔符）才是 `pos + sepLen`。
- **修复**：`chunk = buffer.substr(0, pos); buffer = buffer.substr(pos + sepLen);`，同时为更稳健地匹配不同实现，**兼容 `\r\n\r\n` 与 `\n\n` 两种分隔符**，按**先出现的位置**为准（`p1 != npos && (p2 == npos || p1 <= p2)` 用 `\r\n\r\n`，否则退化到 `\n\n`）。

### 坑 4：请求体字段名是 `max_tokens`，不是 `maxTokens`

- **现象**：`requestBody["maxTokens"] = maxToken;` 设置进去，DeepSeek 服务端会**默默忽略**，参数永远不生效，调用方调小 `maxToken` 也不会被截断，看起来"配置没起作用"。
- **原因**：DeepSeek/OpenAI 兼容 API 用下划线命名 `max_tokens`，自定义驼峰键名服务端识别不到。
- **修复**：JSON 序列化时统一使用 `max_tokens`；`requestParam` 接受的键名也同步成 `max_tokens`，与请求体保持一致；`common.h::Config::_max_tokens` 同步重命名。

### 坑 5：收到 `[DONE]` 但没通知调用者

- **现象**：[DeepSeekProvider.h](../AiModelAccessTech/sdk/include/DeepSeekProvider.h) 里 callback 第二个参数定义为"是否为最后一个增量数据"。原实现里 `[DONE]` 只置了本地 `streamFinished = true` 就 `return`，调用方永远收不到 `isLast=true` 的最终回调，UI 也就无法关流。
- **原因**：开发时把"内部标志位"和"对外契约"混在一起。
- **修复**：`[DONE]` 分支同时调一次 `callback("", true)`；`send` 返回后再加一道兜底：`!streamFinished` 时也补一次 `callback("", true)`，避免某些异常路径下上层挂死。

### 坑 6：HTTP 非 200 被静默吞掉

- **现象**：`response_handler` 里把 `gotError = true; errorMessage = "HTTP status code: ...";` 都准备好了，但 `client.send` 返回之后**没有人去检查这两个变量**，结果 401 / 429 / 500 之类的失败只会让函数返回一个空串，调用方完全不知道发生了什么。
- **原因**：错误信号通过 lambda 捕获回主函数，但主函数缺一个检查点。
- **修复**：`send` 返回后立刻 `if (gotError) { ERR("stream request failed: {}", errorMessage); return ""; }`。

### 坑 7：`httplib::Result::error()` 给 fmt 直接打印会编译报错

- **现象**：早期写法 `ERR("send request failed, error: {}", response.error());`，在较新 fmt 上会因为缺乏 `formatter` 而编译失败。
- **原因**：`httplib::Error` 是 `enum class`，从 fmt 10 起不再隐式支持 `enum class` 的格式化。
- **修复**：用 `httplib::to_string(response.error())` 显式转字符串再交给日志宏。

### 坑 8：死变量 `int statusCode = 0;`

- **现象**：在 "流式处理变量" 一段里有 `int statusCode = 0;`，但全函数从未对它赋值或读取。
- **原因**：早期想存一份状态码到本地，后来 `response_handler` 直接取 `res.status` 就够了，遗忘了。
- **修复**：直接删除，避免被读者误以为它有作用。

---

## 五、不在本次范围（仅备注）

- [AiModelAccessTech/sdk/include/util/mylog.h](../AiModelAccessTech/sdk/include/util/mylog.h) 里 `TRACE / DBG / INF / WRN / ERR / CRIT` 全部走 `logger->debug()`，等级实际是错位的，会让 spdlog 的级别过滤完全失效。属于另一文件的问题，留待后续单独处理。

---

## 六、验证建议

- 在 shell 里 `export deepseek_apikey=...`，进入 `AiModelAccessTech/test/build/` 后执行 `./testLLM`：
  - 观察日志里有多次 `chunk: ...` 行，最后跟一行 `[DONE]`，再跟一行 `fullData: ...` 完整文本。
  - 在 `INF` 行可看到 `buffer: ...` 的累积过程，可以肉眼校验 SSE 帧切分是否正确。
- 故意把 `apiKey` 改错一位，再跑：现在能看到 `stream request failed: HTTP status code: 401` 这一行，不再静默返回空串。
- 调小 `max_tokens`（比如 32），观察 `fullData` 真的被截断，证明请求体字段名修复后参数生效。