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

    // Блокирующее ожидание с таймаутом для корректного завершения (Shutdown).
    template <typename Rep, typename Period>
    auto waitForData( std::chrono::duration<Rep, Period> timeout ) -> bool {
        //
        return _full.try_acquire_for( timeout );
    }

    // Сигнал о завершении работы (для прерывания waitForData, если нужно).
    auto shutdown() -> void {
        _isStopped.store( true, std::memory_order_release );

        // Искусственно освобождаем семафор, чтобы разбудить поток, заблокированный в waitForData.
        // Поток проверит _isStopped и выйдет.
        _full.release();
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

// template <typename T>
// class mpmc_ring_buffer {
// public:
//     explicit mpmc_ring_buffer( size_t capacity )
//         : _capacity{ capacity }
//         , _buffer{ capacity }
//         , _empty{ static_cast<ptrdiff_t>( capacity ) }
//         , _full{ 0 } {}

//     mpmc_ring_buffer( const mpmc_ring_buffer& ) = delete;
//     auto operator=( const mpmc_ring_buffer& ) -> mpmc_ring_buffer& = delete;

//     // Никогда не блокируется. При переполнении вытесняет самый старый элемент.
//     auto push( T item ) -> void {
//         const auto reserved = _empty.try_acquire();
//         {
//             const auto lock = std::unique_lock{ _mtx };
//             if ( !reserved ) {
//                 _head = next( _head );  // Вытеснили старый.
//                 _dropped.fetch_add( 1, std::memory_order_relaxed );
//             }
//             _buffer[_tail] = std::move( item );
//             _tail = next( _tail );
//         }
//         if ( reserved ) {
//             _full.release();  // Освобождаем permit только если занят новый слот.
//         }
//     }

//     // Ждём первый элемент не дольше timeout, добираем остальные без ожидания.
//     template <typename Rep, typename Period>
//     auto popBatch( size_t maxBatch, std::chrono::duration<Rep, Period> timeout ) -> std::vector<T> {
//         auto batch = std::vector<T>{};
//         if ( !_full.try_acquire_for( timeout ) ) {
//             return batch;
//         }
//         batch.reserve( maxBatch );
//         size_t taken{ 0 };
//         do {
//             {
//                 const auto lock = std::unique_lock{ _mtx };
//                 batch.push_back( std::move( _buffer[_head] ) );
//                 _head = next( _head );
//             }
//             ++taken;
//         } while ( taken < maxBatch && _full.try_acquire() );  // Один permit = один элемент.

//         _empty.release( static_cast<ptrdiff_t>( taken ) );
//         return batch;
//     }

//     // Вызывать только после остановки продюсеров.
//     auto drain() -> std::vector<T> {
//         auto rest = std::vector<T>{};
//         while ( _full.try_acquire() ) {
//             const auto lock = std::unique_lock{ _mtx };
//             rest.push_back( std::move( _buffer[_head] ) );
//             _head = next( _head );
//         }
//         return rest;
//     }

//     auto takeDropped() -> uint64_t { return _dropped.exchange( 0, std::memory_order_relaxed ); }

// private:
//     [[nodiscard]] auto next( size_t idx ) const noexcept -> size_t { return ( idx + 1 ) % _capacity; }

//     size_t _capacity;
//     std::vector<T> _buffer;
//     std::counting_semaphore<> _empty;
//     std::counting_semaphore<> _full;
//     std::mutex _mtx;
//     size_t _head{ 0 };
//     size_t _tail{ 0 };
//     std::atomic<uint64_t> _dropped{ 0 };
// };

}  // namespace tire::log
