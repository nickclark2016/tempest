#ifndef tempest_ecs_archetype_hpp
#define tempest_ecs_archetype_hpp

#include <tempest/algorithm.hpp>
#include <tempest/array.hpp>
#include <tempest/assert.hpp>
#include <tempest/bit.hpp>
#include <tempest/component_type_registry.hpp>
#include <tempest/concepts.hpp>
#include <tempest/ecs_events.hpp>
#include <tempest/event_registry.hpp>
#include <tempest/flat_unordered_map.hpp>
#include <tempest/functional.hpp>
#include <tempest/int.hpp>
#include <tempest/limits.hpp>
#include <tempest/memory.hpp>
#include <tempest/meta.hpp>
#include <tempest/optional.hpp>
#include <tempest/relationship_component.hpp>
#include <tempest/slot_map.hpp>
#include <tempest/span.hpp>
#include <tempest/sparse.hpp>
#include <tempest/string.hpp>
#include <tempest/string_view.hpp>
#include <tempest/traits.hpp>
#include <tempest/vector.hpp>

namespace tempest::ecs
{
    class basic_archetype_registry;

    using basic_archetype_type_info = component_type_info;

    template <typename T>
        requires component<T>
    inline auto create_archetype_type_info() -> basic_archetype_type_info
    {
        using component_type = remove_cvref_t<T>;
        const auto name = []() {
            if constexpr (core::is_normalized_type_name_valid_v<component_type>)
            {
                return core::normalized_type_name<component_type>();
            }
            else
            {
                return core::get_type_name<component_type>();
            }
        }();

        return basic_archetype_type_info{
            .name = name,
            .size = static_cast<uint16_t>(sizeof(T)),
            .alignment = static_cast<uint16_t>(alignof(T)),
            .index = 0,
            .should_duplicate = is_duplicatable_v<T>,
            .descriptor = nullopt,
            .is_serializable = is_serializable_v<T>,
            .is_authorable = is_authorable_v<T>,
            .construct =
                [](void* ptr) {
                    if constexpr (is_default_constructible_v<T>)
                    {
                        [[maybe_unused]] const auto* constructed = tempest::construct_at(static_cast<T*>(ptr));
                    }
                    else
                    {
                        tempest::memset(ptr, 0, sizeof(T));
                    }
                },
            .destruct =
                [](void* ptr) {
                    if constexpr (is_destructible_v<T>)
                    {
                        tempest::destroy_at(static_cast<T*>(ptr));
                    }
                },
            .publish_added = detail::make_component_publish_added<component_type>(),
            .publish_replaced = detail::make_component_publish_replaced<component_type>(),
            .publish_removed = detail::make_component_publish_removed<component_type>(),
        };
    }

    template <typename T>
        requires component<T>
    inline auto create_archetype_type_info(component_type_registry& registry) -> basic_archetype_type_info
    {
        const auto idx = registry.ensure<T>();
        return registry.type_info(idx);
    }

    class TEMPEST_ECS_API basic_archetype_storage
    {
      public:
        basic_archetype_storage(basic_archetype_type_info info, size_t initial_capacity = 0);
        basic_archetype_storage(const basic_archetype_storage& other);
        basic_archetype_storage(basic_archetype_storage&& rhs) noexcept;
        ~basic_archetype_storage();

        auto operator=(const basic_archetype_storage& other) -> basic_archetype_storage&;
        auto operator=(basic_archetype_storage&& rhs) noexcept -> basic_archetype_storage&;

        void reserve(size_t count);
        auto element_at(size_t index) -> byte*;
        [[nodiscard]] auto element_at(size_t index) const -> const byte*;

        [[nodiscard]] auto capacity() const noexcept -> size_t;

        void copy(size_t dst, size_t src);

        [[nodiscard]] auto type_info() const noexcept -> basic_archetype_type_info
        {
            return _storage;
        }

      private:
        basic_archetype_type_info _storage;
        byte* _data{nullptr};
        size_t _size;
    };

    inline auto basic_archetype_storage::capacity() const noexcept -> size_t
    {
        return _size;
    }

    struct TEMPEST_ECS_API basic_archetype_key
    {
        uint32_t index;
        uint32_t generation;
    };

    constexpr auto operator==(basic_archetype_key lhs, basic_archetype_key rhs) noexcept -> bool
    {
        return lhs.index == rhs.index && lhs.generation == rhs.generation;
    }

    constexpr auto operator!=(basic_archetype_key lhs, basic_archetype_key rhs) noexcept -> bool
    {
        return !(lhs == rhs);
    }

    class TEMPEST_ECS_API basic_archetype
    {
      public:
        using key_type = basic_archetype_key;

        basic_archetype(span<const basic_archetype_type_info> field_info);
        basic_archetype(const basic_archetype& other);
        basic_archetype(basic_archetype&& other) noexcept;
        ~basic_archetype();

        auto operator=(const basic_archetype& other) -> basic_archetype&;
        auto operator=(basic_archetype&& other) noexcept -> basic_archetype&;

        auto allocate() -> key_type;
        void reserve(size_t count);
        auto erase(key_type key) -> bool;

        auto element_at(size_t el_index, size_t type_info_index) -> byte*;
        [[nodiscard]] auto element_at(size_t el_index, size_t type_info_index) const -> const byte*;
        auto element_at(key_type key, size_t type_info_index) -> byte*;
        [[nodiscard]] auto element_at(key_type key, size_t type_info_index) const -> const byte*;

        [[nodiscard]] auto size() const noexcept -> size_t;
        [[nodiscard]] auto capacity() const noexcept -> size_t;
        [[nodiscard]] auto empty() const noexcept -> bool;

        [[nodiscard]] auto storages() const noexcept -> span<const basic_archetype_storage>;

      private:
        vector<basic_archetype_key> _trampoline;
        vector<uint32_t> _look_back_table; // points from the index of the value to the trampoline table

        vector<basic_archetype_storage> _storage;
        size_t _element_count{0};
        size_t _element_capacity{0};
        size_t _first_free_element{0};
    };

    inline auto basic_archetype::size() const noexcept -> size_t
    {
        return _element_count;
    }

    inline auto basic_archetype::capacity() const noexcept -> size_t
    {
        return _element_capacity;
    }

    inline auto basic_archetype::empty() const noexcept -> bool
    {
        return _element_count == 0;
    }

    inline auto basic_archetype::storages() const noexcept -> span<const basic_archetype_storage>
    {
        return _storage;
    }

    struct basic_archetype_entity
    {
        basic_archetype::key_type archetype_key;
        size_t archetype_index;
    };

    namespace detail
    {
        /**
         * @brief A bidirectional iterator for basic entity stores.
         *
         * @tparam T The type of the value the iterator points to.
         * @tparam EPC The number of entities per chunk.
         * @tparam EPB The number of entities per block.
         * @tparam BPC The number of blocks per chunk.
         *
         * This struct defines a basic iterator for entity stores in an ECS (Entity Component System). It provides
         * the functionality to iterate over entities in a chunked storage system, where entities are stored in blocks,
         * and blocks are grouped into chunks.
         *
         * The iterator supports bidirectional iteration, meaning it can increment and decrement.
         *
         * @see tempest::ecs::basic_entity_store
         */
        template <typename T, size_t EPC, size_t EPB, size_t BPC>
        struct basic_entity_store_iterator
        {
            // Iterator traits
            using value_type = T::value_type;
            using pointer = value_type*;
            using const_pointer = const value_type*;
            using reference = value_type&;
            using const_reference = const value_type&;
            using difference_type = ptrdiff_t;

            // Named constants
            static constexpr size_t entities_per_chunk = EPC;
            static constexpr size_t entities_per_block = EPB;
            static constexpr size_t blocks_per_chunk = BPC;

            /**
             * @brief Default constructor.
             */
            constexpr basic_entity_store_iterator() noexcept = default;
            constexpr basic_entity_store_iterator(const basic_entity_store_iterator&) noexcept = default;
            constexpr basic_entity_store_iterator(basic_entity_store_iterator&&) noexcept = default;
            constexpr auto operator=(const basic_entity_store_iterator&) noexcept -> basic_entity_store_iterator& = default;
            constexpr auto operator=(basic_entity_store_iterator&&) noexcept -> basic_entity_store_iterator& = default;
            ~basic_entity_store_iterator() = default;

            template <typename OtherT>
                requires(!is_same_v<OtherT, T> && is_convertible_v<OtherT*, T*>)
            constexpr basic_entity_store_iterator(
                const basic_entity_store_iterator<OtherT, EPC, EPB, BPC>& other) noexcept
                : chunks{other.chunks}, index{other.index}, end{other.end}
            {
            }

            /**
             * @brief Construct a new basic entity store iterator object.
             *
             * @param chunks A pointer to the chunks in the entity store.
             * @param index The index of the entity the iterator points to.
             * @param end The end index of the entity store.  This is equivalent to the total number of entities in the
             * store.
             */
            constexpr basic_entity_store_iterator(T* chunks, size_t index, size_t end) noexcept;

            /**
             * @brief Dereference operator.
             */
            [[nodiscard]] constexpr auto operator*() const noexcept -> value_type;

            /**
             * @brief Pre-increment operator.
             */
            constexpr auto operator++() noexcept -> basic_entity_store_iterator&;

