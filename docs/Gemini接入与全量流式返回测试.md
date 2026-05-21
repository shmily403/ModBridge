# Gemini 接入与全量/流式返回测试

> 本次迭代覆盖：新增 `GeminiProvider`，基于 Gemini 的 OpenAI 兼容接口跑通 `sendMessage` 全量返回与 `sendMessageStream` SSE 流式返回，并把 `testLLM` 端到端用例切到 Gemini 验证。

---

## 一、概览

| 维度       | 内容                                                         |
| ---------- | ------------------------------------------------------------ |
| 主要目标   | 实现 `GeminiProvider`，支持 `messages -> sendMessage/sendMessageStream -> 文本回复` |
| 涉及模块   | `sdk/include`、`sdk/src`、`test/`、`docs/`                   |
| 第三方依赖 | `jsoncpp`、`spdlog`（+`fmt`）、`cpp-httplib`、`OpenSSL`、`gtest` |
| 构建方式   | CMake 3.10+，C++17                                           |
| 运行入口   | `AiModelAccessTech/test/build/testLLM`，依赖环境变量 `gemini_apikey` |
| 上游接口   | `POST https://generativelanguage.googleapis.com/v1beta/openai/chat/completions` |

> 这里使用的是 Gemini 的 OpenAI 兼容接口，所以请求体和响应解析整体沿用 DeepSeek/OpenAI Chat Completions 风格：`messages` 入参、`choices[0].message.content` 全量返回、`choices[0].delta.content` 流式增量返回、`data: [DONE]` 结束。

---

## 二、调用链路

`GeminiProvider` 与 `DeepSeekProvider` 的整体形态一致：`sendMessage` 走普通 POST 并等待完整响应；`sendMessageStream` 使用 `httplib::Request` 的 `response_handler` 与 `content_receiver`，边收 SSE 边向调用方派发增量文本。

### 1. 全量返回时序

```mermaid
sequenceDiagram
    autonumber
    participant Caller as "调用方"
    participant SDK as "GeminiProvider.sendMessage"
    participant Lib as "cpp-httplib"
    participant API as "Gemini OpenAI API"

    Caller->>SDK: "sendMessage(messages, params)"
    SDK->>SDK: "构造 JSON: model/messages/temperature/max_tokens"
    SDK->>Lib: "POST /v1beta/openai/chat/completions"
    Lib->>API: "HTTPS request"
    API-->>Lib: "完整 JSON 响应"
    Lib-->>SDK: "Response"
    SDK->>SDK: "解析 choices[0].message.content"
    SDK-->>Caller: "replyContent"
```

### 2. 流式返回时序

```mermaid
sequenceDiagram
    autonumber
    participant Caller as "调用方"
    participant SDK as "GeminiProvider.sendMessageStream"
    participant Lib as "cpp-httplib"
    participant API as "Gemini OpenAI API"

    Caller->>SDK: "sendMessageStream(messages, params, callback)"
    SDK->>Lib: "client.send(request) [stream=true]"
    Lib->>API: "POST /v1beta/openai/chat/completions"
    API-->>Lib: "HTTP response headers"
    Lib->>SDK: "response_handler(res) status==200 ?"
    SDK-->>Lib: "true (继续) / false (中止)"

    loop "body 每来一段字节"
        API-->>Lib: "SSE chunk bytes"
        Lib->>SDK: "content_receiver(data, length, ...)"
        SDK->>SDK: "拼 buffer / 按 \\n\\n 切帧 / 解析 data:"
        alt "choices[0].delta.content"
            SDK->>SDK: "fullResponse += content"
            SDK->>Caller: "callback(content, false)"
        else "data: [DONE]"
            SDK->>SDK: "streamFinished = true"
            SDK->>Caller: "callback(\"\", true)"
        end
    end

    Lib-->>SDK: "send 返回 Result"
    SDK->>SDK: "检查 Result.error()/gotError/streamFinished"
    alt "兜底未结束"
        SDK->>Caller: "callback(\"\", true)"
    end
    SDK-->>Caller: "fullResponse"
```

---

## 三、新增 / 修改清单

