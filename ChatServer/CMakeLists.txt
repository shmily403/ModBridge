# 设置Cmake最低版本
cmake_minimum_required(VERSION 3.10)

# 设置项目名称
project(AIChatServer)

# 设置C++标准
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 设置构建类型 Debug
set(CMAKE_BUILD_TYPE Debug)

# SDK路径
set(SDK_DIR ${PROJECT_SOURCE_DIR}/../AiModelAccessTech/sdk)

# 添加可执行文件
add_executable(AIChatServer
    main.cpp
    ChatServer.cpp
    # ${SDK_DIR}/src/util/myLog.cpp
    # ${SDK_DIR}/src/DeepSeekProvider.cpp
    # ${SDK_DIR}/src/ChatGPTProvider.cpp
    # ${SDK_DIR}/src/GeminiProvider.cpp
    # ${SDK_DIR}/src/OllamaLLMProvider.cpp
    # ${SDK_DIR}/src/LLMManager.cpp
    # ${SDK_DIR}/src/SessionManager.cpp
    # ${SDK_DIR}/src/DataManager.cpp
    # ${SDK_DIR}/src/ChatSDK.cpp
)

# 可执行文件输出到当前构建目录（例如 ChatServer/build/AIChatServer）
set_target_properties(AIChatServer PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

# # 添加头文件搜索路径
# target_include_directories(AIChatServer PRIVATE
#     ${PROJECT_SOURCE_DIR}
#     ${SDK_DIR}/include
# )

find_package(OpenSSL REQUIRED)

# cpp-httplib 访问 https 需在包含头文件前定义
target_compile_definitions(AIChatServer PRIVATE CPPHTTPLIB_OPENSSL_SUPPORT)
target_compile_definitions(AIChatServer PRIVATE AI_CHAT_SERVER_SOURCE_WWW_DIR=\"${PROJECT_SOURCE_DIR}/www\")

# 设置静态库目录
link_directories(/usr/local/lib)

# 链接库
target_link_libraries(AIChatServer
    ai_chat_sdk
    jsoncpp
    fmt
    spdlog
    gflags
    OpenSSL::SSL
    OpenSSL::Crypto
    sqlite3
    pthread
)

# 拷贝配置文件到可执行文件所在目录，方便程序默认读取 ChatServer.conf
configure_file(${PROJECT_SOURCE_DIR}/ChatServer.conf ${CMAKE_BINARY_DIR}/ChatServer.conf COPYONLY)
