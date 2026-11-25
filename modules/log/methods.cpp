module;

#include <print>
#include <format>
#include <source_location>
#include <exception>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

export module log : methods;

import : logger;

namespace tire::log {

/*
 * Example - "\033[1;32m[info] \033[0m"
 * here, \033 is the ESC character, ASCII 27. It is followed by [, then zero or more numbers separated by ;, and
 * finally the letter m. The numbers describe the colour and format to switch to from that point onwards.
 *
 * The codes for foreground and background colours are:
 *
 *          foreground background
 * black        30         40
 * red          31         41
 * green        32         42
 * yellow       33         43
 * blue         34         44
 * magenta      35         45
 * cyan         36         46
 * white        37         47
 *
 * Additionally, you can use these:
 *
 * reset             0  (everything back to normal)
 * bold/bright       1  (often a brighter shade of the same colour)
 * italic            3
 * underline         4
 * blink             5
 * inverse           7  (swap foreground and background colours)
 * crossed           9
 * bold/bright off  21
 * underline off    24
 * inverse off      27
 **/

constexpr size_t elideAfter{ 18 };

export auto elideRight( std::string_view str, size_t after ) -> std::string {
    const auto length{ str.size() };

    if ( length > after ) {
        return std::format( "{}...", str.substr( 0, length - after ) );
    } else {
        return std::string{ str };
    }
}

export auto elideLeft( std::string_view str, size_t after ) -> std::string {
    const auto length{ str.size() };

    if ( length > after ) {
        return std::format( "...{}", str.substr( length - after ) );
    } else {
        return std::string{ str };
    }
}

namespace detail {

// Barry Revzin on Stackoverflow proposed solution.
template <typename... Ts>
struct SourceFormat {
    std::format_string<Ts...> format;
    std::source_location location;

    template <typename T>
    requires std::constructible_from<std::format_string<Ts...>, const T&> consteval
    SourceFormat( const T& str, const std::source_location& loc = std::source_location::current() )
        : format{ str }
        , location{ loc } {}
};

template <typename... Ts>
using SourceFormatOf = SourceFormat<std::type_identity_t<Ts>...>;

enum class Level { INFO, NOTICE, DEBUG, WARNING, ERROR, FATAL };

constexpr auto preambleColored( Level level ) -> std::string_view {
    switch ( level ) {
        case Level::INFO: {
            return "\033[3;32m[info] \033[0m\t\t";
        }
        case Level::NOTICE: {
            return "\033[3;36m[notice] \033[0m\t";
        }
        case Level::DEBUG: {
            return "\033[3;35m[debug] \033[0m\t";
        }
        case Level::WARNING: {
            return "\033[3;33m[warning] \033[0m\t";
        }
        case Level::ERROR: {
            return "\033[3;31m[error] \033[0m\t";
        }
        case Level::FATAL: {
            return "\033[3;31m[fatal] \033[0m\t";
        }
    }
    std::unreachable();
}

constexpr auto preambleClean( Level level ) -> std::string_view {
    switch ( level ) {
        case Level::INFO: {
            return "[info] \t\t";
        }
        case Level::NOTICE: {
            return "[notice] \t";
        }
        case Level::DEBUG: {
            return "[debug] \t";
        }
        case Level::WARNING: {
            return "[warning] \t";
        }
        case Level::ERROR: {
            return "[error] \t";
        }
        case Level::FATAL: {
            return "[fatal] \t";
        }
    }
    std::unreachable();
}

// Bridges the methods level enum to the logger file level.
constexpr auto toLogLevel( Level level ) -> LogLevel {
    switch ( level ) {
        case Level::INFO: {
            return LogLevel::INFO;
        }
        case Level::NOTICE: {
            return LogLevel::INFO;
        }
        case Level::DEBUG: {
            return LogLevel::DEBUG;
        }
        case Level::WARNING: {
            return LogLevel::WARN;
        }
        case Level::ERROR: {
            return LogLevel::ERROR;
        }
        case Level::FATAL: {
            return LogLevel::ERROR;
        }
    }
    std::unreachable();
}

template <typename... Ts>
auto write( Level level, const SourceFormatOf<Ts...>& msg, Ts&&... args ) -> void {
    const auto elided = elideLeft( msg.location.file_name(), elideAfter );
    const auto sourceInfo = std::format( "\033[3;90m[{}({})] \033[0m", elided, msg.location.line() );
    const auto message = std::format( msg.format, std::forward<Ts>( args )... );

    std::print( "{}{} {}\n", preambleColored( level ), sourceInfo, message );

    const auto toFile = std::format( "{}{} {}\n", preambleClean( level ), sourceInfo, message );
    Logger::instance().log( toLogLevel( level ), toFile );
}

}  // namespace detail

export template <bool enable = true, typename... Ts>
auto info( detail::SourceFormatOf<Ts...> msg, Ts&&... args ) -> void {
    if constexpr ( enable ) {
        detail::write( detail::Level::INFO, msg, std::forward<Ts>( args )... );
    }
}

export template <bool enable = true, typename... Ts>
auto notice( detail::SourceFormatOf<Ts...> msg, Ts&&... args ) -> void {
    if constexpr ( enable ) {
        detail::write( detail::Level::NOTICE, msg, std::forward<Ts>( args )... );
    }
}

export template <bool enable = true, typename... Ts>
auto debug( detail::SourceFormatOf<Ts...> msg, Ts&&... args ) -> void {
    if constexpr ( enable ) {
        detail::write( detail::Level::DEBUG, msg, std::forward<Ts>( args )... );
    }
}

export template <bool enable = true, typename... Ts>
auto warning( detail::SourceFormatOf<Ts...> msg, Ts&&... args ) -> void {
    if constexpr ( enable ) {
        detail::write( detail::Level::WARNING, msg, std::forward<Ts>( args )... );
    }
}

export template <bool enable = true, typename... Ts>
auto error( detail::SourceFormatOf<Ts...> msg, Ts&&... args ) -> void {
    if constexpr ( enable ) {
        detail::write( detail::Level::ERROR, msg, std::forward<Ts>( args )... );
    }
}

export template <bool enable = true, typename... Ts>
auto fatal( detail::SourceFormatOf<Ts...> msg, Ts&&... args ) -> void {
    if constexpr ( enable ) {
        detail::write( detail::Level::FATAL, msg, std::forward<Ts>( args )... );
    }

    Logger::instance().flushAndStop();

    // Terminates the program after the log flush.
    std::terminate();
}

export template <bool enable = true>
auto print_source( const std::source_location& location = std::source_location::current() ) -> void {
    constexpr char preamble[] = "\033[3;34m[source] \033[0m";

    std::print( "{}file: {}({}:{}) `{}`\n", preamble, location.file_name(), location.line(), location.column(),
                location.function_name() );
}

}  // namespace tire::log