            /**
             * @brief Post-increment operator.
             */
            constexpr auto operator++(int) noexcept -> basic_entity_store_iterator;

            /**
             * @brief Pre-decrement operator.
             */
            constexpr auto operator--() noexcept -> basic_entity_store_iterator&;

            /**
             * @brief Post-decrement operator.
             */
            constexpr auto operator--(int) noexcept -> basic_entity_store_iterator;

            /**
             * Pointer to an array of chunks.
             */
            T* chunks{nullptr};

            /**
             * The index of the entity the iterator points to.
             */
            size_t index{0};

            /**
             * The end index of the entity store.
             */
            size_t end{0};
        };

        template <typename T, size_t EPC, size_t EPB, size_t BPC>
        constexpr basic_entity_store_iterator<T, EPC, EPB, BPC>::basic_entity_store_iterator(T* chunks, size_t index,
                                                                                             size_t end) noexcept
            : chunks{chunks}, index{index}, end{end}
        {
        }

        template <typename T, size_t EPC, size_t EPB, size_t BPC>
        constexpr auto basic_entity_store_iterator<T, EPC, EPB, BPC>::operator*() const noexcept
            -> basic_entity_store_iterator<T, EPC, EPB, BPC>::value_type
        {
            auto chunk_index = index / entities_per_chunk;
            auto chunk_offset = index % entities_per_chunk;

            auto block_index = chunk_offset / entities_per_block;
            auto block_offset = chunk_offset % entities_per_block;

            return chunks[chunk_index].blocks[block_index].entities[block_offset];
        }

        template <typename T, size_t EPC, size_t EPB, size_t BPC>
        constexpr auto basic_entity_store_iterator<T, EPC, EPB, BPC>::operator++() noexcept
            -> basic_entity_store_iterator<T, EPC, EPB, BPC>&
        {
            ++index;
            if (index >= end)
            {
                index = end;
                return *this;
            }

            using occupancy_type = make_unsigned_t<remove_cvref_t<decltype(chunks[0].blocks[0].occupancy)>>;

            auto chunk_index = index / entities_per_chunk;
            const auto chunk_offset = index % entities_per_chunk;
            auto block_index = chunk_offset / entities_per_block;
            const auto block_offset = chunk_offset % entities_per_block;

            auto occ = static_cast<occupancy_type>(chunks[chunk_index].blocks[block_index].occupancy);
            const auto remaining = static_cast<occupancy_type>(occ >> block_offset);

            if (remaining != 0)
            {
                const auto trailing_zeros = static_cast<size_t>(tempest::countr_zero(remaining));
                index += trailing_zeros;
                return *this;
            }

            // Advance to the boundary of the next block
            index += (entities_per_block - block_offset);
            ++block_index;
            if (block_index == blocks_per_chunk)
            {
                block_index = 0;
                ++chunk_index;
            }

            // Word-skip subsequent empty blocks in O(1) operations per word
            while (index < end)
            {
                occ = static_cast<occupancy_type>(chunks[chunk_index].blocks[block_index].occupancy);
                if (occ != 0)
                {
                    const auto trailing_zeros = static_cast<size_t>(tempest::countr_zero(occ));
                    index += trailing_zeros;
                    if (index > end)
                    {
                        index = end;
                    }
                    return *this;
                }

                index += entities_per_block;
                ++block_index;
                if (block_index == blocks_per_chunk)
                {
                    block_index = 0;
                    ++chunk_index;
                }
            }

            index = end;
            return *this;
        }

        template <typename T, size_t EPC, size_t EPB, size_t BPC>
        constexpr auto basic_entity_store_iterator<T, EPC, EPB, BPC>::operator++(int) noexcept
            -> basic_entity_store_iterator<T, EPC, EPB, BPC>
        {
            auto self = *this;
            ++(*this);
            return self;
        }

        template <typename T, size_t EPC, size_t EPB, size_t BPC>
        constexpr auto basic_entity_store_iterator<T, EPC, EPB, BPC>::operator--() noexcept
            -> basic_entity_store_iterator<T, EPC, EPB, BPC>&
        {
            if (index == 0)
            {
                return *this;
            }

            using occupancy_type = make_unsigned_t<remove_cvref_t<decltype(chunks[0].blocks[0].occupancy)>>;

            const auto prev_index = index - 1;
            auto chunk_index = prev_index / entities_per_chunk;
            const auto chunk_offset = prev_index % entities_per_chunk;
            auto block_index = chunk_offset / entities_per_block;
            const auto block_offset = chunk_offset % entities_per_block;

            auto occ = static_cast<occupancy_type>(chunks[chunk_index].blocks[block_index].occupancy);
            auto remaining = static_cast<occupancy_type>(0);

            if (block_offset + 1 < entities_per_block)
            {
                const auto mask =
                    (static_cast<occupancy_type>(1) << (block_offset + 1)) - static_cast<occupancy_type>(1);
                remaining = static_cast<occupancy_type>(occ & mask);
            }
            else
            {
                remaining = occ;
            }

            if (remaining != 0)
            {
                constexpr auto total_bits = sizeof(occupancy_type) * char_bit;
                const auto highest_bit = static_cast<size_t>((total_bits - 1) - tempest::countl_zero(remaining));
                const auto block_base = prev_index - block_offset;
                index = block_base + highest_bit;
                return *this;
            }

            if (block_index == 0 && chunk_index == 0)
            {
                index = 0;
                return *this;
            }

            auto block_base = prev_index - block_offset;
            block_base -= entities_per_block;
            if (block_index > 0)
            {
                --block_index;
            }
            else
            {
                block_index = blocks_per_chunk - 1;
                --chunk_index;
            }

            // Word-skip preceding empty blocks backwards in O(1) operations per word
            while (true)
            {
                occ = static_cast<occupancy_type>(chunks[chunk_index].blocks[block_index].occupancy);
                if (occ != 0)
                {
                    constexpr auto total_bits = sizeof(occupancy_type) * char_bit;
                    const auto highest_bit = static_cast<size_t>((total_bits - 1) - tempest::countl_zero(occ));
                    index = block_base + highest_bit;
                    return *this;
                }

                if (block_index == 0 && chunk_index == 0)
                {
                    index = 0;
                    return *this;
                }

                block_base -= entities_per_block;
                if (block_index > 0)
                {
                    --block_index;
                }
                else
                {
                    block_index = blocks_per_chunk - 1;
                    --chunk_index;
                }
            }

            return *this;
        }

        template <typename T, size_t EPC, size_t EPB, size_t BPC>
        constexpr auto basic_entity_store_iterator<T, EPC, EPB, BPC>::operator--(int) noexcept
            -> basic_entity_store_iterator<T, EPC, EPB, BPC>
        {
            auto self = *this;
            --(*this);
            return self;
        }

        /**
         * @brief Equality operator.
         *
         * Checks for equality of two iterators by the index they point to. If the iterators were generated from
         * different basic_entity_stores, this function is undefined.
         *
         * @param lhs The left hand side iterator.
         * @param rhs The right hand side iterator.
         * @return true if the iterators point to the same index, false otherwise.
         */
        template <typename T1, typename T2, size_t EPC, size_t EPB, size_t BPC>
        [[nodiscard]] constexpr auto operator==(const basic_entity_store_iterator<T1, EPC, EPB, BPC>& lhs,
                                                const basic_entity_store_iterator<T2, EPC, EPB, BPC>& rhs) noexcept
            -> bool
        {
            return lhs.index == rhs.index;
        }

        /**
         * @brief Three-way comparison operator.
         *
         * Compares two iterators by the index they point to. If the iterators were generated from different
         * basic_entity_stores, this function is undefined.
         *
         * @param lhs The left hand side iterator.
         * @param rhs The right hand side iterator.
         * @return strong_ordering representing the comparison result of the indices.
         */
        template <typename T1, typename T2, size_t EPC, size_t EPB, size_t BPC>
        [[nodiscard]] constexpr auto operator<=>(const basic_entity_store_iterator<T1, EPC, EPB, BPC>& lhs,
                                                 const basic_entity_store_iterator<T2, EPC, EPB, BPC>& rhs) noexcept
        {
            return lhs.index <=> rhs.index;
        }
    } // namespace detail

    template <typename T, size_t N, integral O>
    class basic_entity_store
    {
      public:
        static constexpr size_t entities_per_chunk = N;
        static constexpr size_t entities_per_block = sizeof(O) * char_bit;
        static constexpr size_t blocks_per_chunk = entities_per_chunk / entities_per_block;

        struct block
        {
            O occupancy{0};
            array<T, entities_per_block> entities{};
        };

        struct chunk
        {
            using value_type = T;

            array<block, blocks_per_chunk> blocks;
        };

        using traits_type = entity_traits<T>;
        using entity_type = traits_type::value_type;
        using version_type = traits_type::version_type;

        using size_type = size_t;

        using iterator =
            detail::basic_entity_store_iterator<chunk, entities_per_chunk, entities_per_block, blocks_per_chunk>;
        using const_iterator =
            detail::basic_entity_store_iterator<const chunk, entities_per_chunk, entities_per_block, blocks_per_chunk>;

        constexpr basic_entity_store() = default;
        constexpr explicit basic_entity_store(size_t initial_capacity);

        [[nodiscard]] constexpr size_type size() const noexcept;
        [[nodiscard]] constexpr size_type capacity() const noexcept;
        [[nodiscard]] constexpr auto empty() const noexcept -> bool;

