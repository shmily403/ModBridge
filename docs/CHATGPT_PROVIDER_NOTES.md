# ChatGPTProvider 接入与排障记录

## 一、改动概览

本次新增 `ChatGPTProvider`，用于通过 OpenAI Responses API 调用 `gpt-4o-mini`，并把 `testLLM` 的验证入口临时切换到 ChatGPT 请求链路。

主要涉及文件：

| 文件 | 说明 |
| --- | --- |
| `AiModelAccessTech/sdk/include/ChatGPTProvider.h` | 新增 ChatGPT provider 类声明，继承通用 LLM provider 接口 |
| `AiModelAccessTech/sdk/src/ChatGPTProvider.cpp` | 新增模型初始化、可用性检查、模型信息、非流式消息发送逻辑 |
| `AiModelAccessTech/test/testLLM.cpp` | 将测试入口切换为 `ChatGPTProvider`，读取 `chatgpt_apikey` 环境变量 |
| `AiModelAccessTech/test/CMakeLists.txt` | 将 `ChatGPTProvider.cpp` 加入 `testLLM` 构建目标 |
| `AiModelAccessTech/sdk/include/LLMProvider.h` | 增加 `#pragma once`，避免头文件重复包含 |
| `AiModelAccessTech/sdk/src/DeepSeekProvider.cpp` | 将读超时时间从 30 秒调整为 60 秒 |

## 二、新增功能

### 1. ChatGPTProvider 初始化

`ChatGPTProvider::initModel` 从 `modelConfig` 读取：

- `apiKey`：OpenAI API Key。
- `endpoint`：OpenAI API 地址，目前测试中使用 `https://api.openai.com`。

初始化成功后设置 provider 可用状态，并只输出 endpoint，避免把 API Key 打到日志里。

### 2. 非流式消息发送

`ChatGPTProvider::sendMessage` 当前调用：

```text
POST /v1/responses
```

请求体字段包括：

- `model`：当前为 `gpt-4o-mini`。
- `input`：由 SDK 内部 `Message` 列表转换得到。
- `temperature`：默认 `0.7`，可通过 `requestParam["temperature"]` 覆盖。
- `max_output_tokens`：默认 `2048`，可通过 `requestParam["max_output_tokens"]` 覆盖。

成功响应后，从 Responses API 返回体的 `output[0].content[0].text` 中提取文本。

### 3. testLLM 验证入口

`testLLM` 当前验证 ChatGPT 链路：

```bash
export chatgpt_apikey="你的 OpenAI API Key"
./AiModelAccessTech/test/build/testLLM
```

测试会：

1. 创建 `ChatGPTProvider`。
2. 从环境变量读取 `chatgpt_apikey`。
3. 初始化 endpoint 为 `https://api.openai.com`。
4. 发送一句用户消息。
5. 断言返回文本非空并打印模型回复。

## 三、运行环境说明

当前云服务器不能直接使用本机 Windows 上的代理，因此使用 SSH 反向隧道把云服务器的本地端口转发到 Windows 代理：

```powershell
ssh -N -R 7897:127.0.0.1:7897 hzy@云服务器公网IP
```

转发成功后，云服务器上的程序访问：

```text
127.0.0.1:7897
```

实际会经由 SSH 隧道连接到 Windows 上的代理端口。

当前 `ChatGPTProvider` 中仍直接设置：

```cpp
client.set_proxy("127.0.0.1", 7897);
```

后续更推荐把代理地址和端口改为配置项或环境变量，避免写死运行环境。

## 四、踩过的坑

### 1. 环境变量只在当前 shell 生效

最初 `testLLM` 报错：

```text
请先设置环境变量 chatgpt_apikey
```

原因是测试进程所在 shell 没有拿到 `chatgpt_apikey`。需要在运行 `testLLM` 的同一个终端里执行 `export chatgpt_apikey=...`，或者把变量写入 shell 启动配置。

### 2. 云服务器访问不到 Windows 本地代理

代码中设置了 `127.0.0.1:7897` 代理，但在云服务器视角下，`127.0.0.1` 是云服务器自己，不是连接它的 Windows 设备。

因此最初出现：

```text
sendMessage failed, response is null
```

本质是 HTTP 请求连接代理失败。通过 SSH 反向隧道后，云服务器本机才有可用的 `127.0.0.1:7897`。

### 3. Content-Type 不能重复设置

`cpp-httplib` 的：

```cpp
client.Post(path, headers, body, "application/json")
```

会自动设置 `Content-Type: application/json`。如果 headers 里再手动加入 `Content-Type`，OpenAI 会收到重复请求头并返回：

```text
Unsupported content type: 'application/json, application/json'
```

修复方式是 headers 里只保留 `Authorization`，让 `Post` 的 `content_type` 参数负责设置 `Content-Type`。

### 4. Responses API 返回体结构需要按数组解析

Responses API 的文本内容在：

```text
output[0].content[0].text
```

因此检查 `text` 字段时需要访问 `content[0]`，不能在 `content` 数组本身上调用 `isMember("text")`。

### 5. 不要在日志中输出完整 API Key

调试阶段曾输出过完整 API Key。现在初始化日志只保留 endpoint，避免凭据泄漏。

如果完整 key 已经出现在终端、日志或提交历史中，建议在 OpenAI 控制台重新生成 API Key。

## 五、后续优化建议

- 将代理配置改为环境变量，例如 `CHATGPT_PROXY_HOST`、`CHATGPT_PROXY_PORT`。
- 为 `ChatGPTProvider::sendMessageStream` 补齐 OpenAI 流式输出支持。
- 将 `testLLM` 拆成 DeepSeek 和 ChatGPT 两个独立测试，避免频繁注释切换测试目标。
- 在 HTTP 请求失败时打印 `httplib` 的错误类型，方便区分连接失败、TLS 失败、超时和代理失败。
