#include "ChatServer.h"

#include <ai_chat_sdk/util/mylog.h>
#include <gflags/gflags.h>
#include <spdlog/common.h>

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>

DEFINE_string(config_file, "ChatServer.conf", "ChatServer config file path");
DEFINE_string(host, "0.0.0.0", "ChatServer bind host");
DEFINE_int32(port, 8080, "ChatServer bind port");
DEFINE_string(log_level, "INFO", "Log level: TRACE, DEBUG, INFO, WARN, ERROR, CRITICAL");
DEFINE_double(temperature, 0.7, "Model temperature, valid range is [0.0, 2.0]");
DEFINE_int32(max_tokens, 2048, "Max generated token count, must not be negative");
DEFINE_string(ollama_model_name, "deepseek-r1:1.5b", "Ollama model name");
DEFINE_string(ollama_model_desc, "deepseek is a large language model developed by DeepSeek company.", "Ollama model description");
DEFINE_string(ollama_endpoint, "http://127.0.0.1:11434", "Ollama endpoint");

namespace
{
constexpr const char* kServerName = "AIChatServer";
constexpr const char* kVersion = "1.0.0";
std::atomic<bool> g_stop{false};

void handleSignal(int)
{
    g_stop.store(true);
}

std::string getEnvOrEmpty(const char* name)
{
    const char* value = std::getenv(name);
    return value == nullptr ? "" : value;
}

bool fileExists(const std::string& path)
{
    std::ifstream file(path);
    return file.good();
}

std::string getConfigPathFromArgs(int argc, char** argv)
{
    const std::string prefix = "--config_file=";
    for(int i = 1; i < argc; ++i)
    {
        std::string arg = argv[i] == nullptr ? "" : argv[i];
        if(arg.compare(0, prefix.size(), prefix) == 0)
        {
            return arg.substr(prefix.size());
        }
        if(arg == "--config_file" && i + 1 < argc && argv[i + 1] != nullptr)
        {
            return argv[i + 1];
        }
    }
    return FLAGS_config_file;
}

std::string toUpper(std::string value)
{
    for(char& ch : value)
    {
        if(ch >= 'a' && ch <= 'z')
        {
            ch = static_cast<char>(ch - 'a' + 'A');
        }
    }
    return value;
}

spdlog::level::level_enum parseLogLevel(const std::string& value)
{
    std::string level = toUpper(value);
    if(level == "TRACE")
    {
        return spdlog::level::trace;
    }
    if(level == "DEBUG" || level == "DBG")
    {
        return spdlog::level::debug;
    }
    if(level == "INFO" || level == "INF")
    {
        return spdlog::level::info;
    }
    if(level == "WARN" || level == "WARNING" || level == "WRN")
    {
        return spdlog::level::warn;
    }
    if(level == "ERROR" || level == "ERR")
    {
        return spdlog::level::err;
    }
    if(level == "CRITICAL" || level == "CRIT")
    {
        return spdlog::level::critical;
    }
    return spdlog::level::info;
}

void printVersion()
{
    std::cout << kServerName << " version " << kVersion << std::endl;
}

void printHelp(const std::string& configPath)
{
    std::cout
        << kServerName << " " << kVersion << "\n\n"
        << "Usage:\n"
        << "  ./AIChatServer [options]\n"
        << "  ./AIChatServer --config_file=" << configPath << "\n\n"
        << "Options:\n"
        << "  -h, --help                         Show this help message\n"
        << "  -v, --version                      Show version\n"
        << "  --config_file                      Config file path, default: ChatServer.conf\n"
        << "  --host                             Bind host, default: 0.0.0.0\n"
        << "  --port                             Bind port, default: 8080\n"
        << "  --log_level                        Log level: TRACE, DEBUG, INFO, WARN, ERROR, CRITICAL\n"
        << "  --temperature                      Model temperature, range: 0.0 ~ 2.0, default: 0.7\n"
        << "  --max_tokens                       Max generated token count, default: 2048\n"
        << "  --ollama_model_name                Ollama model name\n"
        << "  --ollama_model_desc                Ollama model description\n"
        << "  --ollama_endpoint                  Ollama endpoint\n\n"
        << "Environment variables:\n"
        << "  deepseek_apikey                    DeepSeek API key\n"
        << "  chatgpt_apikey                     ChatGPT API key\n"
        << "  gemini_apikey                      Gemini API key\n\n"
        << "Examples:\n"
        << "  ./AIChatServer\n"
        << "  ./AIChatServer --config_file=./ChatServer.conf\n"
        << "  ./AIChatServer --host=127.0.0.1 --port=9000 --log_level=DEBUG\n"
        << "  deepseek_apikey=xxx ./AIChatServer --temperature=0.8 --max_tokens=1024\n\n"
        << "Config file:\n"
        << "  Default config path: " << configPath << "\n"
        << "  Command line flags override values in this file.\n\n"
        << "HTTP APIs:\n"
        << "  POST   /api/session                Create a chat session\n"
        << "  GET    /api/sessions               Get session list\n"
        << "  GET    /api/models                 Get available model list\n"
        << "  DELETE /api/session/{id}           Delete a session\n"
        << "  GET    /api/session/{id}/history   Get session history messages\n"
        << "  POST   /api/message                Send message and get full response\n"
        << "  POST   /api/message/async          Send message and get SSE stream response\n";
}

bool hasHelpOrVersionFlag(int argc, char** argv)
{
    for(int i = 1; i < argc; ++i)
    {
        std::string arg = argv[i] == nullptr ? "" : argv[i];
        if(arg == "-h" || arg == "--help")
        {
            printHelp(getConfigPathFromArgs(argc, argv));
            return true;
        }
        if(arg == "-v" || arg == "--version")
        {
            printVersion();
            return true;
        }
    }
    return false;
}

bool validateConfig(const ai_chat_server::ServerConfig& config)
{
    if(config.temperature < 0.0 || config.temperature > 2.0)
    {
        ERR("temperature must be in range [0.0, 2.0], current value: {}", config.temperature);
        return false;
    }
    if(config.max_tokens < 15)
    {
        ERR("max_tokens must not be less than 15, current value: {}", config.max_tokens);
        return false;
    }
    if(config._deepseekAPIKey.empty() && config._chatGPTAPIKey.empty() && config._geminiAPIKey.empty())
    {
        ERR("at least one API key must be set in environment variables: deepseek_apikey, chatgpt_apikey, gemini_apikey");
        return false;
    }
    if(config._ollamaModelName.empty() || config._ollamaModelDesc.empty() || config._ollamaEndpoint.empty())
    {
        ERR("ollama_model_name, ollama_model_desc and ollama_endpoint must not be empty");
        return false;
    }
    return true;
}

ai_chat_server::ServerConfig buildServerConfig()
{
    ai_chat_server::ServerConfig config;
    config._host = FLAGS_host;
    config._port = FLAGS_port;
    config._logLevel = FLAGS_log_level;
    config.temperature = FLAGS_temperature;
    config.max_tokens = FLAGS_max_tokens;
    config._deepseekAPIKey = getEnvOrEmpty("deepseek_apikey");
    config._chatGPTAPIKey = getEnvOrEmpty("chatgpt_apikey");
    config._geminiAPIKey = getEnvOrEmpty("gemini_apikey");
    config._ollamaModelName = FLAGS_ollama_model_name;
    config._ollamaModelDesc = FLAGS_ollama_model_desc;
    config._ollamaEndpoint = FLAGS_ollama_endpoint;
    return config;
}
} // namespace

