module;

#include <vector>
#include <mutex>
#include <chrono>
#include <semaphore>
#include <atomic>

export module log : queue;

namespace tire::log {

// ============================================================================
// ============= MPMCRingBuffer ===============================================
// ============================================================================

export template <typename T>
struct MPMCRingBuffer final {
    explicit MPMCRingBuffer( size_t capacity )
        : _mtx{}
        , _empty{ static_cast<ptrdiff_t>( capacity ) }
        , _full{ 0 }
        , _head{ 0 }
        , _tail{ 0 }
        , _capacity{ capacity }
        , _buffer{ capacity }
        , _isStopped{ false } {}

    MPMCRingBuffer( const MPMCRingBuffer& rhs ) = delete;
    MPMCRingBuffer( MPMCRingBuffer&& rhs ) = delete;
    auto operator=( const MPMCRingBuffer& rhs ) -> MPMCRingBuffer& = delete;
    auto operator=( MPMCRingBuffer&& rhs ) -> MPMCRingBuffer& = delete;

    // Вставка с политикой "вытеснения старого" (Drop Oldest).
    auto push( T item ) -> void {
        const auto slotAcquired = _empty.try_acquire();
        {
            const auto lock = std::unique_lock{ _mtx };
            if ( !slotAcquired ) {
                // Buffer is full, evict the oldest element, its slot is reused immediately.
                _head = next( _head );
            }
            _buffer[_tail] = std::move( item );
            _tail = next( _tail );
        }
        if ( slotAcquired ) {
            _full.release();
        }
    }

    // Пакетное извлечение для высокой производительности записи на диск.
    auto tryPopBatch( size_t maxBatchSize ) -> std::vector<T> {
        auto batch = std::vector<T>{};

        // Пытаемся получить хотя бы один элемент. Если нет - возвращаем пустой вектор.
        if ( !_full.try_acquire() ) {
            return batch;
        }

        batch.reserve( maxBatchSize );

        size_t taken{ 0 };

        // Мы уже гарантированно забрали первый элемент семафором выше.
        // Остальные забираем без ожидания, пока не достигнут лимит пачки. Один permit = один элемент.
        do {
            {
                const auto lock = std::unique_lock{ _mtx };
                batch.push_back( std::move( _buffer[_head] ) );
                _head = next( _head );
            }
            ++taken;
        } while ( taken < maxBatchSize && _full.try_acquire() );

        _empty.release( static_cast<ptrdiff_t>( taken ) );

        return batch;
    }

    // Waits up to the timeout for the first element then grabs the rest without waiting.
    template <typename Rep, typename Period>
    auto popBatch( size_t maxBatchSize, std::chrono::duration<Rep, Period> timeout ) -> std::vector<T> {
        auto batch = std::vector<T>{};

        // Only the first acquisition may block, further ones must be instant.
        if ( !_full.try_acquire_for( timeout ) ) {
            return batch;
        }

        batch.reserve( maxBatchSize );

        size_t taken{ 0 };

        do {
            {
                const auto lock = std::unique_lock{ _mtx };
                batch.push_back( std::move( _buffer[_head] ) );
                _head = next( _head );
            }
            ++taken;
        } while ( taken < maxBatchSize && _full.try_acquire() );

        // One acquired permit corresponds to exactly one popped element.
        _empty.release( static_cast<ptrdiff_t>( taken ) );

        return batch;
    }

    // Signals the worker to stop. It wakes by timeout and drains the rest via tryPopBatch.
    auto shutdown() -> void {
        //
        _isStopped.store( true, std::memory_order_release );
    }

    auto isStopped() const -> bool {
        //
        return _isStopped.load( std::memory_order_acquire );
    }

private:
    [[nodiscard]] auto next( size_t idx ) const noexcept -> size_t {
        //
        return ( idx + 1 ) % _capacity;
    }

private:
    std::mutex _mtx;
    std::counting_semaphore<> _empty;
    std::counting_semaphore<> _full;
    size_t _head{ 0 };
    size_t _tail{ 0 };
    size_t _capacity;
    std::vector<T> _buffer;
    std::atomic<bool> _isStopped{ false };
};

}  // namespace tire::log
