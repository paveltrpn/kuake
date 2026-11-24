module;

#include <iostream>
#include <string>
#include <format>
#include <vector>
#include <array>
#include <thread>
#include <mutex>
#include <chrono>
#include <fstream>
#include <source_location>
#include <optional>
#include <semaphore>
#include <atomic>

export module log : logger;

import : queue;

namespace tire::log {

enum class LogLevel { DEBUG, INFO, WARN, ERROR };

struct LogMessage {
    std::chrono::system_clock::time_point timestamp;
    uint64_t thread_id;
    LogLevel level;
    std::string text;
    std::source_location location;
};

// Пакетное извлечение (try_pop_batch): Логер должен забирать из очереди сразу пачку сообщений,
// чтобы сделать один системный вызов записи на диск, а не блокировать мьютекс на каждое сообщение отдельно.
//
// Политика "Drop Oldest": В твоем коде try_push просто возвращает false. Логер же должен перезаписывать
// старые сообщения, чтобы не блокировать потоки приложения.
//
// Корректное завершение (Graceful Shutdown): Семафоры нужно уметь прерывать, чтобы фоновый поток
// логера мог завершиться и сбросить остаток буфера при выходе из программы.

class AsyncLogger {
public:
    AsyncLogger( const AsyncLogger& ) = delete;
    AsyncLogger& operator=( const AsyncLogger& ) = delete;

    static AsyncLogger& instance() {
        static AsyncLogger logger;
        return logger;
    }

    void log( LogLevel level, std::string msg, std::source_location loc = std::source_location::current() ) {
        LogMessage record{ std::chrono::system_clock::now(), reinterpret_cast<uint64_t>( std::this_thread::get_id() ),
                           level, std::move( msg ), loc };
        queue_.push( std::move( record ) );
    }

    ~AsyncLogger() { flush_and_stop(); }

private:
    AsyncLogger()
        : file_( "app.log", std::ios::app ) {
        if ( !file_.is_open() ) {
            throw std::runtime_error( "Failed to open log file" );
        }
        worker_ = std::jthread( [this]( std::stop_token stoken ) { worker_func( stoken ); } );
    }

    void worker_func( std::stop_token stoken ) {
        while ( !stoken.stop_requested() && !queue_.is_stopped() ) {
            // Ждем данные с таймаутом (например, 100мс), чтобы периодически сбрасывать буфер диска
            // и иметь возможность реагировать на запрос остановки.
            if ( queue_.wait_for_data( std::chrono::milliseconds( 100 ) ) ) {
                auto batch = queue_.try_pop_batch( 256 );  // Забираем пачками до 256 сообщений

                for ( const auto& msg : batch ) {
                    write_to_disk( msg );
                }
            }
        }

        // Финальный сброс остатка буфера при завершении
        while ( true ) {
            auto batch = queue_.try_pop_batch( 256 );
            if ( batch.empty() ) break;
            for ( const auto& msg : batch ) {
                write_to_disk( msg );
            }
        }
        file_.flush();
    }

    void flush_and_stop() {
        queue_.shutdown();
        // std::jthread автоматически вызовет request_stop() и дождется завершения worker_func
    }

    void write_to_disk( const LogMessage& msg ) {
        auto time_t = std::chrono::system_clock::to_time_t( msg.timestamp );
        char time_buf[20];
        std::strftime( time_buf, sizeof( time_buf ), "%Y-%m-%d %H:%M:%S", std::localtime( &time_t ) );

        constexpr std::array level_str = { "DBG", "INF", "WRN", "ERR" };

        std::string line =
            std::format( "[{}] [{}] [T:{}] [{}:{}] {}\n", time_buf, level_str[static_cast<int>( msg.level )],
                         msg.thread_id, msg.location.file_name(), msg.location.line(), msg.text );

        file_ << line;
    }

    static constexpr std::size_t capacity_ = 8192;
    MPMCRingBuffer<LogMessage> queue_{ capacity_ };
    std::jthread worker_;
    std::ofstream file_;
};

// template <typename... Args>
// void log_debug(std::format_string<Args...> fmt, Args&&... args) {
//     AsyncLogger::instance().log(LogLevel::DEBUG, std::format(fmt, std::forward<Args>(args)...));
// }

// template <typename... Args>
// void log_info(std::format_string<Args...> fmt, Args&&... args) {
//     AsyncLogger::instance().log(LogLevel::INFO, std::format(fmt, std::forward<Args>(args)...));
// }

// template <typename... Args>
// void log_warn(std::format_string<Args...> fmt, Args&&... args) {
//     AsyncLogger::instance().log(LogLevel::WARN, std::format(fmt, std::forward<Args>(args)...));
// }

// template <typename... Args>
// void log_error(std::format_string<Args...> fmt, Args&&... args) {
//     AsyncLogger::instance().log(LogLevel::ERROR, std::format(fmt, std::forward<Args>(args)...));
}

}  // namespace tire::log
