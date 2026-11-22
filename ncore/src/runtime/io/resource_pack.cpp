// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: resource_pack.cpp

#include <cstdlib>
#include <cstring>
#include <zip.h>

#include <ncore/core/collection.h>
#include <ncore/object/serialization.h>
#include <ncore/runtime/io/resource_factory.h>
#include <ncore/runtime/io/resource_pack.h>
#include <ncore/utils/log.h>

namespace nc {

struct ResourcePack::Impl {
    zip_t* archive = nullptr;
    bool dirty     = false;
    mutable HashMap<String, zip_uint64_t> name_to_index;

    ~Impl()
    {
        discard();
    }

    void discard()
    {
        if (archive) {
            if (dirty)
                NC_LOG_DEBUG_C( log::IO, "discarding archive with uncommitted changes (missing flush()?)" );
            zip_discard( archive );
            archive = nullptr;
        }
        dirty = false;
    }

    Error commit()
    {
        if (!archive)
            return Error::OK;
        if (zip_close( archive ) < 0) {
            NC_LOG_DEBUG_C( log::IO, "zip_close failed: {}", zip_strerror( archive ) );
            zip_discard( archive );
            archive = nullptr;
            return Error::ERR_FILE_CANT_WRITE;
        }
        NC_LOG_DEBUG_C( log::IO, "archive committed" );
        archive = nullptr;
        dirty   = false;
        return Error::OK;
    }

    void rebuild_index()
    {
        name_to_index.clear();
        if (!archive)
            return;
        zip_int64_t num = zip_get_num_entries( archive, 0 );
        for (zip_int64_t i = 0; i < num; ++i) {
            const char* nm = zip_get_name( archive, i, ZIP_FL_ENC_UTF_8 );
            if (nm) {
                name_to_index[nm] = static_cast<zip_uint64_t>( i );
            }
        }
    }

    std::optional<zip_uint64_t> lookup_index( StringView p_name ) const
    {
        String key( p_name );
        auto it = name_to_index.find( key );
        if (it != name_to_index.end())
            return it->second;
        zip_int64_t idx = zip_name_locate( archive, key.c_str(), ZIP_FL_ENC_UTF_8 );
        if (idx >= 0) {
            name_to_index[key] = static_cast<zip_uint64_t>( idx );
            return static_cast<zip_uint64_t>( idx );
        }
        return std::nullopt;
    }

    Error map_libzip_error( int p_ze ) const
    {
        switch (p_ze) {
            case ZIP_ER_OK:
                return Error::OK;
            case ZIP_ER_NOENT:
            case ZIP_ER_OPEN:
                return Error::ERR_FILE_NOT_FOUND;
            case ZIP_ER_READ:
            case ZIP_ER_EOF:
            case ZIP_ER_SEEK:
                return Error::ERR_FILE_CANT_READ;
            case ZIP_ER_WRITE:
            case ZIP_ER_CLOSE:
                return Error::ERR_FILE_CANT_WRITE;
            case ZIP_ER_CRC:
            case ZIP_ER_INCONS:
            case ZIP_ER_TRUNCATED_ZIP:
                return Error::ERR_FILE_CORRUPT;
            case ZIP_ER_INVAL:
                return Error::ERR_INVALID_PARAMETER;
            case ZIP_ER_NOZIP:
                return Error::ERR_NOT_SUPPORTED;
            case ZIP_ER_RDONLY:
                return Error::ERR_FILE_CANT_WRITE;
            default:
                return Error::FAIL;
        }
    }

