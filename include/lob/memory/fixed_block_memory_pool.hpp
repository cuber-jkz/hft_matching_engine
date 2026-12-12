#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <type_traits>
#include <algorithm>
#include <bit>
#include <utility>

namespace lob::memory {

template <typename T, std::size_t Capacity, std::size_t Alignment = alignof(T)>
class FixedBlockMemoryPool {
public:
    static_assert(Capacity > 0, "Capacity must be greater than 0");
    // TODO 1: 思考还需要哪些编译期 static_assert 约束？（对齐必须是 2 的幂？Alignment >= alignof(T)？）
    static_assert(std::has_single_bit(Alignment), "Alignment must be the power of 2");
    static_assert(Alignment >= alignof(T), "Alignment must be greater or equal than alignof(T)");

    FixedBlockMemoryPool() {
        void* raw_mem = ::operator new(sizeof(Slot) * Capacity, std::align_val_t{SlotAlign});
        buffer_ = static_cast<Slot*>(raw_mem);
        for(std::size_t i = 0; i < Capacity - 1; i++) {
            buffer_[i].next = &buffer_[i + 1];
        }
        buffer_[Capacity - 1].next = nullptr;
        free_head_ = buffer_;
    }
    ~FixedBlockMemoryPool() {
        if(buffer_ != nullptr) {
            ::operator delete(buffer_, std::align_val_t{SlotAlign});
        }
    }

    // 内存池持有大量底层存储，禁止拷贝与移动（思考：为什么？）
    FixedBlockMemoryPool(const FixedBlockMemoryPool&) = delete;
    FixedBlockMemoryPool& operator=(const FixedBlockMemoryPool&) = delete;

    // 从池中申请原始未构造内存（O(1)，满时返回 nullptr，严禁抛异常）
    [[nodiscard]] void* allocate() noexcept {
        if(free_head_ == nullptr) return nullptr;
        Slot* slot = free_head_;
        free_head_ = slot->next;
        free_count_--;
        return slot->storage;
    }

    // 归还内存块至 Free-List 头部（O(1)）
    void deallocate(void* ptr) noexcept {
        if(ptr == nullptr) [[unlikely]] { return; }
        Slot* slot = reinterpret_cast<Slot*>(ptr);
        slot->next = free_head_;
        free_head_ = slot;
        free_count_++;
    }

    // 进阶便捷接口：完美转发参数 + 原地构造 (std::construct_at) / 显式析构 (std::destroy_at)
    template <typename... Args>
    [[nodiscard]] T* construct(Args&&... args) noexcept(std::is_nothrow_constructible_v<T, Args...>) {
        void* mem = allocate();
        if (!mem) [[unlikely]] { return nullptr; }
        return std::construct_at(static_cast<T*>(mem), std::forward<Args>(args)...);
    }

    void destroy(T* ptr) noexcept {
        if (!ptr) [[unlikely]] {
            return;
        }
        std::destroy_at(ptr);
        deallocate(ptr);
    }

    [[nodiscard]] std::size_t capacity() const noexcept { return Capacity; }
    [[nodiscard]] std::size_t free_count() const noexcept { return free_count_; } // 可选，方便调试与单测

private:
    // TODO 2: 设计每个 Slot 的对齐字节存储与侵入式 FreeNode 指针
    static constexpr std::size_t SlotAlign = std::max({Alignment, alignof(T), alignof(void*)});
    static constexpr std::size_t RawSize = std::max(sizeof(T), sizeof(void*));
    static constexpr std::size_t SlotSize = (RawSize + SlotAlign - 1) & ~(SlotAlign - 1);
    union alignas(SlotAlign) Slot { Slot* next; std::byte storage[SlotSize]; };
    static_assert(sizeof(Slot) == SlotSize);
    Slot* buffer_{nullptr};
    Slot* free_head_{nullptr};
    std::size_t free_count_{Capacity};
    // TODO 3: 思考存储数组放在栈上还是堆上（Capacity 很大比如 100 万时，直接当成员变量放栈上会怎样？）
    // TODO 4: 构造函数中如何把所有连续 Slot 串联成 Free-List 并完成内存预热（Warm-up）？
};

} // namespace lob::memory