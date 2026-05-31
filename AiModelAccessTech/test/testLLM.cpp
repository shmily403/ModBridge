#include <gtest/gtest.h>
#include <spdlog/common.h>
#include <cstdlib>
#include <memory>
// #include "../sdk/include/DeepSeekProvider.h"
// #include "../sdk/include/ChatGPTProvider.h"
// #include "../sdk/include/GeminiProvider.h"
// #include "../sdk/include/OllamaLLMProvider.h"
// #include "../sdk/include/LLMManager.h"
#include "../sdk/include/util/mylog.h"
#include "../sdk/include/ChatSDK.h"

// TEST(DeepSeekProvider, TestLLM)
// {
//     auto provider = std::make_shared<ai_chat_sdk::DeepSeekProvider>();
//     ASSERT_TRUE(provider != nullptr);

//     const char *apiKeyEnv = std::getenv("deepseek_apikey");
//     ASSERT_NE(apiKeyEnv, nullptr) << "请先设置环境变量 deepseek_apikey";

//     std::map<std::string, std::string> modelParam;
//     // 与 DeepSeekProvider::initModel 中的键名一致
//     modelParam["apiKey"] = apiKeyEnv;
//     modelParam["endpoint"] = "https://api.deepseek.com";

//     ASSERT_TRUE(provider->initModel(modelParam));
//     ASSERT_TRUE(provider->isAvailable());

//     std::map<std::string, std::string> requestParam = 
//     {
//         {"temperature", "0.7"},
//         {"max_tokens", "2048"},
//     };
//     std::vector<ai_chat_sdk::Message> messages;
//     messages.push_back({"user", "你好, 你是谁?"});

//     // // 调用sendMessage
//     // std::string response = provider->sendMessage(messages, requestParam);
//     // std::cout << "\n--- 模型回复 ---\n"
//     //           << response << "\n----------------\n"
//     //           << std::flush;

//     auto writeChunk = [&](const std::string &chunk, bool isLast) {
//         INF("chunk: {}", chunk);
//         if(isLast)
//         {
//             INF("[DONE]");
//         }
//     };
//     std::string fullData = provider->sendMessageStream(messages, requestParam, writeChunk);
//     ASSERT_TRUE(fullData.size() > 0);
//     INF("fullData: {}", fullData);
// }

// TEST(ChatGPTProvider, TestLLM)
// {
//     auto provider = std::make_shared<ai_chat_sdk::ChatGPTProvider>();
//     ASSERT_TRUE(provider != nullptr);

//     const char *apiKeyEnv = std::getenv("chatgpt_apikey");
//     ASSERT_NE(apiKeyEnv, nullptr) << "请先设置环境变量 chatgpt_apikey";

//     std::map<std::string, std::string> modelParam;
//     // 与 ChatGPTProvider::initModel 中的键名一致
//     modelParam["apiKey"] = apiKeyEnv;
//     modelParam["endpoint"] = "https://api.openai.com";

//     ASSERT_TRUE(provider->initModel(modelParam));
//     ASSERT_TRUE(provider->isAvailable());

//     std::map<std::string, std::string> requestParam = 
//     {
//         {"temperature", "0.7"},
//         {"max_output_tokens", "1024"},
//     };
//     std::vector<ai_chat_sdk::Message> messages;
//     messages.push_back({"user", "你好"});

//     // // 调用sendMessage
//     // std::string response = provider->sendMessage(messages, requestParam);
//     // ASSERT_TRUE(response.size() > 0);
//     // std::cout << "\n--- 模型回复 ---\n"
//     //           << response << "\n----------------\n"
//     //           << std::flush;

    // auto writeChunk = [&](const std::string &chunk, bool isLast) {
    //     INF("chunk: {}", chunk);
    //     if(isLast)
    //     {
    //         INF("[DONE]");
    //     }
    // };
    // std::string fullData = provider->sendMessageStream(messages, requestParam, writeChunk);
    // ASSERT_TRUE(fullData.size() > 0);
    // INF("fullData: {}", fullData);
// }


// TEST(GeminiProvider, TestLLM)
// {
//     auto provider = std::make_shared<ai_chat_sdk::GeminiProvider>();
//     ASSERT_TRUE(provider != nullptr);

//     const char *apiKeyEnv = std::getenv("gemini_apikey");
//     ASSERT_NE(apiKeyEnv, nullptr) << "请先设置环境变量 gemini_apikey";

//     std::map<std::string, std::string> modelParam;
//     modelParam["apiKey"] = apiKeyEnv;
//     modelParam["endpoint"] = "https://generativelanguage.googleapis.com";

