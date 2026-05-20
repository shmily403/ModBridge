#pragma once

#include <spdlog/logger.h>
#include <spdlog/spdlog.h>

namespace MyLogModule
{
    class Logger
    {
    public:
        static void initLogger(const std::string &loggerName, const std::string &loggerFile, spdlog::level::level_enum logLevel = spdlog::level::info);
        static std::shared_ptr<spdlog::logger> getLogger();

    private:
        Logger();
        Logger(const Logger &) = delete;
        Logger &operator=(const Logger &) = delete;

    private:
        static std::shared_ptr<spdlog::logger> _logger;
        static std::mutex _mutex;
    };
    
    /* spdlog 使用 {fmt}，占位符须为 {}，勿使用 printf 的 %s/%d */
    #define TRACE(format, ...) \
        MyLogModule::Logger::getLogger()->debug( \
            "[{:>10s}:{:<4d}] " format, __FILE__, __LINE__, ##__VA_ARGS__ \
        )
    #define DBG(format, ...) \
        MyLogModule::Logger::getLogger()->debug( \
            "[{:>10s}:{:<4d}] " format, __FILE__, __LINE__, ##__VA_ARGS__ \
        )
    #define INF(format, ...) \
        MyLogModule::Logger::getLogger()->info( \
            "[{:>10s}:{:<4d}] " format, __FILE__, __LINE__, ##__VA_ARGS__ \
        )
    #define WRN(format, ...) \
        MyLogModule::Logger::getLogger()->warn( \
            "[{:>10s}:{:<4d}] " format, __FILE__, __LINE__, ##__VA_ARGS__ \
        )
    #define ERR(format, ...) \
        MyLogModule::Logger::getLogger()->error( \
            "[{:>10s}:{:<4d}] " format, __FILE__, __LINE__, ##__VA_ARGS__ \
        )
    #define CRIT(format, ...) \
        MyLogModule::Logger::getLogger()->critical( \
            "[{:>10s}:{:<4d}] " format, __FILE__, __LINE__, ##__VA_ARGS__ \
        )
}