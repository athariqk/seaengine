#pragma once

#include <ncore/core/collection.h>
#include <ncore/core/errors.h>
#include <ncore/core/filesystem.h>
#include <ncore/core/typedefs.h>
#include <ncore/object/object_info.h>
#include <ncore/structs/color.h>
#include <ncore/structs/vector.h>
#include <ncore/types/typedb.h>

namespace nc {

/**
 * @brief Represents a simple keyval config file.
 * Can only parse INI-formatted files lol
 */
class NCAPI CfgFile : public RefCounted {
    NCLASS( CfgFile, RefCounted )

public:
    CfgFile() = default;
    CfgFile( const FileSystemPath& p_path );

    /**
     * @brief Load the config file at the given filesystem path.
     *
     * A missing file loads as an empty config (all reads fall back to
     * their defaults).
     *
     * @return OK, or ERR_FILE_CORRUPT when the file cannot be parsed.
     */
    Error load( const FileSystemPath& p_path );
    Error operator()( const FileSystemPath& p_path );

    /**
     * @brief Error captured by the last load() call.
     */
    Error get_load_error() const;

    /**
     * @brief Detail message for the last load error, if any.
     */
    const String& get_error_message() const NC_LIFETIME_BOUND;

    String operator[]( const String& key ) const;

    String get( const String& key, const String& default_value = "" ) const;
    bool has( const String& key ) const;
    [[noreturn]] void save();

    float get_float( const String& key, float default_value = 0.0f ) const;
    int get_int( const String& key, int default_value = 0 ) const;
    bool get_bool( const String& key, bool default_value = false ) const;
    Vec3f get_vec3( const String& key, Vec3f default_value = Vec3f() ) const;
    /**
     * @brief Parses "R,G,B[,A]" with 0-255 channels into RGBA color.
     */
    Color get_color( const String& key, Color default_value = Color() ) const;

    /**
     * @brief Deserializes data into a type-safe struct/class.
     */
    template<typename T>
    Error read( T& p_container ) const
    {
        return NC_FAILED( load_error ) ? load_error : read_into( TypeDB::find_record<T>(), &p_container );
    }

private:
    /**
     * @brief Decodes data to a type-safe struct.
     */
    Error read_into( const types::RecordInfo* type_info, void* result ) const;

private:
    OrderedHashMap<String, String> data; // ordered by field name.
    Error load_error = Error::OK;
    String error_msg;
};

} // namespace nc
