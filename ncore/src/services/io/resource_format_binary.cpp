// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: resource_format_binary.cpp

#include <cstring>
#include <filesystem>

#include <ncore/filesystem/filesystem.h>
#include <ncore/services/io/binary_serialization.h>
#include <ncore/services/io/resource_factory.h>
#include <ncore/services/io/resource_format_binary.h>
#include <ncore/services/io/resource_header.h>
#include <ncore/utils/log.h>

namespace nc {

namespace {

/**
 * @brief Bytes shared by every artifact, regardless of payload.
 *
 * magic (4) + container version (4) + format id (4) + resource version (4) +
 * source hash (8) + dependency count (4).
 */
static constexpr size_t FIXED_HEADER_BYTES = 4 + 4 + 4 + 4 + 8 + 4;

/**
 * @brief Longest install dependency path representable by the u16 length prefix.
 */
static constexpr size_t MAX_DEPENDENCY_PATH_BYTES = 0xFFFF;

template<typename T>
void write_pod( std::byte*& p_dst, const T& p_value )
{
    std::memcpy( p_dst, &p_value, sizeof( T ) );
    p_dst += sizeof( T );
}

template<typename T>
bool read_pod( const std::byte*& p_src, const std::byte* p_end, T& p_value )
{
    if (static_cast<size_t>( p_end - p_src ) < sizeof( T ))
        return false;
    std::memcpy( &p_value, p_src, sizeof( T ) );
    p_src += sizeof( T );
    return true;
}

} // namespace

// ---------------------------------------------------------------------------

Error ParsedResourceBinaryData::parse( const ResourceBinaryData& p_blob )
{
    const auto* src = p_blob.data();
    const auto* end = src + p_blob.size();

    if (p_blob.size() < FIXED_HEADER_BYTES) {
        NC_LOG_DEBUG_C( log::IO, "{} bytes is smaller than the {}-byte header", p_blob.size(), FIXED_HEADER_BYTES );
        return Error::ERR_FILE_CORRUPT;
    }

    if (std::memcmp( src, ResourceHeader::MAGIC, sizeof( ResourceHeader::MAGIC ) ) != 0) {
        NC_LOG_DEBUG_C( log::IO, "compiled artifact has no '{}' magic (stale pack?)", "NCRS" );
        return Error::ERR_NOT_SUPPORTED;
    }
    src += sizeof( ResourceHeader::MAGIC );

    uint32_t container_version = 0;
    read_pod( src, end, container_version );
    if (container_version != ResourceHeader::CURRENT_VERSION) {
        NC_LOG_DEBUG_C(
            log::IO, "unsupported compiled artifact header version {} (expected {})", container_version,
            ResourceHeader::CURRENT_VERSION
        );
        return Error::ERR_NOT_SUPPORTED;
    }

    uint32_t type_id          = 0;
    uint32_t resource_version = 0;
    uint64_t source_hash      = 0;
    uint32_t dependency_count = 0;
    read_pod( src, end, type_id );
    read_pod( src, end, resource_version );
    read_pod( src, end, source_hash );
    read_pod( src, end, dependency_count );

    const ResourceTypeId parsed_format( type_id );
    if (!parsed_format.is_valid() || resource_version == 0) {
        NC_LOG_DEBUG_C( log::IO, "invalid header (type_id={}, version={})", type_id, resource_version );
        return Error::ERR_FILE_CORRUPT;
    }

    // Every dependency costs at least its u16 length prefix.
    if (dependency_count > static_cast<size_t>( end - src ) / sizeof( uint16_t )) {
        NC_LOG_DEBUG_C( log::IO, "invalid header: {} install dependencies do not fit", dependency_count );
        return Error::ERR_FILE_CORRUPT;
    }

    header = ResourceHeader( static_cast<int32_t>( resource_version ), parsed_format, source_hash );
    header.install_dependencies.reserve( dependency_count );

    for (uint32_t i = 0; i < dependency_count; ++i) {
        uint16_t length = 0;
        if (!read_pod( src, end, length ) || static_cast<size_t>( end - src ) < length) {
            NC_LOG_DEBUG_C( log::IO, "invalid header: truncated install dependency {}", i );
            return Error::ERR_FILE_CORRUPT;
        }

        header.install_dependencies.push_back( fs::Path( StringView( reinterpret_cast<const char*>( src ), length ) ) );
        src += length;
    }

    payload      = src;
    payload_size = static_cast<size_t>( end - src );
    return Error::OK;
}

// ---------------------------------------------------------------------------

Ref<IResource> ResourceFormatLoaderBinary::load( const fs::Path& p_path, ResourceHeader* p_header )
{
    if (!p_path.is_valid()) {
        NC_LOG_ERROR_C( log::IO, "'{}' is not a valid data/ path", p_path );
        return nullptr;
    }

    ResourceBinaryData blob;
    if (auto err = FileSystem::get()->read( p_path, blob ); NC_FAILED( err )) {
        NC_LOG_ERROR_C( log::IO, "Could not read '{}': {}", p_path, get_error_string( err ) );
        return nullptr;
    }

    ParsedResourceBinaryData parsed;
    if (Error err = parsed.parse( blob ); NC_FAILED( err )) {
        NC_LOG_ERROR_C( log::IO, "'{}' is not a valid artifact: {}", p_path, get_error_string( err ) );
        return nullptr;
    }

    Ref<IResource> resource = ResourceFactory::get()->create( parsed.header.get_type_id() );
    if (!resource) {
        NC_LOG_ERROR_C(
            log::IO, "No resource factory registered for type id '{}'", parsed.header.get_type_id().to_string()
        );
        return nullptr;
    }

    if (parsed.header.version != resource->get_version()) {
        NC_LOG_ERROR_C(
            log::IO, "'{}' was compiled as version {} but the engine expects {}", p_path, parsed.header.version,
            resource->get_version()
        );
        return nullptr;
    }

    String payload;
    if (parsed.payload_size > 0)
        payload.assign( reinterpret_cast<const char*>( parsed.payload ), parsed.payload_size );

    serial::StreamReader reader( payload );
    serial::BinaryReaderVisitor visitor( reader );
    resource->get_class_info().visit( resource.get(), &visitor );
    if (!visitor.success()) {
        NC_LOG_ERROR_C( log::IO, "'{}' payload could not be deserialized", p_path );
        return nullptr;
    }

    if (p_header)
        *p_header = parsed.header;

    return resource;
}

bool ResourceFormatLoaderBinary::is_handling_format( const ResourceTypeId& p_format_id ) const
{
    // The binary container carries every resource format the compiler emits.
    return p_format_id.is_valid();
}

void ResourceFormatLoaderBinary::get_dependencies( const fs::Path& p_path, DynamicArray<fs::Path>& p_dependencies )
{
    if (!p_path.is_valid())
        return;

    ResourceBinaryData blob;
    if (auto err = FileSystem::get()->read( p_path, blob ); NC_FAILED( err ))
        return;

    ParsedResourceBinaryData parsed;
    if (auto err = parsed.parse( blob ); NC_FAILED( err ))
        return;

    for (auto& dependency : parsed.header.install_dependencies) {
        if (dependency.is_valid())
            p_dependencies.push_back( dependency.string() );
    }
}

// ---------------------------------------------------------------------------

Error ResourceFormatSaverBinary::save(
    const Ref<IResource>& p_resource, const fs::Path& p_path, const ResourceHeader* p_meta
)
{
    if (!p_path.is_valid()) {
        NC_LOG_ERROR_C( log::IO, "'{}' is not a valid data/ path", p_path );
        return Error::ERR_INVALID_PARAMETER;
    }

    ResourceBinaryData out;
    if (Error err = serialize_resource( p_resource, p_meta, out ); NC_FAILED( err ))
        return err;

    if (auto err = FileSystem::get()->write( p_path, out ); NC_FAILED( err )) {
        NC_LOG_ERROR_C( log::IO, "Failed while writing '{}'", p_path );
        return Error::ERR_FILE_CANT_WRITE;
    }

    NC_LOG_DEBUG_C( log::IO, "Saved {} to '{}' ({} bytes)", p_resource->get_class_name(), p_path, out.size() );
    return Error::OK;
}

bool ResourceFormatSaverBinary::is_handling_format( const ResourceTypeId& p_format_id ) const
{
    // The binary container writes every resource format the compiler emits.
    return p_format_id.is_valid();
}

Error ResourceFormatSaverBinary::serialize_resource(
    const Ref<IResource>& p_resource, const ResourceHeader* p_meta, ResourceBinaryData& p_out
) const
{
    if (!p_resource) {
        NC_LOG_ERROR_C( log::IO, "Cannot serialize a null resource" );
        return Error::ERR_INVALID_PARAMETER;
    }

    const uint32_t version =
        p_meta && p_meta->version != 0 ? p_meta->version : static_cast<uint32_t>( p_resource->get_version() );
    ResourceHeader header(
        static_cast<int32_t>( version ), p_resource->get_resource_type(), p_meta ? p_meta->source_hash : 0
    );
    if (p_meta)
        header.install_dependencies = p_meta->install_dependencies;

    if (!header.type_id.is_valid() || header.version == 0) {
        NC_LOG_ERROR_C( log::IO, "'{}' has no valid format id / version", p_resource->get_class_name() );
        return Error::ERR_INVALID_PARAMETER;
    }

    serial::StreamWriter writer;
    serial::BinaryWriterVisitor visitor( writer );
    p_resource->get_class_info().visit( const_cast<IResource*>( p_resource.get() ), &visitor );
    if (!visitor.success()) {
        NC_LOG_ERROR_C( log::IO, "'{}' payload could not be serialized", p_resource->get_class_name() );
        return Error::FAIL;
    }

    const String payload = writer.str();
    const StringView payload_view( payload );

    size_t dependency_bytes = 0;
    for (const fs::Path& dependency : header.install_dependencies) {
        const String& path = dependency.string();
        if (path.size() > MAX_DEPENDENCY_PATH_BYTES) {
            NC_LOG_ERROR_C( log::IO, "Install dependency path is too long: '{}'", path );
            return Error::ERR_INVALID_PARAMETER;
        }
        dependency_bytes += sizeof( uint16_t ) + path.size();
    }

    p_out.clear();
    p_out.resize( FIXED_HEADER_BYTES + dependency_bytes + payload_view.size() );
    std::byte* dst = p_out.data();

    std::memcpy( dst, ResourceHeader::MAGIC, sizeof( ResourceHeader::MAGIC ) );
    dst += sizeof( ResourceHeader::MAGIC );
    write_pod( dst, ResourceHeader::CURRENT_VERSION );
    write_pod( dst, header.type_id.value );
    write_pod( dst, header.version );
    write_pod( dst, header.source_hash );
    write_pod( dst, static_cast<uint32_t>( header.install_dependencies.size() ) );

    for (const fs::Path& dependency : header.install_dependencies) {
        const String& path = dependency.string();
        write_pod( dst, static_cast<uint16_t>( path.size() ) );
        if (!path.empty()) {
            std::memcpy( dst, path.data(), path.size() );
            dst += path.size();
        }
    }

    if (!payload_view.empty())
        std::memcpy( dst, payload_view.data(), payload_view.size() );

    return Error::OK;
}

} // namespace nc
