#include "ChatServer.h"
#include <cstdint>
#include <jsoncpp/json/json.h>
#include <jsoncpp/json/writer.h>
#include <string>
#include <thread>

namespace ai_chat_server
{
    namespace
    {
        std::string getStaticFilesDir()
        {
#ifdef AI_CHAT_SERVER_SOURCE_WWW_DIR
            return AI_CHAT_SERVER_SOURCE_WWW_DIR;
#endif

            return "";
        }
    }

    ChatServer::ChatServer(const ServerConfig& config)
        : _config(config)
        , _isRunning(false)
    {
        // deepseek-v4-pro
        auto deepseekConfig = std::make_shared<ai_chat_sdk::APIConfig>();
        deepseekConfig->_modelName = "deepseek-v4-pro";
        deepseekConfig->_apiKey = config._deepseekAPIKey;
        deepseekConfig->_endpoint = "https://api.deepseek.com";
        deepseekConfig->_temperature = config.temperature;
        deepseekConfig->_max_tokens = config.max_tokens;

        // chatgpt-4o-mini
        auto chatgptConfig = std::make_shared<ai_chat_sdk::APIConfig>();
        chatgptConfig->_modelName = "gpt-4o-mini";
        chatgptConfig->_apiKey = config._chatGPTAPIKey;
        chatgptConfig->_endpoint = "https://api.openai.com";
        chatgptConfig->_temperature = config.temperature;
        chatgptConfig->_max_tokens = config.max_tokens;

        // gemini-2.5-flash
        auto geminiConfig = std::make_shared<ai_chat_sdk::APIConfig>();
        geminiConfig->_modelName = "gemini-2.5-flash";
        geminiConfig->_apiKey = config._geminiAPIKey;
        geminiConfig->_endpoint = "https://generativelanguage.googleapis.com";
        geminiConfig->_temperature = config.temperature;
        geminiConfig->_max_tokens = config.max_tokens;

        // ollama-deepseek-r1:1.5b
        auto ollamaConfig = std::make_shared<ai_chat_sdk::OllamaConfig>();
        ollamaConfig->_modelName = config._ollamaModelName;
        ollamaConfig->_modelDesc = config._ollamaModelDesc;
        ollamaConfig->_endpoint = config._ollamaEndpoint;
        ollamaConfig->_temperature = config.temperature;
        ollamaConfig->_max_tokens = config.max_tokens;

        std::vector<std::shared_ptr<ai_chat_sdk::Config>> configs = {
            deepseekConfig, chatgptConfig, geminiConfig, ollamaConfig
        };

        _chatSDK = std::make_shared<ai_chat_sdk::ChatSDK>();
        if(!_chatSDK->initModels(configs))
        {
            ERR("Failed to initialize models");
            return;
        }

        // 创建http服务器
        _chatServer = std::make_unique<httplib::Server>();
        if(nullptr == _chatServer)
        {
            ERR("Failed to create http server");
            return;
        }
    }

    bool ChatServer::start()
    {
        if(_isRunning.load())
        {
            ERR("Server is already running");
            return false;
        }

        if(nullptr == _chatServer)
        {
            ERR("Server is not initialized");
            return false;
        }

        // 设置HTTP路由规则
        setHttpRoutes();

        // 设置静态资源路径
        // 前端页面相关的静态资源, 如html, css, js等, 放在www目录下
        std::string staticFilesDir = getStaticFilesDir();
        if(staticFilesDir.empty())
        {
            ERR("Static files directory not found");
            return false;
        }
        if(!_chatServer->set_mount_point("/", staticFilesDir))
        {
            ERR("Failed to mount static files directory: {}", staticFilesDir);
            return false;
        }
        INF("Static files directory mounted: {}", staticFilesDir);

        if(!_chatServer->bind_to_port(_config._host.c_str(), _config._port))
        {
            ERR("Failed to bind server on {}:{}", _config._host, _config._port);
            return false;
        }

        _isRunning.store(true);

        // 为了让服务器不卡主线程, 需要使用一个单独的线程来处理请求
        std::thread serverThread([this]() {
            INF("Server started on {}:{}", _config._host, _config._port);
            if(!_chatServer->listen_after_bind() && _isRunning.load())
            {
                ERR("Server listen failed on {}:{}", _config._host, _config._port);
            }
            _isRunning.store(false);
            INF("Server stopped");
        });
        serverThread.detach();
        INF("Server start success");
        return true;
    }

    bool ChatServer::stop()
    {
        if(!_isRunning.load())
        {
            ERR("Server is not running");
            return false;
        }

        if(nullptr != _chatServer)
        {
            _chatServer->stop();
        }

        _isRunning.store(false);
        INF("Server stop success");
        return true;
    }

    bool ChatServer::isRunning() const
    {
        return _isRunning.load();
    }

    // 构造响应
    std::string ChatServer::buildResponse(const std::string& message, bool success, const Json::Value& data)
    {
        Json::Value responseJson;
        responseJson["success"] = success;
        responseJson["message"] = message;
        if(!data.empty())
        {
            responseJson["data"] = data;
        }
        // 序列化
        Json::FastWriter writer;
        return writer.write(responseJson);
    }


