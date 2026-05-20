#include "../include/ChatGPTProvider.h"
#include "../include/util/mylog.h"
#include <jsoncpp/json/json.h>
#include <httplib.h>

namespace ai_chat_sdk
{
    // 初始化模型
    bool ChatGPTProvider::initModel(const std::map<std::string, std::string> &modelConfig)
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
        INF("ChatGPTProvider initModel success, endpoint: {}", _endpoint);
        return true;
    }

    // 检测模型是否有效
    bool ChatGPTProvider::isAvailable() const
    {
        return _isAvailable;
    }

    // 获取模型名称
    std::string ChatGPTProvider::getModelName() const
    {
        return "gpt-4o-mini";
    }

    // 获取模型描述
    std::string ChatGPTProvider::getModelDesc() const
    {
        return "gpt-4o-mini is a powerful AI model that can help you with your questions and tasks.";
    }

    // 发送消息 - 全量返回
    std::string ChatGPTProvider::sendMessage(const std::vector<Message> &messages, const std::map<std::string, std::string> &requestParam)
    {
        // 检测模型是否有效
        if (!_isAvailable)
        {
            ERR("model is not available");
            return "";
        }

        // 构建请求参数
        double temperature = 0.7;
        int max_output_tokens = 2048;
        // 如果用户没有提供具体的参数, 则使用默认值
        if (requestParam.find("temperature") != requestParam.end())
        {
            temperature = std::stod(requestParam.at("temperature"));
        }
        if (requestParam.find("max_output_tokens") != requestParam.end())
        {
            max_output_tokens = std::stoi(requestParam.at("max_output_tokens"));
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
        requestBody["input"] = messageArray;
        requestBody["temperature"] = temperature;
        requestBody["max_output_tokens"] = max_output_tokens;

        // 序列化请求体
        Json::FastWriter fastWriter;
        std::string requestBodyStr = fastWriter.write(requestBody);
        INF("requestBodyStr: {}", requestBodyStr);

        // 发送请求
        httplib::Client client(_endpoint);
        httplib::Headers headers = {
            {"Authorization", "Bearer " + _apiKey},
        };
        client.set_connection_timeout(30);
        client.set_read_timeout(60);
        client.set_proxy("127.0.0.1", 7897);

        auto response = client.Post("/v1/responses", headers, requestBodyStr, "application/json");
        // 解析响应
        if(!response)
        {
            ERR("sendMessage failed, response is null");
            return "";
        }
        if (response->status != 200)
        {
            ERR("send message failed, status: {}, response: {}", response->status, response->body);
            return "";
        }

        // 解析响应
        Json::Value responseBody;
        Json::Reader reader;
        if (!reader.parse(response->body, responseBody))
        {
            ERR("parse response failed, response: {}", response->body);
            return "";
        }

        // 提取响应内容
        if(responseBody.isMember("output") 
        && responseBody["output"].isArray() 
        && responseBody["output"].size() > 0
        && responseBody["output"][0].isMember("content")
        && responseBody["output"][0]["content"].isArray()
        && responseBody["output"][0]["content"].size() > 0
        && responseBody["output"][0]["content"][0].isMember("text"))
        {
            return responseBody["output"][0]["content"][0]["text"].asString();
        }

        ERR("parse response failed, response: {}", response->body);
        return "";
    }

    // 发送消息 - 增量返回 - 流式响应
    std::string ChatGPTProvider::sendMessageStream(const std::vector<Message> &messages, const std::map<std::string, std::string> &requestParam, std::function<void(const std::string &, bool)> callback)
    {
        // 检测模型是否有效
        if (!_isAvailable)
        {
            ERR("model is not available");
            return "";
        }

        // 构建请求参数
        double temperature = 0.7;
        int max_output_tokens = 2048;
        // 如果用户没有提供具体的参数, 则使用默认值
        if (requestParam.find("temperature") != requestParam.end())
        {
            temperature = std::stod(requestParam.at("temperature"));
        }
        if (requestParam.find("max_output_tokens") != requestParam.end())
        {
            max_output_tokens = std::stoi(requestParam.at("max_output_tokens"));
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
        requestBody["input"] = messageArray;
        requestBody["temperature"] = temperature;
        requestBody["max_output_tokens"] = max_output_tokens;
        requestBody["stream"] = true;

        // 序列化请求体
        Json::FastWriter fastWriter;
        std::string requestBodyStr = fastWriter.write(requestBody);
        INF("requestBodyStr: {}", requestBodyStr);

        // 使用cpp-httplib发送请求
        httplib::Client client(_endpoint);
        client.set_connection_timeout(30);
        client.set_read_timeout(60);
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
        request.path = "/v1/responses";
        request.body = requestBodyStr;
        request.headers = headers;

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
            if(gotError)
            {
                return false;
            }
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
                std::string event = buffer.substr(0, pos);
                buffer = buffer.substr(pos + sepLen);

                // 解析事件类型和具体数据
                std::istringstream eventStream(event);
                std::string eventType;
                std::string eventData;
                std::string line;
                while(std::getline(eventStream, line))
                {
                    if(line.empty())
                    {
                        continue;
                    }
                    if(line.compare(0, 6, "event:") == 0)
                    {
                        eventType = line.substr(7);
                        eventType = eventType.substr(0, eventType.find(" "));
                    }
                    else if(line.compare(0, 5, "data:") == 0)
                    {
                        eventData = line.substr(6);
                    }
                }

                Json::Value chunk;
                Json::Reader reader;
                if(!reader.parse(eventData, chunk))
                {
                    ERR("parse event data failed, eventData: {}", eventData);
                    continue;
                }
                if(eventType == "response.output_text.delta")
                {
                    if(chunk.isMember("delta") && chunk["delta"].isString())
                    {
                        std::string delta = chunk["delta"].asString();
                        fullResponse += delta;
                        callback(delta, false);
                    }
        
                }
                else if(eventType == "response.output_item.done")
                {
                    if(chunk.isMember("item") 
                    && chunk["item"].isObject()
                    && chunk["item"].size() > 0
                    && chunk["item"].isMember("content")
                    && chunk["item"]["content"].isArray()
                    && chunk["item"]["content"].size() > 0
                    && chunk["item"]["content"][0].isMember("text")
                    && chunk["item"]["content"][0]["text"].isString())
                    {
                        std::string text = chunk["item"]["content"][0]["text"].asString();
                        if(fullResponse.empty())
                        {
                            fullResponse = text;
                        }
                    }
                }
                else if(eventType == "response.completed")
                {
                    streamFinished = true;
                    callback("", true);
                }
            }
            return true;
        };

        // 发送请求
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
            // 服务器未发送 response.completed 时兜底通知一次, 避免调用方挂死
            callback("", true);
        }
        return fullResponse;
    }
} // namespace ai_chat_sdk