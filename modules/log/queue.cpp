module;

#include <vector>
#include <mutex>
#include <chrono>
#include <semaphore>
#include <atomic>

export module log : queue;

namespace tire::log {

template <typename T>
class MPMCRingBuffer {
public:
    explicit MPMCRingBuffer( std::size_t capacity )
        : sem_empty_( capacity )
        , sem_full_( 0 )
        , capacity_( capacity )
        , buffer_( capacity ) {}

    // Вставка с политикой "вытеснения старого" (Drop Oldest)
    void push( T item ) {
        // Пытаемся занять слот. Если не вышло - буфер полон.
        bool slot_acquired = sem_empty_.try_acquire();

        std::unique_lock<std::mutex> lock( mtx_ );

        if ( !slot_acquired ) {
            // Буфер полон. Вытесняем самый старый элемент, сдвигая head.
            // Мы НЕ вызываем sem_empty_.release(), потому что немедленно
            // займем этот слот для нового элемента. Общее кол-во элементов не меняется.
            head_ = next( head_ );
        }

        buffer_[tail_] = std::move( item );
        tail_ = next( tail_ );
        lock.unlock();  // Освобождаем мьютекс ДО уведомления семафора

        sem_full_.release();
    }

    // Пакетное извлечение для высокой производительности записи на диск
    std::vector<T> try_pop_batch( std::size_t max_batch_size ) {
        // Пытаемся получить хотя бы один элемент. Если нет - возвращаем пустой вектор.
        if ( !sem_full_.try_acquire() ) {
            return {};
        }

        std::unique_lock<std::mutex> lock( mtx_ );
        std::vector<T> batch;
        batch.reserve( max_batch_size );

        // Мы уже гарантированно забрали 1 элемент семафором выше.
        // Забираем остальные, пока буфер не пуст или не достигнут лимит пачки.
        do {
            batch.push_back( std::move( buffer_[head_] ) );
            head_ = next( head_ );
            sem_empty_.release();  // Освобождаем слот для продюсеров

            if ( batch.size() >= max_batch_size ) {
                break;
            }
        } while ( head_ != tail_ );  // Безопасно проверять, так как мы держим mtx_

        return batch;
    }

    // Блокирующее ожидание с таймаутом для корректного завершения (Shutdown)
    template <typename Rep, typename Period>
    bool wait_for_data( std::chrono::duration<Rep, Period> timeout ) {
        return sem_full_.try_acquire_for( timeout );
    }

    // Сигнал о завершении работы (для прерывания wait_for_data, если нужно)
    void shutdown() {
        is_stopped_.store( true, std::memory_order_release );
        // Искусственно освобождаем семафор, чтобы разбудить ожидающий поток,
        // если он заблокирован в wait_for_data. Поток проверит is_stopped_ и выйдет.
        sem_full_.release();
    }

    bool is_stopped() const { return is_stopped_.load( std::memory_order_acquire ); }

private:
    [[nodiscard]] std::size_t next( std::size_t idx ) const noexcept { return ( idx + 1 ) % capacity_; }

private:
    std::mutex mtx_;
    std::counting_semaphore<> sem_empty_;
    std::counting_semaphore<> sem_full_;
    std::size_t head_{ 0 };
    std::size_t tail_{ 0 };
    std::size_t capacity_;
    std::vector<T> buffer_;
    std::atomic<bool> is_stopped_{ false };
};
}  // namespace tire::log
