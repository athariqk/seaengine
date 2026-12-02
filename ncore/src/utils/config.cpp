#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <exception>
#include <sstream>

#include <inicpp.h>

#include <ncore/utils/config.h>
#include <ncore/utils/log.h>

namespace nc {

namespace {

// Parses up to `max_count` comma/space separated floats. Returns the number parsed.
int parse_floats_( const String& value, float* out, int max_count )
{
    std::string normalized;
    normalized.reserve( value.size() );
    for (char ch : value)
        normalized.push_back( ch == ',' ? ' ' : ch );

    std::istringstream stream( normalized );
    int count = 0;
    for (; count < max_count; ++count) {
        if (!( stream >> out[count] ))
            break;
    }
    return count;
}

} // namespace

CfgFile::CfgFile( const FileSystemPath& p_path )
{
    load( p_path );
}

Error CfgFile::operator()( const FileSystemPath& p_path )
{
    return load( p_path );
}

String CfgFile::operator[]( const String& key ) const
{
    return get( key );
}

Error CfgFile::load( const FileSystemPath& p_path )
{
    data.clear();
    load_error = Error::OK;
    error_msg.clear();

    try {
        ini::IniFile file( p_path.string() );
        for (auto& it : file) {
            auto& section = it.second;
            for (auto& field_it : section) {
                auto& field                  = field_it.second;
                auto qualified_name          = it.first + "." + field_it.first;
                data[qualified_name.c_str()] = field.as<std::string>();
            }
        }
        file.clear();
    } catch (const std::exception& p_ex) {
        data.clear();
        load_error = Error::ERR_FILE_CORRUPT;
        error_msg  = p_ex.what();
        NC_LOG_ERROR( "Config file '{}' is malformed: {}", p_path.string(), error_msg );
        return load_error;
    }

    String summary;
    std::for_each( data.begin(), data.end(), [&summary]( const std::pair<String, String>& pair ) {
        summary += "\n    " + pair.first + " = " + pair.second;
    } );
    NC_LOG_INFO( "Config file \"{}\" loaded: {}", p_path.string(), summary );
    return Error::OK;
}

Error CfgFile::get_load_error() const
{
    return load_error;
}

const String& CfgFile::get_error_message() const
{
    return error_msg;
}

void CfgFile::save()
{
    throw std::exception( "CfgFile::save() is not implemented." );
}

Error CfgFile::read_into( const types::RecordInfo* type_info, void* result ) const
{
    NC_FAIL_MSG_RETVAL( result, Error::ERR_INVALID_PARAMETER, "Pointer to container data must be provided." );
    NC_FAIL_MSG_RETVAL( type_info, Error::ERR_INVALID_PARAMETER, "Type of container to read is not recognized." );

    for (auto& field : type_info->fields()) {
        String name = types::get_base_type_name( type_info->name ) + "." + field.name.data();
        auto it     = data.find( name );
        if (it == data.end()) {
            NC_LOG_WARN_C( log::IO, "Field '{}' was not found, skipping read.", field.name );
            continue;
        }
        auto* type = field.get_type();
        if (!type) {
            NC_LOG_WARN_C( log::IO, "Field '{}' has no runtime type information, skipping read.", field.name );
            continue;
        }

        if (field.has_accessors() && !field.has_setter()) {
            NC_LOG_WARN_C( log::IO, "Field '{}' is read-only, skipping read.", field.name );
            continue;
        }

        types::FieldValue value( field, result );
        void* slot = value.get();
        bool wrote = false;
        switch (type->kind) {
            case types::TypeKind::BOOL: {
                ini::Convert<bool> c;
                c.decode( it->second.c_str(), *static_cast<bool*>( slot ) );
                wrote = true;
                break;
            }
            case types::TypeKind::INT32: {
                ini::Convert<int> c;
                c.decode( it->second.c_str(), *static_cast<int*>( slot ) );
                wrote = true;
                break;
            }
            case types::TypeKind::FLOAT: {
                ini::Convert<float> c;
                c.decode( it->second.c_str(), *static_cast<float*>( slot ) );
                wrote = true;
                break;
            }
            case types::TypeKind::STRING: {
                *static_cast<String*>( slot ) = it->second;
                wrote = true;
                break;
            }
            case types::TypeKind::ENUM: {
                auto enum_t = static_cast<const types::EnumInfo*>( type );
                int64_t raw = 0;
                if (enum_t->is_unsigned) {
                    unsigned long parsed = 0;
                    ini::Convert<unsigned long> c;
                    c.decode( it->second.c_str(), parsed );
                    raw = static_cast<int64_t>( parsed );
                } else {
                    long parsed = 0;
                    ini::Convert<long> c;
                    c.decode( it->second.c_str(), parsed );
                    raw = static_cast<int64_t>( parsed );
                }
                enum_t->set_value( slot, raw );
                wrote = true;
                break;
            }
            default:
                break;
        }

        if (wrote)
            value.commit();
    }

    return Error::OK;
}

String CfgFile::get( const String& key, const String& default_value ) const
{
    auto it = data.find( key );
    if (it != data.end()) {
        return it->second;
    }
    return default_value;
}

bool CfgFile::has( const String& key ) const
{
    return data.find( key ) != data.end();
}

float CfgFile::get_float( const String& key, float default_value ) const
{
    auto it = data.find( key );
    if (it == data.end() || it->second.empty())
        return default_value;
    return std::strtof( it->second.c_str(), nullptr );
}

int CfgFile::get_int( const String& key, int default_value ) const
{
    auto it = data.find( key );
    if (it == data.end() || it->second.empty())
        return default_value;
    return static_cast<int>( std::strtol( it->second.c_str(), nullptr, 10 ) );
}

bool CfgFile::get_bool( const String& key, bool default_value ) const
{
    auto it = data.find( key );
    if (it == data.end())
        return default_value;

    String value = it->second;
    std::transform( value.begin(), value.end(), value.begin(), []( unsigned char c ) {
        return static_cast<char>( std::tolower( c ) );
    } );

    if (value == "1" || value == "true" || value == "yes" || value == "on")
        return true;
    if (value == "0" || value == "false" || value == "no" || value == "off")
        return false;
    return default_value;
}

Vec3f CfgFile::get_vec3( const String& key, Vec3f default_value ) const
{
    auto it = data.find( key );
    if (it == data.end())
        return default_value;

    float out[3] = { default_value.x, default_value.y, default_value.z };
    if (parse_floats_( it->second, out, 3 ) < 3)
        return default_value;
    return Vec3f( out[0], out[1], out[2] );
}

Color CfgFile::get_color( const String& key, Color default_value ) const
{
    auto it = data.find( key );
    if (it == data.end())
        return default_value;

    float rgba[4] = { 0, 0, 0, 255 };
    if (parse_floats_( it->second, rgba, 4 ) < 3)
        return default_value;
    return Color(
        static_cast<uint8_t>( rgba[0] ), static_cast<uint8_t>( rgba[1] ), static_cast<uint8_t>( rgba[2] ),
        static_cast<uint8_t>( rgba[3] )
    );
}

} // namespace nc
