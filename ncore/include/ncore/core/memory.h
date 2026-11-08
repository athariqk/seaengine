// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: The most important file and innermost core header of the engine.

#pragma once

#include <bit>
#include <memory>
#include <utility>
#include <vector>

#include <ncore.h>
#include <ncore/core/typedefs.h>

// AddressSanitizer builds bypass mimalloc so every engine allocation is
// tracked by the sanitizer (redzones, use-after-free, leak reports).
// NC_ASAN is defined by CMake for the Debug config; __has_feature is the
// automatic fallback for ad-hoc clang invocations.
#if defined( NC_ASAN ) || ( defined( __has_feature ) && __has_feature( address_sanitizer ) )
#define NC_ASAN_ENABLED 1
#else
#define NC_ASAN_ENABLED 0
#endif

namespace nc {

NCAPI void* memalloc( size_t size );
NCAPI void* memalloc_aligned( size_t size, size_t alignment );
NCAPI void memfree( void* ptr );
NCAPI void memfree_align( void* ptr, size_t alignment );
NCAPI void* memrealloc( void* ptr, size_t size );
NCAPI void* memcalloc( size_t count, size_t size );

/**
 * @brief STL-compatible allocator object for NCORE.
 */
template<typename T>
struct NcAllocator {
    using value_type = T;

    template<typename U>
    struct rebind {
        using other = NcAllocator<U>;
    };

    using propagate_on_container_copy_assignment = std::true_type;
    using propagate_on_container_move_assignment = std::true_type;
    using propagate_on_container_swap            = std::true_type;
    using is_always_equal                        = std::true_type;

    NcAllocator() = default;

    template<typename U>
    NcAllocator( const NcAllocator<U>& )
    {}

    T* allocate( size_t n )
    {
        return static_cast<T*>( memalloc_aligned( n * sizeof( T ), alignof( T ) ) );
    }

    void deallocate( T* p, size_t )
    {
        memfree_align( p, alignof( T ) );
    }
};

template<typename T, typename U>
bool operator==( const NcAllocator<T>&, const NcAllocator<U>& )
{
    return true;
}

template<typename T, typename U>
bool operator!=( const NcAllocator<T>&, const NcAllocator<U>& )
{
    return false;
}

// ---------------------------------------------------------------------------

/**
 * @brief Alias to the C++ standard-library unique pointer.
 */
template<typename T, typename D = std::default_delete<T>>
using Ptr = std::unique_ptr<T, D>;

// ---------------------------------------------------------------------------

/**
 * @brief BumpAllocator defines a single contiguous block of memory on the heap.
 *
 * Allocation means moving/bumping the "free" memory address pointer.
 */
template<typename T>
class BumpAllocator {
public:
    static constexpr uint32_t DEFAULT_ARENA_SIZE = 256; // 256 elements of T

    using value_type     = T;
    using iterator       = T*;
    using const_iterator = const T*;

    BumpAllocator( size_t p_capacity = DEFAULT_ARENA_SIZE ) : capacity( p_capacity )
    {
        data_ = static_cast<T*>( memalloc_aligned( capacity * sizeof( T ), alignof( T ) ) );
    }

    ~BumpAllocator()
    {
        dealloc();
    }

    T* alloc()
    {
        if (head_ >= capacity)
            return nullptr;
        return &data_[head_++];
    }

    T* alloc_at( size_t position )
    {
        if (position >= capacity)
            return nullptr;
        head_ = position;
        return &data_[head_];
    }

    /**
     * @brief Allocate and construct object in-place.
     * @return The pointer to constructed object, or nullptr if allocation failed (arena full).
     */
    template<typename... Args>
    T* emplace( Args&&... args )
    {
        T* ptr = alloc();
        if (!ptr)
            return nullptr;
        new ( ptr ) T( std::forward<Args>( args )... );
        return ptr;
    }

    /**
     * @brief Deallocates the entire arena and frees the memory.
     *
     * This calls the destructors of all allocated objects in the arena.
     */
    void dealloc()
    {
        if (!data_)
            return;
        head_ = 0;
        std::destroy( begin(), end() );
        memfree_align( data_, alignof( T ) );
        data_ = nullptr;
    }

    T* operator[]( size_t index )
    {
        if (index >= head_)
            return nullptr;
        return &data_[index];
    }
    const T* operator[]( size_t index ) const
    {
        if (index >= head_)
            return nullptr;
        return &data_[index];
    }

    /**
     * @brief This does NOT free memory, just resets the head pointer to 0!
     *
     * See also: dealloc() to free the memory.
     */
    void reset()
    {
        head_ = 0;
        std::destroy( begin(), end() );
    }

    /**
     * @brief Return current position of the head pointer.
     */
    size_t head() const
    {
        return head_;
    }
    void set_head( size_t position )
    {
        NC_ASSERT_MSG( position <= capacity, "Out of bounds" );
        head_ = position;
    }

    size_t get_capacity() const
    {
        return capacity;
    }

    const T* data() const
    {
        return data_;
    }

    iterator begin()
    {
        return data_;
    }
    iterator end()
    {
        return data_ + head_;
    }