int main(int argc, char** argv)
{
    google::SetVersionString(kVersion);
    google::SetUsageMessage("AIChatServer - HTTP chat server for AI models");

    if(hasHelpOrVersionFlag(argc, argv))
    {
        return 0;
    }

    // 从命令行参数中获取配置文件路径, 如果未设置, 则使用默认配置文件路径
    std::string configPath = getConfigPathFromArgs(argc, argv);
    if(configPath.empty())
    {
        std::cerr << "config_file must not be empty" << std::endl;
        return 1;
    }
    if(!fileExists(configPath))
    {
        std::cerr << "Config file not found: " << configPath << std::endl;
        return 1;
    }

    google::ReadFromFlagsFile(configPath, argv[0], false);
    google::ParseCommandLineFlags(&argc, &argv, true);

    MyLogModule::Logger::initLogger("ChatServer", "stdout", parseLogLevel(FLAGS_log_level));

    ai_chat_server::ServerConfig config = buildServerConfig();
    if(!validateConfig(config))
    {
        google::ShutDownCommandLineFlags();
        return 1;
    }

    std::signal(SIGINT, handleSignal);
    std::signal(SIGTERM, handleSignal);

    ai_chat_server::ChatServer server(config);
    if(!server.start())
    {
        google::ShutDownCommandLineFlags();
        return 1;
    }

    INF("{} started on {}:{}", kServerName, config._host, config._port);
    while(!g_stop.load())
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }

    INF("stop signal received, shutting down {}", kServerName);
    server.stop();
    google::ShutDownCommandLineFlags();
    return 0;
}
