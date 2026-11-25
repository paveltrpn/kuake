module;

#include <source_location>
#include <thread>
#include <array>
#include <chrono>
#include <atomic>
#include <format>
#include <fstream>
#include <mutex>
#include <print>
#include <stdexcept>
#include <string>
#include <vector>

export module log : logger;

import : queue;

namespace tire::log {

constexpr size_t kQueueCapacity{ 8192 };
constexpr size_t kQueueBatchSize{ 256 };
constexpr size_t kWaitForDataMsec{ 100 };

export enum class LogLevel { DEBUG, INFO, WARN, ERROR };

export struct LogMessage {
    std::chrono::system_clock::time_point _timestamp;
    std::thread::id _threadId;
    LogLevel _level;
    std::string _text;
    std::source_location _location;
};

// Пакетное извлечение (tryPopBatch): Логер должен забирать из очереди сразу пачку сообщений.
// Это позволяет сделать один системный вызов записи на диск.
// Так логер не блокирует мьютекс на каждое сообщение отдельно.
//
// Политика "Drop Oldest": В твоем коде try_push просто возвращает false.
// Логер же должен перезаписывать старые сообщения, чтобы не блокировать потоки приложения.
//
// Корректное завершение (Graceful Shutdown): Семафоры нужно уметь прерывать.
// Это позволяет фоновому потоку логера завершиться и сбросить остаток буфера при выходе из программы.

// ============================================================================
// ================== Logger ==================================================
// ============================================================================

export struct Logger final {
    Logger( const Logger& rhs ) = delete;
    Logger( Logger&& rhs ) = delete;
    auto operator=( const Logger& rhs ) -> Logger& = delete;
    auto operator=( Logger&& rhs ) -> Logger& = delete;

    ~Logger() {
        //
        flushAndStop();
    }

    static auto init( const std::string& logFile = "app.log" ) -> void {
        if ( _initSuccess ) {
            // NOTE: warning
            std::println( "Warning: Singleton already initialized. Ignoring new arguments." );
        }

        std::call_once( _initFlag, [&]() -> void {
            _instance.store( new Logger( logFile ) );
            _initSuccess = true;
        } );
    }

    [[nodiscard]]
    static auto ptr() -> Logger* {
        const auto ptr = _instance.load();

        if ( !ptr ) {
            throw std::runtime_error( "Logger singleton must be initialized via init() before retrieving a instance." );
        }

        return ptr;
    }

    [[nodiscard]]
    static auto instance() -> Logger& {
        return *Logger::ptr();
    }

    auto log( LogLevel level, std::string msg, std::source_location loc = std::source_location::current() ) -> void {
        const auto record = LogMessage{ ._timestamp = std::chrono::system_clock::now(),
                                        ._threadId = std::this_thread::get_id(),
                                        ._level = level,
                                        ._text = std::move( msg ),
                                        ._location = loc };
        _queue.push( std::move( record ) );
    }

    auto flushAndStop() -> void {
        //
        _queue.shutdown();
    }

private:
    Logger( const std::string& logFile )
        : _file{ logFile, std::ios::out | std::ios::trunc } {
        if ( !_file.is_open() ) {
            throw std::runtime_error( "Failed to open log file!" );
        }

        _worker = std::jthread( [this]( std::stop_token stoken ) -> void {
            //
            workerFunc( stoken );
        } );
    }

    auto workerFunc( std::stop_token stoken ) -> void {
        while ( !stoken.stop_requested() && !_queue.isStopped() ) {
            if ( _queue.waitForData( std::chrono::milliseconds( kWaitForDataMsec ) ) ) {
                const auto batch = _queue.tryPopBatch( kQueueBatchSize );

                for ( const auto& msg : batch ) {
                    writeToDisk( msg );
                }
            }
        }

        while ( true ) {
            const auto batch = _queue.tryPopBatch( kQueueBatchSize );

            if ( batch.empty() ) {
                break;
            }

            for ( const auto& msg : batch ) {
                writeToDisk( msg );
            }
        }

        _file.flush();
    }

    auto writeToDisk( const LogMessage& msg ) -> void {
        const auto timeT = std::chrono::system_clock::to_time_t( msg._timestamp );

        auto timeBuf = std::array<char, 32>{};
        std::strftime( timeBuf.data(), timeBuf.size(), "%Y-%m-%d %H:%M:%S", std::localtime( &timeT ) );

        constexpr std::array levelStr = { "DBG", "INF", "WRN", "ERR" };

        const auto line =
            std::format( "[{}] [{}] [T:{}] [{}:{}] {}\n", timeBuf.data(), levelStr[static_cast<int>( msg._level )],
                         msg._threadId,  // Форматируется автоматически как "12345678" или аналогично.
                         msg._location.file_name(), msg._location.line(), msg._text );

        _file << line;
    }

private:
    inline static std::atomic<Logger*> _instance{ nullptr };
    inline static std::once_flag _initFlag;
    inline static bool _initSuccess{ false };

private:
    MPMCRingBuffer<LogMessage> _queue{ kQueueCapacity };
    std::jthread _worker;
    std::ofstream _file;
};

// auto workerFunc( std::stop_token stoken ) -> void {
//     while ( !stoken.stop_requested() ) {
//         reportDropped();  // Маркер о потерях.
//         const auto batch = _queue.popBatch( 256, std::chrono::milliseconds{ 50 } );
//         for ( const auto& m : batch ) {
//             writeToDisk( m );
//         }
//     }
//     for ( const auto& m : _queue.drain() ) {
//         writeToDisk( m );
//     }
//     reportDropped();
//     _file.flush();
// }

// auto reportDropped() -> void {
//     if ( const auto n = _queue.takeDropped(); n > 0 ) {
//         _file << std::format( "--- пропущено {} сообщений (переполнение буфера) ---\n", n );
//     }
// }

// template <typename... Args>
// auto logDebug( std::format_string<Args...> fmt, Args&&... args ) -> void {
//     Logger::instance().log( LogLevel::DEBUG, std::format( fmt, std::forward<Args>( args )... ) );
// }

// template <typename... Args>
// auto logInfo( std::format_string<Args...> fmt, Args&&... args ) -> void {
//     Logger::instance().log( LogLevel::INFO, std::format( fmt, std::forward<Args>( args )... ) );
// }

// template <typename... Args>
// auto logWarn( std::format_string<Args...> fmt, Args&&... args ) -> void {
//     Logger::instance().log( LogLevel::WARN, std::format( fmt, std::forward<Args>( args )... ) );
// }

// template <typename... Args>
// auto logError( std::format_string<Args...> fmt, Args&&... args ) -> void {
//     Logger::instance().log( LogLevel::ERROR, std::format( fmt, std::forward<Args>( args )... ) );
// }

}  // namespace tire::log