    const_iterator begin() const
    {
        return data_;
    }
    const_iterator end() const
    {
        return data_ + head_;
    }

    const_iterator cbegin() const
    {
        return data_;
    }
    const_iterator cend() const
    {
        return data_ + head_;
    }

    size_t size() const
    {
        return head_ + 1;
    }

private:
    size_t capacity = 0;
    size_t head_    = 0;
    T* data_        = nullptr;
};

/**
 * @brief PagedAllocator defines a growable collection of indexable elements on
 * the heap, allocated in pages (chunks) of fixed size.
 *
 * You may only ever allocate linearly to the arena. Pointers are guaranteed to
 * be stable. Calling dealloc() frees all previously allocated pages.
 *
 * This is intended to be used on top of managers that handle object lifetimes.
 * Otherwise, you are responsible for calling the constructors and destructors
 * of the allocated objects.
 */
template<typename T>
class PagedAllocator {
public:
    static constexpr uint32_t DEFAULT_PAGE_SIZE = 4096; // 4KB

    PagedAllocator( size_t p_page_capacity = DEFAULT_PAGE_SIZE ) :
        page_capacity( static_cast<uint32_t>( std::bit_ceil( p_page_capacity ) ) )
    {
        // these are for power of 2 division and modulo optimizations
        // used during new allocations to find the right page index
        // and slot index. (supposed to save up a few CPU cycles)
        page_shift = std::countr_zero( page_capacity );
        page_mask  = page_capacity - 1;

        pages.reserve( 1 );
    }

    ~PagedAllocator()
    {
        dealloc();
    }

    /**
     * @brief Allocates a new memory of the given T size in the arena.
     *
     * @return A typed pointer to it.
     */
    T* alloc()
    {
        uint32_t idx = alloc_idx();
        return &pages[idx >> page_shift][idx & page_mask];
    }

    /**
     * @brief Allocates a new memory of the given T size in the arena.
     *
     * @return The index to it.
     */
    uint32_t alloc_idx()
    {
        uint32_t idx      = size;
        uint32_t page_idx = idx >> page_shift;

        if (page_idx >= get_page_count()) {
            auto chunk = static_cast<T*>( memalloc_aligned( page_capacity * sizeof( T ), alignof( T ) ) );
            pages.push_back( chunk );
        }

        size++;
        return idx;
    }

    /**
     * @brief Deallocates all previously allocated pages in the arena.
     *
     * Generally, this is not necessary to call, as the destructor
     * will automatically free all pages.
     */
    void dealloc()
    {
        size = 0;
        for (auto page : pages) {
            memfree_align( page, alignof( T ) );
        }
        pages.clear();
    }

    T* get( uint32_t i )
    {
        if (i >= size)
            return nullptr;
        return &pages[i >> page_shift][i & page_mask];
    }

    const T* get( uint32_t i ) const
    {
        if (i >= size)
            return nullptr;
        return &pages[i >> page_shift][i & page_mask];
    }

    T& operator[]( uint32_t i )
    {
        NC_ASSERT_MSG( i < size, "Index out of bounds" );
        return pages[i >> page_shift][i & page_mask];
    }

    /**
     * @brief Checks if a pointer is within the bounds of the allocated pages in the arena.
     */
    bool is_bounded_ptr( T* ptr ) const
    {
        // yes we're iterating through every pages...
        for (auto page : pages) {
            if (ptr >= page && ptr < page + page_capacity) {
                return true;
            }
        }
        return false;
    }

    /**
     * @brief This does NOT free memory, just resets the counter to 0!
     */
    void reset()
    {
        size = 0;
    }

    /**
     * @brief Returns the total number of elements allocated in the arena.
     */
    uint32_t get_size() const
    {
        return size;
    }

    /**
     * @brief Returns the number of pages currently allocated.
     */
    size_t get_page_count() const
    {
        return pages.size();
    }

    /**
     * @brief Returns the size of each page in the arena.
     */
    uint32_t get_page_capacity() const
    {
        return page_capacity;
    }

    template<bool IsConst>
    class PageIterator {
    public:
        using iterator_category = std::random_access_iterator_tag;
        using value_type        = T;
        using difference_type   = std::ptrdiff_t;
        using pointer           = std::conditional_t<IsConst, const T*, T*>;
        using reference         = std::conditional_t<IsConst, const T&, T&>;
        using allocator_type    = std::conditional_t<IsConst, const PagedAllocator, PagedAllocator>;

    private:
        allocator_type* m_alloc;
        uint32_t m_index;

        friend class PagedAllocator;
        template<bool>
        friend class PageIterator;

        PageIterator( allocator_type* alloc, uint32_t index ) : m_alloc( alloc ), m_index( index ) {}

    public:
        PageIterator() : m_alloc( nullptr ), m_index( 0 ) {}

        template<bool C = IsConst, typename = std::enable_if_t<C>>
        PageIterator( const PageIterator<false>& other ) : m_alloc( other.m_alloc ), m_index( other.m_index )
        {}

