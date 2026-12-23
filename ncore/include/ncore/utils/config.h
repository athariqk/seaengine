#pragma once

#include <ncore/filesystem/path.h>
#include <ncore/foundation/errors.h>
#include <ncore/foundation/typedefs.h>
#include <ncore/object/object_info.h>
#include <ncore/structs/color.h>
#include <ncore/structs/vector.h>
#include <ncore/types/variant.h>

namespace nc {

/**
 * @brief Represents a Key-Val config file.
 */
class NCAPI ConfigFile : public RefCounted {
    NCLASS( ConfigFile, RefCounted )

public:
    ConfigFile();
    ConfigFile( const fs::Path& p_path );
    ~ConfigFile() override;

    /**
     * @brief Load the config file at the given virtual path.
     *
     * A missing file loads as an empty config (all reads fall back to
     * their defaults).
     *
     * @return OK, ERR_INVALID_PARAMETER for a path without a `user/` or
     * `data/` scheme, or ERR_FILE_CORRUPT when the file cannot be parsed.
     */
    Error load( const fs::Path& p_path );
    Error operator()( const fs::Path& p_path );

    /**
     * @brief Error captured by the last load() call.
     */
    Error get_load_error() const;

    /**
     * @brief Detail message for the last load error, if any.
     */
    const String& get_error_message() const NC_LIFETIME_BOUND;

    bool has_error() const;

    /**
     * @brief Persist the in-memory config tree to the path it was loaded from.
     *
     * The tree is rewritten as Simplified JSON. Comments from the original file
     * are not preserved because the parser does not retain them.
     *
     * @return OK, ERR_INVALID_PARAMETER when no path is known, the last load
     * error when the file never parsed, or a file error.
     */
    Error save();

    /**
     * @brief Persist the in-memory config tree to @p p_path (save-as).
     *
     * Updates the stored path on success. Only `user/` paths are writable.
     */
    Error save( const fs::Path& p_path );

    String operator[]( StringView p_key ) const;
    bool has( StringView p_key ) const;

    String get( StringView p_key, const String& p_default_value = "" ) const;
    String get_string( StringView p_key, const String& p_default_value = "" ) const;
    float get_float( StringView p_key, float p_default_value = 0.0f ) const;
    int get_int( StringView p_key, int p_default_value = 0 ) const;
    bool get_bool( StringView p_key, bool p_default_value = false ) const;
    Vec3f get_vec3( StringView p_key, Vec3f p_default_value = Vec3f() ) const;
    /**
     * @brief Reads an RGB/RGBA array with 0-255 channels into an RGBA color.
     */
    Color get_color( StringView p_key, Color p_default_value = Color() ) const;

    /**
     * @brief Writes a string value, creating intermediate sections as needed.
     */
    void set( StringView p_key, StringView p_value );
    void set_string( StringView p_key, StringView p_value );
    /**
     * @brief Writes a numeric value, creating intermediate sections as needed.
     */
    void set_float( StringView p_key, float p_value );
    void set_double( StringView p_key, double p_value );
    void set_int( StringView p_key, int p_value );

    void set_bool( StringView p_key, bool p_value );

    /**
     * @brief Writes a 3-component array value.
     */
    void set_vec3( StringView p_key, Vec3f p_value );

    /**
     * @brief Writes an RGBA array value with 0-255 channels.
     */
    void set_color( StringView p_key, Color p_value );

    /**
     * @brief Deserializes data into a type-safe struct/class.
     */
    template<typename T>
    bool read( T& p_container ) const
    {
        return read_into( TypedPtr::create( p_container ) );
    }

    /**
     * @brief Serializes a type-safe struct/class into its config section.
     *
     * The section named after the type is replaced, so fields removed from the
     * struct do not linger in the config. Other sections are left untouched.
     */
    template<typename T>
    bool write( const T& p_container )
    {
        return write_into( ConstTypedPtr::create( p_container ) );
    }

private:
    /**
     * @brief Decodes data to a type-safe struct.
     */
    bool read_into( TypedPtr p_data ) const;

    /**
     * @brief Encodes a type-safe struct into its config section.
     */
    bool write_into( ConstTypedPtr p_data );

    Var _root;
    fs::Path _file_path;

    Error _load_error = Error::OK;
    String _error_msg;
};

} // namespace nc
