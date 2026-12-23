#pragma once

#include <ncore/object/object_info.h>

namespace nc {

/**
 * @brief Represents a component as integer ID.
 */
using EcsComponent = uint64_t;

/**
 * @brief Base for ECS components via CRTP.
 *
 * An ECS component is typically a POD struct with NC_PROPERTY()-annotated fields.
 * Though, it can be any type that is default-constructible and copyable.
 *
 * ncore-reflector registers ObjectClass<T> at CRT. static_info() looks it up
 * after TypeDB::get()->initialize().
 */
template<typename T>
struct EcsComponentBase {
    using Self = T;

    inline static const ::nc::types::RecordInfo& static_info()
    {
        return ::nc::TypeDB::get()->get_record<T>();
    }

    const ::nc::types::RecordInfo& get_class_info() const
    {
        return static_info();
    }
};

} // namespace nc

/**
 * @brief Declare an ECS component (see EcsComponentBase).
 *
 * An ECS component is typically a POD struct with NC_PROPERTY()-annotated fields.
 * It is registered with the ECS world.
 *
 * Example use:
 * @code
 * NC_COMPONENT(FooBar)
 * {
 *     NC_PROPERTY() int value = 0;
 * };
 * @endcode
 */
#define NC_COMPONENT( N ) struct N : ::nc::EcsComponentBase<N>

/**
 * @brief Same as NC_COMPONENT but exports the type from ncore (NCAPI).
 */
#define NC_COMPONENT_API( N ) struct NCAPI N : ::nc::EcsComponentBase<N>
