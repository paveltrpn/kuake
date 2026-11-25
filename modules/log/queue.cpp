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

    ~MPMCRingBuffer() = default;

    // Push with the "Drop Oldest" eviction policy.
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

    // Batch extraction for high-performance disk writes.
    auto tryPopBatch( size_t maxBatchSize ) -> std::vector<T> {
        auto batch = std::vector<T>{};

        // Try to acquire at least one element. If none is available, return an empty vector.
        if ( !_full.try_acquire() ) {
            return batch;
        }

        batch.reserve( maxBatchSize );

        size_t taken{ 0 };

        // The first element is already guaranteed to be acquired by the semaphore above.
        // The rest are taken without waiting until the batch limit is reached. One permit equals one element.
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

    [[nodiscard]]
    auto isStopped() const -> bool {
        //
        return _isStopped.load( std::memory_order_acquire );
    }

private:
    [[nodiscard]]
    auto next( size_t idx ) const noexcept -> size_t {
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

// ============================================================================
// ============= SPSCRingBuffer ===============================================
// ============================================================================

export template <typename T>
struct SPSCRingBuffer final {
    explicit SPSCRingBuffer( size_t capacity )
        : _capacity{ capacity }
        , _buffer{ capacity } {}

    SPSCRingBuffer( const SPSCRingBuffer& ) = delete;
    SPSCRingBuffer( SPSCRingBuffer&& ) = delete;
    auto operator=( const SPSCRingBuffer& ) -> SPSCRingBuffer& = delete;
    auto operator=( SPSCRingBuffer&& ) -> SPSCRingBuffer& = delete;
    ~SPSCRingBuffer() = default;

    // ============ Producer thread only ============

    auto push( T item ) -> void {
        const auto tail = _tail.load( std::memory_order_relaxed );  // only producer writes _tail
        auto head = _head.load( std::memory_order_acquire );        // see consumer's slot reads

        if ( tail - head >= _capacity ) {
            // Full: drop oldest. The consumer may advance _head concurrently,
            // so this must be a CAS (bounded, rarely contended).
            _head.compare_exchange_weak( head, head + 1, std::memory_order_acquire, std::memory_order_relaxed );
        }

        _buffer[tail % _capacity] = std::move( item );
        _tail.store( tail + 1, std::memory_order_release );
        _tail.notify_one();  // wake a parked consumer, if any
    }

    // ============ Consumer thread only ============

    auto tryPopBatch( size_t maxBatchSize ) -> std::vector<T> {
        auto batch = std::vector<T>{};
        const auto head = _head.load( std::memory_order_relaxed );
        const auto tail = _tail.load( std::memory_order_acquire );

        const auto taken = std::min( tail - head, maxBatchSize );
        if ( taken == 0 ) return batch;

        batch.reserve( taken );
        for ( size_t i = 0; i < taken; ++i ) {
            batch.push_back( std::move( _buffer[( head + i ) % _capacity] ) );
        }
        _head.store( head + taken, std::memory_order_release );
        return batch;
    }

    template <typename Rep, typename Period>
    auto popBatch( size_t maxBatchSize, std::chrono::duration<Rep, Period> timeout ) -> std::vector<T> {
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        auto head = _head.load( std::memory_order_relaxed );
        auto tail = _tail.load( std::memory_order_acquire );

        while ( tail == head ) {
            if ( std::chrono::steady_clock::now() >= deadline || _isStopped.load( std::memory_order_acquire ) ) {
                return {};  // worker drains the rest via tryPopBatch
            }
            _tail.wait( tail, std::memory_order_relaxed );  // parks in userspace
            tail = _tail.load( std::memory_order_acquire );
        }

        return tryPopBatch( maxBatchSize );  // re-reads indices, grabs everything available
    }

    auto shutdown() -> void {
        _isStopped.store( true, std::memory_order_release );
        _tail.notify_all();
    }

    [[nodiscard]]
    auto isStopped() const -> bool {
        return _isStopped.load( std::memory_order_acquire );
    }

private:
    size_t _capacity;
    std::vector<T> _buffer;

    // Monotonic counters — never wrap, so `tail - head` is always exact.
    alignas( std::hardware_destructive_interference_size ) std::atomic<size_t> _head{ 0 };
    alignas( std::hardware_destructive_interference_size ) std::atomic<size_t> _tail{ 0 };
    alignas( std::hardware_destructive_interference_size ) std::atomic<bool> _isStopped{ false };
};

}  // namespace tire::log
