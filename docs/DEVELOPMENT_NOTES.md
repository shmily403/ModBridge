# 开发记录 · DeepSeek 接入与 testLLM

> 本次迭代覆盖：接入 DeepSeek HTTP API、完善 `LLMProvider` 接口、修复日志模块、
> 新增基于 GoogleTest 的端到端用例，并整理 `.gitignore` 与构建产物。

---

## 一、概览

| 维度       | 内容                                                                                  |
| -------- | ----------------------------------------------------------------------------------- |
| 主要目标     | 实现 `DeepSeekProvider`，跑通 `messages -> sendMessage -> 文本回复` 全链路                      |
| 涉及模块     | `sdk/include`、`sdk/src`、`test/`、`docs/`                                              |
| 第三方依赖    | `jsoncpp`、`spdlog`（+`fmt`）、`cpp-httplib`、`OpenSSL`、`gtest`                           |
| 构建方式     | CMake 3.10+，C++17                                                                   |
| 运行入口     | `AiModelAccessTech/test/build/testLLM`                                              |

---

## 二、新增 / 修改清单

### 1. 接口与数据结构

- `AiModelAccessTech/sdk/include/LLMProvider.h`
  - `initModel` 返回值由 `void` 改为 `bool`，便于上层判断初始化失败。
  - `sendMessage` / `sendMessageStream` 改为 **纯虚函数**，避免基类残留未实现定义。
  - 成员 `_isAvailable / _apiKey / _endpoint` 由 `private` 改为 `protected`，
    供 `DeepSeekProvider` 等子类直接访问。

- `AiModelAccessTech/sdk/include/common.h`
  - `Message` 构造函数签名改为 `const std::string&`，
    支持 `messages.push_back({"user", "你好"})` 这种用字面量直接构造的写法。

### 2. 日志模块

- `AiModelAccessTech/sdk/include/util/mylog.h`
  - 宏体改用 spdlog/{fmt} 占位符 `{}`，并把前缀模板与用户传入的 `format` 直接以
    字符串字面量拼接（编译期常量，避免运行期再做 `std::string` 拼接）。
  - 修复了与 `printf` 风格 `%s/%d` 混用导致的格式异常（spdlog 默认走 fmt，
    `%s` 不会被替换，导致日志看似“吞参数”）。

- `AiModelAccessTech/sdk/src/util/myLog.cpp`
  - `basic_logger_mt` 模板参数从 `spdlog::async_logger` 改为 **工厂类型**
    `spdlog::async_factory`，否则编译失败。

### 3. 新增 `DeepSeekProvider`

- `AiModelAccessTech/sdk/include/DeepSeekProvider.h`
- `AiModelAccessTech/sdk/src/DeepSeekProvider.cpp`
  - `initModel(modelConfig)`：要求 `apiKey`、`endpoint` 两个键存在，缺一返回 `false`。
  - `sendMessage(messages, requestParam)`：
    1. 用 jsoncpp 构造请求体 `{ model, messages[], temperature, max_tokens }`；
    2. `httplib::Client` 设置 `Authorization: Bearer <apiKey>`、`Content-Type: application/json`；
    3. POST 到 `/v1/chat/completions`；
    4. 解析响应 `choices[0].message.content` 并返回字符串；
    5. 任意异常路径均会记录日志并返回空字符串。
  - `sendMessageStream`：当前为占位实现，待补 SSE 解析。

### 4. 测试

- `AiModelAccessTech/test/testLLM.cpp`
  - 通过 `std::getenv("deepseek_apikey")` 读取密钥，并对 `nullptr`
    断言保护，避免直接赋给 `std::string` 触发 `strlen(NULL)`。
  - 与实现侧统一使用 `apiKey` / `endpoint` 两个键名。
  - `requestParam` 只放 `temperature`、`max_tokens`。
  - 调用 `sendMessage` 后将回复以 `std::cout` 打印，便于直接观察。

- `AiModelAccessTech/test/CMakeLists.txt`
  - `target_compile_definitions(testLLM PRIVATE CPPHTTPLIB_OPENSSL_SUPPORT)`，
    使 cpp-httplib 支持 `https://`。
  - 链接：`jsoncpp / fmt / spdlog / gtest / OpenSSL::SSL / OpenSSL::Crypto`。
  - 用 `RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}` 替代旧的
    `EXECUTABLE_OUTPUT_PATH`，避免 `test/build/build/testLLM` 这种嵌套目录。

### 5. 仓库治理

- `.gitignore` 增加 C/C++ 与 CMake 构建产物规则（`build/`、`CMakeFiles/`、
  `CMakeCache.txt`、`*.o`、`a.out` 等），以及 `*.log` / `/console`、
  `.vscode/` / `.idea/` / `compile_commands.json` 等编辑器残留。
- 删除 `AiModelAccessTech/libStudy/spdlog/` 下的学习残留
  （`a.out`、`logs/network.log`、`spdlog.cc`）。

---

## 三、踩坑记录

每条按「现象 → 原因 → 修复 → 经验」给出。

### 坑 1：`push_back({"user", "..."})` 编译报错

- **现象**：clang 报 `No matching member function for call to 'push_back'`。
- **原因**：`Message(std::string &role, std::string &content)` 是 **非 const 左值引用**，
  无法绑定字符串字面量产生的临时 `std::string`。
- **修复**：构造函数签名改为 `const std::string&`。
- **经验**：对外暴露的“值语义”构造函数应使用 `const T&` 或 `T&&`，避免限制调用方写法。

### 坑 2：testLLM 段错误 `SIGSEGV at __strlen_evex`

