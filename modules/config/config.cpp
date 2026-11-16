module;

#include <atomic>
#include <mutex>
#include <string>
#include <format>
#include <type_traits>
#include <filesystem>
#include <fstream>
#include <charconv>
#include <iterator>
#include <unordered_map>

export module config : config;

import : cfg;
import log;

namespace tire {

template <typename T>
concept ConfigParamType =
    std::is_same_v<bool, std::remove_cv_t<T>> || std::is_same_v<int, std::remove_cv_t<T>> ||
    std::is_same_v<float, std::remove_cv_t<T>> || std::is_same_v<std::string, std::remove_cv_t<T>>;

// ============================================================================
// ============== Config ======================================================
// ============================================================================

// Config singleton backed by CfgParser: owns a parser, reads the config file
// once, builds a command name to first argument map and serves typed lookups
// over it.
export struct Config final {
public:
    Config( const Config& rhs ) = delete;
    Config( Config&& rhs ) = delete;
    auto operator=( const Config& rhs ) -> Config& = delete;
    auto operator=( Config&& rhs ) -> Config& = delete;

    static auto init( const std::filesystem::path& fname ) -> void {
        if ( _initSuccess ) {
            log::error()( "Warning: Singleton already initialized. Ignoring new arguments." );
        }

        std::call_once( _initFlag, [&]() -> void {
            _instance.store( new Config( fname ) );
            _initSuccess = true;
        } );
    }

    [[nodiscard]] static auto instance() -> Config& {
        const auto ptr = _instance.load();

        if ( !ptr ) {
            throw std::runtime_error( "Singleton must be initialized via init() before calling getInstance()." );
        }
        return *ptr;
    }

    [[nodiscard]] auto basePath() const -> std::filesystem::path {
        //
        return _basePath;
    }

    template <ConfigParamType T>
    [[nodiscard]] auto get( std::string_view param, T dflt = {} ) const -> T {
        const auto it = _params.find( std::string{ param } );

        if ( it == _params.end() ) {
            log::warning()( "no such config parameter \"{}\", default value used", param );
            return dflt;
        }

        const auto value = convert<T>( it->second );

        if ( !value.has_value() ) {
            log::warning()(
                "config parameter \"{}\" value \"{}\" can not be converted, default value used", param, it->second );
            return dflt;
        }

        return *value;
    }

private:
    explicit Config( const std::filesystem::path& fname )
        : _basePath{ std::filesystem::canonical( "/proc/self/exe" ).parent_path().parent_path() } {
        const auto path = std::filesystem::path{ _basePath / fname };

        auto file = std::ifstream{ path };

        if ( !file.is_open() ) {
            throw std::runtime_error( std::format( "file not found: {}\n", path.string() ) );
        }

        const auto source = std::string{ std::istreambuf_iterator<char>( file ), std::istreambuf_iterator<char>() };

        try {
            const auto parser = CfgParser{ source };
            const auto commands = parser.commands();

            for ( const auto& command : commands ) {
                if ( command._args.empty() ) {
                    continue;
                }

                _params.insert_or_assign( command._name, command._args.front() );
            }
        } catch ( const std::runtime_error& e ) {
            log::error()( "config parse error\n{}", e.what() );
        }
    }

    ~Config() = default;

    template <typename T>
    static auto convert( const std::string& raw ) -> std::optional<T> {
        if constexpr ( std::is_same_v<T, bool> ) {
            if ( ( raw == "1" ) || ( raw == "true" ) ) {
                return true;
            }

            if ( ( raw == "0" ) || ( raw == "false" ) ) {
                return false;
            }

            return std::nullopt;
        } else if constexpr ( std::is_same_v<T, int> ) {
            auto value = int{};

            const auto [ptr, ec] = std::from_chars( raw.data(), raw.data() + raw.size(), value );

            if ( ( ec != std::errc{} ) || ( ptr != raw.data() + raw.size() ) ) {
                return std::nullopt;
            }

            return value;
        } else if constexpr ( std::is_same_v<T, float> ) {
            auto value = float{};

            const auto [ptr, ec] = std::from_chars( raw.data(), raw.data() + raw.size(), value );

            if ( ( ec != std::errc{} ) || ( ptr != raw.data() + raw.size() ) ) {
                return std::nullopt;
            }

            return value;
        } else {
            return raw;
        }
    }

private:
    inline static std::atomic<Config*> _instance{ nullptr };
    inline static std::once_flag _initFlag;
    inline static bool _initSuccess{ false };

private:
    std::unordered_map<std::string, std::string> _params{};
    std::filesystem::path _basePath{};
};

}  // namespace tire