        [[nodiscard]] constexpr auto begin() noexcept -> iterator;
        [[nodiscard]] constexpr auto begin() const noexcept -> const_iterator;
        [[nodiscard]] constexpr auto cbegin() const noexcept -> const_iterator;

        [[nodiscard]] constexpr auto end() noexcept -> iterator;
        [[nodiscard]] constexpr auto end() const noexcept -> const_iterator;
        [[nodiscard]] constexpr auto cend() const noexcept -> const_iterator;

        [[nodiscard]] constexpr T acquire();
        constexpr void release(T e) noexcept;
        [[nodiscard]] constexpr bool is_valid(T e) const noexcept;
        constexpr void clear() noexcept;
        void reserve(size_t new_capacity);

      private:
        vector<chunk> _chunks;
        T _head = null;

        size_t _count{0};
    };

    template <typename T, size_t N, integral O>
    constexpr basic_entity_store<T, N, O>::basic_entity_store(size_t initial_capacity)
    {
        reserve(initial_capacity);
    }

    template <typename T, size_t N, integral O>
    constexpr basic_entity_store<T, N, O>::size_type basic_entity_store<T, N, O>::size() const noexcept
    {
        return _count;
    }

    template <typename T, size_t N, integral O>
    constexpr basic_entity_store<T, N, O>::size_type basic_entity_store<T, N, O>::capacity() const noexcept
    {
        return _chunks.size() * entities_per_chunk;
    }

    template <typename T, size_t N, integral O>
    constexpr auto basic_entity_store<T, N, O>::empty() const noexcept -> bool
    {
        return size() == 0;
    }

    template <typename T, size_t N, integral O>
    constexpr auto basic_entity_store<T, N, O>::begin() noexcept -> basic_entity_store<T, N, O>::iterator
    {
        using occupancy_type = make_unsigned_t<O>;
        for (size_t chunk_idx = 0; chunk_idx < _chunks.size(); ++chunk_idx)
        {
            for (size_t block_idx = 0; block_idx < blocks_per_chunk; ++block_idx)
            {
                const auto occ = static_cast<occupancy_type>(_chunks[chunk_idx].blocks[block_idx].occupancy);
                if (occ != 0)
                {
                    const auto block_offset = static_cast<size_t>(tempest::countr_zero(occ));
                    return iterator(_chunks.data(),
                                    (chunk_idx * entities_per_chunk) + (block_idx * entities_per_block) +
                                        block_offset,
                                    capacity());
                }
            }
        }
        return end();
    }

    template <typename T, size_t N, integral O>
    constexpr auto basic_entity_store<T, N, O>::begin() const noexcept -> basic_entity_store<T, N, O>::const_iterator
    {
        using occupancy_type = make_unsigned_t<O>;
        for (size_t chunk_idx = 0; chunk_idx < _chunks.size(); ++chunk_idx)
        {
            for (size_t block_idx = 0; block_idx < blocks_per_chunk; ++block_idx)
            {
                const auto occ = static_cast<occupancy_type>(_chunks[chunk_idx].blocks[block_idx].occupancy);
                if (occ != 0)
                {
                    const auto block_offset = static_cast<size_t>(tempest::countr_zero(occ));
                    return const_iterator(_chunks.data(),
                                          (chunk_idx * entities_per_chunk) + (block_idx * entities_per_block) +
                                              block_offset,
                                          capacity());
                }
            }
        }
        return end();
    }

    template <typename T, size_t N, integral O>
    constexpr auto basic_entity_store<T, N, O>::cbegin() const noexcept -> basic_entity_store<T, N, O>::const_iterator
    {
        return begin();
    }

    template <typename T, size_t N, integral O>
    constexpr auto basic_entity_store<T, N, O>::end() noexcept -> basic_entity_store<T, N, O>::iterator
    {
        return iterator(_chunks.data(), capacity(), capacity());
    }

    template <typename T, size_t N, integral O>
    constexpr auto basic_entity_store<T, N, O>::end() const noexcept -> basic_entity_store<T, N, O>::const_iterator
    {
        return const_iterator(_chunks.data(), capacity(), capacity());
    }

    template <typename T, size_t N, integral O>
    constexpr auto basic_entity_store<T, N, O>::cend() const noexcept -> basic_entity_store<T, N, O>::const_iterator
    {
        return const_iterator(_chunks.data(), capacity(), capacity());
    }

    template <typename T, size_t N, integral O>
    constexpr T basic_entity_store<T, N, O>::acquire()
    {
        if (size() == capacity())
        {
            reserve(size() + 1);
        }

        TEMPEST_ASSERT(_head != null);
        T ent = _head;

        auto index = traits_type::as_entity(ent);

        auto chunk_index = index / entities_per_chunk;
        auto chunk_offset = index % entities_per_chunk;

        auto block_index = chunk_offset / entities_per_block;
        auto block_offset = chunk_offset % entities_per_block;

        block& blk = _chunks[chunk_index].blocks[block_index];
        T next = blk.entities[block_offset];
        TEMPEST_ASSERT(next != null);
        _head = next;

        blk.occupancy = tempest::set_bit<size_t>(blk.occupancy, block_offset);

        auto result = traits_type::construct(traits_type::as_entity(ent), traits_type::as_version(next));
        blk.entities[block_offset] = result;

        ++_count;

        return result;
    }

    template <typename T, size_t N, integral O>
    constexpr void basic_entity_store<T, N, O>::release(T e) noexcept
    {
        auto index = traits_type::as_entity(e);

        auto chunk_index = index / entities_per_chunk;
        auto chunk_offset = index % entities_per_chunk;

        auto block_index = chunk_offset / entities_per_block;
        auto block_offset = chunk_offset % entities_per_block;

        block& blk = _chunks[chunk_index].blocks[block_index];

        blk.occupancy = tempest::clear_bit<size_t>(blk.occupancy, block_offset);

        auto head_index = traits_type::as_entity(_head);
        T& to_erase = blk.entities[block_offset];
        to_erase = traits_type::construct(head_index,
                                          traits_type::as_version(to_erase) + 1); // point entity to next, bump version

        _head = e;
        --_count;
    }

    template <typename T, size_t N, integral O>
    constexpr bool basic_entity_store<T, N, O>::is_valid(T e) const noexcept
    {
        auto index = traits_type::as_entity(e);

        auto chunk_index = index / entities_per_chunk;
        auto chunk_offset = index % entities_per_chunk;

        auto block_index = chunk_offset / entities_per_block;
        auto block_offset = chunk_offset % entities_per_block;

        if (chunk_index < _chunks.size())
        {
            const block& blk = _chunks[chunk_index].blocks[block_index];
            return tempest::is_bit_set<size_t>(blk.occupancy, block_offset) &&
                   traits_type::as_version(blk.entities[block_offset]) == traits_type::as_version(e);
        }

        return false;
    }

    template <typename T, size_t N, integral O>
    constexpr void basic_entity_store<T, N, O>::clear() noexcept
    {
        size_t index = 0;
        for (auto& chunk : _chunks)
        {
            for (auto& block : chunk.blocks)
            {
                block.occupancy = 0;
                for (auto& entity : block.entities)
                {
                    entity = traits_type::construct(index + 1, traits_type::as_version(entity) +
                                                                   1); // point entity to next, bump version
                    ++index;
                }
            }
        }

        _count = 0;

        if (!_chunks.empty())
        {
            _head = traits_type::construct(0, traits_type::as_version(_chunks[0].blocks[0].entities[0]));
        }
        else
        {
            _head = null;
        }
    }

    template <typename T, size_t N, integral O>
    inline void basic_entity_store<T, N, O>::reserve(size_t new_capacity)
    {
        if (new_capacity <= capacity())
        {
            return;
        }

        size_t new_chunks = (new_capacity + entities_per_chunk - 1) / entities_per_chunk;

        size_t current_cap = capacity();
        size_t current_chunk_count = _chunks.size();

        _chunks.resize(new_chunks);

        // build next chain
        auto idx = current_cap;
        for (size_t chunk_idx = current_chunk_count; chunk_idx < new_chunks; ++chunk_idx)
        {
            for (size_t block_idx = 0; block_idx < blocks_per_chunk; ++block_idx)
            {
                for (size_t block_offset = 0; block_offset < entities_per_block; ++block_offset)
                {
                    _chunks[chunk_idx].blocks[block_idx].entities[block_offset] =
                        traits_type::construct(idx + 1, 0); // new blocks have all entities as version 0
                    ++idx;
                }
            }
        }

        // attach to current chain
        auto last_chunk = _chunks.size() - 1;
        auto last_block = blocks_per_chunk - 1;
        auto last_offset = entities_per_block - 1;
        _chunks[last_chunk].blocks[last_block].entities[last_offset] = traits_type::construct(current_cap, 0);
        _head = traits_type::construct(current_cap, 0);
    }

    namespace detail
    {
        template <typename... Ts>
        struct component_view_arg_applier
        {
            static constexpr auto arg_count = sizeof...(Ts);

            template <typename Fn, size_t... Is>
            static void apply(Fn&& func, const array<byte*, arg_count>& args, index_sequence<Is...> /*unused*/)
            {
                tempest::forward<Fn>(func)(*reinterpret_cast<remove_cvref_t<Ts>*>(args[Is])...);
            }
        };
    } // namespace detail

