// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: node.h

#pragma once

#include <ncore/foundation/collection.h>
#include <ncore/object/object_info.h>
#include <ncore/runtime/ecs/ecs_component.h>
#include <ncore/runtime/ecs/ecs_entity.h>
#include <ncore/runtime/ecs/ecs_query.h>
#include <ncore/types/variant.h>

namespace nc {

class EcsWorld;
class Scene;

/**
 * @brief Component is a lightweight wrapper over an EcsComponent.
 * For use in the Scene API.
 */
struct NCAPI Component {
    NC_PROPERTY() EcsComponent EcsId = 0;
    NC_PROPERTY() bool Active        = false;
    NC_PROPERTY() bool Toggleable    = false;
};

NC_COMPONENT_API( NodeAddedEvent ){};

/**
 * @brief Node is a lightweight wrapper over an EcsEntity. Node provides
 * first-class operations for Scene hierarchy and relationships. You can
 * add any components to a Node as POD or even non-POD classes/structs.
 */
class NCAPI Node : public Object {
    NCLASS( Node, Object )

public:
    using NodePool = PagedPool<Node>;

    // lets increase the max number later if needed
    inline static const uint32_t MAX_TRACKED_COMPONENTS = 16;

    Node() = default;
    Node( const String& p_name, Scene* p_scene NC_LIFETIME_BOUND, Node* p_parent NC_LIFETIME_BOUND );
    ~Node() override;

    Node( const Node& )            = delete;
    Node& operator=( const Node& ) = delete;

    bool operator==( const Node& other ) const;
    bool operator==( const Node* other ) const;
    bool operator!=( const Node& other ) const;

    class NCAPI ChildRange {
    public:
        struct NCAPI Iterator {
            using iterator_category = std::input_iterator_tag;
            using value_type        = Node;
            using difference_type   = std::ptrdiff_t;
            using pointer           = Node*;
            using reference         = Node&;

            reference operator*();
            Iterator& operator++() NC_LIFETIME_BOUND;
            bool operator!=( const Iterator& o ) const;
            bool operator!=( std::nullptr_t ) const
            {
                return !done_;
            }

        private:
            friend class ChildRange;
            Iterator( EcsTableIterator iter, Scene* scene NC_LIFETIME_BOUND, bool end );

            EcsTableIterator iter_;
            Scene* scene_  = nullptr;
            int32_t index_ = 0;
            int32_t count_ = 0;
            bool done_     = true;
        };

        ChildRange( EcsQuery& query, Scene* scene NC_LIFETIME_BOUND );
        ~ChildRange() = default;

        ChildRange( const ChildRange& )            = delete;
        ChildRange& operator=( const ChildRange& ) = delete;
        ChildRange( ChildRange&& o ) noexcept;
        ChildRange& operator=( ChildRange&& o ) noexcept;

        Iterator begin();
        Iterator end();

    private:
        EcsQuery query;
        Scene* scene_;
    };

    Node* get_parent();

    /**
     * @brief Recreate a new parent-child entity relationship.
     * @param parent The new parent for this node.
     */
    void reparent_to( Node* parent );

    /**
     * @brief Checks whether this node is a child of the specified node.
     */
    bool is_descendant_of( Node& node );

    /**
     * @brief Queue removal of this Node from the Scene.
     */
    void destroy();

    /**
     * @brief Add a named child to this Node.
     * @return The new child node instance.
     */
    Node* create_child( const String& name = String() );
    ChildRange get_children();
    uint32_t get_child_count();
    void destroy_children();

    /**
     * @brief Create and add a component to this Node.
     * @param p_component_val the component type with optional initial data.
     */
    void add_component( const ConstTypedPtr& p_component_val );

    /**
     * @brief Create and add a component to this Node.
     * @param args Optional value to set to the component using copy-semantics.
     */
    template<class T, class... Args>
    void add_component( Args&&... args )
    {
        if constexpr (sizeof...( Args ) != 0) {
            T val( std::forward<Args>( args )... );
            add_component( ConstTypedPtr::create( val ) );
        } else {
            add_component( TypeDB::get()->find<T>() );
        }
    }

    /**
     * @brief Get immutable pointer to component instance, no staging.
     */
    const void* get_component_const_or_null( const types::TypeInfo* type ) const;
    /**
     * @brief Get mutable pointer to component instance.
     * @return The matching component owned by this node or nullptr if no match.
     */
    void* get_component_or_null( const types::TypeInfo* type ) const;

    /**
     * @brief Get read-only pointer to component instance of type T.
     * @return The matching component owned by this node or nullptr if no match.
     */
    template<class T>
    const T* get_component_const_or_null() const
    {
        auto result = get_component_const_or_null( TypeDB::get()->find<T>() );
        return static_cast<const T*>( result );
    }

    /**
     * @brief Get read-write pointer to component instance of type T.
     * @return The matching component owned by this node or nullptr if no match.
     */
    template<class T>
    T* get_component_or_null()
    {
        auto result = get_component_or_null( TypeDB::get()->find<T>() );
        return static_cast<T*>( result );
    }

    Span<Component> get_components();

    /**
     * @brief Return true if this Node has component of given RTTI type.
     */
    bool has_component( const types::TypeInfo* type ) const;
    /**
     * @brief Remove component owned by this node by type.
     */
    bool remove_component( const types::TypeInfo* type );

    template<class T>
    bool has_component() const
    {
        return has_component_impl( TypeDB::get()->find<T>() );
    }

    template<class T>
    bool remove_component()
    {
        return remove_component_impl( TypeDB::get()->find<T>() );
    }

    template<class T>
    void emit_event( const T& data, EcsEntity target ) const
    {
        emit_event_impl( TypeDB::get()->find<T>(), target, &data );
    }

    template<class T>
    void emit_event( EcsEntity target ) const
    {
        emit_event_impl( TypeDB::get()->find<T>(), target, nullptr );
    }

    void set_component_enabled( const types::TypeInfo* type, bool enabled );
    bool is_component_enabled( const types::TypeInfo* type ) const;

    template<class T>
    void set_component_enabled( bool enabled )
    {
        set_component_enabled( TypeDB::get()->find<T>(), enabled );
    }

    template<class T>
    bool is_component_enabled() const
    {
        return is_component_enabled( TypeDB::get()->find<T>() );
    }

    /**
     * @brief Signal that a component has been modified (fires ecs::ON_SET event).
     */
    void notify_changed( const types::TypeInfo* type ) const;
    template<class T>
    void notify_changed()
    {
        notify_changed( TypeDB::get()->find<T>() );
    }

    StringView get_name() const;
    void set_name( StringView name );
    uint64_t get_id() const;

    bool* get_active() NC_LIFETIME_BOUND;

    inline Scene* get_scene() const
    {
        return scene;
    }

private:
    friend class Scene;

    void track_ecs_component( const types::TypeInfo* type, EcsComponent id );
    bool has_component_impl( const types::TypeInfo* type ) const;
    bool remove_component_impl( const types::TypeInfo* type );
    void emit_event_impl( const types::TypeInfo* type, EcsEntity target, const void* data ) const;

    bool active           = true;
    Scene* scene          = nullptr;
    Node* parent          = nullptr;
    NodePool* node_pool   = nullptr; // owned by a Scene instance.
    EcsEntity internal_id = INVALID_ENTITY_ID;
    EcsQuery child_query{};
    Array<Component, MAX_TRACKED_COMPONENTS> components{};
    uint32_t component_count = 0;
};

} // namespace nc