### 1. 新增 `GeminiProvider`

- [AiModelAccessTech/sdk/include/GeminiProvider.h](../AiModelAccessTech/sdk/include/GeminiProvider.h)
  - 新增 `GeminiProvider : public LLMProvider`，接口与 `DeepSeekProvider`、`ChatGPTProvider` 对齐。
  - 覆盖 `initModel`、`getModelName`、`getModelDesc`、`isAvailable`、`sendMessage`、`sendMessageStream`。

- [AiModelAccessTech/sdk/src/GeminiProvider.cpp](../AiModelAccessTech/sdk/src/GeminiProvider.cpp)
  - `initModel(modelConfig)`：要求 `apiKey`、`endpoint` 两个键存在，缺一返回 `false`。
  - `getModelName()`：当前固定返回 `gemini-2.5-flash`。
  - `sendMessage(messages, requestParam)`：
    1. 读取 `temperature`、`max_tokens`，未传时分别默认 `0.7`、`2048`；
    2. 组装 OpenAI Chat Completions 风格请求体 `{ model, messages[], temperature, max_tokens }`；
    3. 设置 `Authorization: Bearer <apiKey>`、`Content-Type: application/json`；
    4. POST 到 `/v1beta/openai/chat/completions`；
    5. 解析 `choices[0].message.content` 并返回。
  - `sendMessageStream(messages, requestParam, callback)`：
    1. 请求体额外加 `"stream": true`，请求头加 `Accept: text/event-stream`；
    2. 使用 `request.response_handler` 检查 HTTP 状态码，非 200 时中止并记录错误；
    3. 使用 `request.content_receiver` 维护 `buffer`，兼容 `\r\n\r\n` 与 `\n\n` 两种 SSE 分隔符；
    4. 解析 `data: ...`，从 `choices[0].delta.content` 提取增量文本，累积到 `fullResponse` 并回调 `callback(delta, false)`；
    5. 收到 `data: [DONE]` 时回调 `callback("", true)`；
    6. 服务器未发送 `[DONE]` 时，`send` 返回后兜底回调一次 `callback("", true)`，避免上层一直等待结束信号。

### 2. 测试接入

- [AiModelAccessTech/test/testLLM.cpp](../AiModelAccessTech/test/testLLM.cpp)
  - 注释掉原 `ChatGPTProvider` 用例，新增 `TEST(GeminiProvider, TestLLM)`。
  - 密钥从环境变量 `gemini_apikey` 读取，没有硬编码。
  - endpoint 使用 `https://generativelanguage.googleapis.com`。
  - `requestParam` 使用 `temperature` 与 `max_tokens`，与 Gemini OpenAI 兼容接口字段保持一致。
  - 当前实际验证路径是 `sendMessageStream`：通过 `writeChunk` 打印每个增量，结束时打印 `[DONE]`，并断言 `fullData.size() > 0`。
  - `sendMessage` 全量返回路径保留在注释中，便于需要时手动切换验证。

### 3. 构建配置

- [AiModelAccessTech/test/CMakeLists.txt](../AiModelAccessTech/test/CMakeLists.txt)
  - `add_executable(testLLM ...)` 新增编译 `../sdk/src/GeminiProvider.cpp`。
  - 继续沿用 `CPPHTTPLIB_OPENSSL_SUPPORT` 与 OpenSSL 链接配置，保证 `https://` 可用。

---

## 四、复现与运行

```bash
# 1) 构建
cd AiModelAccessTech/test
mkdir -p build && cd build
cmake ..
cmake --build .

# 2) 运行（必须先设置 API Key）
export gemini_apikey='your-gemini-key'
./testLLM
```

预期输出（节选）：

```text
[ RUN      ] GeminiProvider.TestLLM
[hh:mm:ss][testLLM][debug] ... requestBodyStr: {"messages":[...],"model":"gemini-2.5-flash",...}
[hh:mm:ss][testLLM][debug] ... chunk: 你好
[hh:mm:ss][testLLM][debug] ... [DONE]
[hh:mm:ss][testLLM][debug] ... fullData: 你好...
[       OK ] GeminiProvider.TestLLM
```