    template <typename... Ts>
    class basic_archetype_with_components_view;

    template <typename... Ts>
    class basic_archetype_with_components_iter
    {
      public:
        using view_type = const basic_archetype_with_components_view<Ts...>;

        auto operator++() -> basic_archetype_with_components_iter&
        {
            _parent->_acquire_next_entity(_archetype_index, _entity_index);
            return *this;
        }

        auto operator++(int) -> basic_archetype_with_components_iter
        {
            auto copy = *this;
            _parent->_acquire_next_entity(_archetype_index, _entity_index);
            return copy;
        }

        using reference = tuple<add_lvalue_reference_t<remove_reference_t<Ts>>...>;
        using const_reference = tuple<add_lvalue_reference_t<add_const_t<remove_cvref_t<Ts>>>...>;

        [[nodiscard]] auto operator*() const -> const_reference;

        friend auto operator==(const basic_archetype_with_components_iter& lhs,
                               const basic_archetype_with_components_iter& rhs) -> bool
        {
            return lhs._parent == rhs._parent && lhs._archetype_index == rhs._archetype_index &&
                   lhs._entity_index == rhs._entity_index;
        }

        friend auto operator!=(const basic_archetype_with_components_iter& lhs,
                               const basic_archetype_with_components_iter& rhs) -> bool
        {
            return lhs._entity_index != rhs._entity_index || lhs._archetype_index != rhs._archetype_index ||
                   lhs._parent != rhs._parent;
        }

      private:
        basic_archetype_with_components_iter(view_type& view, size_t archetype_idx, size_t entity_idx)
            : _parent{&view}, _archetype_index{archetype_idx}, _entity_index{entity_idx}
        {
        }

        view_type* _parent;
        size_t _archetype_index;
        size_t _entity_index;

        template <size_t... Is>
        auto _deref_const(const auto& archetype, span<const size_t> argument_indices,
                          index_sequence<Is...> /*unused*/) const -> tuple<add_const_t<remove_cvref_t<Ts>>&...>
        {
            return make_tuple(tempest::cref(*reinterpret_cast<add_const_t<remove_cvref_t<Ts>>*>(
                archetype.element_at(_entity_index, argument_indices[Is])))...);
        }

        friend class basic_archetype_with_components_view<Ts...>;
    };

    /**
     * @brief A view into a basic archetype with a specific set of components. This type is not for exact matching of an
     * archetype, but finding entities in archetypes that contain at least the set of components specified.
     *
     * @tparam Ts The types of the components in the archetype.
     */
    template <typename... Ts>
    class basic_archetype_with_components_view
    {
      public:
        using registry_type = const basic_archetype_registry;

        explicit basic_archetype_with_components_view(registry_type& parent);

        template <typename... Ex>
        auto without() const -> basic_archetype_with_components_view<Ts...>;

        auto begin() const -> basic_archetype_with_components_iter<Ts...>
        {
            return cbegin();
        }

        auto cbegin() const -> basic_archetype_with_components_iter<Ts...>;

        auto end() const -> basic_archetype_with_components_iter<Ts...>
        {
            return cend();
        }

        auto cend() const -> basic_archetype_with_components_iter<Ts...>;

      private:
        friend class basic_archetype_registry;
        friend class basic_archetype_with_components_iter<Ts...>;

        registry_type* _registry;
        basic_archetype_types_hash<component_type_registry::max_component_types> _type_hash_mask;
        basic_archetype_types_hash<component_type_registry::max_component_types> _exclude_hash_mask{};
        static constexpr auto argument_count = sizeof...(Ts);

        auto _acquire_next_entity(/*inout*/ size_t& archetype_index, /*intout*/ size_t& entity_index) const -> void;
    };

    class registry_snapshot;
    class raw_registry_access;

    class TEMPEST_ECS_API basic_archetype_registry
    {
      public:
        static constexpr size_t max_component_types = component_type_registry::max_component_types;
        static constexpr size_t default_entities_per_chunk = 4096;
        using types_hash_type = basic_archetype_types_hash<max_component_types>;

        basic_archetype_registry(event::event_registry& event_registry, component_type_registry& type_registry);

        basic_archetype_registry(const basic_archetype_registry&) = delete;
        basic_archetype_registry(basic_archetype_registry&& other) noexcept;
        ~basic_archetype_registry() = default;

        auto operator=(const basic_archetype_registry&) -> basic_archetype_registry& = delete;
        auto operator=(basic_archetype_registry&& other) noexcept -> basic_archetype_registry&;

        [[nodiscard]] auto snapshot() const -> registry_snapshot;
        auto restore(registry_snapshot&& snap) -> void;
        auto restore(const registry_snapshot& snap) -> void;

        using entity_type = entity;

        template <typename... Ts>
            requires(component<Ts> && ...)
        auto create() -> entity_type;

        template <typename... Ts>
            requires(component<Ts> && ...) && (sizeof...(Ts) > 0)
        auto create_initialized(Ts&&... components) -> entity_type;

        void destroy(entity_type entity);

        template <typename T>
        auto assign(entity_type entity, T&& component) -> const remove_cvref_t<T>&;

        template <typename T>
        auto replace(entity_type entity, T&& component) -> const remove_cvref_t<T>&;

        template <typename T>
        auto assign_or_replace(entity_type entity, T&& component) -> const remove_cvref_t<T>&;

        template <typename T>
        void remove(entity_type entity);

        template <typename T>
        auto get(entity_type entity) const -> const remove_cvref_t<T>&;

        template <typename T>
        auto get(entity_type entity) -> remove_cvref_t<T>&;

        template <typename T>
        auto try_get(entity_type entity) const noexcept -> const remove_cvref_t<T>*;

        template <typename T>
        auto try_get(entity_type entity) noexcept -> remove_cvref_t<T>*;

        template <typename... Ts>
        [[nodiscard]] auto has(entity_type entity) const -> bool;

        [[nodiscard]] auto is_valid(entity_type entity) const noexcept -> bool;

        [[nodiscard]] auto size() const noexcept -> size_t;

        auto duplicate(entity_type src) -> entity_type;

        auto reparent(entity_type child, entity_type new_parent, entity_type insert_before = tombstone) -> bool;
        auto reparent_head(entity_type child, entity_type new_parent) -> bool;
        auto reparent_children(span<const entity_type> children, entity_type new_parent,
                               entity_type insert_before = tombstone) -> bool;
        void unlink(entity_type child);
        void destroy_recursive(entity_type root);
        void destroy_and_reparent_children(entity_type target);

        template <typename Fn>
        void each(Fn&& func);

        [[nodiscard]] auto name(entity_type entity) const -> optional<string_view>;
        void name(entity_type entity, string_view name);

        [[nodiscard]] auto find_first_with_name(string_view name) const -> optional<entity_type>;
        [[nodiscard]] auto find_all_with_name(string_view name) const -> vector<entity_type>;

        template <typename... Ts>
        auto with() -> basic_archetype_with_components_view<Ts...>
        {
            return basic_archetype_with_components_view<Ts...>(*this);
        }

        template <typename... Ts>
        auto with() const -> basic_archetype_with_components_view<Ts...>
        {
            return basic_archetype_with_components_view<Ts...>(*this);
        }

        [[nodiscard]] auto has_event_registry() const noexcept -> bool
        {
            return _event_registry != nullptr;
        }

        [[nodiscard]] auto event_registry() noexcept -> event::event_registry&
        {
            return *_event_registry;
        }

        [[nodiscard]] auto event_registry() const noexcept -> const event::event_registry&
        {
            return *_event_registry;
        }

        [[nodiscard]] auto type_registry() noexcept -> component_type_registry&
        {
            return *_type_registry;
        }

        [[nodiscard]] auto type_registry() const noexcept -> const component_type_registry&
        {
            return *_type_registry;
        }

      private:
        vector<basic_archetype> _archetypes;
        vector<types_hash_type> _hashes;

        basic_entity_store<entity_type, default_entities_per_chunk, uint64_t> _entities;
        sparse_map<basic_archetype_entity> _entity_archetype_mapping;

        flat_unordered_map<entity, tempest::string> _names;

        event::event_registry* _event_registry;
        component_type_registry* _type_registry;

        template <typename Fn, typename... Args>
        void _each_impl(Fn&& func, core::type_list<Args...>*);

        [[nodiscard]] auto _index_of_component_in_archetype(size_t arch_index, size_t component_id) const -> size_t;

        template <typename... Ts>
        friend class basic_archetype_with_components_iter;

        template <typename... Ts>
        friend class basic_archetype_with_components_view;

        friend class raw_registry_access;
        friend class registry_snapshot;

        [[nodiscard]] auto _has_raw(entity_type entity, uint32_t type_index) const noexcept -> bool;
        [[nodiscard]] auto _get_component_raw(entity_type entity, uint32_t type_index) const noexcept -> const void*;
        [[nodiscard]] auto _get_component_raw(entity_type entity, uint32_t type_index) noexcept -> void*;
        [[nodiscard]] auto _get_component_types(entity_type entity) const -> vector<component_type_info>;
        auto _assign_raw(entity_type entity, const component_type_info& type_info, const void* src_data = nullptr)
            -> void*;
        auto _assign_raw(entity_type entity, uint32_t type_index, const void* src_data = nullptr) -> void*;
        auto _remove_raw(entity_type entity, uint32_t type_index) -> bool;
    };

