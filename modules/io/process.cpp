module;

#include <string>
#include <string_view>
#include <vector>

#include <uv.h>

export module io : process;

import log;

import : scheduler;

namespace tire {

// ======================================================================================
// ==================== Process =========================================================
// ======================================================================================

export struct Process final {
    explicit Process( std::string executable, std::string args ) {
        auto tokens = std::vector<std::string>{};
        tokens.push_back( std::move( executable ) );

        auto view = std::string_view{ args };

        while ( true ) {
            const auto start = view.find_first_not_of( " \t\n\r\f\v" );

            if ( start == std::string_view::npos ) {
                break;
            }

            view.remove_prefix( start );

            // Quoted token: everything up to the closing quote is one
            // argument, an unterminated quote takes the rest of the input.
            if ( view.front() == '"' ) {
                view.remove_prefix( 1 );

                const auto end = view.find( '"' );

                if ( end == std::string_view::npos ) {
                    tokens.emplace_back( view );

                    break;
                }

                tokens.emplace_back( view.substr( 0, end ) );
                view.remove_prefix( end + 1 );

                continue;
            }

            const auto end = view.find_first_of( " \t\n\r\f\v" );

            if ( end == std::string_view::npos ) {
                tokens.emplace_back( view );

                break;
            }

            tokens.emplace_back( view.substr( 0, end ) );
            view.remove_prefix( end );
        }

        const auto scheduler = Scheduler::ptr();

        // Argument strings are captured by value into the job so the writable
        // std::string storage outlives the uv_spawn call, libuv may write into
        // them in place.
        scheduler->schedule(
            [this, scheduler, tokens = std::move( tokens ), args = std::move( args )]( uv_loop_t* ) -> void {
                auto argv = std::vector<char*>{};
                argv.reserve( tokens.size() + 1 );

                for ( const auto& token : tokens ) {
                    argv.push_back( const_cast<char*>( token.c_str() ) );
                }

                argv.push_back( nullptr );

                uv_stdio_container_t stdio[3]{};

                stdio[0].flags = UV_IGNORE;
                stdio[1].flags = UV_IGNORE;
                stdio[2].flags = UV_IGNORE;

                uv_process_options_t options{};

                options.file = tokens.front().c_str();
                options.args = argv.data();
                options.stdio_count = 3;
                options.stdio = stdio;
                options.flags = UV_PROCESS_DETACHED;
                options.exit_cb = nullptr;

                const auto status = uv_spawn( scheduler->loop(), &_process, &options );

                if ( status == 0 ) {
                    log::info( "spawned detached process \"{}\" with args \"{}\"", tokens.front(), args );

                    // The spawned handle must not stay active on the loop, close
                    // it immediately, the member storage outlives the async close.
                    uv_close( reinterpret_cast<uv_handle_t*>( &_process ), nullptr );
                } else {
                    log::error( "uv_spawn failed: {}", uv_strerror( status ) );
                }
            } );
    }

    Process( const Process& other ) = delete;
    Process( Process&& other ) = delete;

    auto operator=( const Process& other ) -> Process& = delete;
    auto operator=( Process&& other ) -> Process& = delete;

    ~Process() = default;

private:
    uv_process_t _process{};
};

}  // namespace tire
