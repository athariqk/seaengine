// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: servicedb.h

#pragma once

#include <memory>
#include <ranges>

#include <ncore/foundation/collection.h>
#include <ncore/services/service.h>
#include <ncore/types/typedb.h>

namespace nc {

/**
 * @brief ServiceDB implements the service locator pattern for managing "singleton" IService classes.
 */
class NCAPI ServiceDB {
public:
    enum class ServiceState : uint8_t {
        UNREGISTERED = 0, // Only returned for a service the DB does not know about.
        REGISTERED,       // init() has not run yet.
        INITIALIZING,     // init() is running.
        READY,            // init() succeeded.
        FAILED,           // init() returned an error, see ServiceDB::get_error().
        SHUT_DOWN         // shutdown() has run.
    };

public:
    ServiceDB()                              = default;
    ServiceDB( const ServiceDB& )            = delete;
    ServiceDB& operator=( const ServiceDB& ) = delete;

    /**
     * @brief Registers a service instance of the given type.
     *
     * NOTE: services are ordered by insertion. This is an important
     * property for cross-service dependency and in-order initialization
     * if using init_all().
     *
     * @return New allocated instance or existing one if the type is already registered.
     */
    IService* provide( Ptr<IService>&& p_service );

    /**
     * @brief Resolves the concrete service object of the given type.
     *
     * Type argument can be either the exact type or any types in
     * IService's inheritance hierarchy. Resolved services are cached
     * to avoid future RTTI hits.
     *
     * TODO: add docs explaining implementation details and caveats
     *
     * @return The **first** matching instance if multiple services are
     * found, or nullptr if no matching service is found.
     */
    IService* resolve( StringView p_class_name ) const NC_LIFETIME_BOUND;
    IService* resolve( types::TypeId p_class_id ) const NC_LIFETIME_BOUND;

    Error init( IService* p_service, const Ref<ConfigFile>& p_cfg_file );
    Error init_all( const Ref<ConfigFile>& p_cfg_file );
    void shutdown( IService* p_service );
    void shutdown_all();

    ServiceState get_state( const IService* p_service ) const;
    /**
     * @brief Result of the last init() attempt on this service, or OK.
     */
    Error get_error( const IService* p_service ) const;
    bool is_ready( const IService* p_service ) const;

    /**
     * @brief Shuts down and destroys all registered services.
     */
    void clear();

    auto view()
    {
        return std::views::transform( _services, []( auto& entry ) -> IService* { return entry.service.get(); } );
    }

    template<std::derived_from<IService> T>
    T* resolve()
    {
        types::TypeId target = TypeDB::get()->get_type_id<T>();
        return static_cast<T*>( resolve( target ) );
    }

    template<std::derived_from<IService> T, typename... Args>
    T* provide( Args&&... args )
    {
        auto instance = std::make_unique<T>( std::forward<Args>( args )... );
        return static_cast<T*>( provide( std::move( instance ) ) );
    }

    template<std::derived_from<IService> T>
    ServiceState get_state() const
    {
        return get_state( resolve<T>() );
    }

    template<std::derived_from<IService> T>
    bool is_ready() const
    {
        return get_state<T>() == ServiceState::READY;
    }

private:
    struct ServiceEntry {
        types::TypeId id;
        Ptr<IService> service;
        ServiceState state = ServiceState::REGISTERED;
        Error error        = Error::OK;
    };

    static constexpr size_t NPOS = static_cast<size_t>( -1 );

    size_t find_index( const IService* p_service ) const;
    void shutdown_at( size_t p_index );

private:
    DynamicArray<ServiceEntry> _services;
    HashMap<types::TypeId, IService*> _cache_by_id;
    HashMap<StringView, IService*> _cache_by_name;
};

} // namespace nc
