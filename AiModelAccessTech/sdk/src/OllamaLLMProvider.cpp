#include "../include/OllamaLLMProvider.h"
#include "../include/util/mylog.h"
#include <jsoncpp/json/json.h>
#include <httplib.h>

namespace ai_chat_sdk
{
    bool OllamaLLMProvider::initModel(const std::map<std::string, std::string> &modelConfig)
    {
        if(modelConfig.find("modelName") == modelConfig.end())
        {
            ERR("modelName not found in modelConfig");
            return false;
        }
        _ollamaModelName = modelConfig.at("modelName");
        if(modelConfig.find("modelDesc") == modelConfig.end())
        {
            ERR("modelDesc not found in modelConfig");
            return false;
        }
        _ollamaModelDesc = modelConfig.at("modelDesc");
        if(modelConfig.find("endpoint") == modelConfig.end())
        {
            ERR("endpoint not found in modelConfig");
            return false;
        }
        _endpoint = modelConfig.at("endpoint");

        _isAvailable = true;
        INF("OllamaLLMProvider initModel success, modelName: {}, modelDesc: {}", _ollamaModelName, _ollamaModelDesc);
        return true;
    }

    std::string OllamaLLMProvider::getModelName() const
    {
        return _ollamaModelName;
    }

    std::string OllamaLLMProvider::getModelDesc() const
    {
        return _ollamaModelDesc;
    }

    bool OllamaLLMProvider::isAvailable() const
    {
        return _isAvailable;
    }

    std::string OllamaLLMProvider::sendMessage(const std::vector<Message> &messages, const std::map<std::string, std::string> &requestParam)
    {
        // 检测模型是否有效
        if (!_isAvailable)
        {
            ERR("model is not available");
            return "";
        }

        // 构建请求参数
        double temperature = 0.7;
        int num_ctx = 2048;
        // 如果用户没有提供具体的参数, 则使用默认值
        if (requestParam.find("temperature") != requestParam.end())
        {
            temperature = std::stod(requestParam.at("temperature"));
        }
        if (requestParam.find("num_ctx") != requestParam.end())
        {
            num_ctx = std::stoi(requestParam.at("num_ctx"));
        }
        Json::Value options;
        options["temperature"] = temperature;
        options["num_ctx"] = num_ctx;

        // 构造历史消息列表
        Json::Value messageArray;
        for (const auto &message : messages)
        {
            Json::Value messageObj;
            messageObj["role"] = message._role;
            messageObj["content"] = message._content;
            messageArray.append(messageObj);
        }

        // 构造请求体
        Json::Value requestBody;
        requestBody["model"] = getModelName();
        requestBody["messages"] = messageArray;
        requestBody["options"] = options;
        requestBody["stream"] = false;

        // 序列化
        Json::FastWriter fastWriter;
        std::string requestBodyStr = fastWriter.write(requestBody);
        INF("requestBodyStr: {}", requestBodyStr);

        // 使用cpp-httplib构造http客户端
        httplib::Client client(_endpoint);
        client.set_default_headers({
            {"Content-Type", "application/json"},
        });
        client.set_connection_timeout(30);
        client.set_read_timeout(60);

        // 发送请求
        auto response = client.Post("/api/chat", requestBodyStr, "application/json");
        if(!response)
        {
            ERR("sendMessage failed, response is null");
            return "";
        }
        if (response->status != 200)
        {
            ERR("sendMessage failed, status: {}, response: {}", response->status, response->body);
            return "";
        }
        INF("sendMessage success, status: {}, response: {}", response->status, response->body);

        // 解析响应
        Json::Value responseBody;
        Json::Reader reader;
        if (!reader.parse(response->body, responseBody))
        {
            ERR("parse response failed, response: {}", response->body);
            return "";
        }

        // 提取响应内容
        if(responseBody.isMember("message") 
        && responseBody["message"].isObject()
        && responseBody["message"].isMember("content")
        && responseBody["message"]["content"].isString())
        {
            auto replyContent = responseBody["message"]["content"].asString();
            if(!replyContent.empty())
            {
                INF("content: {}", replyContent);
                return replyContent;
            }
        }
        ERR("extract response content failed, response: {}", response->body);
        return "";
    }

