module;

#include <print>
#include <format>
#include <source_location>
#include <exception>
#include <string>
#include <string_view>

export module log : methods;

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

inline constexpr size_t elideAfter{ 18 };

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

export template <bool enable = true>
auto info( const std::source_location& location = std::source_location::current() ) {
    if constexpr ( enable ) {
        return [&, location]<typename... Ts>( std::format_string<Ts...> msg = "", Ts&&... args ) -> void {
            constexpr char preamble[] = "\033[3;32m[info] \033[0m";

            const auto elided = elideLeft( location.file_name(), elideAfter );

            const auto sourceInfo = std::format( "\033[3;90m[{}({})] \033[0m", elided, location.line() );

            const auto message = std::vformat( msg.get(), std::make_format_args( args... ) );

            std::print( "{}\t\t{} {}\n", preamble, sourceInfo, message );
        };
    } else {
        return []<typename... Ts>( std::format_string<Ts...> msg = "", Ts&&... args ) -> void {
            //
        };
    }
}

export template <bool enable = true>
auto notice( const std::source_location& location = std::source_location::current() ) {
    if constexpr ( enable ) {
        return [&, location]<typename... Ts>( std::format_string<Ts...> msg = "", Ts&&... args ) -> void {
            constexpr char preamble[] = "\033[3;36m[notice] \033[0m";

            const auto elided = elideLeft( location.file_name(), elideAfter );

            const auto sourceInfo = std::format( "\033[3;90m[{}({})] \033[0m", elided, location.line() );

            const auto message = std::vformat( msg.get(), std::make_format_args( args... ) );

            std::print( "{}\t{} {}\n", preamble, sourceInfo, message );
        };
    } else {
        return []<typename... Ts>( std::format_string<Ts...> msg = "", Ts&&... args ) -> void {
            //
        };
    }
}

export template <bool enable = true>
auto debug( const std::source_location& location = std::source_location::current() ) {
    if constexpr ( enable ) {
        return [&, location]<typename... Ts>( std::format_string<Ts...> msg = "", Ts&&... args ) -> void {
            constexpr char preamble[] = "\033[3;35m[debug] \033[0m";

            const auto elided = elideLeft( location.file_name(), elideAfter );

            const auto sourceInfo = std::format( "\033[3;90m[{}({})] \033[0m", elided, location.line() );

            const auto message = std::vformat( msg.get(), std::make_format_args( args... ) );

            std::print( "{}\t{} {}\n", preamble, sourceInfo, message );
        };
    } else {
        return []<typename... Ts>( std::format_string<Ts...> msg = "", Ts&&... args ) -> void {
            //
        };
    }
}

export template <bool enable = true>
auto warning( const std::source_location& location = std::source_location::current() ) {
    if constexpr ( enable ) {
        return [&, location]<typename... Ts>( std::format_string<Ts...> msg = "", Ts&&... args ) -> void {
            constexpr char preamble[] = "\033[3;33m[warning] \033[0m";

            const auto elided = elideLeft( location.file_name(), elideAfter );

            const auto sourceInfo = std::format( "\033[3;90m[{}({})] \033[0m", elided, location.line() );

            const auto message = std::vformat( msg.get(), std::make_format_args( args... ) );

            std::print( "{}\t{} {}\n", preamble, sourceInfo, message );
        };
    } else {
        return []<typename... Ts>( std::format_string<Ts...> msg = "", Ts&&... args ) -> void {
            //
        };
    }
}

export template <bool enable = true>
auto error( const std::source_location& location = std::source_location::current() ) {
    if constexpr ( enable ) {
        return [&, location]<typename... Ts>( std::format_string<Ts...> msg = "", Ts&&... args ) -> void {
            constexpr char preamble[] = "\033[3;31m[error] \033[0m\t";

            const auto message = std::vformat( msg.get(), std::make_format_args( args... ) );

            std::print( "{}\t{}\n", preamble, message );

            const auto source = elideLeft( location.file_name(), elideAfter );
            const auto sourceInfo = std::format( "\033[3;90m[{}({})] \033[0m", source, location.line() );

            std::print( "\t\tfile: {}\n", sourceInfo );

            const auto function = location.function_name();
            const auto functionInfo = std::format( "\033[3;90m[{}] \033[0m", function );

            std::print( "\t\tfunc: {}\n", functionInfo );
        };
    } else {
        return []<typename... Ts>( std::format_string<Ts...> msg = "", Ts&&... args ) -> void {
            //
        };
    }
}

export template <bool enable = true>
auto fatal( const std::source_location& location = std::source_location::current() ) {
    return [&, location]<typename... Ts>( std::format_string<Ts...> msg = "", Ts&&... args ) -> void {
        constexpr char preamble[] = "\033[3;31m[fatal] \033[0m";

        const auto message = std::vformat( msg.get(), std::make_format_args( args... ) );

        std::print( "{}\t{}\n", preamble, message );

        const auto source = elideLeft( location.file_name(), elideAfter );
        const auto sourceInfo = std::format( "\033[3;90m[{}({})] \033[0m", source, location.line() );

        std::print( "\t\tfile: {}\n", sourceInfo );

        const auto function = location.function_name();
        const auto functionInfo = std::format( "\033[3;90m[{}] \033[0m", function );

        std::print( "\t\tfunc: {}\n", functionInfo );

        // Terminate!!!
        std::terminate();
    };
}

export template <bool enable = true>
auto print_source( const std::source_location& location = std::source_location::current() ) -> void {
    constexpr char preamble[] = "\033[3;34m[source] \033[0m";

    std::print( "{}file: {}({}:{}) `{}`\n", preamble, location.file_name(), location.line(), location.column(),
                location.function_name() );
}

}  // namespace tire::log