        // Element access
        reference operator*() const
        {
            return m_alloc->pages[m_index >> m_alloc->page_shift][m_index & m_alloc->page_mask];
        }

        pointer operator->() const
        {
            return &m_alloc->pages[m_index >> m_alloc->page_shift][m_index & m_alloc->page_mask];
        }

        reference operator[]( difference_type n ) const
        {
            return *( *this + n );
        }

        // Arithmetic
        PageIterator& operator++()
        {
            ++m_index;
            return *this;
        }
        PageIterator operator++( int )
        {
            PageIterator tmp = *this;
            ++m_index;
            return tmp;
        }

        PageIterator& operator--()
        {
            --m_index;
            return *this;
        }
        PageIterator operator--( int )
        {
            PageIterator tmp = *this;
            --m_index;
            return tmp;
        }

        PageIterator& operator+=( difference_type n )
        {
            m_index += n;
            return *this;
        }
        PageIterator& operator-=( difference_type n )
        {
            m_index -= n;
            return *this;
        }

        friend PageIterator operator+( PageIterator it, difference_type n )
        {
            return PageIterator( it.m_alloc, it.m_index + n );
        }
        friend PageIterator operator+( difference_type n, PageIterator it )
        {
            return PageIterator( it.m_alloc, it.m_index + n );
        }
        friend PageIterator operator-( PageIterator it, difference_type n )
        {
            return PageIterator( it.m_alloc, it.m_index - n );
        }

        friend difference_type operator-( const PageIterator& a, const PageIterator& b )
        {
            return static_cast<difference_type>( a.m_index ) - static_cast<difference_type>( b.m_index );
        }

        // Relational operators
        friend bool operator==( const PageIterator& a, const PageIterator& b )
        {
            return a.m_index == b.m_index;
        }
        friend bool operator!=( const PageIterator& a, const PageIterator& b )
        {
            return a.m_index != b.m_index;
        }
        friend bool operator<( const PageIterator& a, const PageIterator& b )
        {
            return a.m_index < b.m_index;
        }
        friend bool operator>( const PageIterator& a, const PageIterator& b )
        {
            return a.m_index > b.m_index;
        }
        friend bool operator<=( const PageIterator& a, const PageIterator& b )
        {
            return a.m_index <= b.m_index;
        }
        friend bool operator>=( const PageIterator& a, const PageIterator& b )
        {
            return a.m_index >= b.m_index;
        }
    };

    using iterator               = PageIterator<false>;
    using const_iterator         = PageIterator<true>;
    using reverse_iterator       = std::reverse_iterator<iterator>;
    using const_reverse_iterator = std::reverse_iterator<const_iterator>;

    iterator begin()
    {
        return iterator( this, 0 );
    }
    iterator end()
    {
        return iterator( this, size );
    }

    const_iterator begin() const
    {
        return const_iterator( this, 0 );
    }
    const_iterator end() const
    {
        return const_iterator( this, size );
    }

    const_iterator cbegin() const
    {
        return const_iterator( this, 0 );
    }
    const_iterator cend() const
    {
        return const_iterator( this, size );
    }

    reverse_iterator rbegin()
    {
        return reverse_iterator( end() );
    }
    reverse_iterator rend()
    {
        return reverse_iterator( begin() );
    }

    const_reverse_iterator rbegin() const
    {
        return const_reverse_iterator( end() );
    }
    const_reverse_iterator rend() const
    {
        return const_reverse_iterator( begin() );
    }

    const_reverse_iterator crbegin() const
    {
        return const_reverse_iterator( end() );
    }
    const_reverse_iterator crend() const
    {
        return const_reverse_iterator( begin() );
    }

private:
    // "static" values
    uint32_t page_capacity = 0;
    uint32_t page_shift    = 0;
    uint32_t page_mask     = 0;

    // moving values/ptrs
    uint32_t size = 0;

    // TODO: for purity, we probably shouldn't use std::vector
    std::vector<T*> pages;
};

// ------------------------------------------------------------------------------
// Legacy
// ------------------------------------------------------------------------------

/**
 * @brief NoobPool defines a naive-implementation of an object pool for
 * managing a growable collection of reusable objects on the memory heap.
 */
template<typename T>
class NoobPool {
public:
    size_t alloc()
    {
        if (!free_indices.empty()) {
            size_t idx = free_indices.back();
            free_indices.pop_back();
            return idx;
        }

        size_t idx = items.size();
        items.emplace_back();
        return idx;
    }

    void dealloc( size_t idx )
    {
        if (idx < items.size()) {
            free_indices.push_back( idx );
        }
    }

    T* get( size_t idx )
    {
        if (idx < items.size()) {
            return &items[idx];
        }
        return nullptr;
    }

    const T* get( size_t idx ) const
    {
        if (idx < items.size()) {
            return &items[idx];
        }
        return nullptr;
    }

    void clear()
    {
        items.clear();
        free_indices.clear();
    }

    size_t capacity() const
    {
        return items.size();
    }
    size_t size() const
    {
        return items.size() - free_indices.size();
    }

private:
    std::vector<T> items;
    std::vector<size_t> free_indices;
};

} // namespace nc
