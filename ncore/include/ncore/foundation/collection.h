// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: collection.h
// Defines template classes and some non-template ones for managing
// objects in a collection/container.

#pragma once

#include <array>
#include <cstddef>
#include <format>
#include <map>
#include <set>
#include <span>
#include <unordered_map>
#include <unordered_set>

#include <ncore/utils/assert.h>

#include "memory.h"

namespace nc {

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

using Blob     = std::vector<std::byte, NcAllocator<std::byte>>;
using BlobView = Span<const std::byte>;

// ---------------------------------------------------------------------------

template<typename T, class TSlot, bool IsConst>
class SlotIterator {
public:
    using underlying = std::conditional_t<
        IsConst, typename PagedAllocator<TSlot>::const_iterator, typename PagedAllocator<TSlot>::iterator>;

    SlotIterator( underlying p_it, underlying p_end ) : _it( p_it ), _end( p_end )
    {
        skip_non_alive();
    }

    using TQ = std::conditional_t<IsConst, const T, T>;

    TQ& operator*() const
    {
        return *reinterpret_cast<TQ*>( &( *_it ).data );
    }

    TQ* operator->() const
    {
        return reinterpret_cast<TQ*>( &( *_it ).data );
    }

    SlotIterator& operator++()
    {
        ++_it;
        skip_non_alive();
        return *this;
    }

    bool operator==( const SlotIterator& o ) const
    {
        return _it == o._it;
    }
    bool operator!=( const SlotIterator& o ) const
    {
        return _it != o._it;
    }

private:
    void skip_non_alive()
    {
        while (_it != _end && !( *_it ).is_alive)
            ++_it;
    }

    underlying _it, _end;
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
    PagedPool( uint32_t p_page_capacity = PagedAllocator<T>::DEFAULT_PAGE_SIZE ) :
        _arena( p_page_capacity ),
        _free_list( nullptr ),
        _active_count( 0 )
    {}

    ~PagedPool()
    {
        release_all();
    }

    template<typename... Args>
    T* acquire( Args&&... p_args )
    {
        Slot* slot = nullptr;

        if (_free_list) {
            slot       = reinterpret_cast<Slot*>( _free_list );
            _free_list = _free_list->next;
        } else {
            slot = _arena.alloc();
        }

        T* ptr = reinterpret_cast<T*>( slot );
        new ( ptr ) T( std::forward<Args>( p_args )... );
        slot->is_alive = true;
        ++_active_count;
        return ptr;
    }

    void release( T* p_obj )
    {
        NC_FAIL_MSG_RET( p_obj != nullptr, "Cannot release a null object" );
        Slot* slot = reinterpret_cast<Slot*>( p_obj );
        NC_FAIL_MSG_RET( _arena.is_bounded_ptr( slot ), "Object does not belong to this pool" );

        p_obj->~T();
        new ( p_obj ) FreeList{ _free_list };
        FreeList* node = reinterpret_cast<FreeList*>( p_obj );
        _free_list     = node;
        slot->is_alive = false;
        --_active_count;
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
        for (uint32_t i = 0; i < _arena.get_size(); i++) {
            Slot* slot = _arena.get( i );
            if (slot && slot->is_alive) {
                T* obj = reinterpret_cast<T*>( slot );
                obj->~T();
                slot->is_alive = false;
            }
        }
        _arena.reset();
        _free_list = nullptr;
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
        _arena.reset();
        _free_list = nullptr;
    }

    uint32_t get_active_count() const
    {
        return _active_count;
    }

    /**
     * @brief Alias for get_active_count()
     */
    size_t size() const
    {
        return static_cast<size_t>( _active_count );
    }

    uint32_t get_page_count() const
    {
        return _arena.get_page_count();
    }

    /**
     * @brief This is unsafe as it may return released objects.
     */
    T& operator[]( uint32_t i )
    {
        Slot* it = _arena.get( i );
        NC_ASSERT_MSG( it, "Out of bounds" );
        return *reinterpret_cast<T*>( it );
    }

    bool is_valid( T* p_obj )
    {
        Slot* slot = reinterpret_cast<Slot*>( p_obj );
        return slot->is_alive;
    }

    using iterator       = SlotIterator<T, Slot, false>;
    using const_iterator = SlotIterator<T, Slot, true>;

    iterator begin()
    {
        return iterator( _arena.begin(), _arena.end() );
    }
    iterator end()
    {
        return iterator( _arena.end(), _arena.end() );
    }
    const_iterator begin() const
    {
        return const_iterator( _arena.begin(), _arena.end() );
    }
    const_iterator end() const
    {
        return const_iterator( _arena.end(), _arena.end() );
    }

private:
    PagedAllocator<Slot> _arena;
    FreeList* _free_list;
    uint32_t _active_count = 0;
};

// ---------------------------------------------------------------------------

/**
 * @brief RingBuffer is an implementation of overwriting-circular-buffer.
 */
template<typename T>
class RingBuffer {
public:
    static constexpr size_t DEFAULT_CAPACITY = 512; // 512 * sizeof(T) bytes

    RingBuffer( size_t p_capacity = DEFAULT_CAPACITY ) : _arena( p_capacity ) {}

    void push( const T& p_value )
    {
        if (full()) {
            _tail = ( _tail + 1 ) % static_cast<uint32_t>( _arena.get_capacity() );
        } else {
            _size++;
        }

        size_t head = _arena.head();
        T* write    = _arena.alloc_at( head );
        head        = ( head + 1 ) % _arena.get_capacity();
        _arena.set_head( head );
        *write = p_value;
    }

    T* pop()
    {
        if (empty())
            return nullptr;

        _size--;
        T* read = _arena[_tail];
        _tail   = ( _tail + 1 ) % static_cast<uint32_t>( _arena.get_capacity() );
        return read;
    }

    const T* peek() const
    {
        return empty() ? nullptr : _arena[_tail];
    }

    bool empty() const
    {
        return _size == 0;
    }

    bool full() const
    {
        return _size >= _arena.get_capacity();
    }

    uint32_t get_size() const
    {
        return _size;
    }

    class Iterator {
    public:
        using iterator_category = std::forward_iterator_tag;
        using value_type        = T;
        using difference_type   = std::ptrdiff_t;
        using pointer           = T*;
        using reference         = T&;

    private:
        RingBuffer* _buffer;
        size_t _logical_index;

    public:
        Iterator( RingBuffer* p_buffer, size_t p_index ) : _buffer( p_buffer ), _logical_index( p_index ) {}

        reference operator*() const
        {
            size_t physical_index = ( _buffer->_arena.head() + _logical_index ) % _buffer->_arena.get_capacity();
            return _buffer->_arena[physical_index];
        }

        pointer operator->()
        {
            return &( operator*() );
        }

        Iterator& operator++()
        {
            _logical_index++;
            return *this;
        }

        Iterator operator++( int )
        {
            Iterator tmp = *this;
            _logical_index++;
            return tmp;
        }

        friend bool operator==( const Iterator& a, const Iterator& b )
        {
            return a._buffer == b._buffer && a._logical_index == b._logical_index;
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
        return Iterator( this, _size );
    }

private:
    BumpAllocator<T> _arena;
    uint32_t _tail = 0;
    uint32_t _size = 0;
};

} // namespace nc
