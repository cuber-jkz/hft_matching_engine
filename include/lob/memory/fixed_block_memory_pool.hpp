#pragma once
#include <NeForce/core/algorithm/compare.hpp>
#include <NeForce/core/memory/construct.hpp>
#include <NeForce/core/memory/bit.hpp>
#include <NeForce/core/typeinfo/type_traits.hpp>
#include <NeForce/core/utility/scope.hpp>
namespace lob::memory {

    /**
     * @brief 固定类型、固定容量的对象池
     *
     * 构造时一次性分配 Capacity 个连续槽位，并通过侵入式空闲链表管理
     *
     * @tparam T 对象类型
     * @tparam Capacity 槽位数量
     * @tparam Alignment 槽位对齐要求
     * @warning 本类非线程安全，多线程访问需要由调用方同步
     */
    template <typename T, neforce::size_t Capacity, neforce::size_t Alignment = alignof(T)>
    class FixedBlockMemoryPool {
    public:
        static_assert(Capacity > 0, "Capacity must be greater than 0");
        static_assert(neforce::has_single_bit(Alignment), "Alignment must be the power of 2");
        static_assert(Alignment >= alignof(T), "Alignment must be greater or equal than alignof(T)");

        /**
         * @brief 构造内存池并预分配全部槽位
         * @throws std::bad_alloc 当底层 ::operator new 分配失败时抛出
         */
        FixedBlockMemoryPool() {
            void* raw_mem = ::operator new(sizeof(Slot) * Capacity, std::align_val_t{SlotAlign});
            buffer_ = static_cast<Slot*>(raw_mem);
            for (neforce::size_t i = 0; i < Capacity - 1; i++) {
                buffer_[i].next = &buffer_[i + 1];
            }
            buffer_[Capacity - 1].next = nullptr;
            free_head_ = buffer_;
        }

        /**
         * @brief 析构内存池并释放底层存储
         * @note 不会调用仍存活对象的析构函数，调用方需先 destroy 所有已构造对象
         */
        ~FixedBlockMemoryPool() {
            if (buffer_ != nullptr) {
                ::operator delete(buffer_, std::align_val_t{SlotAlign});
            }
        }

        FixedBlockMemoryPool(const FixedBlockMemoryPool&) = delete;
        FixedBlockMemoryPool& operator=(const FixedBlockMemoryPool&) = delete;

        /**
         * @brief 分配一个未构造对象的槽位
         * @return 槽位地址，池耗尽时返回 nullptr
         */
        NEFORCE_LEAK_NODISCARD void* allocate() noexcept {
            if (free_head_ == nullptr) {
                return nullptr;
            }
            Slot* slot = free_head_;
            free_head_ = slot->next;
            free_count_--;
            return slot->storage;
        }

        /**
         * @brief 归还一个槽位
         * @param ptr 由 allocate 或 construct 取得的地址
         * @note ptr 其中已构造对象时应先析构该对象
         * @warning 重复归还或传入其他内存池的指针属于未定义行为
         */
        void deallocate(void* ptr) noexcept {
            if (ptr == nullptr) [[unlikely]] {
                return;
            }
            Slot* slot = static_cast<Slot*>(ptr);
            slot->next = free_head_;
            free_head_ = slot;
            free_count_++;
        }

        /**
         * @brief 在池中就地构造一个 T 对象
         * @tparam Args 构造函数参数类型
         * @param args 转发给 T 构造函数的参数
         * @return 指向新对象的指针，池耗尽时返回 nullptr
         * @note 若 T 的构造函数抛出异常，异常会原样传播，已分配的槽位会自动归还
         */
        template <typename... Args>
        NEFORCE_LEAK_NODISCARD T* construct(Args&&... args) noexcept(neforce::is_nothrow_constructible_v<T, Args...>) {
            void* mem = allocate();
            if (!mem) [[unlikely]] {
                return nullptr;
            }
            if constexpr (!neforce::is_nothrow_constructible_v<T, Args...>) {
                neforce::scope_fail fail([this, mem]() noexcept { deallocate(mem); });
            }
            return neforce::construct(static_cast<T*>(mem), neforce::forward<Args>(args)...);
        }

        /**
         * @brief 析构对象并归还其槽位
         * @param ptr 指向本池中仍存活对象的指针
         */
        void destroy(T* ptr) noexcept {
            if (!ptr) [[unlikely]] {
                return;
            }
            neforce::destroy(ptr);
            deallocate(ptr);
        }

        /**
         * @brief 获取池中槽位的总容量
         * @return 编译期容量 Capacity
         */
        NEFORCE_NODISCARD static constexpr neforce::size_t capacity() noexcept { return Capacity; }

        /**
         * @brief 获取当前空闲槽位数量
         * @return 空闲槽位数 [0, capacity()]
         */
        NEFORCE_NODISCARD neforce::size_t free_count() const noexcept { return free_count_; }

    private:
        // TODO 2: 设计每个 Slot 的对齐字节存储与侵入式 FreeNode 指针
        static constexpr neforce::size_t SlotAlign = neforce::max({Alignment, alignof(T), alignof(void*)});
        static constexpr neforce::size_t RawSize = neforce::max(sizeof(T), sizeof(void*));
        static constexpr neforce::size_t SlotSize = (RawSize + SlotAlign - 1) & ~(SlotAlign - 1);

        union alignas(SlotAlign) Slot {
            Slot* next;
            neforce::byte_t storage[SlotSize];
        };
        static_assert(sizeof(Slot) == SlotSize);

        Slot* buffer_{nullptr};
        Slot* free_head_{nullptr};
        neforce::size_t free_count_{Capacity};
        // TODO 3: 思考存储数组放在栈上还是堆上（Capacity 很大比如 100 万时，直接当成员变量放栈上会怎样？）
        // TODO 4: 构造函数中如何把所有连续 Slot 串联成 Free-List 并完成内存预热（Warm-up）？
    };

} // namespace lob::memory
