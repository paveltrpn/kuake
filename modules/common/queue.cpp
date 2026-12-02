module;

#include <vector>
#include <mutex>
#include <chrono>
#include <semaphore>
#include <atomic>

export module common : queue;

namespace tire::common {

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
        , _count{ 0 }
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
            } else {
                ++_count;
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
                --_count;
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
                --_count;
            }
            ++taken;
        } while ( taken < maxBatchSize && _full.try_acquire() );

        // One acquired permit corresponds to exactly one popped element.
        _empty.release( static_cast<ptrdiff_t>( taken ) );

        return batch;
    }

    // Pops exactly one element if available.
    auto tryPop() -> std::optional<T> {
        if ( !_full.try_acquire() ) {
            return std::nullopt;
        }
        auto item = std::optional<T>{ std::in_place };
        {
            const auto lock = std::unique_lock{ _mtx };
            *item = std::move( _buffer[_head] );
            _head = next( _head );
            --_count;
        }
        _empty.release();
        return item;
    }

    // Blocks until an element appears or shutdown() is called.
    // The semaphore has no "wait with stop", so we poll with a short timeout.
    //
    // May be incorrect or performance loss due to timeout. Change semaphore
    // based to other implementation?
    auto pop() -> std::optional<T> {
        while ( !_full.try_acquire_for( std::chrono::milliseconds{ 1 } ) ) {
            if ( _isStopped.load() ) {
                return std::nullopt;
            }
        }
        auto item = std::optional<T>{ std::in_place };
        {
            const auto lock = std::unique_lock{ _mtx };
            *item = std::move( _buffer[_head] );
            _head = next( _head );
            --_count;
        }
        _empty.release();
        return item;
    }

    // Signals the worker to stop. It wakes by timeout and drains the rest via tryPopBatch.
    auto shutdown() -> void {
        //
        _isStopped.store( true );
    }

    [[nodiscard]]
    auto isStopped() const -> bool {
        //
        return _isStopped.load();
    }

    // Returns the count of elements currently stored in the buffer.
    [[nodiscard]]
    auto occupancyRate() -> size_t {
        const auto lock = std::unique_lock{ _mtx };
        return _count;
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
    // Count of stored elements, guarded by _mtx.
    size_t _count{ 0 };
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
        // Only producer writes _tail.
        const auto tail = _tail.load();
        // See consumer's slot reads.
        auto head = _head.load();

        if ( tail - head >= _capacity ) {
            // Full: drop oldest. The consumer may advance _head concurrently,
            // so this must be a CAS (bounded, rarely contended).
            _head.compare_exchange_weak( head, head + 1 );
        }

        _buffer[tail % _capacity] = std::move( item );
        _tail.store( tail + 1 );

        // Wake a parked consumer, if any.
        _tail.notify_one();
    }

    // ============ Consumer thread only ============

    auto tryPopBatch( size_t maxBatchSize ) -> std::vector<T> {
        auto batch = std::vector<T>{};
        const auto head = _head.load();
        const auto tail = _tail.load();

        const auto taken = std::min( tail - head, maxBatchSize );
        if ( taken == 0 ) return batch;

        batch.reserve( taken );
        for ( size_t i = 0; i < taken; ++i ) {
            batch.push_back( std::move( _buffer[( head + i ) % _capacity] ) );
        }
        _head.store( head + taken );
        return batch;
    }

    template <typename Rep, typename Period>
    auto popBatch( size_t maxBatchSize, std::chrono::duration<Rep, Period> timeout ) -> std::vector<T> {
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        auto head = _head.load();
        auto tail = _tail.load();

        while ( tail == head ) {
            if ( std::chrono::steady_clock::now() >= deadline || _isStopped.load() ) {
                // Worker drains the rest via tryPopBatch.
                return {};
            }

            // Parks in userspace.
            _tail.wait( tail );

            tail = _tail.load();
        }

        // Re-reads indices, grabs everything available.
        return tryPopBatch( maxBatchSize );
    }

    // ============ Consumer thread only ============

    // Pops exactly one element if available.
    auto tryPop() -> std::optional<T> {
        const auto head = _head.load();
        const auto tail = _tail.load();

        if ( tail == head ) {
            return std::nullopt;
        }

        auto item = std::optional<T>{ std::in_place };
        *item = std::move( _buffer[head % _capacity] );
        _head.store( head + 1 );
        return item;
    }

    // Parks in userspace until an element appears or shutdown() is called.
    auto pop() -> std::optional<T> {
        auto head = _head.load();
        auto tail = _tail.load();

        while ( tail == head ) {
            if ( _isStopped.load() ) {
                return std::nullopt;
            }
            _tail.wait( tail );
            tail = _tail.load();
        }

        auto item = std::optional<T>{ std::in_place };
        *item = std::move( _buffer[head % _capacity] );
        _head.store( head + 1 );
        return item;
    }

    auto shutdown() -> void {
        _isStopped.store( true );
        _tail.notify_all();
    }

    [[nodiscard]]
    auto isStopped() const -> bool {
        return _isStopped.load();
    }

    // Returns the count of elements currently stored in the buffer.
    // Callable from any thread, the value is a transient snapshot of the counters.
    [[nodiscard]]
    auto occupancyRate() const -> size_t {
        const auto tail = _tail.load();
        const auto head = _head.load();
        return tail - head;
    }