    Error write_entry( StringView p_entry_name, const Blob& p_data );
    Error read_entry( StringView p_entry_name, Blob& p_out ) const;
};

ResourcePack::ResourcePack() = default;

ResourcePack::~ResourcePack() = default;

Error ResourcePack::open( const FileSystemPath& p_pak_path, bool p_writable )
{
    if (!pImpl)
        pImpl = std::make_unique<Impl>();

    writable = p_writable;

    pImpl->discard();

    int zerr  = 0;
    int flags = writable ? ZIP_CREATE : 0;
    zip_t* ar = zip_open( p_pak_path.string().c_str(), flags, &zerr );
    if (!ar) {
        zip_error_t ze;
        zip_error_init_with_code( &ze, zerr );
        NC_LOG_DEBUG_C(
            log::IO, "zip_open('{}', {}) failed: {}", p_pak_path.string(), writable ? "rw" : "ro",
            zip_error_strerror( &ze )
        );
        zip_error_fini( &ze );
        return zerr == ZIP_ER_NOENT ? Error::ERR_FILE_NOT_FOUND : Error::ERR_FILE_CANT_OPEN;
    }

    path     = p_pak_path;
    filename = path.filename().string();

    pImpl->archive = ar;
    pImpl->dirty   = false;

    pImpl->rebuild_index();
    sync_entries();

    NC_LOG_DEBUG_C( log::IO, "opened '{}' ({}, {} entries)", filename, writable ? "rw" : "ro", entries.size() );
    return Error::OK;
}

Error ResourcePack::open( const FileSystemPath& p_pak_path, Ref<ResourcePack>& p_out, bool p_writable )
{
    auto pack = Ref<ResourcePack>::create();
    if (!pack)
        return Error::FAIL;

    Error err = pack->open( p_pak_path, p_writable );
    if (NC_FAILED( err ))
        return err;

    p_out = pack;
    return Error::OK;
}

Error ResourcePack::save( StringView p_entry_name, const Ref<IResource>& p_in )
{
    NC_FAIL_MSG_RETVAL( pImpl && pImpl->archive, Error::ERR_NOT_CONFIGURED, "Pack is not open" );
    NC_FAIL_MSG_RETVAL( p_in, Error::ERR_INVALID_PARAMETER, "Null resource given" );
    NC_FAIL_MSG_RETVAL(
        writable, Error::ERR_FILE_CANT_WRITE, std::format( "Pack '{}' was opened read-only", filename ).c_str()
    );

    ResourceHeader header;
    header.format_id = p_in->get_format_id();
    header.version   = p_in->get_version();

    if (!header.format_id.is_valid() || header.version == 0) {
        NC_LOG_ERROR_C( log::IO, "'{}' has no valid format id / version", p_in->get_class_name() );
        return Error::ERR_INVALID_PARAMETER;
    }

    BinaryWriter body_writer;
    p_in->serialize( body_writer );
    const String body = body_writer.str();
    header.size_bytes = body.size();

    const uint32_t format_id  = header.format_id.value;
    const uint32_t version    = header.version;
    const uint64_t size_bytes = header.size_bytes;

    constexpr size_t header_bytes = sizeof( format_id ) + sizeof( version ) + sizeof( size_bytes );
    Blob blob( header_bytes + body.size() );
    std::byte* dst = blob.data();
    std::memcpy( dst, &format_id, sizeof( format_id ) );
    dst += sizeof( format_id );
    std::memcpy( dst, &version, sizeof( version ) );
    dst += sizeof( version );
    std::memcpy( dst, &size_bytes, sizeof( size_bytes ) );
    dst += sizeof( size_bytes );
    if (!body.empty())
        std::memcpy( dst, body.data(), body.size() );

    Error werr = pImpl->write_entry( p_entry_name, blob );
    if (NC_FAILED( werr ))
        return werr;

    pImpl->dirty = true;
    sync_entries();
    NC_LOG_DEBUG_C( log::IO, "saved '{}' to '{}' ({} bytes)", p_entry_name, filename, blob.size() );
    return Error::OK;
}

Error ResourcePack::load( StringView p_entry_name, Ref<IResource>& p_out ) const
{
    NC_FAIL_MSG_RETVAL( !p_entry_name.empty(), Error::ERR_INVALID_PARAMETER, "Empty entry name given" );
    NC_FAIL_MSG_RETVAL( !p_out, Error::ERR_INVALID_PARAMETER, "Output ref is already set" );
    NC_FAIL_MSG_RETVAL( pImpl && pImpl->archive, Error::ERR_NOT_CONFIGURED, "Pack is not open" );

    Blob raw;
    Error rerr = pImpl->read_entry( p_entry_name, raw );
    if (NC_FAILED( rerr ))
        return rerr;

    constexpr size_t header_bytes = sizeof( uint32_t ) + sizeof( uint32_t ) + sizeof( uint64_t );
    if (raw.size() < header_bytes) {
        NC_LOG_DEBUG_C(
            log::IO, "load('{}'): {} bytes is smaller than the {}-byte header", p_entry_name, raw.size(), header_bytes
        );
        return Error::ERR_FILE_CORRUPT;
    }

    ResourceHeader header{};
    size_t off          = 0;
    uint32_t format_id  = 0;
    uint32_t version    = 0;
    uint64_t size_bytes = 0;
    std::memcpy( &format_id, raw.data() + off, sizeof( format_id ) );
    off += sizeof( format_id );
    std::memcpy( &version, raw.data() + off, sizeof( version ) );
    off += sizeof( version );
    std::memcpy( &size_bytes, raw.data() + off, sizeof( size_bytes ) );
    off += sizeof( size_bytes );

    header.format_id  = ResourceFormatId( format_id );
    header.version    = version;
    header.size_bytes = size_bytes;

    if (!header.format_id.is_valid() || header.version == 0) {
        NC_LOG_DEBUG_C(
            log::IO, "load('{}'): invalid header (format_id={}, version={})", p_entry_name, format_id, version
        );
        return Error::ERR_NOT_SUPPORTED;
    }

    auto format_str = header.format_id.to_string();

    size_t psz = raw.size() - header_bytes;
    // TODO: decide if this sanity check is even needed
    // if (header.size_bytes != psz) {
    //     NC_LOG_DEBUG_C(
    //         log::IO, "load('{}'): header says {} payload bytes but entry has {}", p_entry_name, header.size_bytes,
    //         psz
    //     );
    //     return Error::ERR_FILE_CORRUPT;
    // }

    Blob payload( psz );
    if (psz > 0)
        std::memcpy( payload.data(), raw.data() + header_bytes, psz );

    BinaryReader reader;
    std::string tmp( reinterpret_cast<const char*>( payload.data() ), payload.size() );
    reader.str( std::move( tmp ) );

    p_out = ResourceFactory::get().create( header.format_id );
    if (!p_out) {
        NC_LOG_DEBUG_C( log::IO, "load('{}'): no factory registered for format_id={}", p_entry_name, format_str );
        return Error::ERR_NOT_SUPPORTED;
    }

    p_out->deserialize( reader );
    NC_LOG_DEBUG_C(
        log::IO, "loaded '{}' from '{}' (format_id={}, v{}, {} bytes)", p_entry_name, filename, format_str, version, psz
    );
    return Error::OK;
}

bool ResourcePack::has_entry( StringView p_entry_name ) const
{
    if (!pImpl || !pImpl->archive)
        return false;
    return pImpl->lookup_index( p_entry_name ).has_value();
}

DynamicArray<String> ResourcePack::get_entries( StringView p_prefix ) const
{
    DynamicArray<String> out;
    for (const auto& name : entries) {
        if (!p_prefix.empty() && !name.starts_with( p_prefix ))
            continue;
        out.push_back( name );
    }
    return out;
}

void ResourcePack::sync_entries()
{
    entries.clear();
    if (!pImpl || !pImpl->archive)
        return;

    zip_int64_t num = zip_get_num_entries( pImpl->archive, 0 );
    for (zip_int64_t i = 0; i < num; ++i) {
        const char* nm = zip_get_name( pImpl->archive, i, ZIP_FL_ENC_UTF_8 );
        if (nm)
            entries.push_back( nm );
    }
}

StringView ResourcePack::get_filename() const
{
    return filename;
}

Error ResourcePack::flush()
{
    if (!pImpl || !pImpl->dirty)
        return Error::OK;
    NC_LOG_DEBUG_C( log::IO, "flushing '{}'", filename );
    return pImpl->commit();
}

// -----------------------------------------------------------------------------------------------
// Impl raw I/O implementations

Error ResourcePack::Impl::write_entry( StringView p_entry_name, const Blob& p_data )
{
    if (!archive)
        return Error::ERR_NOT_CONFIGURED;

    void* buf = nullptr;
    if (!p_data.empty()) {
        buf = std::malloc( p_data.size() );
        if (!buf)
            return Error::FAIL;
        std::memcpy( buf, p_data.data(), p_data.size() );
    }

    zip_source_t* src = zip_source_buffer( archive, buf, p_data.size(), buf ? 1 : 0 );
    if (!src) {
        NC_LOG_DEBUG_C(
            log::IO, "write_entry('{}'): zip_source_buffer failed: {}", p_entry_name, zip_strerror( archive )
        );
        std::free( buf );
        return Error::ERR_FILE_CANT_WRITE;
    }

    zip_int64_t idx =
        zip_file_add( archive, std::string( p_entry_name ).c_str(), src, ZIP_FL_ENC_UTF_8 | ZIP_FL_OVERWRITE );
    if (idx < 0) {
        NC_LOG_DEBUG_C( log::IO, "write_entry('{}'): zip_file_add failed: {}", p_entry_name, zip_strerror( archive ) );
        zip_source_free( src );
        return Error::ERR_FILE_CANT_WRITE;
    }
    zip_set_file_compression( archive, static_cast<zip_uint64_t>( idx ), ZIP_CM_DEFLATE, 6 );
    rebuild_index();
    dirty = true;
    return Error::OK;
}

Error ResourcePack::Impl::read_entry( StringView p_entry_name, Blob& p_out ) const
{
    p_out.clear();
    if (!archive)
        return Error::ERR_NOT_CONFIGURED;

    auto idx = lookup_index( p_entry_name );
    if (!idx)
        return Error::ERR_FILE_NOT_FOUND;

    zip_stat_t st;
    zip_stat_init( &st );
    if (zip_stat( archive, std::string( p_entry_name ).c_str(), ZIP_FL_ENC_UTF_8, &st ) != 0) {
        NC_LOG_DEBUG_C( log::IO, "read_entry('{}'): zip_stat failed: {}", p_entry_name, zip_strerror( archive ) );
        return Error::ERR_FILE_NOT_FOUND;
    }

    zip_file_t* f = zip_fopen_index( archive, *idx, 0 );
    if (!f) {
        NC_LOG_DEBUG_C(
            log::IO, "read_entry('{}'): zip_fopen_index failed: {}", p_entry_name, zip_strerror( archive )
        );
        return Error::ERR_FILE_CANT_OPEN;
    }

    p_out.resize( st.size );
    zip_int64_t rd = zip_fread( f, p_out.data(), p_out.size() );
    zip_fclose( f );

    if (rd < 0 || static_cast<size_t>( rd ) != st.size) {
        NC_LOG_DEBUG_C( log::IO, "read_entry('{}'): short read, got {} of {} bytes", p_entry_name, rd, st.size );
        return Error::ERR_FILE_CANT_READ;
    }
    return Error::OK;
}

} // namespace nc