    // 处理创建会话请求
    void ChatServer::handleCreateSession(const httplib::Request& req, httplib::Response& res)
    {
        // 获取请求参数, 请求参数在请求体中
        // 通过反序列化拿到请求体的json格式
        Json::Value requestBody;
        Json::Reader reader;
        if(!reader.parse(req.body, requestBody))
        {
            std::string responseBodyStr = buildResponse("parse request body failed, json format error", false);
            res.status = 400;
            res.set_content(responseBodyStr, "application/json");
            return;
        }

        // 获取请求参数, 如果没有则使用默认值
        std::string modelName = requestBody.get("model", "deepseek-v4-pro").asString();
        // 创建会话
        std::string sessionId = _chatSDK->createSession(modelName);
        if(sessionId.empty())
        {
            std::string responseBodyStr = buildResponse("create session failed", false);
            res.status = 500;
            res.set_content(responseBodyStr, "application/json");
            return;
        }

        // 构建响应体
        Json::Value dataJson;
        dataJson["session_id"] = sessionId;
        dataJson["model"] = modelName;

        std::string responseBodyStr = buildResponse("create session success", true, dataJson);
        res.status = 200;
        res.set_content(responseBodyStr, "application/json");
    }

    // 处理获取会话列表请求
    void ChatServer::handleGetSessionList(const httplib::Request& req, httplib::Response& res)
    {
        // 获取会话列表
        std::vector<std::string> sessionList = _chatSDK->getSessionList();
        // 构建响应体
        Json::Value dataArray;
        for(const auto& sessionId : sessionList)
        {
            auto session = _chatSDK->getSession(sessionId);
            if(nullptr == session)
            {
                continue;
            }
            Json::Value sessionJson;
            sessionJson["id"] = sessionId;
            sessionJson["model"] = session->_modelName;
            sessionJson["created_at"] = static_cast<int64_t>(session->_createAt);
            sessionJson["updated_at"] = static_cast<int64_t>(session->_updateAt);
            sessionJson["message_count"] = session->_messages.size();
            if(!session->_messages.empty())
            {
                sessionJson["first_user_message"] = session->_messages.front()._content;
            }
            else
            {
                sessionJson["first_user_message"] = "";
            }
            dataArray.append(sessionJson);
        }
        std::string responseBodyStr = buildResponse("get session list success", true, dataArray);
        res.status = 200;
        res.set_content(responseBodyStr, "application/json");
    }

    // 处理获取模型列表请求
    void ChatServer::handleGetModelList(const httplib::Request& req, httplib::Response& res)
    {
        // 获取模型列表
        std::vector<ai_chat_sdk::ModelInfo> modelList = _chatSDK->getAvailableModels();
        // 构建响应体
        Json::Value dataArray;
        for(const auto& model : modelList)
        {
            Json::Value modelJson;
            modelJson["name"] = model._modelName;
            modelJson["desc"] = model._modelDesc;
            dataArray.append(modelJson);
        }
        std::string responseBodyStr = buildResponse("get model list success", true, dataArray);
        res.status = 200;
        res.set_content(responseBodyStr, "application/json");
    }

    // 处理删除会话请求
    void ChatServer::handleDeleteSession(const httplib::Request& req, httplib::Response& res)
    {
        // 获取会话id, 会话id在请求路径中
        std::string sessionId = req.matches[1];
        // 删除会话
        bool result = _chatSDK->deleteSession(sessionId);
        if(!result)
        {
            std::string responseBodyStr = buildResponse("delete session failed", false);
            res.status = 500;
            res.set_content(responseBodyStr, "application/json");
            return;
        }

        // 构建响应体
        std::string responseBodyStr = buildResponse("delete session success", true);
        res.status = 200;
        res.set_content(responseBodyStr, "application/json");
    }

    // 处理获取历史消息请求
    void ChatServer::handleGetHistoryMessages(const httplib::Request& req, httplib::Response& res)
    {
        // 获取会话id
        std::string sessionId = req.matches[1];
        // 获取会话
        auto session = _chatSDK->getSession(sessionId);
        if(nullptr == session)
        {
            std::string responseBodyStr = buildResponse("session not found", false);
            res.status = 404;
            res.set_content(responseBodyStr, "application/json");
            return;
        }

        // 构建响应体
        Json::Value dataArray;
        for(const auto& message : session->_messages)
        {
            Json::Value messageJson;
            messageJson["id"] = message._messageId;
            messageJson["role"] = message._role;
            messageJson["content"] = message._content;
            messageJson["timestamp"] = static_cast<int64_t>(message._timestamp);
            dataArray.append(messageJson);
        }
        std::string responseBodyStr = buildResponse("get history messages success", true, dataArray);
        res.status = 200;
        res.set_content(responseBodyStr, "application/json");
    }

