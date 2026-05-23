#include <gtest/gtest.h>
#include <spdlog/common.h>
#include <cstdlib>
#include <memory>
// #include "../sdk/include/DeepSeekProvider.h"
// #include "../sdk/include/ChatGPTProvider.h"
// #include "../sdk/include/GeminiProvider.h"
#include "../sdk/include/OllamaLLMProvider.h"
#include "../sdk/include/LLMManager.h"
#include "../sdk/include/util/mylog.h"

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

TEST(OllamaLLMProvider, TestLLM)
{
    auto manager = std::make_shared<ai_chat_sdk::LLMManager>();
    auto provider = std::make_unique<ai_chat_sdk::OllamaLLMProvider>();
    ASSERT_TRUE(manager != nullptr);
    ASSERT_TRUE(provider != nullptr);

    ASSERT_TRUE(manager->registerProvider("deepseek-r1:1.5b", std::move(provider)));
    std::map<std::string, std::string> modelParam;
    modelParam["modelName"] = "deepseek-r1:1.5b";
    modelParam["modelDesc"] = "deepseek is a large language model developed by DeepSeek company.";
    modelParam["endpoint"] = "http://127.0.0.1:11434";

    ASSERT_TRUE(manager->initModel("deepseek-r1:1.5b", modelParam));
    ASSERT_TRUE(manager->isModelAvailable("deepseek-r1:1.5b"));

    std::map<std::string, std::string> requestParam = 
    {
        {"temperature", "0.7"},
        {"num_ctx", "2048"},
    };
    std::vector<ai_chat_sdk::Message> messages;
    messages.push_back({"user", "你好"});

    // // 调用sendMessage
    // std::string response = provider->sendMessage(messages, requestParam);
    // ASSERT_TRUE(response.size() > 0);
    // std::cout << "\n--- 模型回复 ---\n"
    //           << response << "\n----------------\n"
    //           << std::flush;

    auto writeChunk = [&](const std::string &chunk, bool isLast) {
        INF("chunk: {}", chunk);
        if(isLast)
        {
            INF("[DONE]");
        }
    };
    std::string fullData = manager->sendMessageStream("deepseek-r1:1.5b", messages, requestParam, writeChunk);
    ASSERT_TRUE(fullData.size() > 0);
    INF("fullData: {}", fullData);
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