//     ASSERT_TRUE(provider->initModel(modelParam));
//     ASSERT_TRUE(provider->isAvailable());

//     std::map<std::string, std::string> requestParam = 
//     {
//         {"temperature", "0.7"},
//         {"max_tokens", "1024"},
//     };
//     std::vector<ai_chat_sdk::Message> messages;
//     messages.push_back({"user", "你好"});

//     // // 调用sendMessage
//     // std::string response = provider->sendMessage(messages, requestParam);
//     // ASSERT_TRUE(response.size() > 0);
//     // std::cout << "\n--- 模型回复 ---\n"
//     //           << response << "\n----------------\n"
//     //           << std::flush;

    // auto writeChunk = [&](const std::string &chunk, bool isLast) {
    //     INF("chunk: {}", chunk);
    //     if(isLast)
    //     {
    //         INF("[DONE]");
    //     }
    // };
    // std::string fullData = provider->sendMessageStream(messages, requestParam, writeChunk);
    // ASSERT_TRUE(fullData.size() > 0);
    // INF("fullData: {}", fullData);
// }

// TEST(OllamaLLMProvider, TestLLM)
// {
//     auto provider = std::make_shared<ai_chat_sdk::OllamaLLMProvider>();
//     ASSERT_TRUE(provider != nullptr);

//     std::map<std::string, std::string> modelParam;
//     modelParam["modelName"] = "deepseek-r1:1.5b";
//     modelParam["modelDesc"] = "deepseek is a large language model developed by DeepSeek company.";
//     modelParam["endpoint"] = "http://127.0.0.1:11434";

//     ASSERT_TRUE(provider->initModel(modelParam));
//     ASSERT_TRUE(provider->isAvailable());

//     std::map<std::string, std::string> requestParam = 
//     {
//         {"temperature", "0.7"},
//         {"num_ctx", "2048"},
//     };
//     std::vector<ai_chat_sdk::Message> messages;
//     messages.push_back({"user", "你好"});

//     // // 调用sendMessage
//     // std::string response = provider->sendMessage(messages, requestParam);
//     // ASSERT_TRUE(response.size() > 0);
//     // std::cout << "\n--- 模型回复 ---\n"
//     //           << response << "\n----------------\n"
//     //           << std::flush;

//     auto writeChunk = [&](const std::string &chunk, bool isLast) {
//         INF("chunk: {}", chunk);
//         if(isLast)
//         {
//             INF("[DONE]");
//         }
//     };
//     std::string fullData = provider->sendMessageStream(messages, requestParam, writeChunk);
//     ASSERT_TRUE(fullData.size() > 0);
//     INF("fullData: {}", fullData);
// }
//
// TEST(OllamaLLMProvider, TestLLM)
// {
//     auto manager = std::make_shared<ai_chat_sdk::LLMManager>();
//     auto provider = std::make_unique<ai_chat_sdk::OllamaLLMProvider>();
//     ASSERT_TRUE(manager != nullptr);
//     ASSERT_TRUE(provider != nullptr);

//     ASSERT_TRUE(manager->registerProvider("deepseek-r1:1.5b", std::move(provider)));
//     std::map<std::string, std::string> modelParam;
//     modelParam["modelName"] = "deepseek-r1:1.5b";
//     modelParam["modelDesc"] = "deepseek is a large language model developed by DeepSeek company.";
//     modelParam["endpoint"] = "http://127.0.0.1:11434";

//     ASSERT_TRUE(manager->initModel("deepseek-r1:1.5b", modelParam));
//     ASSERT_TRUE(manager->isModelAvailable("deepseek-r1:1.5b"));

//     std::map<std::string, std::string> requestParam = 
//     {
//         {"temperature", "0.7"},
//         {"num_ctx", "2048"},
//     };
//     std::vector<ai_chat_sdk::Message> messages;
//     messages.push_back({"user", "你好"});

//     // // 调用sendMessage
//     // std::string response = provider->sendMessage(messages, requestParam);
//     // ASSERT_TRUE(response.size() > 0);
//     // std::cout << "\n--- 模型回复 ---\n"
//     //           << response << "\n----------------\n"
//     //           << std::flush;

//     auto writeChunk = [&](const std::string &chunk, bool isLast) {
//         INF("chunk: {}", chunk);
//         if(isLast)
//         {
//             INF("[DONE]");
//         }
//     };
//     std::string fullData = manager->sendMessageStream("deepseek-r1:1.5b", messages, requestParam, writeChunk);
//     ASSERT_TRUE(fullData.size() > 0);
//     INF("fullData: {}", fullData);
// }