    // 处理发送消息请求 - 全量返回
    void ChatServer::handleSendMessage(const httplib::Request& req, httplib::Response& res)
    {
        // 获取请求参数
        // 通过反序列化拿到请求体的json格式
        Json::Value requestBody;
        Json::Reader reader;
        if(!reader.parse(req.body, requestBody))
        {
            std::string responseBodyStr = buildResponse("parse request body failed, json format error", false);
            res.status = 400;
            res.set_content(responseBodyStr, "application/json");
            return;
        }

        // 获取请求参数
        std::string sessionId = requestBody["session_id"].asString();
        std::string message = requestBody["message"].asString();
        if(sessionId.empty() || message.empty())
        {
            std::string responseBodyStr = buildResponse("session id or message is empty", false);
            res.status = 400;
            res.set_content(responseBodyStr, "application/json");
            return;
        }
        
        // 发送消息
        std::string assistantMessage = _chatSDK->sendMessage(sessionId, message);
        if(assistantMessage.empty())
        {
            std::string responseBodyStr = buildResponse("send message failed", false);
            res.status = 500;
            res.set_content(responseBodyStr, "application/json");
            return;
        }

        // 构建响应体
        Json::Value dataJson;
        dataJson["session_id"] = sessionId;
        dataJson["response"] = assistantMessage;
        std::string responseBodyStr = buildResponse("send message success", true, dataJson);
        res.status = 200;
        res.set_content(responseBodyStr, "application/json");
    }

    // 处理发送消息请求 - 增量返回
    void ChatServer::handleSendMessageStream(const httplib::Request& req, httplib::Response& res)
    {
        // 获取请求参数
        Json::Value requestBody;
        Json::Reader reader;
        if(!reader.parse(req.body, requestBody))
        {
            std::string responseBodyStr = buildResponse("parse request body failed, json format error", false);
            res.status = 400;
            res.set_content(responseBodyStr, "application/json");
            return;
        }

        // 获取请求参数
        std::string sessionId = requestBody["session_id"].asString();
        std::string message = requestBody["message"].asString();
        if(sessionId.empty() || message.empty())
        {
            std::string responseBodyStr = buildResponse("session id or message is empty", false);
            res.status = 400;
            res.set_content(responseBodyStr, "application/json");
            return;
        }

        // 准备流式响应
        res.status = 200;
        res.set_header("cache-control", "no-cache");  // 不适用缓存, 服务器立即将响应数据发送给客户端
        res.set_header("connection", "keep-alive");   // 保持连接, 服务器可以持续发送数据给客户端

        // 告诉服务器使用流式响应, 而不是一次性返回所有数据
        res.set_chunked_content_provider("text/event-stream", [this, sessionId, message](size_t offset, httplib::DataSink& sink) {
            bool streamFinished = false;
            // 设置回调函数, 处理模型返回的增量数据
            auto writeChunk = [&](const std::string& chunk, bool isLast) {
                // 将chunk转化为SSE数据格式
                // valueToQuotedString: 对chunk进行Json格式化, 目的时防止chunk中包含换行符等特殊字符, 导致SSE数据格式化失败
                std::string sseData= "data: " + Json::valueToQuotedString(chunk.c_str()) + "\n\n";
                // 需要把模型返回的增量数据发送给客户端
                // DataSink用于将数据写入到响应流, 即立即发送给客户端
                sink.write(sseData.c_str(), sseData.size());

                if(isLast)
                {
                    streamFinished = true;
                    std::string doneData = "data: [DONE]\n\n";
                    sink.write(doneData.c_str(), doneData.size());
                    sink.done();  // 表示流式响应结束
                }
            };

            // 先给客户端发送一个空的数据, 避免用户长时间等待
            writeChunk("", false);
            // 发送消息
            _chatSDK->sendMessageStream(sessionId, message, writeChunk);
            // 没有正常结束流时主动发送 error 并 sink.done()，避免客户端一直挂住
            if(!streamFinished)
            {
                std::string errorData = "event: error\ndata: \"send message failed\"\n\n";
                sink.write(errorData.c_str(), errorData.size());
                sink.done();
            }
            return true;  // 后续会继续调用这个回调函数, 直到流式响应结束
        });
    }

    // 设置HTTP路由规则
    void ChatServer::setHttpRoutes()
    {
        _chatServer->Post(R"(/api/session)", [this](const httplib::Request& req, httplib::Response& res) {
            handleCreateSession(req, res);
        });
        _chatServer->Get(R"(/api/sessions)", [this](const httplib::Request& req, httplib::Response& res) {
            handleGetSessionList(req, res);
        });
        _chatServer->Get(R"(/api/models)", [this](const httplib::Request& req, httplib::Response& res) {
            handleGetModelList(req, res);
        });
        _chatServer->Delete(R"(/api/session/([^/]+))", [this](const httplib::Request& req, httplib::Response& res) {
            handleDeleteSession(req, res);
        });
        _chatServer->Get(R"(/api/session/([^/]+)/history)", [this](const httplib::Request& req, httplib::Response& res) {
            handleGetHistoryMessages(req, res);
        });
        _chatServer->Post(R"(/api/message)", [this](const httplib::Request& req, httplib::Response& res) {
            handleSendMessage(req, res);
        });
        _chatServer->Post(R"(/api/message/async)", [this](const httplib::Request& req, httplib::Response& res) {
            handleSendMessageStream(req, res);
        });
    }
}