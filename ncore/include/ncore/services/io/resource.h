// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: resource.h - base class for resources

#pragma once

#include <ncore/app_context.h>
#include <ncore/filesystem/path.h>
#include <ncore/foundation/collection.h>
#include <ncore/object/object_info.h>
#include <ncore/structs/rid.h>

namespace nc {

// ------------------------------------------------------------------------------

/**
 * @brief ResourceTypeId uniquely identifies a resource type (e.g. image, etc).
 */
struct NCAPI ResourceTypeId {
    NC_PROPERTY() uint32_t value = 0;

    ResourceTypeId() = default;
    ResourceTypeId( StringView p_ascii_id );
    ResourceTypeId( const char* p_ascii_id );
    ResourceTypeId( uint32_t p_id );

    bool operator==( ResourceTypeId o ) const noexcept
    {
        return value == o.value;
    }
    bool operator!=( ResourceTypeId o ) const noexcept
    {
        return value != o.value;
    }

    bool is_valid() const;
    String to_string() const;
};

// ------------------------------------------------------------------------------

/**
 * @brief IResource is the base class for any CPU-side and
 * reference-counted objects.
 *
 * Resources are data containers owned by the world that loaded them.
 *
 * A resource owns its live representation (e.g. a GPU buffer/texture).
 * `ResourceLoader` runs `IResource::install()` after loading or reloading a
 * file-backed resource. Consumers can still pull `install()` at the point of
 * use for in-memory resources, device resets, and dependency changes.
 */
class NCAPI IResource : public RefCounted {
    NCLASS( IResource, RefCounted )

public:
    static const ResourceTypeId get_static_resource_type()
    {
        return ResourceTypeId();
    }

    virtual ResourceTypeId get_resource_type() const = 0;
    virtual uint32_t get_version() const;
    virtual size_t get_size_bytes() const;

    void set_path( const fs::Path& p_path );
    fs::Path get_path() const;

    /**
     * @brief Handle of this resource's installed representation.
     *
     * RID::INVALID when nothing has been installed yet, or when the resource has
     * no installed representation at all.
     */
    RID get_rid() const;

    /**
     * @brief Bumped every time the installed representation is (re)created.
     *
     * Consumers cache this value to detect that a dependency changed underneath
     * them (hot reload, device reset) and rebuild their own state.
     */
    uint32_t get_revision() const;

    /**
     * @brief Materialize the live representation.
     *
     * Idempotent and main-thread only. Pulls dependencies first, so call order
     * does not matter. Also flushes pending CPU->backend updates (e.g. a dirty
     * material parameter block). Returns get_rid().
     *
     * `ResourceLoader` calls this after load and in-place reload; callers may
     * still invoke it directly (in-memory resources, device reset recovery).
     */
    virtual RID install( AppContext& p_app_ctx );

    /**
     * @brief Called by the resource loader after CPU data is loaded or refreshed,
     * before install().
     */
    virtual void on_loaded() {}

    /**
     * @brief Replace this resource's CPU state with p_source, keeping identity.
     *
     * Hot reload must never swap the object: consumers hold `Ref<T>` to this
     * instance, and cached RIDs/GPU handles are keyed off it. The default
     * implementation round-trips the serialized state; because `Ref<T>` slots
     * are not serialized they are reset in the process, so resources that own
     * live dependencies (Material, Mesh) override this and preserve them.
     *
     * @return false when p_source is a different resource format or the round
     * trip failed. On failure this object is left unspecified.
     */
    virtual bool refresh_from( IResource* p_source );

    /**
     * @brief Finish an in-place reload started by refresh_from().
     *
     * Drops the installed representation, bumps get_revision() so dependents
     * rebuild, and lets the concrete type rebuild its derived CPU state.
     */
    void mark_reloaded();

protected:
    /**
     * @brief Drop the installed representation through the owning service.
     *
     * Called from concrete destructors and before a rebuild. Safe to call after
     * the owning service shut down: implementations compare the service
     * revision they installed against and skip the release when it moved on.
     */
    virtual void release() {}

    /**
     * @brief Record a freshly created installed representation.
     *
     * Bumps get_revision() so consumers can detect that the representation was
     * rebuilt (hot reload, device reset, dependency change).
     */
    void set_installed( RID p_rid, uint32_t p_service_revision );

protected:
    fs::Path _path;
    RID _installed_rid         = RID::INVALID;
    uint32_t _revision         = 0;
    uint32_t _service_revision = 0;
};

} // namespace nc

namespace std {
template<>
struct hash<nc::ResourceTypeId> {
    size_t operator()( const nc::ResourceTypeId& p_id ) const noexcept
    {
        return std::hash<uint32_t>()( p_id.value );
    }
};
} // namespace std

/**
 * @brief Registers a resource type ID and version to a resource class.
 */
#define NRESOURCE( type, version )                                                                                     \
public:                                                                                                                \
    constexpr static int32_t const VERSION = version;                                                                  \
                                                                                                                       \
public:                                                                                                                \
    static const ::nc::ResourceTypeId& get_static_resource_type()                                                      \
    {                                                                                                                  \
        static const ::nc::ResourceTypeId id( type );                                                                  \
        return id;                                                                                                     \
    }                                                                                                                  \
    ::nc::ResourceTypeId get_resource_type() const override                                                            \
    {                                                                                                                  \
        return get_static_resource_type();                                                                             \
    }                                                                                                                  \
    uint32_t get_version() const override                                                                              \
    {                                                                                                                  \
        return version;                                                                                                \
    }
