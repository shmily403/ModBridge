#include "../include/GeminiProvider.h"
#include "../include/util/mylog.h"
#include <jsoncpp/json/json.h>
#include <httplib.h>

namespace ai_chat_sdk
{
    // 初始化模型
    bool GeminiProvider::initModel(const std::map<std::string, std::string> &modelConfig)
    {
        auto apiKey_iter = modelConfig.find("apiKey");
        if (apiKey_iter == modelConfig.end())
        {
            ERR("apiKey not found in modelConfig");
            return false;
        }
        _apiKey = apiKey_iter->second;

        // 初始化Base URL
        auto endpoint_iter = modelConfig.find("endpoint");
        if (endpoint_iter == modelConfig.end())
        {
            ERR("endpoint not found in modelConfig");
            return false;
        }
        _endpoint = endpoint_iter->second;

        _isAvailable = true;
        INF("GeminiProvider initModel success, endpoint: {}", _endpoint);
        return true;
    }

    // 检测模型是否有效
    bool GeminiProvider::isAvailable() const
    {
        return _isAvailable;
    }

    // 获取模型名称
    std::string GeminiProvider::getModelName() const
    {
        return "gemini-2.5-flash";
    }

    // 获取模型描述
    std::string GeminiProvider::getModelDesc() const
    {
        return "gemini-2.5-flash is a powerful AI model that can help you with your questions and tasks.";
    }

