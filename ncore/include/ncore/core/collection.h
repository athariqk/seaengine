// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: collection.h
// Defines template classes and some non-template ones for managing
// objects in a collection/container.

#pragma once

#include <array>
#include <format>
#include <map>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

#include <ncore/utils/assert.h>

#include "memory.h"

namespace nc {

using String = std::basic_string<char, std::char_traits<char>, NcAllocator<char>>;

/**
 * @brief Non-owning view of string.
 */
using StringView = std::basic_string_view<char>;

/**
 * @brief Fixed-size array.
 */
template<typename T, size_t S>
using Array = std::array<T, S>;

/**
 * @brief Dynamic-size growable array.
 */
template<typename T>
using DynamicArray = std::vector<T, NcAllocator<T>>;

/**
 * @brief Non-owning view of array.
 */
template<typename T, size_t Extent = std::dynamic_extent>
using Span = std::span<T, Extent>;

template<typename TKey, typename TVal, typename THasher = std::hash<TKey>>
using HashMap = std::unordered_map<TKey, TVal, THasher, std::equal_to<TKey>, NcAllocator<std::pair<const TKey, TVal>>>;

template<typename TKey, typename TVal, typename TPr = std::less<TKey>>
using OrderedHashMap = std::map<TKey, TVal, TPr, NcAllocator<std::pair<const TKey, TVal>>>;

template<typename T, typename THasher = std::hash<T>, typename TKeyEq = std::equal_to<T>>
using HashSet = std::unordered_set<T, THasher, TKeyEq, NcAllocator<T>>;

template<typename T, typename TPr = std::less<T>>
using OrderedHashSet = std::set<T, TPr, NcAllocator<T>>;

using Blob = std::vector<std::byte, NcAllocator<std::byte>>;

// ---------------------------------------------------------------------------

template<typename T, class TSlot, bool IsConst>
class SlotIterator {
public:
    using underlying = std::conditional_t<
        IsConst, typename PagedAllocator<TSlot>::const_iterator, typename PagedAllocator<TSlot>::iterator>;

    SlotIterator( underlying it, underlying end ) : it_( it ), end_( end )
    {
        skip_non_alive();
    }

    using TQ = std::conditional_t<IsConst, const T, T>;

    TQ& operator*() const
    {
        return *reinterpret_cast<TQ*>( &( *it_ ).data );
    }

    TQ* operator->() const
    {
        return reinterpret_cast<TQ*>( &( *it_ ).data );
    }

    SlotIterator& operator++()
    {
        ++it_;
        skip_non_alive();
        return *this;
    }

    bool operator==( const SlotIterator& o ) const
    {
        return it_ == o.it_;
    }
    bool operator!=( const SlotIterator& o ) const
    {
        return it_ != o.it_;
    }

private:
    void skip_non_alive()
    {
        while (it_ != end_ && !( *it_ ).is_alive)
            ++it_;
    }

    underlying it_, end_;
};

// ---------------------------------------------------------------------------

/**
 * @brief PagedPool is a memory pool that pre-allocates objects of type T in
 * fixed-size indexable chunks. All pooled objects incur a 1-byte validation
 * flag overhead. Pointer to pooled objects are guaranteed to be stable.
 *
 * TODO: write clearer docstring later
 *
 * This calls the constructor of T when acquiring an object and calls the
 * destructor of T when releasing it.
 *
 * The internal allocator is backed by a PagedAllocator. See PagedAllocator for
 * the underlying page allocation mechanism.
 *
 * Useful reference: https://8dcc.github.io/programming/pool-allocator.html
 */
template<typename T>
class PagedPool {
    struct FreeList {
        FreeList* next;
    };

    // ensures the input type is at least pointer-sized
    // so we can fit in a free list node into its allocated memory
    struct alignas( alignof( T ) ) Slot {
        std::byte data[( std::max ) ( sizeof( T ), sizeof( FreeList ) )];
        bool is_alive = false;
    };

public:
    PagedPool( uint32_t page_capacity = PagedAllocator<T>::DEFAULT_PAGE_SIZE ) :
        arena( page_capacity ),
        free_list( nullptr ),
        active_count( 0 )
    {}

    ~PagedPool()
    {
        release_all();
    }

    template<typename... Args>
    T* acquire( Args&&... args )
    {
        Slot* slot = nullptr;

        if (free_list) {
            slot      = reinterpret_cast<Slot*>( free_list );
            free_list = free_list->next;
        } else {
            slot = arena.alloc();
        }

        T* ptr = reinterpret_cast<T*>( slot );
        new ( ptr ) T( std::forward<Args>( args )... );
        slot->is_alive = true;
        ++active_count;
        return ptr;
    }

    void release( T* obj )
    {
        NC_FAIL_MSG_RET( obj != nullptr, "Cannot release a null object" );
        Slot* slot = reinterpret_cast<Slot*>( obj );
        NC_FAIL_MSG_RET( arena.is_bounded_ptr( slot ), "Object does not belong to this pool" );

        obj->~T();
        new ( obj ) FreeList{ free_list };
        FreeList* node = reinterpret_cast<FreeList*>( obj );
        free_list      = node;
        slot->is_alive = false;
        --active_count;
    }

