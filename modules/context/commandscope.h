#pragma once

#include <print>

#include <type_traits>
#include <vector>

#include <coroutine>
#include <exception>

#include <vulkan/vulkan.h>
#include <vulkan/vulkan_core.h>
#include <vulkan/vk_enum_string_helper.h>

#include "log/log.h"

namespace tire {

enum class CommandScopeState {
    //
    INITIAL,
    BEGIN,
    END
};

using BlockingScopeData = VkCommandBuffer;
using AsyncScopeData = std::tuple<VkCommandBuffer, std::vector<VkSemaphore>>;

template <typename T>
concept CommandScopeDataConcept = std::same_as<T, BlockingScopeData> || std::same_as<T, AsyncScopeData>;

template <CommandScopeDataConcept T>
struct CommandScope {
    using scope_data_type = T;

    struct promise_type;

    using handle_type = std::coroutine_handle<promise_type>;

    struct promise_type {
        auto get_return_object() -> CommandScope {
            //
            return CommandScope{ handle_type::from_promise( *this ) };
        }

        auto initial_suspend() -> std::suspend_always {
            //
            return {};
        }

        auto final_suspend() noexcept -> std::suspend_never {
            //
            return {};
        }

        auto unhandled_exception() -> void {
            //
            _exception = std::current_exception();
        }

        auto yield_value( scope_data_type value ) -> std::suspend_always {
            _value = value;
            return {};
        }

        auto return_void() -> void {
            //
        }

        scope_data_type _value{};
        std::exception_ptr _exception{};
    };

    CommandScope() = delete;
    CommandScope( handle_type h )
        : _h( h ) {}

    CommandScope( const CommandScope& other ) = delete;
    CommandScope( CommandScope&& other ) = delete;

    auto operator=( const CommandScope& other ) = delete;
    auto operator=( CommandScope&& other ) = delete;

    ~CommandScope() = default;

    auto begin() -> void {
        post();
        _state = CommandScopeState::BEGIN;
    }

    auto end() -> void {
        //
        if ( _state != CommandScopeState::BEGIN ) {
            log::warning()( "You must call begin() for scope first!" );
        }

        post();
        _state = CommandScopeState::END;
    }

    [[nodiscard]]
    auto buffer() const -> VkCommandBuffer {
        if constexpr ( std::is_same_v<T, AsyncScopeData> ) {
            return std::get<0>( _h.promise()._value );
        } else if constexpr ( std::is_same_v<T, BlockingScopeData> ) {
            return _h.promise()._value;
        }
    }

    [[nodiscard]]
    auto semaphores() const -> std::vector<VkSemaphore> {
        if constexpr ( std::is_same_v<T, AsyncScopeData> ) {
            return std::get<1>( _h.promise()._value );
        } else {
            log::fatal()( " There is no semaphores in BlockingScopeData!" );
        };
    }

    [[nodiscard]]
    auto data() const -> scope_data_type {
        //
        return _h.promise()._value;
    }

    [[nodiscard]]
    auto state() const -> CommandScopeState {
        //
        return _state;
    }

private:
    void post() {
        if ( _state == CommandScopeState::END ) {
            log::warning()( "Scope already at END state!" );
            return;
        }

        _h.resume();

        if ( _h.promise()._exception ) {
            std::rethrow_exception( _h.promise()._exception );
        }
    }

private:
    handle_type _h;
    CommandScopeState _state{ CommandScopeState::INITIAL };
};

}  // namespace tire