private:
    size_t _capacity;
    std::vector<T> _buffer;

    // Monotonic counters — never wrap, so `tail - head` is always exact.
    std::atomic<size_t> _head{ 0 };
    std::atomic<size_t> _tail{ 0 };
    std::atomic<bool> _isStopped{ false };
};

// ============================================================================
// ============= MPSCRingBuffer ===============================================
// ============================================================================

export template <typename T>
struct MPSCRingBuffer final {
    explicit MPSCRingBuffer( size_t capacity )
        : _mtx{}
        , _capacity{ capacity }
        , _buffer{ capacity } {}

    MPSCRingBuffer( const MPSCRingBuffer& ) = delete;
    MPSCRingBuffer( MPSCRingBuffer&& ) = delete;
    auto operator=( const MPSCRingBuffer& ) -> MPSCRingBuffer& = delete;
    auto operator=( MPSCRingBuffer&& ) -> MPSCRingBuffer& = delete;
    ~MPSCRingBuffer() = default;

    // ============ Any producer thread ============

    // Push with the "Drop Oldest" eviction policy.
    auto push( T item ) -> void {
        {
            const auto lock = std::unique_lock{ _mtx };

            // Only producers write _tail, the mutex serializes them.
            const auto tail = _tail.load();
            // See consumer's slot reads.
            auto head = _head.load();

            while ( tail - head >= _capacity ) {
                // Full: drop oldest. The consumer may advance _head concurrently,
                // so this must be a CAS; on failure it reloads head and we recheck.
                if ( _head.compare_exchange_weak( head, head + 1 ) ) {
                    // The oldest slot is evicted and free for reuse.
                    ++head;
                }
            }

            _buffer[tail % _capacity] = std::move( item );
            _tail.store( tail + 1 );
        }

        // Wake a parked consumer, if any. Safe outside the mutex scope since
        // the consumer never takes it.
        _tail.notify_one();
    }

    // ============ Consumer thread only ============

    auto tryPopBatch( size_t maxBatchSize ) -> std::vector<T> {
        auto batch = std::vector<T>{};

        while ( true ) {
            auto head = _head.load();
            const auto tail = _tail.load();

            const auto taken = std::min( tail - head, maxBatchSize );
            if ( taken == 0 ) {
                return batch;
            }

            batch.reserve( taken );
            for ( size_t i = 0; i < taken; ++i ) {
                batch.push_back( std::move( _buffer[( head + i ) % _capacity] ) );
            }

            // The commit must be a CAS: the producer evictors advance _head too.
            if ( _head.compare_exchange_weak( head, head + taken ) ) {
                return batch;
            }

            // An eviction raced the pop, the batch items are simply lost.
            batch.clear();
        }
    }

    template <typename Rep, typename Period>
    auto popBatch( size_t maxBatchSize, std::chrono::duration<Rep, Period> timeout ) -> std::vector<T> {
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        auto head = _head.load();
        auto tail = _tail.load();

        while ( tail == head ) {
            if ( std::chrono::steady_clock::now() >= deadline || _isStopped.load() ) {
                // Worker drains the rest via tryPopBatch.
                return {};
            }

            // Parks in userspace.
            _tail.wait( tail );

            tail = _tail.load();
        }

        // Re-reads indices, grabs everything available.
        return tryPopBatch( maxBatchSize );
    }

    // Pops exactly one element if available.
    auto tryPop() -> std::optional<T> {
        while ( true ) {
            auto head = _head.load();
            const auto tail = _tail.load();

            if ( tail == head ) {
                return std::nullopt;
            }

            auto item = std::optional<T>{ std::in_place };
            *item = std::move( _buffer[head % _capacity] );

            // The commit must be a CAS: the producer evictors advance _head too.
            if ( _head.compare_exchange_weak( head, head + 1 ) ) {
                return item;
            }
        }
    }

    // Parks in userspace until an element appears or shutdown() is called.
    auto pop() -> std::optional<T> {
        auto head = _head.load();
        auto tail = _tail.load();

        while ( tail == head ) {
            if ( _isStopped.load() ) {
                return std::nullopt;
            }
            _tail.wait( tail );
            tail = _tail.load();
        }

        return tryPop();
    }

    auto shutdown() -> void {
        _isStopped.store( true );
        _tail.notify_all();
    }

    [[nodiscard]]
    auto isStopped() const -> bool {
        return _isStopped.load();
    }

    // Returns the count of elements currently stored in the buffer.
    // Callable from any thread, the value is a transient snapshot of the counters.
    [[nodiscard]]
    auto occupancyRate() const -> size_t {
        const auto tail = _tail.load();
        const auto head = _head.load();
        return tail - head;
    }

private:
    // Serializes the producers, the consumer never takes it.
    std::mutex _mtx;
    size_t _capacity;
    std::vector<T> _buffer;

    // Monotonic counters — never wrap, so `tail - head` is always exact.
    std::atomic<size_t> _head{ 0 };
    std::atomic<size_t> _tail{ 0 };
    std::atomic<bool> _isStopped{ false };
};

}  // namespace tire::common