    /// @brief Opaque snapshot capturing all archetype storage data, entity store versions,
    /// free list state, entity mappings, and name tables for Play Mode restoration.
    class TEMPEST_ECS_API registry_snapshot
    {
      public:
        registry_snapshot() = default;

        [[nodiscard]] auto empty() const noexcept -> bool
        {
            return _entities.empty();
        }

        [[nodiscard]] auto size() const noexcept -> size_t
        {
            return _entities.size();
        }

      private:
        vector<basic_archetype> _archetypes;
        vector<basic_archetype_registry::types_hash_type> _hashes;
        basic_entity_store<entity, basic_archetype_registry::default_entities_per_chunk, uint64_t> _entities;
        sparse_map<basic_archetype_entity> _entity_archetype_mapping;
        flat_unordered_map<entity, tempest::string> _names;

        friend class basic_archetype_registry;
    };

    /// @brief Friended system-level accessor for type-erased component manipulation.
    /// Exposes raw storage operations needed by serializers, inspectors, and tools
    /// without polluting the type-safe public interface of basic_archetype_registry.
    class TEMPEST_ECS_API raw_registry_access
    {
      public:
        [[nodiscard]] static auto has(const basic_archetype_registry& registry,
                                      basic_archetype_registry::entity_type entity,
                                      uint32_t type_index) noexcept -> bool
        {
            return registry._has_raw(entity, type_index);
        }

        [[nodiscard]] static auto get_component_raw(const basic_archetype_registry& registry,
                                                    basic_archetype_registry::entity_type entity,
                                                    uint32_t type_index) noexcept -> const void*
        {
            return registry._get_component_raw(entity, type_index);
        }

        [[nodiscard]] static auto get_component_raw(basic_archetype_registry& registry,
                                                    basic_archetype_registry::entity_type entity,
                                                    uint32_t type_index) noexcept -> void*
        {
            return registry._get_component_raw(entity, type_index);
        }

        [[nodiscard]] static auto get_component_types(const basic_archetype_registry& registry,
                                                      basic_archetype_registry::entity_type entity)
            -> vector<component_type_info>
        {
            return registry._get_component_types(entity);
        }

        static auto assign_raw(basic_archetype_registry& registry,
                               basic_archetype_registry::entity_type entity,
                               const component_type_info& type_info,
                               const void* src_data = nullptr) -> void*
        {
            return registry._assign_raw(entity, type_info, src_data);
        }

        static auto assign_raw(basic_archetype_registry& registry,
                               basic_archetype_registry::entity_type entity,
                               uint32_t type_index,
                               const void* src_data = nullptr) -> void*
        {
            return registry._assign_raw(entity, type_index, src_data);
        }

        static auto remove_raw(basic_archetype_registry& registry,
                               basic_archetype_registry::entity_type entity,
                               uint32_t type_index) -> bool
        {
            return registry._remove_raw(entity, type_index);
        }
    };

    struct TEMPEST_ECS_API self_component
    {
        basic_archetype_registry::entity_type entity;
    };

    template <>
    struct is_duplicatable<self_component> : false_type
    {
    };

    template <>
    struct is_serializable<self_component> : false_type
    {
    };

    template <>
    struct is_authorable<self_component> : false_type
    {
    };

    inline basic_archetype_registry::basic_archetype_registry(event::event_registry& event_registry,
                                                              component_type_registry& type_registry)
        : _event_registry{&event_registry}, _type_registry{&type_registry}
    {
    }

    inline basic_archetype_registry::basic_archetype_registry(basic_archetype_registry&& other) noexcept
        : _archetypes{tempest::move(other._archetypes)}, _hashes{tempest::move(other._hashes)},
          _entities{tempest::move(other._entities)},
          _entity_archetype_mapping{tempest::move(other._entity_archetype_mapping)},
          _names{tempest::move(other._names)},
          _event_registry{tempest::exchange(other._event_registry, nullptr)},
          _type_registry{tempest::exchange(other._type_registry, nullptr)}
    {
    }

    inline auto basic_archetype_registry::operator=(basic_archetype_registry&& other) noexcept
        -> basic_archetype_registry&
    {
        if (this == &other)
        {
            return *this;
        }

        _archetypes = tempest::move(other._archetypes);
        _hashes = tempest::move(other._hashes);
        _entities = tempest::move(other._entities);
        _entity_archetype_mapping = tempest::move(other._entity_archetype_mapping);
        _names = tempest::move(other._names);
        _event_registry = tempest::exchange(other._event_registry, nullptr);
        _type_registry = tempest::exchange(other._type_registry, nullptr);

        return *this;
    }

    template <typename... Ts>
        requires(component<Ts> && ...)
    inline auto basic_archetype_registry::create() -> basic_archetype_registry::entity_type
    {
        auto key = _entities.acquire();

        assign(key, self_component{
                        .entity = key,
                    });

        (assign(key, Ts{}), ...);

        _event_registry->dispatcher<entity_created_event<basic_archetype_registry::entity_type>>().publish({
            .entity = key,
        });

        return key;
    }

    template <typename... Ts>
        requires(component<Ts> && ...) && (sizeof...(Ts) > 0)
    inline auto basic_archetype_registry::create_initialized(Ts&&... components)
        -> basic_archetype_registry::entity_type
    {
        auto entity = create<Ts...>();
        (assign<Ts>(entity, tempest::forward<Ts>(components)), ...);
        return entity;
    }

    template <typename T>
    inline auto basic_archetype_registry::assign(basic_archetype_registry::entity_type entity, T&& component)
        -> const remove_cvref_t<T>&
    {
        using component_type = remove_cvref_t<T>;

        // Check if the entity has an archetype
        const auto archetype_key_iter = _entity_archetype_mapping.find(entity);
        const auto is_empty_entity = archetype_key_iter == _entity_archetype_mapping.end();
        const auto type_index = _type_registry->ensure<component_type>();
        const auto type_info = _type_registry->type_info(type_index);

        const auto type_hash = [&]() -> types_hash_type {
            if (is_empty_entity)
            {
                auto hash = types_hash_type{};
                hash.hash[type_index / char_bit] |= static_cast<byte>(1 << (type_index % char_bit));
                return hash;
            }

            const auto existing_key = archetype_key_iter->second;
            const auto existing_archetype_index = existing_key.archetype_index;

            auto existing_hash = _hashes[existing_archetype_index];
            existing_hash.hash[type_index / char_bit] |= static_cast<byte>(1 << (type_index % char_bit));

            return existing_hash;
        }();

        auto hash_iter = tempest::find(_hashes.begin(), _hashes.end(), type_hash);
        if (hash_iter == _hashes.end())
        {
            // Create a new archetype
            auto new_types = vector<basic_archetype_type_info>();
            new_types.push_back(type_info);

            if (!is_empty_entity)
            {
                const auto& existing_arch = _archetypes[archetype_key_iter->second.archetype_index];
                auto existing_storage_view = existing_arch.storages();

                for (const auto& storage : existing_storage_view)
                {
                    new_types.push_back(storage.type_info());
                }

                tempest::sort(new_types.begin(), new_types.end(),
                              [](const auto& lhs, const auto& rhs) -> auto { return lhs.index < rhs.index; });
            }

            _hashes.push_back(type_hash);

            hash_iter = _hashes.end() - 1;

            _archetypes.emplace_back(new_types);
        }

        const auto target_archetype_index = tempest::distance(_hashes.begin(), hash_iter);
        auto& target_arch = _archetypes[target_archetype_index];
        const auto target_arch_key = target_arch.allocate();

        if (!is_empty_entity)
        {
            // Copy existing components
            const auto existing_arch_index = archetype_key_iter->second.archetype_index;
            auto& existing_arch = _archetypes[existing_arch_index];

            for (size_t i = 0; i < existing_arch.storages().size(); ++i)
            {
                auto ti = existing_arch.storages()[i].type_info();
                auto storage_index = ti.index;
                auto existing_component_index = _index_of_component_in_archetype(existing_arch_index, storage_index);
                auto new_component_index = _index_of_component_in_archetype(target_archetype_index, storage_index);

                auto* existing_data =
                    existing_arch.element_at(archetype_key_iter->second.archetype_key, existing_component_index);
                auto new_data = target_arch.element_at(target_arch_key, new_component_index);

                tempest::copy_n(existing_data, ti.size, new_data);
            }

            existing_arch.erase(archetype_key_iter->second.archetype_key);
        }

        auto new_component_index = _index_of_component_in_archetype(target_archetype_index, type_info.index);
        auto new_component_ptr = target_arch.element_at(target_arch_key, new_component_index);
        auto* result_ptr = construct_at(reinterpret_cast<remove_cvref_t<T>*>(new_component_ptr), component);

        auto new_key = ecs::basic_archetype_entity{
            .archetype_key = target_arch_key,
            .archetype_index = static_cast<uint64_t>(target_archetype_index),
        };

        if (is_empty_entity)
        {
            _entity_archetype_mapping.insert(entity, new_key);
        }
        else
        {
            _entity_archetype_mapping[entity] = new_key;
        }

        if constexpr (event::event_type<component_added_event<basic_archetype_registry::entity_type, component_type>>)
        {
            _event_registry
                ->dispatcher<component_added_event<basic_archetype_registry::entity_type, component_type>>()
                .publish({
                    .entity = entity,
                    .component = *result_ptr,
                });
        }

        if (_event_registry != nullptr)
        {
            _event_registry->dispatcher<entity_component_added_event<basic_archetype_registry::entity_type>>().publish({
                .entity = entity,
                .component_type_index = type_info.index,
            });
        }

        return *result_ptr;
    }