// 测试ChatSDK
TEST(ChatSDKTest, sendMessage)
{
    auto chatSDK = std::make_shared<ai_chat_sdk::ChatSDK>();
    ASSERT_TRUE(chatSDK != nullptr);
    
    // 配置支持的模型参数
    // deepseek-v4-pro
    auto deepseekConfig = std::make_shared<ai_chat_sdk::APIConfig>();
    ASSERT_TRUE(deepseekConfig != nullptr);
    deepseekConfig->_modelName = "deepseek-v4-pro";
    deepseekConfig->_apiKey = std::getenv("deepseek_apikey");
    ASSERT_FALSE(deepseekConfig->_apiKey.empty());
    deepseekConfig->_endpoint = "https://api.deepseek.com";
    deepseekConfig->_temperature = 0.7;
    deepseekConfig->_max_tokens = 2048;

    // chatgpt-4o-mini
    auto chatgptConfig = std::make_shared<ai_chat_sdk::APIConfig>();
    ASSERT_TRUE(chatgptConfig != nullptr);
    chatgptConfig->_modelName = "gpt-4o-mini";
    chatgptConfig->_apiKey = std::getenv("chatgpt_apikey");
    ASSERT_FALSE(chatgptConfig->_apiKey.empty());
    chatgptConfig->_endpoint = "https://api.openai.com";
    chatgptConfig->_temperature = 0.7;
    chatgptConfig->_max_tokens = 2048;

    // gemini-2.5-flash
    auto geminiConfig = std::make_shared<ai_chat_sdk::APIConfig>();
    ASSERT_TRUE(geminiConfig != nullptr);
    geminiConfig->_modelName = "gemini-2.5-flash";
    geminiConfig->_apiKey = std::getenv("gemini_apikey");
    ASSERT_FALSE(geminiConfig->_apiKey.empty());
    geminiConfig->_endpoint = "https://generativelanguage.googleapis.com";
    geminiConfig->_temperature = 0.7;
    geminiConfig->_max_tokens = 2048;

    // ollama-deepseek-r1:1.5b
    auto ollamaConfig = std::make_shared<ai_chat_sdk::OllamaConfig>();
    ASSERT_TRUE(ollamaConfig != nullptr);
    ollamaConfig->_modelName = "deepseek-r1:1.5b";
    ollamaConfig->_modelDesc = "deepseek is a large language model developed by DeepSeek company.";
    ollamaConfig->_endpoint = "http://127.0.0.1:11434";
    ollamaConfig->_temperature = 0.7;
    ollamaConfig->_max_tokens = 2048;
    
    std::vector<std::shared_ptr<ai_chat_sdk::Config>> configs = {
        deepseekConfig,
        chatgptConfig,
        geminiConfig,
        ollamaConfig
    };

    chatSDK->initModels(configs);

    // auto sessionId = chatSDK->createSession(deepseekConfig->_modelName);
    // auto sessionId = chatSDK->_sessionManager.createSession(chatgptConfig->_modelName);
    // auto sessionId = chatSDK->_sessionManager.createSession(geminiConfig->_modelName);
    auto sessionId = chatSDK->_sessionManager.createSession(ollamaConfig->_modelName);
    ASSERT_FALSE(sessionId.empty());

    std::string message;
    std::cout << ">>> ";
    std::getline(std::cin, message);
    // auto response = chatSDK->sendMessage(sessionId, message);
    auto response = chatSDK->sendMessageStream(sessionId, message, [&](const std::string &chunk, bool isLast) {
        std::cout << chunk;
        if(isLast)
        {
            std::cout << std::endl;
        }
    });
    ASSERT_TRUE(response.size() > 0);

    std::cout << ">>> ";
    std::getline(std::cin, message);
    // response = chatSDK->sendMessage(sessionId, message);
    response = chatSDK->sendMessageStream(sessionId, message, [&](const std::string &chunk, bool isLast) {
        std::cout << chunk;
        if(isLast)
        {
            std::cout << std::endl;
        }
    });
    ASSERT_TRUE(response.size() > 0);
    
    // 获取会话历史消息
    auto historyMessages = chatSDK->_sessionManager.getHistoryMessages(sessionId);
    ASSERT_TRUE(historyMessages.size() > 0);
    for(const auto &message : historyMessages)
    {
        std::cout << message._role << ": " << message._content << std::endl;
    }
}

int main(int argc, char **argv)
{
    // 初始化spdlog日志库
    MyLogModule::Logger::initLogger("testLLM", "stdout", spdlog::level::debug);
    // 初始化gtest
    testing::InitGoogleTest(&argc, argv);
    // 运行所有测试用例
    return RUN_ALL_TESTS();
}