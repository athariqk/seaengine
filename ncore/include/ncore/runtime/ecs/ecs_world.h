#pragma once

#include <ncore/object/object_info.h>
#include <ncore/types/typedb.h>
#include <ncore/types/variant.h>

#include "ecs_entity.h"
#include "ecs_query.h"
#include "ecs_system.h"

namespace nc {

class IGameWorld;
class Node;

/**
 * @brief EcsWorld is an implementation of archetype-based ECS architecture.
 *
 * Currently, we're just doing wrappers over Flecs C API.
 * Just something that we can build upon in the future
 * from a standardized base.
 *
 * Another justification for this wrapper is that, we can keep the logic for
 * handling ECS component registration, lookups etc which leverages our
 * existing RTTI system all in one place.
 */
class NCAPI EcsWorld : public Object {
    NCLASS( EcsWorld, Object )

public:
    EcsWorld();
    ~EcsWorld() override;

    EcsWorld( const EcsWorld& )            = delete;
    EcsWorld& operator=( const EcsWorld& ) = delete;

    /**
     * @brief Tick all systems.
     */
    void progress( double p_delta_time );

    // Entities

    /**
     * @brief Create a new named entity OR edit an existing one.
     * @param p_name New/existing entity name.
     * @return A fluent builder for registering named entity.
     */
    EcsEntityBuilder entity( const String& p_name = String() ) NC_LIFETIME_BOUND;
    /**
     * @brief Create a new entity OR edit an existing one.
     * @param p_entity New/existing entity ID.
     * @return A fluent builder for registering entity.
     */
    EcsEntityBuilder entity( EcsEntity p_entity ) NC_LIFETIME_BOUND;
    /**
     * @brief Lookup entity info by its name.
     * @param p_entity_name The name of the entity to look up.
     * @param p_parent If a valid ID, then a child entity of this entity will be searched.
     */
    EcsEntity lookup( StringView p_entity_name, EcsEntity p_parent = INVALID_ENTITY_ID ) const;
    /**
     * @brief Lookup entity name by its ID.
     */
    StringView lookup( EcsEntity p_entity ) const NC_LIFETIME_BOUND;
    /**
     * @brief Return all alive entities.
     */
    Span<EcsEntity> get_entities() const;
    size_t get_entity_count( bool alive = true ) const;
    bool is_alive( EcsEntity p_entity ) const;
    /**
     * @brief Return a mutable pointer to a component owned by the given entity.
     *
     * @return The pointer or nullptr when the entity does not own the component or is not alive.
     */
    void* get_component_ptr( EcsEntity p_entity, const types::TypeInfo* p_type ) const;
    void destroy_entity( EcsEntity p_entity );

    void add_pair( EcsEntity p_entity, EcsComponent p_first, EcsComponent p_second );
    bool has_pair( EcsEntity p_entity, EcsComponent p_first, EcsComponent p_second ) const;
    void remove_pair( EcsEntity p_entity, EcsComponent p_first, EcsComponent p_second );

    void emit_event( EcsEntity p_event, EcsEntity p_target );

    // Components

    /**
     * @brief Registers and/or resolves a component type to/from world
     * via ncore's RTTI system.
     *
     * @return The resolved component ID.
     */
    EcsComponent register_component_type( const types::TypeInfo* p_type ) const;

    /**
     * @return True if EcsWorld has a singleton component of given ID.
     */
    template<class T>
    bool has_component( EcsComponent p_id ) const
    {
        return has_component_impl( p_id, TypeDB::get()->find<T>() );
    }

    template<class T>
    EcsComponent resolve_component() const
    {
        auto type = TypeDB::get()->find<T>();
        return register_component_type( type );
    }

    const types::TypeInfo* resolve_component( EcsComponent p_id ) const;

    /**
     * @brief Get all component types previously registered via register_component_type().
     *
     * @return Non-owning list of component TypeInfo.
     */
    Span<const types::TypeInfo*> get_component_types() const NC_LIFETIME_BOUND;

    /**
     * @brief Remove a component from entity.
     * @param p_eid The entity with the component to remove.
     */
    template<class T>
    bool remove_component( EcsEntity p_eid )
    {
        const types::TypeInfo* type = TypeDB::get()->find<T>();
        return remove_component_impl( p_eid, type );
    }