    template <typename T>
    inline auto basic_archetype_registry::replace(basic_archetype_registry::entity_type entity, T&& value)
        -> const remove_cvref_t<T>&
    {
        using component_type = remove_cvref_t<T>;
        const auto type_index = _type_registry->ensure<component_type>();

        auto key = _entity_archetype_mapping[entity];
        auto archetype_index = key.archetype_index;
        const auto comp_index = _index_of_component_in_archetype(archetype_index, type_index);

        auto& arch = _archetypes[archetype_index];
        auto* data = arch.element_at(key.archetype_key, comp_index);

        const auto old_value = *reinterpret_cast<component_type*>(data);

        auto* res = construct_at(reinterpret_cast<component_type*>(data), value);

        if constexpr (event::event_type<component_replaced_event<basic_archetype_registry::entity_type, component_type>>)
        {
            _event_registry
                ->dispatcher<component_replaced_event<basic_archetype_registry::entity_type, component_type>>()
                .publish({
                    .entity = entity,
                    .old_component = old_value,
                    .new_component = *res,
                });
        }

        return *res;
    }

    template <typename T>
    inline auto basic_archetype_registry::assign_or_replace(basic_archetype_registry::entity_type entity, T&& value)
        -> const remove_cvref_t<T>&
    {
        if (has<T>(entity))
        {
            return replace(entity, tempest::move(value));
        }
        return assign(entity, tempest::move(value));
    }

    template <typename T>
    inline void basic_archetype_registry::remove(basic_archetype_registry::entity_type entity)
    {
        using component_type = remove_cvref_t<T>;
        const auto type_info_index = _type_registry->ensure<component_type>();

        auto key = _entity_archetype_mapping[entity];
        auto archetype_index = key.archetype_index;

        auto comp_index = _index_of_component_in_archetype(archetype_index, type_info_index);

        auto* arch = &_archetypes[archetype_index];
        auto* data = arch->element_at(key.archetype_key, comp_index);

        const auto old_value = *reinterpret_cast<component_type*>(data);

        (void)destroy_at(reinterpret_cast<component_type*>(data));

        // Create a hash without the component
        auto hash = _hashes[archetype_index];
        hash.hash[type_info_index / char_bit] &= static_cast<byte>(~(1 << (type_info_index % char_bit)));

        // Check if the archetype already exists
        const auto* archetype_it = tempest::find(_hashes.begin(), _hashes.end(), hash);

        if (archetype_it == _hashes.end())
        {
            // Create a new archetype
            auto existing_storage_view = arch->storages();
            vector<basic_archetype_type_info> new_types;

            for (const auto& storage : existing_storage_view)
            {
                if (storage.type_info().index != type_info_index)
                {
                    new_types.push_back(storage.type_info());
                }
            }

            tempest::sort(new_types.begin(), new_types.end(),
                          [](const auto& lhs, const auto& rhs) -> auto { return lhs.index < rhs.index; });

            auto capacity = arch->capacity();
            auto& new_arch = _archetypes.emplace_back(new_types);
            new_arch.reserve(capacity);
            _hashes.push_back(hash);

            archetype_it = _hashes.end() - 1;
        }

        auto new_archetype_index = tempest::distance(_hashes.cbegin(), archetype_it);
        auto& new_arch = _archetypes[new_archetype_index];
        auto new_key = new_arch.allocate();

        arch = &_archetypes[key.archetype_index];

        // Copy the entity's data to the new archetype, skipping the removed component
        const auto& existing_hash = _hashes[archetype_index];
        const auto& new_hash = _hashes[new_archetype_index];

        size_t components_written = 0;

        for (size_t i = 0; i < max_component_types; ++i)
        {
            // Test the bit at i
            const bool existing_bit =
                (existing_hash.hash[i / char_bit] & static_cast<byte>(1 << (i % char_bit))) != static_cast<byte>(0);
            const bool new_bit =
                (new_hash.hash[i / char_bit] & static_cast<byte>(1 << (i % char_bit))) != static_cast<byte>(0);

            auto existing_component_index = _index_of_component_in_archetype(archetype_index, i);
            auto new_component_index = _index_of_component_in_archetype(new_archetype_index, i);

            if (existing_bit && new_bit)
            {
                // Copy the component
                auto* existing_data = arch->element_at(key.archetype_key, existing_component_index);
                auto* new_data = new_arch.element_at(new_key, new_component_index);
                copy_n(existing_data, arch->storages()[existing_component_index].type_info().size, new_data);

                ++components_written;
            }

            // Early exit if we've copied all the components
            if (components_written == new_arch.storages().size())
            {
                break;
            }
        }

        // Erase the old entity
        arch->erase(key.archetype_key);

        // Update the entity key
        auto entity_key = basic_archetype_entity{
            .archetype_key = new_key,
            .archetype_index = static_cast<size_t>(new_archetype_index),
        };

        _entity_archetype_mapping[entity] = entity_key;

        if constexpr (event::event_type<component_removed_event<basic_archetype_registry::entity_type, component_type>>)
        {
            _event_registry
                ->dispatcher<component_removed_event<basic_archetype_registry::entity_type, component_type>>()
                .publish({
                    .entity = entity,
                    .component = old_value,
                });
        }

        if (_event_registry != nullptr)
        {
            _event_registry->dispatcher<entity_component_removed_event<basic_archetype_registry::entity_type>>().publish({
                .entity = entity,
                .component_type_index = type_info_index,
            });
        }
    }

    template <typename T>
    inline auto basic_archetype_registry::get(basic_archetype_registry::entity_type entity) const
        -> const remove_cvref_t<T>&
    {
        const auto* comp_ptr = try_get<T>(entity);
        TEMPEST_ASSERT(comp_ptr != nullptr);
        return *comp_ptr;
    }

    template <typename T>
    inline auto basic_archetype_registry::try_get(basic_archetype_registry::entity_type entity) const noexcept
        -> const remove_cvref_t<T>*
    {
        using component_type = remove_cvref_t<T>;
        const auto type_index_opt = _type_registry->template type_index<component_type>();
        if (!type_index_opt.has_value())
        {
            return nullptr;
        }
        return reinterpret_cast<const component_type*>(_get_component_raw(entity, *type_index_opt));
    }

    template <typename T>
    inline auto basic_archetype_registry::get(basic_archetype_registry::entity_type entity)
        -> remove_cvref_t<T>&
    {
        auto* comp_ptr = try_get<T>(entity);
        TEMPEST_ASSERT(comp_ptr != nullptr);
        return *comp_ptr;
    }

    template <typename T>
    inline auto basic_archetype_registry::try_get(basic_archetype_registry::entity_type entity) noexcept
        -> remove_cvref_t<T>*
    {
        using component_type = remove_cvref_t<T>;
        const auto type_index_opt = _type_registry->template type_index<component_type>();
        if (!type_index_opt.has_value())
        {
            return nullptr;
        }
        return reinterpret_cast<component_type*>(_get_component_raw(entity, *type_index_opt));
    }

    template <typename... Ts>
    inline auto basic_archetype_registry::has(basic_archetype_registry::entity_type entity) const -> bool
    {
        const auto iter = _entity_archetype_mapping.find(entity);
        if (iter == _entity_archetype_mapping.end())
        {
            return false;
        }

        const auto key = iter->second;
        if (key.archetype_index >= _hashes.size())
        {
            return false;
        }

        const auto& hash = _hashes[key.archetype_index];
        auto check_has = [this, &hash]<typename U>() -> bool {
            const auto opt_idx = _type_registry->template type_index<remove_cvref_t<U>>();
            if (!opt_idx.has_value())
            {
                return false;
            }
            const auto type_index = *opt_idx;
            if (type_index >= max_component_types)
            {
                return false;
            }
            return (hash.hash[type_index / char_bit] & static_cast<byte>(1 << (type_index % char_bit))) !=
                   static_cast<byte>(0);
        };
        return (check_has.template operator()<Ts>() && ...);
    }

    inline auto basic_archetype_registry::size() const noexcept -> size_t
    {
        return _entities.size();
    }

    inline auto basic_archetype_registry::is_valid(entity_type entity) const noexcept -> bool
    {
        return _entities.is_valid(entity);
    }

    inline auto basic_archetype_registry::_index_of_component_in_archetype(size_t arch_index, size_t component_id) const
        -> size_t
    {
        size_t result = 0;

        for (size_t i = 0; i < _archetypes[arch_index].storages().size(); ++i)
        {
            if (_archetypes[arch_index].storages()[i].type_info().index == component_id)
            {
                return result;
            }
            ++result;
        }
        return result;
    }

    namespace detail
    {
        template <size_t N, typename... Ts>
        struct for_each_fn_applier;