    // 发送消息 - 全量返回
    std::string GeminiProvider::sendMessage(const std::vector<Message> &messages, const std::map<std::string, std::string> &requestParam)
    {
        // 检测模型是否有效
        if (!_isAvailable)
        {
            ERR("model is not available");
            return "";
        }

        // 构建请求参数
        double temperature = 0.7;
        int max_tokens = 2048;
        // 如果用户没有提供具体的参数, 则使用默认值
        if (requestParam.find("temperature") != requestParam.end())
        {
            temperature = std::stod(requestParam.at("temperature"));
        }
        if (requestParam.find("max_tokens") != requestParam.end())
        {
            max_tokens = std::stoi(requestParam.at("max_tokens"));
        }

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
        requestBody["temperature"] = temperature;
        requestBody["max_tokens"] = max_tokens;

        // 序列化
        Json::FastWriter fastWriter;
        std::string requestBodyStr = fastWriter.write(requestBody);
        INF("requestBodyStr: {}", requestBodyStr);

        // 使用cpp-httplib构造http客户端
        httplib::Client client(_endpoint);
        client.set_default_headers({
            {"Authorization", "Bearer " + _apiKey},
            {"Content-Type", "application/json"},
        });
        client.set_connection_timeout(30);
        client.set_read_timeout(60);
        client.set_proxy("127.0.0.1", 7897);

        // 发送请求
        auto response = client.Post("/v1beta/openai/chat/completions", requestBodyStr, "application/json");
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

        // 解析响应
        Json::Value responseBody;
        Json::Reader reader;
        if (!reader.parse(response->body, responseBody))
        {
            ERR("parse response body failed, response: {}", response->body);
            return "";
        }

        // 提取响应内容
        if(responseBody.isMember("choices") 
        && responseBody["choices"].isArray() 
        && responseBody["choices"].size() > 0
        && responseBody["choices"][0].isMember("message")
        && responseBody["choices"][0]["message"].isMember("content"))
        {
            auto replyContent = responseBody["choices"][0]["message"]["content"].asString();
            INF("content: {}", replyContent);
            return replyContent;
        }
        ERR("extract reply content failed, responseBody: {}", responseBody.toStyledString());
        return "";
    }
    // 发送消息 - 增量返回 - 流式相应
    std::string GeminiProvider::sendMessageStream(const std::vector<Message> &messages,
                           const std::map<std::string, std::string> &requestParam,
                           std::function<void(const std::string &, bool)> callback)
    {
        // 检测模型是否有效
        if (!_isAvailable)
        {
            ERR("model is not available");
            return "";
        }

        // 构建请求参数
        double temperature = 0.7;
        int max_tokens = 2048;
        if (requestParam.find("temperature") != requestParam.end())
        {
            temperature = std::stod(requestParam.at("temperature"));
        }
        if (requestParam.find("max_tokens") != requestParam.end())
        {
            max_tokens = std::stoi(requestParam.at("max_tokens"));
        }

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
        requestBody["temperature"] = temperature;
        requestBody["max_tokens"] = max_tokens;
        requestBody["stream"] = true;

        // 序列化
        Json::FastWriter fastWriter;
        std::string requestBodyStr = fastWriter.write(requestBody);
        INF("requestBodyStr: {}", requestBodyStr);

        // 使用cpp-httplib发送请求
        httplib::Client client(_endpoint);
        client.set_connection_timeout(30);
        client.set_read_timeout(60);  // 流式响应需要更长的时间
        client.set_proxy("127.0.0.1", 7897);
        
        // 流式处理变量
        std::string buffer;           // 缓冲区, 用于存储响应数据
        bool gotError = false;        // 标记是否发生错误
        std::string errorMessage;     // 错误描述
        bool streamFinished = false;  // 标记流式响应是否结束
        std::string fullResponse;     // 累计完整的响应内容

        // 设置请求头
        httplib::Headers headers = {
            {"Authorization", "Bearer " + _apiKey},
            {"Content-Type", "application/json"},
            {"Accept", "text/event-stream"},  // 流式响应需要设置Accept为text/event-stream
        };

        // 创建请求对象
        httplib::Request request;
        request.method = "POST";
        request.path = "/v1beta/openai/chat/completions";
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

            // 处理所有的流式响应数据块, 数据块之间以 \n\n (或 \r\n\r\n) 分割
            while(true)
            {
                size_t pos = std::string::npos;
                size_t sepLen = 0;
                size_t p1 = buffer.find("\r\n\r\n");
                size_t p2 = buffer.find("\n\n");
                // 优先使用 \r\n\r\n 分割, 如果 \r\n\r\n 不存在, 则使用 \n\n 分割
                if(p1 != std::string::npos && (p2 == std::string::npos || p1 <= p2))
                {
                    pos = p1;
                    sepLen = 4;
                }
                else if(p2 != std::string::npos)
                {
                    pos = p2;
                    sepLen = 2;
                }
                if(pos == std::string::npos)
                {
                    break;
                }
                std::string chunk = buffer.substr(0, pos);
                buffer = buffer.substr(pos + sepLen);

                // 以 ':' 开头的是 SSE 注释 / keep-alive 行, 跳过
                if(chunk.empty() || chunk[0] == ':')
                {
                    continue;
                }
                // 获取模型返回的有效数据
                if(chunk.compare(0, 6, "data: ") == 0)
                {
                    std::string modelData = chunk.substr(6);
                    if(modelData == "[DONE]")
                    {
                        streamFinished = true;
                        // 通知调用者流结束
                        callback("", true);
                        return true;
                    }
                    // 反序列化模型返回的有效数据
                    Json::Value responseBody;
                    Json::Reader reader;
                    if(!reader.parse(modelData, responseBody))
                    {
                        ERR("parse model data failed, modelData: {}", modelData);
                        return false;
                    }
                    // 提取响应内容
                    if(responseBody.isMember("choices") 
                    && responseBody["choices"].isArray() 
                    && responseBody["choices"].size() > 0
                    && responseBody["choices"][0].isMember("delta")
                    && responseBody["choices"][0]["delta"].isMember("content"))
                    {
                        auto replyContent = responseBody["choices"][0]["delta"]["content"].asString();
                        fullResponse += replyContent;
                        // 将本次解析出的模型返回的增量数据转给用户
                        callback(replyContent, false);
                    }
                    else
                    {
                        WRN("model data is not valid, modelData: {}", modelData);
                    }
                }
            }
            return true;
        };

        // 发送请求
        // send 函数默认是阻塞的, 会等待响应完成, 适合小文件的处理或者简单 API 请求
        // 设置 request.content_receiver 后, 响应体不再等全部接收完再放进 response->body, 而是边接收边调用这个回调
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
            // 服务器未发送 [DONE] 时兜底通知一次, 避免调用方挂死
            callback("", true);
        }
        return fullResponse;
    }
}