    std::string OllamaLLMProvider::sendMessageStream(const std::vector<Message> &messages, const std::map<std::string, std::string> &requestParam, std::function<void(const std::string &, bool)> callback)
    {
        // 检测模型是否有效
        if (!_isAvailable)
        {
            ERR("model is not available");
            return "";
        }

        // 构建请求参数
        double temperature = 0.7;
        int num_ctx = 2048;
        if (requestParam.find("temperature") != requestParam.end())
        {
            temperature = std::stod(requestParam.at("temperature"));
        }
        if (requestParam.find("num_ctx") != requestParam.end())
        {
            num_ctx = std::stoi(requestParam.at("num_ctx"));
        }
        Json::Value options;
        options["temperature"] = temperature;
        options["num_ctx"] = num_ctx;

        // 构造历史消息列表
        Json::Value messageArray;
        for (const auto &message : messages)
        {
            Json::Value messageObj;
            messageObj["role"] = message._role;
            messageObj["content"] = message._content;
            messageArray.append(messageObj);
        }

        // 构造请求体
        Json::Value requestBody;
        requestBody["model"] = getModelName();
        requestBody["messages"] = messageArray;
        requestBody["options"] = options;
        requestBody["stream"] = true;

        // 序列化
        Json::FastWriter fastWriter;
        std::string requestBodyStr = fastWriter.write(requestBody);
        INF("requestBodyStr: {}", requestBodyStr);

        // 使用cpp-httplib发送请求
        httplib::Client client(_endpoint);
        client.set_connection_timeout(30);
        client.set_read_timeout(60); 
        
        // 流式处理变量
        std::string buffer;           // 缓冲区, 用于存储响应数据
        bool gotError = false;        // 标记是否发生错误
        std::string errorMessage;     // 错误描述
        bool streamFinished = false;  // 标记流式响应是否结束
        std::string fullResponse;     // 累计完整的响应内容

        // 设置请求头
        httplib::Headers headers = {
            {"Content-Type", "application/json"},
            {"Accept", "text/event-stream"}, 
        };

        // 创建请求对象
        httplib::Request request;
        request.method = "POST";
        request.path = "/api/chat";
        request.headers = headers;
        request.body = requestBodyStr;

        // 设置响应处理器
        request.response_handler = [&](const httplib::Response &res) {
            if(res.status != 200)
            {
                gotError = true;
                errorMessage = "HTTP status code: " + std::to_string(res.status);
                return false;
            }
            return true;
        };
        
        // 设置数据接收处理器
        request.content_receiver = [&](const char *data, size_t length, size_t offset, size_t total_length) {
            // 验证响应头是否出错, 如果出错, 就不需要继续处理数据
            if(gotError)
            {
                return false;
            }
            // 追加数据到缓冲区
            buffer.append(data, length);
            INF("buffer: {}", buffer);

            // 处理所有的流式响应数据块
            // 此处接受到的数据块并不是模型真实返回的SSE数据格式, 而是经过Ollama处理之后的数据
            while(true)
            {
                // 数据经处理之后, 每个数据块以\n结尾
                auto pos = buffer.find("\n");
                if(pos == std::string::npos)
                {
                    break;
                }
                std::string chunk = buffer.substr(0, pos);
                buffer = buffer.substr(pos + 1);
                if(chunk.empty() || chunk[0] == ':')
                {
                    continue;
                }
                
                // 反序列化模型返回的有效数据
                Json::Value responseBody;
                Json::Reader reader;
                if(!reader.parse(chunk, responseBody))
                {
                    ERR("parse model data failed, modelData: {}", chunk);
                    return false;
                }

                // 提取响应内容
                if(responseBody.isMember("message")
                && responseBody["message"].isObject()
                && responseBody["message"].isMember("content"))
                {
                    std::string replyContent = responseBody["message"]["content"].asString();
                    fullResponse += replyContent;
                    callback(replyContent, false);
                }
                else
                {
                    WRN("model data is not valid, modelData: {}", chunk);
                }

                // 检查是否结束
                if(responseBody["done"].asBool()) 
                {
                    streamFinished = true;
                    // 通知调用者流结束
                    callback("", true);
                    return true;
                }
            }
            return true;
        };

        auto response = client.send(request);
        if(!response)
        {
            // httplib::Result::error() 返回 enum class httplib::Error, 需要先转字符串再交给 fmt
            ERR("send request failed, error: {}", httplib::to_string(response.error()));
            return "";
        }
        if(gotError)
        {
            ERR("stream request failed: {}", errorMessage);
            return "";
        }
        if(!streamFinished)
        {
            callback("", true);
        }
        return fullResponse;
    }
}