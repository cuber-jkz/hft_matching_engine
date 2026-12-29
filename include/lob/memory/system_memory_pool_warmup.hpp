#pragma once
#include <NeForce/core/memory/memory_pool.hpp>

/**
 * @file system_memory_pool_warmup.hpp
 * @brief system_memory_pool 启动预热辅助函数。
 */

namespace lob::memory {

    /**
     * @brief 预热 neforce::system_memory_pool()
     * @param blocks_per_class 每个尺寸类预热时同时持有的块数
     * @return 已预热的 neforce::system_memory_pool() 引用
     * @note 线程本地缓存是每线程独立的
     */
    inline neforce::memory_pool& warm_system_memory_pool(const neforce::size_t blocks_per_class = 32) noexcept {
        neforce::memory_pool& pool = neforce::system_memory_pool();
        constexpr neforce::size_t max_blocks = 256;
        const neforce::size_t count = blocks_per_class < max_blocks ? blocks_per_class : max_blocks;
        void* blocks[max_blocks];

        for (neforce::size_t class_index = 0; class_index < neforce::memory_pool::class_count; ++class_index) {
            const neforce::size_t block_size = neforce::memory_pool::block_size(class_index);
            if (block_size == 0) {
                continue;
            }

            neforce::size_t allocated = 0;
            while (allocated < count) {
                void* block = pool.try_allocate(block_size, neforce::memory_pool::min_align);
                if (block == nullptr) {
                    break;
                }
                blocks[allocated++] = block;
            }
            while (allocated > 0) {
                --allocated;
                pool.deallocate(blocks[allocated], block_size);
            }
        }
        return pool;
    }

} // namespace lob::memory
