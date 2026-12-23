// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: servicedb.cpp

#include <ncore/services/servicedb.h>
#include <ncore/utils/log.h>

namespace nc {

IService* ServiceDB::provide( Ptr<IService>&& p_service )
{
    if (!p_service)
        return nullptr;

    const auto& id   = p_service->get_type_id();
    const auto& name = p_service->get_class_name();

    _cache_by_id[id]     = p_service.get();
    _cache_by_name[name] = p_service.get();

    ServiceEntry& entry = _services.emplace_back();
    entry.id            = id;
    entry.service       = std::move( p_service );
    return entry.service.get();
}

IService* ServiceDB::resolve( StringView p_class_name ) const
{
    auto it = _cache_by_name.find( p_class_name );
    if (it != _cache_by_name.end()) {
        return it->second;
    }

    for (const auto& entry : _services) {
        if (entry.service->get_class_name() == p_class_name) {
            return entry.service.get();
        }
    }

    NC_LOG_DEBUG( "service class_name='{}' could not be resolved", p_class_name );
    return nullptr;
}

IService* ServiceDB::resolve( types::TypeId p_class_id ) const
{
    auto it = _cache_by_id.find( p_class_id );
    if (it != _cache_by_id.end()) {
        return it->second;
    }

    for (const auto& entry : _services) {
        if (entry.id == p_class_id) {
            return entry.service.get();
        }
    }

    for (const auto& entry : _services) {
        if (entry.service->is_a( p_class_id )) {
            return entry.service.get();
        }
    }

    NC_LOG_DEBUG( "service class_id='{}' could not be resolved", p_class_id.value );
    return nullptr;
}

Error ServiceDB::init( IService* p_service, const Ref<ConfigFile>& p_cfg_file )
{
    const size_t index = find_index( p_service );
    if (index == NPOS) {
        NC_LOG_ERROR( "Service is not registered in this ServiceDB" );
        return Error::ERR_INVALID_PARAMETER;
    }

    const StringView name = p_service->get_class_name();

    switch (_services[index].state) {
        case ServiceState::READY:
            return Error::OK;
        case ServiceState::INITIALIZING:
            NC_LOG_ERROR( "Service '{}' is already initializing (dependency cycle?)", name );
            return Error::ERR_NOT_SUPPORTED;
        default:
            break; // REGISTERED, FAILED and SHUT_DOWN may (re)initialize
    }

    _services[index].state = ServiceState::INITIALIZING;
    _services[index].error = Error::OK;

    const Error err = p_service->init( p_cfg_file );

    ServiceEntry& entry = _services[index];
    entry.error         = err;
    entry.state         = NC_FAILED( err ) ? ServiceState::FAILED : ServiceState::READY;
    return err;
}

Error ServiceDB::init_all( const Ref<ConfigFile>& p_cfg_file )
{
    // index-based because init() may register more services while this runs.
    for (size_t i = 0; i < _services.size(); ++i) {
        if (_services[i].state == ServiceState::READY)
            continue;

        if (Error err = init( _services[i].service.get(), p_cfg_file ); NC_FAILED( err ))
            return err;
    }
    return Error::OK;
}

void ServiceDB::shutdown( IService* p_service )
{
    if (const size_t index = find_index( p_service ); index != NPOS)
        shutdown_at( index );
}

void ServiceDB::shutdown_all()
{
    // shut down in reverse registration order.
    for (size_t i = _services.size(); i-- > 0;)
        shutdown_at( i );
}

ServiceDB::ServiceState ServiceDB::get_state( const IService* p_service ) const
{
    const size_t index = find_index( p_service );
    return index == NPOS ? ServiceState::UNREGISTERED : _services[index].state;
}

Error ServiceDB::get_error( const IService* p_service ) const
{
    const size_t index = find_index( p_service );
    return index == NPOS ? Error::ERR_INVALID_PARAMETER : _services[index].error;
}

bool ServiceDB::is_ready( const IService* p_service ) const
{
    return get_state( p_service ) == ServiceState::READY;
}

void ServiceDB::clear()
{
    shutdown_all();

    while (!_services.empty())
        _services.pop_back(); // free in reverse order.
    _cache_by_id.clear();
    _cache_by_name.clear();
}

size_t ServiceDB::find_index( const IService* p_service ) const
{
    if (!p_service)
        return NPOS;
    for (size_t i = 0; i < _services.size(); ++i) {
        if (_services[i].service.get() == p_service)
            return i;
    }
    return NPOS;
}

void ServiceDB::shutdown_at( size_t p_index )
{
    if (_services[p_index].state != ServiceState::READY)
        return;

    IService* service = _services[p_index].service.get();
    NC_LOG_DEBUG( "shutting down service '{}'", service->get_class_name() );

    service->shutdown();
    _services[p_index].state = ServiceState::SHUT_DOWN;
}

} // namespace nc