        template <size_t N, typename... Ts>
        struct for_each_fn_applier<N, core::type_list<Ts...>>
        {
            template <typename Fn, size_t... Is>
            static void apply(Fn&& fn, array<byte*, N>&& args, index_sequence<Is...> /*unused*/)
            {
                tempest::forward<Fn>(fn)(*reinterpret_cast<remove_cvref_t<Ts>*>(args[Is])...);
            }

            template <typename Fn>
            static void apply(Fn&& fn, array<byte*, N>&& args)
            {
                using fn_traits = function_traits<remove_cvref_t<Fn>>;
                constexpr auto argument_count = core::type_list_size_v<typename fn_traits::argument_types>;

                using arg_indices = make_index_sequence<argument_count>;

                apply(tempest::forward<Fn>(fn), tempest::move(args), arg_indices{});
            }
        };
    } // namespace detail

    template <typename Fn>
    inline void basic_archetype_registry::each(Fn&& func)
    {
        using fn_traits = function_traits<remove_cvref_t<Fn>>;
        _each_impl(tempest::forward<Fn>(func), static_cast<typename fn_traits::argument_types*>(nullptr));
    }

    template <typename Fn, typename... Args>
    inline void basic_archetype_registry::_each_impl(Fn&& func, core::type_list<Args...>*)
    {
        const auto hash_mask = _type_registry->template hash_mask<remove_cvref_t<Args>...>();
        constexpr auto argument_count = sizeof...(Args);

        for (size_t i = 0; i < _archetypes.size(); ++i)
        {
            // Test against the hash mask
            const auto& hash = _hashes[i];
            bool matches = true;
            for (size_t j = 0; j < types_hash_type::count; ++j)
            {
                if ((hash_mask.hash[j] & hash.hash[j]) != hash_mask.hash[j])
                {
                    matches = false;
                    break;
                }
            }

            if (matches)
            {
                basic_archetype& arch = _archetypes[i];

                const auto argument_indices = array<size_t, argument_count>{_index_of_component_in_archetype(
                    i, _type_registry->template type_index<remove_cvref_t<Args>>().value_or(0))...};

                for (size_t j = 0; j < arch.size(); ++j)
                {
                    array<byte*, argument_count> arguments;

                    for (size_t k = 0; k < argument_count; ++k)
                    {
                        size_t storage_index = argument_indices[k];
                        byte* storage_data = arch.element_at(j, storage_index);

                        arguments[k] = storage_data;
                    }

                    detail::for_each_fn_applier<argument_count, core::type_list<Args...>>::apply(
                        tempest::forward<Fn>(func), tempest::move(arguments));
                }
            }
        }
    }

    using archetype_registry = basic_archetype_registry;
    using registry = archetype_registry;

    class basic_archetype_entity_hierarchy_iterator
    {
      public:
        using value_type = basic_archetype_registry::entity_type;
        using difference_type = ptrdiff_t;

        basic_archetype_entity_hierarchy_iterator(const basic_archetype_registry& reg,
                                                  basic_archetype_registry::entity_type root, size_t level) noexcept;

        auto operator++() noexcept -> basic_archetype_entity_hierarchy_iterator&;
        auto operator++(int) noexcept -> basic_archetype_entity_hierarchy_iterator;

        auto operator*() const noexcept -> value_type;

      private:
        const basic_archetype_registry* _registry;
        basic_archetype_registry::entity_type _current;
        size_t _level;
    };

    inline basic_archetype_entity_hierarchy_iterator::basic_archetype_entity_hierarchy_iterator(
        const basic_archetype_registry& reg, basic_archetype_registry::entity_type root, size_t level) noexcept
        : _registry{&reg}, _current{root}, _level{level}
    {
    }

    inline auto basic_archetype_entity_hierarchy_iterator::operator*() const noexcept
        -> basic_archetype_entity_hierarchy_iterator::value_type
    {
        return _current;
    }

    inline auto basic_archetype_entity_hierarchy_iterator::operator++() noexcept
        -> basic_archetype_entity_hierarchy_iterator&
    {
        const auto* rel_comp =
            _registry->try_get<relationship_component<basic_archetype_registry::entity_type>>(_current);
        if (rel_comp == nullptr)
        {
            _current = tombstone;
            return *this;
        }

        if (rel_comp->first_child != tombstone)
        {
            _current = rel_comp->first_child;
            ++_level;
            return *this;
        }

        if (rel_comp->next_sibling != tombstone)
        {
            _current = rel_comp->next_sibling;
            return *this;
        }

        while (rel_comp->parent != tombstone)
        {
            --_level;

            if (_level == 0) // Reached the root
            {
                _current = tombstone;
                return *this;
            }

            const auto* parent_rel_comp =
                _registry->try_get<relationship_component<basic_archetype_registry::entity_type>>(rel_comp->parent);

            if (parent_rel_comp == nullptr) [[unlikely]]
            {
                _current = tombstone;
                return *this;
            }

            if (parent_rel_comp->next_sibling != tombstone)
            {
                _current = parent_rel_comp->next_sibling;
                return *this;
            }

            rel_comp = parent_rel_comp;
        }

        tempest::unreachable();
    }

    inline auto basic_archetype_entity_hierarchy_iterator::operator++(int) noexcept
        -> basic_archetype_entity_hierarchy_iterator
    {
        auto copy = *this;
        ++(*this);
        return copy;
    }

    inline auto operator==(const basic_archetype_entity_hierarchy_iterator& lhs,
                           const basic_archetype_entity_hierarchy_iterator& rhs) noexcept -> bool
    {
        return *lhs == *rhs;
    }

    inline auto operator!=(const basic_archetype_entity_hierarchy_iterator& lhs,
                           const basic_archetype_entity_hierarchy_iterator& rhs) noexcept -> bool
    {
        return !(lhs == rhs);
    }

    class basic_archetype_entity_hierarchy_view
    {
      public:
        using iterator = basic_archetype_entity_hierarchy_iterator;
        using const_iterator = basic_archetype_entity_hierarchy_iterator;

        basic_archetype_entity_hierarchy_view(const basic_archetype_registry& reg,
                                              basic_archetype_registry::entity_type root) noexcept;

        auto begin() noexcept -> iterator;
        [[nodiscard]] auto begin() const noexcept -> const_iterator;
        [[nodiscard]] auto cbegin() const noexcept -> const_iterator;

        auto end() noexcept -> iterator;
        [[nodiscard]] auto end() const noexcept -> const_iterator;
        [[nodiscard]] auto cend() const noexcept -> const_iterator;

      private:
        const basic_archetype_registry* _registry;
        basic_archetype_registry::entity_type _root;
    };

    inline basic_archetype_entity_hierarchy_view::basic_archetype_entity_hierarchy_view(
        const basic_archetype_registry& reg, basic_archetype_registry::entity_type root) noexcept
        : _registry{&reg}, _root{root}
    {
    }

    inline auto basic_archetype_entity_hierarchy_view::begin() noexcept
        -> basic_archetype_entity_hierarchy_view::iterator
    {
        return {*_registry, _root, 0};
    }

    inline auto basic_archetype_entity_hierarchy_view::begin() const noexcept
        -> basic_archetype_entity_hierarchy_view::const_iterator
    {
        return {*_registry, _root, 0};
    }

    inline auto basic_archetype_entity_hierarchy_view::cbegin() const noexcept
        -> basic_archetype_entity_hierarchy_view::const_iterator
    {
        return {*_registry, _root, 0};
    }

    inline auto basic_archetype_entity_hierarchy_view::end() noexcept -> basic_archetype_entity_hierarchy_view::iterator
    {
        return {*_registry, tombstone, 0};
    }

    inline auto basic_archetype_entity_hierarchy_view::end() const noexcept
        -> basic_archetype_entity_hierarchy_view::const_iterator
    {
        return {*_registry, tombstone, 0};
    }

    inline auto basic_archetype_entity_hierarchy_view::cend() const noexcept
        -> basic_archetype_entity_hierarchy_view::const_iterator
    {
        return {*_registry, tombstone, 0};
    }

    class basic_archetype_entity_ancestor_iterator
    {
      public:
        using value_type = basic_archetype_registry::entity_type;
        using difference_type = ptrdiff_t;

        basic_archetype_entity_ancestor_iterator(const basic_archetype_registry& reg,
                                                 basic_archetype_registry::entity_type root) noexcept;

        auto operator++() noexcept -> basic_archetype_entity_ancestor_iterator&;
        auto operator++(int) noexcept -> basic_archetype_entity_ancestor_iterator;

        auto operator*() const noexcept -> value_type;

      private:
        const basic_archetype_registry* _registry;
        basic_archetype_registry::entity_type _current;
    };

    inline basic_archetype_entity_ancestor_iterator::basic_archetype_entity_ancestor_iterator(
        const basic_archetype_registry& reg, basic_archetype_registry::entity_type root) noexcept
        : _registry{&reg}, _current{root}
    {
    }

    inline auto basic_archetype_entity_ancestor_iterator::operator*() const noexcept
        -> basic_archetype_entity_ancestor_iterator::value_type
    {
        return _current;
    }

    inline auto basic_archetype_entity_ancestor_iterator::operator++() noexcept
        -> basic_archetype_entity_ancestor_iterator&
    {
        const auto* rel_comp =
            _registry->template try_get<relationship_component<basic_archetype_registry::entity_type>>(_current);

        if (rel_comp == nullptr)
        {
            _current = tombstone;
            return *this;
        }

        _current = rel_comp->parent;
        return *this;
    }