- **现象**：gtest 启动后立刻崩溃，gdb 栈顶在 `__strlen_evex` →
  `std::string::operator=(char const*)` → `testLLM.cpp:12`。
- **原因**：环境变量 `deepseek_apikey` 未设置时 `std::getenv` 返回 `nullptr`，
  `modelParam["api_key"] = std::getenv(...)` 触发 `strlen(NULL)`。
- **修复**：先 `const char* k = std::getenv(...); ASSERT_NE(k, nullptr);` 再赋值。
- **经验**：`std::getenv` 必须判空；不要把可能为 `NULL` 的 C 字符串直接赋给
  `std::string`。

### 坑 3：`initModel` 始终找不到 key

- **现象**：日志输出 `apiKey not found in modelConfig`，`isAvailable()` 一直 false。
- **原因**：测试用的是键名 `api_key`，实现里读的是 `apiKey`，**风格不一致**。
- **修复**：当前两边统一为 `apiKey`。
- **TODO**：后续若决定改成下划线风格（`api_key` / `end_point`），需要同时
  调整实现、测试以及未来的其它 Provider。

### 坑 4：HTTPS 请求失败 / 链接报错

- **现象**：cpp-httplib 调用 `https://api.deepseek.com` 无法建立连接，或者
  在引入 `httplib.h` 后链接阶段缺 SSL 符号。
- **原因**：cpp-httplib 是 header-only，必须 **在包含头文件前** 定义
  `CPPHTTPLIB_OPENSSL_SUPPORT`，并链接 OpenSSL，才会启用 `SSLClient`。
- **修复**：
  - `target_compile_definitions(testLLM PRIVATE CPPHTTPLIB_OPENSSL_SUPPORT)`；
  - `target_link_libraries(testLLM ... OpenSSL::SSL OpenSSL::Crypto)`。
- **经验**：header-only 库的特性宏要写在 **编译选项** 里，靠源码 `#define`
  容易因为包含顺序导致部分编译单元未启用。

### 坑 5：spdlog 文件日志器编译失败

- **现象**：`basic_logger_mt<spdlog::async_logger>(...)` 报模板参数错误。
- **原因**：`basic_logger_mt` 的模板参数应是 **工厂类型**，
  即 `spdlog::async_factory` / `spdlog::synchronous_factory`，
  `async_logger` 是“产物类型”不能填这里。
- **修复**：改为 `basic_logger_mt<spdlog::async_factory>(...)`。

### 坑 6：日志宏 / 业务调用占位符混用

- **现象**：`INF("requestBodyStr: %s", str.c_str())` 输出里看不到字符串内容，
  甚至格式串本身看起来怪怪的。
- **原因**：spdlog 走 {fmt}，识别的是 `{}`；`%s/%d` 会被当成普通文本。
- **修复**：宏与所有调用统一改成 `{}`，并把 `c_str()` 改回直接传 `std::string`（fmt 原生支持）。
- **经验**：选定一个格式风格就要全链路一致；可以在 PR/Lint 阶段加规则拒绝 `%s`。

### 坑 7：可执行文件输出在嵌套 `build/build/`

- **现象**：`cmake --build .` 后预期的 `test/build/testLLM` 不存在，
  实际生成在 `test/build/build/testLLM`。
- **原因**：旧 CMakeLists 用了 `set(EXECUTABLE_OUTPUT_PATH ${PROJECT_BINARY_DIR}/build)`，
  当用户已经在 `test/build` 下执行 `cmake ..` 时会再嵌套一层。
- **修复**：改用 `set_target_properties(testLLM PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})`。
- **经验**：现代 CMake 推荐 **以 target 维度** 设置输出路径，避免全局变量与
  `PROJECT_BINARY_DIR` 的耦合。

### 坑 8：构建产物差点提交进仓库

- **现象**：`git status` 把 `test/build/` 整个目录（含 16MB+ 二进制）列为 untracked。
- **原因**：原 `.gitignore` 仅覆盖 Flash/Eclipse 残留，未忽略 C/C++ 构建产物。
- **修复**：补充 C/C++ + CMake + 日志 + IDE 的忽略规则（见 commit 1）。

---

## 四、复现与运行

```bash
# 1) 构建
cd AiModelAccessTech/test
mkdir -p build && cd build
cmake ..
cmake --build .

# 2) 运行（必须先设置 API Key）
export deepseek_apikey='your-deepseek-key'
./testLLM
```

预期输出（节选）：

```
[ RUN      ] DeepSeekProvider.TestLLM
[hh:mm:ss][testLLM][debug] ... requestBodyStr: {"messages":[...]}
[hh:mm:ss][testLLM][debug] ... sendMessage success, status: 200, ...
--- 模型回复 ---
你好！我是 DeepSeek ...
----------------
[       OK ] DeepSeekProvider.TestLLM
```

---

## 五、后续 TODO

- [ ] `sendMessageStream` 实现真正的 SSE 增量解析，并通过 callback 回吐 token。
- [ ] `modelConfig` / `requestParam` 的键名风格统一（`apiKey` vs `api_key`，
      `max_tokens` vs `maxToken`），最好抽到常量头文件里。
- [ ] 抽出公共 HTTP 客户端封装（headers / timeout / retry / 错误码），
      便于接入其它 Provider（OpenAI / Ollama / Claude）。
- [ ] 接入 CI（Gitee Actions / GitHub Actions），在 PR 上自动跑 `testLLM`
      的 mock 版本（不依赖真实 API Key）。
- [ ] 为 `DeepSeekProvider` 增加单元测试，使用 mock server 替代真实端点，
      覆盖错误 status、非法 JSON、空 choices 等边界。