    /**
     * @brief Create and add a singleton component to the world.
     *
     * NOTE: on world teardown, ON_REMOVE observers were removed before any singleton
     * components. As such, cleanup logic depending on such observers WON'T fire.
     * All existing singletons MUST be removed manually via remove_singleton() before
     * world destruction.
     *
     * @param p_args Optional constructor arguments or empty for default construction.
     */
    template<class T, class... Args>
    void add_singleton( Args&&... p_args )
    {
        if constexpr (sizeof...( p_args ) == 0) {
            set_component_impl( INVALID_ENTITY_ID, ConstTypedPtr( TypeDB::get()->find<T>() ) );
        } else {
            T temp{ std::forward<Args>( p_args )... };
            set_component_impl( INVALID_ENTITY_ID, ConstTypedPtr::create( temp ) );
        }
    }

    /**
     * @brief Return a read-only singleton component of the given type owned by EcsWorld,
     * or nullptr if not found.
     */
    template<class T>
    const T* get_singleton_const_or_null() const
    {
        auto result = get_component_const_or_null( INVALID_ENTITY_ID, TypeDB::get()->find<T>() );
        return static_cast<const T*>( result );
    }
    /**
     * @brief Return a read-only singleton component of the given type owned by EcsWorld,
     * or nullptr if not found.
     */
    template<class T>
    const T* get_singleton_or_null() const
    {
        auto result = get_component_const_or_null( INVALID_ENTITY_ID, TypeDB::get()->find<T>() );
        return static_cast<const T*>( result );
    }
    /**
     * @brief Return a read-write singleton component of the given type owned by EcsWorld,
     * or nullptr if not found.
     */
    template<class T>
    T* get_singleton_or_null()
    {
        auto result = get_component_impl_or_null( INVALID_ENTITY_ID, TypeDB::get()->find<T>() );
        return static_cast<T*>( result );
    }

    template<class T>
    void remove_singleton()
    {
        remove_component_impl( INVALID_ENTITY_ID, TypeDB::get()->find<T>() );
    }

    template<class T>
    bool has_singleton()
    {
        return has_component_impl( INVALID_ENTITY_ID, TypeDB::get()->find<T>() );
    }

    template<class T>
    void emit_event( const T& data, EcsEntity target ) const
    {
        auto type = TypeDB::get()->find<T>();
        emit_event_impl( type, target, &data );
    }

    // Systems/Queries

    /**
     * @brief Create a new system.
     * @return A fluent builder for registering a stateless system.
     */
    EcsSystemBuilder system( StringView p_name ) NC_LIFETIME_BOUND;

    /**
     * @brief Create a new query.
     * @return A fluent builder for registering a cached query.
     */
    EcsQueryBuilder query( StringView p_name ) NC_LIFETIME_BOUND;

    void remove_query( StringView p_name );

    /**
     * @brief Create a new event observer.
     * @return A fluent builder for registering an event observer.
     */
    EcsObserverBuilder observer( StringView p_name ) NC_LIFETIME_BOUND;

    /**
     * @brief Sorts systems within each pipeline phase by their order() value
     * and chains them with EcsDependsOn. Call after all features are loaded.
     */
    void finalize_ordering();

    /**
     * @brief Returns the raw implementation world handle.
     */
    void* get_native_handle() const;

private:
    friend class EcsSystemBuilder;
    friend class EcsObserverBuilder;
    friend class EcsQueryBuilder;
    friend class EcsEntityBuilder;
    friend class QueryContext;
    friend class Node; // FIXME: kinda hacky, lets remove later

    EcsEntity create_entity_impl( const String& name ) const;
    void set_component_impl( EcsEntity eid, const ConstTypedPtr& p_component_val );
    void* get_component_impl_or_null( EcsEntity cid, const types::TypeInfo* type ) const; // returns mutable ptr
    const void*
    get_component_const_or_null( EcsEntity cid, const types::TypeInfo* type ) const; // returns const ptr, no staging
    bool has_component_impl( EcsEntity cid, const types::TypeInfo* type ) const;
    bool remove_component_impl( EcsEntity cid, const types::TypeInfo* type ) const;
    EcsQuery create_query_impl( const String& name, void* data ) NC_LIFETIME_BOUND;
    void emit_event_impl( const types::TypeInfo* type, EcsEntity target, const void* data ) const;

    struct Impl;
    Ptr<Impl> pImpl;

    String unnamed_ent = "Unnamed entity";
};

} // namespace nc
