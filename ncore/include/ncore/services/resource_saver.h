// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: resource_saver.h

#pragma once

#include <concepts>
#include <utility>

#include <ncore/errors.h>
#include <ncore/object/object_info.h>
#include <ncore/services/service.h>

#include <ncore/io/resource.h>
#include <ncore/io/resource_header.h>

namespace nc {

/**
 * @brief Writes one resource format (or family of formats) to a file.
 */
class NCAPI IResourceFormatSaver : public RefCounted {
    NCLASS( IResourceFormatSaver, RefCounted )

public:
    /**
     * @brief Write `p_resource` to `p_path`.
     *
     * @param p_meta Optional metadata supplying what the resource cannot know
     * about itself (source hash and install dependencies).
     */
    virtual Error
    save( const Ref<IResource>& p_resource, const fs::Path& p_path, const ResourceHeader* p_meta = nullptr ) = 0;

    virtual bool is_handling_format( const ResourceTypeId& p_format_id ) const = 0;
};

/**
 * @brief ResourceSaver dispatches a resource to the saver for its format.
 */
class NCAPI ResourceSaver : public IService {
    NCLASS( ResourceSaver, IService )

public:
    Error init( const Ref<ConfigFile>& p_cfg_file ) override;
    void shutdown() override;

    /**
     * @brief Write a single resource to a file.
     */
    Error save(
        const Ref<IResource>& p_resource, const fs::Path& p_output_path, const ResourceHeader* p_meta = nullptr
    );

    void register_saver( const Ref<IResourceFormatSaver>& p_saver );

    template<std::derived_from<IResourceFormatSaver> T, typename... TArgs>
        requires( std::constructible_from<T, TArgs...> )
    void register_saver( TArgs&&... args )
    {
        register_saver( Ref<T>::create( std::forward<TArgs>( args )... ) );
    }

    static constexpr int MAX_SAVERS = 64;

private:
    Ref<IResourceFormatSaver> find_handler( const ResourceTypeId& p_format_id ) const;

private:
    int _num_savers = 0;
    Array<Ref<IResourceFormatSaver>, MAX_SAVERS> _savers;
};

} // namespace nc
