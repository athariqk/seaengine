// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: servicedb.h

#pragma once

#include <format>
#include <memory>
#include <ranges>
#include <vector>

#include <ncore/core/collection.h>
#include <ncore/services/service.h>
#include <ncore/types/typedb.h>
#include <ncore/utils/assert.h>

namespace nc {

/**
 * @brief ServiceDB implements the service locator pattern for
 * managing IService "singleton" classes.
 */
class NCAPI ServiceDB {
public:
    ServiceDB()                              = default;
    ServiceDB( const ServiceDB& )            = delete;
    ServiceDB& operator=( const ServiceDB& ) = delete;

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
    template<std::derived_from<IService> T>
    T* resolve()
    {
        types::TypeId target = TypeDB::get_type_id<T>();

        auto it = cache_by_id.find( target );
        if (it != cache_by_id.end()) {
            return static_cast<T*>( it->second );
        }

        for (auto& [id, s] : services) {
            if (id == target) {
                cache_by_id[target] = s.get();
                return static_cast<T*>( s.get() );
            }
        }

        for (auto& [id, s] : services) {
            if (s->is_a( target )) {
                cache_by_id[target] = s.get();
                return static_cast<T*>( s.get() );
            }
        }

        auto class_name = TypeDB::get_type<T>().name;
        NC_FAIL_MSG_RETVAL( false, nullptr, std::format( "Service '{}' could not be resolved", class_name ).c_str() );
    }

    /**
     * @brief Registers a service instance of the given type with
     * the provided constructor arguments.
     *
     * NOTE: services are ordered by insertion. This is an important
     * property for cross-service dependency and in-order initialization
     * if using init_all().
     *
     * @return New allocated instance or existing one if the type is already registered.
     */
    template<std::derived_from<IService> T, typename... Args>
    T* provide( Args&&... args )
    {
        cache_by_id.clear();
        cache_by_name.clear();

        types::TypeId id = TypeDB::get_type_id<T>();

        auto cached = cache_by_id.find( id );
        if (cached != cache_by_id.end())
            return static_cast<T*>( cached->second );

        auto instance       = std::make_unique<T>( std::forward<Args>( args )... );
        ServiceEntry& entry = services.emplace_back();
        entry.first         = id;
        entry.second        = std::move( instance );
        return static_cast<T*>( entry.second.get() );
    }

    IService* resolve_by_name( StringView p_name )
    {
        auto it = cache_by_name.find( p_name );
        if (it != cache_by_name.end()) {
            return it->second;
        }

        for (auto& [id, s] : services) {
            if (s->get_class_name() == p_name) {
                cache_by_name[p_name] = s.get();
                return s.get();
            }
        }

        NC_FAIL_MSG_RETVAL( false, nullptr, std::format( "Service '{}' could not be resolved", p_name ).c_str() );
    }

    /**
     * @brief Clears all registered services from the registry.
     */
    void clear()
    {
        services.clear();
        cache_by_id.clear();
        cache_by_name.clear();
    }

    auto view()
    {
        return std::views::transform( services, []( auto& entry ) -> IService* { return entry.second.get(); } );
    }

private:
    using ServiceEntry = std::pair<types::TypeId, Ptr<IService>>;
    DynamicArray<ServiceEntry> services;
    HashMap<types::TypeId, IService*> cache_by_id;
    HashMap<StringView, IService*> cache_by_name;
};

} // namespace nc
