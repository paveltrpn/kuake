module;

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

import common;

namespace tire::log {

constexpr auto d_queueCapacity = size_t{ 8192 };
constexpr auto d_queueBatchSize = size_t{ 256 };
constexpr auto d_waitForDataMsec = size_t{ 100 };

export enum class LogLevel {
    //
    DEBUG,
    INFO,
    WARN,
    ERROR
};

export struct LogMessage {
    std::chrono::system_clock::time_point _timestamp;
    std::thread::id _threadId;
    LogLevel _level;
    std::string _text;
};

// Batch extraction (tryPopBatch): The logger must take a whole batch of messages from the queue at once.
// This allows a single system call to write them to disk.
// This way the logger does not lock the mutex for every message separately.
//
// "Drop Oldest" policy: A plain try_push simply returns false when full.
// The logger must instead overwrite old messages, so application threads are never blocked.
//
// Graceful shutdown: Semaphores must be interruptible.
// This lets the background logger thread finish and flush the remaining buffer on program exit.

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

    auto log( LogLevel level, std::string msg ) -> void {
        const auto record = LogMessage{ ._timestamp = std::chrono::system_clock::now(),
                                        ._threadId = std::this_thread::get_id(),
                                        ._level = level,
                                        ._text = std::move( msg ) };
        _queue.push( std::move( record ) );
    }

    auto flushAndStop() -> void {
        _queue.shutdown();

        if ( _worker.joinable() ) {
            _worker.join();
        }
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
            const auto batch = _queue.popBatch( d_queueBatchSize, std::chrono::milliseconds( d_waitForDataMsec ) );

            for ( const auto& msg : batch ) {
                writeToDisk( msg );
            }

            _file.flush();
        }

        while ( true ) {
            const auto batch = _queue.tryPopBatch( d_queueBatchSize );

            if ( batch.empty() ) {
                break;
            }

            for ( const auto& msg : batch ) {
                writeToDisk( msg );
            }

            _file.flush();
        }

        _file.flush();
    }

    auto writeToDisk( const LogMessage& msg ) -> void {
        const auto timeT = std::chrono::system_clock::to_time_t( msg._timestamp );

        auto timeBuf = std::array<char, 32>{};
        std::strftime( timeBuf.data(), timeBuf.size(), "%Y-%m-%d %H:%M:%S", std::localtime( &timeT ) );

        const auto line = std::format( "[{}] [T:{}] {}", timeBuf.data(),
                                       msg._threadId,  // Formatted automatically as "12345678" or similar.
                                       msg._text );

        _file << line;
    }

private:
    inline static std::atomic<Logger*> _instance{ nullptr };
    inline static std::once_flag _initFlag;
    inline static bool _initSuccess{ false };

private:
    common::MPMCRingBuffer<LogMessage> _queue{ d_queueCapacity };
    std::jthread _worker;
    std::ofstream _file;
};

}  // namespace tire::log