    inline auto basic_archetype_entity_ancestor_iterator::operator++(int) noexcept
        -> basic_archetype_entity_ancestor_iterator
    {
        auto copy = *this;
        ++(*this);
        return copy;
    }

    inline auto operator==(const basic_archetype_entity_ancestor_iterator& lhs,
                           const basic_archetype_entity_ancestor_iterator& rhs) noexcept -> bool
    {
        return *lhs == *rhs;
    }

    inline auto operator!=(const basic_archetype_entity_ancestor_iterator& lhs,
                           const basic_archetype_entity_ancestor_iterator& rhs) noexcept -> bool
    {
        return !(lhs == rhs);
    }

    class basic_archetype_entity_ancestor_view
    {
      public:
        using iterator = basic_archetype_entity_ancestor_iterator;
        using const_iterator = basic_archetype_entity_ancestor_iterator;
        basic_archetype_entity_ancestor_view(const basic_archetype_registry& reg,
                                             basic_archetype_registry::entity_type root) noexcept;
        auto begin() noexcept -> iterator;
        [[nodiscard]] auto begin() const noexcept -> const_iterator;
        [[nodiscard]] auto cbegin() const noexcept -> const_iterator;
        auto end() noexcept -> iterator;
        [[nodiscard]] auto end() const noexcept -> const_iterator;
        [[nodiscard]] auto cend() const noexcept -> const_iterator;

      private:
        const basic_archetype_registry* _registry;
        basic_archetype_registry::entity_type _root;
    };

    inline basic_archetype_entity_ancestor_view::basic_archetype_entity_ancestor_view(
        const basic_archetype_registry& reg, basic_archetype_registry::entity_type root) noexcept
        : _registry{&reg}, _root{root}
    {
    }

    inline auto basic_archetype_entity_ancestor_view::begin() noexcept -> basic_archetype_entity_ancestor_view::iterator
    {
        return {*_registry, _root};
    }

    inline auto basic_archetype_entity_ancestor_view::begin() const noexcept
        -> basic_archetype_entity_ancestor_view::const_iterator
    {
        return {*_registry, _root};
    }

    inline auto basic_archetype_entity_ancestor_view::cbegin() const noexcept
        -> basic_archetype_entity_ancestor_view::const_iterator
    {
        return {*_registry, _root};
    }

    inline auto basic_archetype_entity_ancestor_view::end() noexcept -> basic_archetype_entity_ancestor_view::iterator
    {
        return {*_registry, tombstone};
    }

    inline auto basic_archetype_entity_ancestor_view::end() const noexcept
        -> basic_archetype_entity_ancestor_view::const_iterator
    {
        return {*_registry, tombstone};
    }

    inline auto basic_archetype_entity_ancestor_view::cend() const noexcept
        -> basic_archetype_entity_ancestor_view::const_iterator
    {
        return {*_registry, tombstone};
    }

    TEMPEST_ECS_API auto reparent(basic_archetype_registry& reg, basic_archetype_registry::entity_type child,
                              basic_archetype_registry::entity_type new_parent,
                              basic_archetype_registry::entity_type insert_before = tombstone) -> bool;

    TEMPEST_ECS_API auto reparent_head(basic_archetype_registry& reg, basic_archetype_registry::entity_type child,
                                   basic_archetype_registry::entity_type new_parent) -> bool;

    TEMPEST_ECS_API auto reparent_children(basic_archetype_registry& reg,
                                       span<const basic_archetype_registry::entity_type> children,
                                       basic_archetype_registry::entity_type new_parent,
                                       basic_archetype_registry::entity_type insert_before = tombstone) -> bool;

    TEMPEST_ECS_API void unlink(basic_archetype_registry& reg, basic_archetype_registry::entity_type child);

    TEMPEST_ECS_API void destroy_recursive(basic_archetype_registry& reg, basic_archetype_registry::entity_type root);

    TEMPEST_ECS_API void destroy_and_reparent_children(basic_archetype_registry& reg,
                                                   basic_archetype_registry::entity_type target);

    TEMPEST_ECS_API void create_parent_child_relationship(basic_archetype_registry& reg,
                                                      basic_archetype_registry::entity_type parent,
                                                      basic_archetype_registry::entity_type child);

    template <typename... Ts>
    inline auto basic_archetype_with_components_iter<Ts...>::operator*() const ->
        typename basic_archetype_with_components_iter<Ts...>::const_reference
    {
        auto& archetype = _parent->_registry->_archetypes[_archetype_index];
        const auto argument_indices = array<size_t, sizeof...(Ts)>{_parent->_registry->_index_of_component_in_archetype(
            _archetype_index,
            _parent->_registry->type_registry().template type_index<remove_cvref_t<Ts>>().value_or(0))...};

        return _deref_const(archetype, argument_indices, make_index_sequence<sizeof...(Ts)>{});
    }

    template <typename... Ts>
    inline basic_archetype_with_components_view<Ts...>::basic_archetype_with_components_view(registry_type& parent)
        : _registry{&parent}, _type_hash_mask{parent.type_registry().template hash_mask<Ts...>()}
    {
    }

    template <typename... Ts>
    template <typename... Ex>
    inline auto basic_archetype_with_components_view<Ts...>::without() const -> basic_archetype_with_components_view<Ts...>
    {
        auto copy = *this;
        const auto exclude_mask = _registry->type_registry().template hash_mask<Ex...>();
        for (size_t byte_idx = 0; byte_idx < copy._exclude_hash_mask.hash.size(); ++byte_idx)
        {
            copy._exclude_hash_mask.hash[byte_idx] |= exclude_mask.hash[byte_idx];
        }
        return copy;
    }

    template <typename... Ts>
    inline auto basic_archetype_with_components_view<Ts...>::cbegin() const
        -> basic_archetype_with_components_iter<Ts...>

    {
        // Find the first matching archetype
        const auto archetype_count = _registry->_archetypes.size();
        auto archetype_idx = archetype_count;
        for (size_t idx = 0; idx < archetype_count; ++idx)
        {
            const auto archetype_hash = _registry->_hashes[idx];

            // Check hash match
            auto match = true;
            for (size_t byte_idx = 0; byte_idx < archetype_hash.hash.size(); ++byte_idx)
            {
                const auto byte_match =
                    (_type_hash_mask.hash[byte_idx] & archetype_hash.hash[byte_idx]) == _type_hash_mask.hash[byte_idx];
                if (!byte_match)
                {
                    match = false;
                    break;
                }

                const auto exclude_match =
                    (_exclude_hash_mask.hash[byte_idx] & archetype_hash.hash[byte_idx]) != static_cast<byte>(0);
                if (exclude_match)
                {
                    match = false;
                    break;
                }
            }

            if (match && !_registry->_archetypes[idx].empty())
            {
                archetype_idx = idx;
                break;
            }
        }

        return basic_archetype_with_components_iter<Ts...>(*this, archetype_idx, 0);
    }

    template <typename... Ts>
    inline auto basic_archetype_with_components_view<Ts...>::cend() const -> basic_archetype_with_components_iter<Ts...>
    {
        const auto archetype_count = _registry->_archetypes.size();
        return basic_archetype_with_components_iter<Ts...>(*this, archetype_count, 0);
    }

    template <typename... Ts>
    inline auto basic_archetype_with_components_view<Ts...>::_acquire_next_entity(size_t& archetype_index,
                                                                                  size_t& entity_index) const -> void
    {
        const auto archetype_count = _registry->_archetypes.size();
        // For the current archetype, get the next entity if there are more
        const auto current_archetype_size = _registry->_archetypes[archetype_index].size();
        if (entity_index + 1 < current_archetype_size)
        {
            ++entity_index;
            return;
        }

        auto archetype_idx = archetype_count;
        for (size_t idx = archetype_index + 1; idx < archetype_count; ++idx)
        {
            const auto& archetype_hash = _registry->_hashes[idx];

            // Check hash match
            auto match = true;
            for (size_t byte_idx = 0; byte_idx < archetype_hash.hash.size(); ++byte_idx)
            {
                const auto byte_match =
                    (_type_hash_mask.hash[byte_idx] & archetype_hash.hash[byte_idx]) == _type_hash_mask.hash[byte_idx];
                if (!byte_match)
                {
                    match = false;
                    break;
                }

                const auto exclude_match =
                    (_exclude_hash_mask.hash[byte_idx] & archetype_hash.hash[byte_idx]) != static_cast<byte>(0);
                if (exclude_match)
                {
                    match = false;
                    break;
                }
            }

            if (match && !_registry->_archetypes[idx].empty())
            {
                archetype_idx = idx;
                break;
            }
        }

        // Set to the start of the next archetype, or one past the last archetype
        archetype_index = archetype_idx;
        entity_index = 0;
    }

    using archetype_entity_hierarchy_iterator = basic_archetype_entity_hierarchy_iterator;
    using archetype_entity_hierarchy_view = basic_archetype_entity_hierarchy_view;

    using archetype_entity_ancestor_iterator = basic_archetype_entity_ancestor_iterator;
    using archetype_entity_ancestor_view = basic_archetype_entity_ancestor_view;

    using archetype_entity = basic_archetype_registry::entity_type;
} // namespace tempest::ecs

#endif // tempest_ecs_archetype_hpp