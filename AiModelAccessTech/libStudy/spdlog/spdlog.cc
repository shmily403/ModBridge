#include <spdlog/spdlog.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/sinks/basic_file_sink.h>

int main() 
{
    spdlog::info("Welcome to spdlog!");
    spdlog::warn("Something may be wrong, value = {}", 42);
    spdlog::error("An error occurred: {}", "out of memory");

    auto logger = spdlog::stdout_color_mt("console");
    logger->info("hello world");

    // 创建一个控制台 sink，并让它带颜色（开发时很爽）
    auto console_sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
    console_sink->set_level(spdlog::level::debug); // sink 可以独立设置等级

    // 创建一个文件 sink，文件名为 logs/network.log
    auto file_sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>("logs/network.log");
    file_sink->set_level(spdlog::level::info);     // 文件只记录 info 及以上

    // 将两个 sink 组装成一个 logger
    auto network_logger = std::make_shared<spdlog::logger>("network", 
                                                        spdlog::sinks_init_list{console_sink, file_sink});
    network_logger->set_level(spdlog::level::trace); // logger 整体等级，最低一档
    spdlog::register_logger(network_logger);        // 注册到全局，方便跨文件使用

    // 使用
    network_logger->debug("This goes to console only");
    network_logger->info("This goes to both console and file");

    return 0;
}