    /**
     * @brief Destroys every live object, then resets the pool to its empty state.
     *
     * Calls T's destructor on each live object, clears the free list, and resets
     * the underlying arena so its slots can be reused.
     *
     * NOTE: This does not free the pool's allocated memory.
     */
    void release_all()
    {
        for (uint32_t i = 0; i < arena.get_size(); i++) {
            Slot* slot = arena.get( i );
            if (slot && slot->is_alive) {
                T* obj = reinterpret_cast<T*>( slot );
                obj->~T();
                slot->is_alive = false;
            }
        }
        arena.reset();
        free_list = nullptr;
    }

    /**
     * @brief Resets the pool to its empty state without destroying objects.
     *
     * Clears the free list and resets the underlying arena so its slots can be
     * reused. T's destructor is NOT called for live objects, so any resources
     * they own are leaked.
     *
     * All pointers previously returned by acquire() become invalid.
     *
     * Use this only when T is trivially destructible or its resources are managed
     * elsewhere. Otherwise, use release_all().
     */
    void reset()
    {
        arena.reset();
        free_list = nullptr;
    }

    uint32_t get_active_count() const
    {
        return active_count;
    }

    /**
     * @brief Alias for get_active_count()
     */
    size_t size() const
    {
        return static_cast<size_t>( active_count );
    }

    uint32_t get_page_count() const
    {
        return arena.get_page_count();
    }

    /**
     * @brief This is unsafe as it may return released objects.
     */
    T& operator[]( uint32_t i )
    {
        Slot* it = arena.get( i );
        NC_ASSERT_MSG( it, "Out of bounds" );
        return *reinterpret_cast<T*>( it );
    }

    bool is_valid( T* obj )
    {
        Slot* slot = reinterpret_cast<Slot*>( obj );
        return slot->is_alive;
    }

    using iterator       = SlotIterator<T, Slot, false>;
    using const_iterator = SlotIterator<T, Slot, true>;

    iterator begin()
    {
        return iterator( arena.begin(), arena.end() );
    }
    iterator end()
    {
        return iterator( arena.end(), arena.end() );
    }
    const_iterator begin() const
    {
        return const_iterator( arena.begin(), arena.end() );
    }
    const_iterator end() const
    {
        return const_iterator( arena.end(), arena.end() );
    }

private:
    PagedAllocator<Slot> arena;
    FreeList* free_list;
    uint32_t active_count = 0;
};

// ---------------------------------------------------------------------------

/**
 * @brief RingBuffer is an implementation of overwriting-circular-buffer.
 */
template<typename T>
class RingBuffer {
public:
    static constexpr size_t DEFAULT_CAPACITY = 512; // 512 * sizeof(T) bytes

    RingBuffer( size_t p_capacity = DEFAULT_CAPACITY ) : arena( p_capacity ) {}

    void push( const T& value )
    {
        if (full()) {
            tail = ( tail + 1 ) % static_cast<uint32_t>( arena.get_capacity() );
        } else {
            size++;
        }

        size_t head = arena.head();
        T* write    = arena.alloc_at( head );
        head        = ( head + 1 ) % arena.get_capacity();
        arena.set_head( head );
        *write = value;
    }

    T* pop()
    {
        if (empty())
            return nullptr;

        size--;
        T* read = arena[tail];
        tail    = ( tail + 1 ) % static_cast<uint32_t>( arena.get_capacity() );
        return read;
    }

    const T* peek() const
    {
        return empty() ? nullptr : arena[tail];
    }

    bool empty() const
    {
        return size == 0;
    }

    bool full() const
    {
        return size >= arena.get_capacity();
    }

    uint32_t get_size() const
    {
        return size;
    }

    class Iterator {
    public:
        using iterator_category = std::forward_iterator_tag;
        using value_type        = T;
        using difference_type   = std::ptrdiff_t;
        using pointer           = T*;
        using reference         = T&;

    private:
        RingBuffer* buffer;
        size_t logical_index;

    public:
        Iterator( RingBuffer* buf, size_t index ) : buffer( buf ), logical_index( index ) {}

        reference operator*() const
        {
            size_t physical_index = ( buffer->arena.head() + logical_index ) % buffer->arena.get_capacity();
            return buffer->arena[physical_index];
        }

        pointer operator->()
        {
            return &( operator*() );
        }

        Iterator& operator++()
        {
            logical_index++;
            return *this;
        }

        Iterator operator++( int )
        {
            Iterator tmp = *this;
            logical_index++;
            return tmp;
        }

        friend bool operator==( const Iterator& a, const Iterator& b )
        {
            return a.buffer == b.buffer && a.logical_index == b.logical_index;
        }

        friend bool operator!=( const Iterator& a, const Iterator& b )
        {
            return !( a == b );
        }
    };

    Iterator begin()
    {
        return Iterator( this, 0 );
    }
    Iterator end()
    {
        return Iterator( this, size );
    }

private:
    BumpAllocator<T> arena;
    uint32_t tail = 0;
    uint32_t size = 0;
};

} // namespace nc
