// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: tools/common/src/resources/compile_database.cpp

#include <array>
#include <filesystem>
#include <sqlite3.h>
#include <system_error>

#include <ncore/utils/log.h>
#include <ncore_tools/resources/compile_database.h>

namespace nc::tools {

namespace {

constexpr const char* SCHEMA_SQL = R"sql(
PRAGMA journal_mode = WAL;
PRAGMA synchronous = NORMAL;
PRAGMA busy_timeout = 5000;
PRAGMA foreign_keys = ON;

CREATE TABLE IF NOT EXISTS meta (
    key   TEXT PRIMARY KEY,
    value TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS compiled_resource (
    resource    TEXT PRIMARY KEY,
    output      TEXT,
    source_hash BLOB NOT NULL
);

CREATE TABLE IF NOT EXISTS compile_dependency (
    resource TEXT NOT NULL,
    path     TEXT NOT NULL,
    PRIMARY KEY (resource, path)
);

CREATE INDEX IF NOT EXISTS idx_compile_dependency_path ON compile_dependency(path);
)sql";

void log_sqlite_error( sqlite3* p_database, const char* p_what )
{
    NC_LOG_ERROR_C( log::IO, "compile database {} failed: {}", p_what, sqlite3_errmsg( p_database ) );
}

bool exec_sql( sqlite3* p_database, const char* p_sql )
{
    char* error = nullptr;
    if (sqlite3_exec( p_database, p_sql, nullptr, nullptr, &error ) != SQLITE_OK) {
        NC_LOG_ERROR_C(
            log::IO, "compile database exec failed: {} ({})", error ? error : sqlite3_errmsg( p_database ), p_sql
        );
        if (error)
            sqlite3_free( error );
        return false;
    }
    return true;
}

struct Statement {
    sqlite3_stmt* handle = nullptr;

    Statement() = default;
    ~Statement()
    {
        if (handle)
            sqlite3_finalize( handle );
    }

    Statement( const Statement& )            = delete;
    Statement& operator=( const Statement& ) = delete;

    bool prepare( sqlite3* p_database, const char* p_sql )
    {
        return sqlite3_prepare_v2( p_database, p_sql, -1, &handle, nullptr ) == SQLITE_OK;
    }

    bool bind_text( int p_index, StringView p_value )
    {
        return sqlite3_bind_text(
                   handle, p_index, p_value.data(), static_cast<int>( p_value.size() ), SQLITE_TRANSIENT
               ) == SQLITE_OK;
    }

    bool bind_blob( int p_index, const void* p_data, int p_size )
    {
        return sqlite3_bind_blob( handle, p_index, p_data, p_size, SQLITE_TRANSIENT ) == SQLITE_OK;
    }

    int step()
    {
        return sqlite3_step( handle );
    }
};

std::array<uint8_t, 8> encode_hash( uint64_t p_hash )
{
    std::array<uint8_t, 8> bytes{};
    for (size_t i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<uint8_t>( ( p_hash >> ( i * 8 ) ) & 0xFF );
    return bytes;
}

uint64_t decode_hash( const void* p_data, int p_size )
{
    if (!p_data || p_size != 8)
        return 0;

    const auto* bytes = static_cast<const uint8_t*>( p_data );
    uint64_t hash     = 0;
    for (size_t i = 0; i < 8; ++i)
        hash |= static_cast<uint64_t>( bytes[i] ) << ( i * 8 );

    return hash;
}

bool replace_dependencies( sqlite3* p_database, StringView p_resource, Span<const String> p_dependencies )
{
    Statement remove;
    if (!remove.prepare( p_database, "DELETE FROM compile_dependency WHERE resource = ?1" ) ||
        !remove.bind_text( 1, p_resource ) || remove.step() != SQLITE_DONE) {
        log_sqlite_error( p_database, "dependency cleanup" );
        return false;
    }

    Statement insert;
    if (!insert.prepare( p_database, "INSERT OR IGNORE INTO compile_dependency(resource, path) VALUES(?1, ?2)" ))
        return false;

    for (const String& dependency : p_dependencies) {
        if (dependency.empty())
            continue;

        sqlite3_reset( insert.handle );
        sqlite3_clear_bindings( insert.handle );

        if (!insert.bind_text( 1, p_resource ) || !insert.bind_text( 2, dependency ) || insert.step() != SQLITE_DONE) {
            log_sqlite_error( p_database, "dependency insert" );
            return false;
        }
    }

    return true;
}

bool delete_resource_rows( sqlite3* p_database, const char* p_sql, StringView p_resource )
{
    Statement statement;
    return statement.prepare( p_database, p_sql ) && statement.bind_text( 1, p_resource ) &&
           statement.step() == SQLITE_DONE;
}

} // namespace

ResourceCompileDatabase::~ResourceCompileDatabase()
{
    close();
}

Error ResourceCompileDatabase::open( const PlatformPath& p_path )
{
    close();

    if (p_path.empty()) {
        NC_LOG_ERROR_C( log::IO, "compile database path is empty" );
        return Error::ERR_INVALID_PARAMETER;
    }

    std::error_code ec;
    const PlatformPath absolute = std::filesystem::absolute( p_path, ec );
    if (ec) {
        NC_LOG_ERROR_C( log::IO, "failed to resolve database path '{}': {}", p_path.string(), ec.message() );
        return Error::ERR_INVALID_PARAMETER;
    }

    if (absolute.has_parent_path()) {
        std::filesystem::create_directories( absolute.parent_path(), ec );
        if (ec) {
            NC_LOG_ERROR_C(
                log::IO, "failed to create database directory '{}': {}", absolute.parent_path().string(), ec.message()
            );
            return Error::ERR_FILE_CANT_WRITE;
        }
    }

    const String path_string = absolute.string().c_str();

    if (sqlite3_open_v2(
            path_string.c_str(), &_database, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX, nullptr
        ) != SQLITE_OK) {
        NC_LOG_ERROR_C(
            log::IO, "failed to open compile database '{}': {}", path_string.c_str(),
            _database ? sqlite3_errmsg( _database ) : "unknown error"
        );
        close();
        return Error::ERR_FILE_CANT_OPEN;
    }

    if (!exec_sql( _database, SCHEMA_SQL )) {
        close();
        return Error::FAIL;
    }

    return Error::OK;
}

void ResourceCompileDatabase::close()
{
    if (!_database)
        return;

    sqlite3_close( _database );
    _database = nullptr;
}

bool ResourceCompileDatabase::find( StringView p_resource, Record& p_out ) const
{
    if (!_database || p_resource.empty())
        return false;

    Statement statement;
    if (!statement.prepare( _database, "SELECT output, source_hash FROM compiled_resource WHERE resource = ?1" ) ||
        !statement.bind_text( 1, p_resource ))
        return false;

    if (statement.step() != SQLITE_ROW)
        return false;

    p_out.resource = String( p_resource );
    p_out.output.clear();

    if (const auto* output = reinterpret_cast<const char*>( sqlite3_column_text( statement.handle, 0 ) ))
        p_out.output = output;

    p_out.hash = decode_hash( sqlite3_column_blob( statement.handle, 1 ), sqlite3_column_bytes( statement.handle, 1 ) );
    return true;
}

Error ResourceCompileDatabase::store( const Record& p_record, Span<const String> p_dependencies )
{
    if (!_database)
        return Error::ERR_NOT_CONFIGURED;
    if (p_record.resource.empty())
        return Error::ERR_INVALID_PARAMETER;

    if (!exec_sql( _database, "BEGIN IMMEDIATE" ))
        return Error::FAIL;

    const auto hash_bytes = encode_hash( p_record.hash );

    // One artifact path belongs to one resource; evict any other record
    // claiming it so stale owners do not linger. Dependency edges stay.
    bool ok = true;
    if (!p_record.output.empty()) {
        Statement evict;
        ok = evict.prepare( _database, "DELETE FROM compiled_resource WHERE output = ?1 AND resource <> ?2" ) &&
             evict.bind_text( 1, p_record.output ) && evict.bind_text( 2, p_record.resource ) &&
             evict.step() == SQLITE_DONE;
        if (!ok)
            log_sqlite_error( _database, "record eviction" );
    }

    if (ok) {
        Statement statement;
        ok = statement.prepare(
            _database,
            "INSERT INTO compiled_resource(resource, output, source_hash) VALUES(?1, ?2, ?3) "
            "ON CONFLICT(resource) DO UPDATE SET output = excluded.output, source_hash = excluded.source_hash"
        );

        if (ok)
            ok = statement.bind_text( 1, p_record.resource );
        if (ok && !p_record.output.empty())
            ok = statement.bind_text( 2, p_record.output );
        else if (ok)
            ok = sqlite3_bind_null( statement.handle, 2 ) == SQLITE_OK;

        if (ok)
            ok = statement.bind_blob( 3, hash_bytes.data(), static_cast<int>( hash_bytes.size() ) );
        if (ok)
            ok = statement.step() == SQLITE_DONE;

        if (!ok)
            log_sqlite_error( _database, "record write" );
    }

    if (ok)
        ok = replace_dependencies( _database, p_record.resource, p_dependencies );

    if (!ok) {
        exec_sql( _database, "ROLLBACK" );
        return Error::FAIL;
    }

    if (!exec_sql( _database, "COMMIT" )) {
        exec_sql( _database, "ROLLBACK" );
        return Error::FAIL;
    }

    return Error::OK;
}

Error ResourceCompileDatabase::store_failure( StringView p_resource, Span<const String> p_dependencies )
{
    if (!_database)
        return Error::ERR_NOT_CONFIGURED;
    if (p_resource.empty())
        return Error::ERR_INVALID_PARAMETER;

    if (!exec_sql( _database, "BEGIN IMMEDIATE" ))
        return Error::FAIL;

    bool ok = delete_resource_rows( _database, "DELETE FROM compiled_resource WHERE resource = ?1", p_resource );
    if (ok && !p_dependencies.empty())
        ok = replace_dependencies( _database, p_resource, p_dependencies );

    if (!ok) {
        log_sqlite_error( _database, "failed record cleanup" );
        exec_sql( _database, "ROLLBACK" );
        return Error::FAIL;
    }

    if (!exec_sql( _database, "COMMIT" )) {
        exec_sql( _database, "ROLLBACK" );
        return Error::FAIL;
    }

    return Error::OK;
}

Error ResourceCompileDatabase::erase_record( StringView p_resource )
{
    if (!_database)
        return Error::ERR_NOT_CONFIGURED;
    if (p_resource.empty())
        return Error::ERR_INVALID_PARAMETER;

    if (!delete_resource_rows( _database, "DELETE FROM compiled_resource WHERE resource = ?1", p_resource )) {
        log_sqlite_error( _database, "record delete" );
        return Error::FAIL;
    }

    return Error::OK;
}

Error ResourceCompileDatabase::remove( StringView p_resource )
{
    if (!_database)
        return Error::ERR_NOT_CONFIGURED;
    if (p_resource.empty())
        return Error::ERR_INVALID_PARAMETER;

    if (!exec_sql( _database, "BEGIN IMMEDIATE" ))
        return Error::FAIL;

    const bool ok =
        delete_resource_rows( _database, "DELETE FROM compiled_resource WHERE resource = ?1", p_resource ) &&
        delete_resource_rows( _database, "DELETE FROM compile_dependency WHERE resource = ?1", p_resource );

    if (!ok) {
        log_sqlite_error( _database, "record remove" );
        exec_sql( _database, "ROLLBACK" );
        return Error::FAIL;
    }

    if (!exec_sql( _database, "COMMIT" )) {
        exec_sql( _database, "ROLLBACK" );
        return Error::FAIL;
    }

    return Error::OK;
}

Error ResourceCompileDatabase::clear_records()
{
    if (!_database)
        return Error::ERR_NOT_CONFIGURED;

    return exec_sql( _database, "DELETE FROM compiled_resource" ) ? Error::OK : Error::FAIL;
}

int ResourceCompileDatabase::record_count() const
{
    if (!_database)
        return 0;

    Statement statement;
    if (!statement.prepare( _database, "SELECT COUNT(*) FROM compiled_resource" ))
        return 0;

    if (statement.step() != SQLITE_ROW)
        return 0;

    return sqlite3_column_int( statement.handle, 0 );
}

bool ResourceCompileDatabase::has_records_under( StringView p_prefix ) const
{
    if (!_database || p_prefix.empty())
        return false;

    Statement statement;
    if (!statement.prepare(
            _database, "SELECT 1 FROM compiled_resource WHERE substr(resource, 1, length(?1)) = ?1 LIMIT 1"
        ) ||
        !statement.bind_text( 1, p_prefix ))
        return false;

    return statement.step() == SQLITE_ROW;
}

bool ResourceCompileDatabase::read_dependencies( StringView p_resource, DynamicArray<String>& p_out ) const
{
    p_out.clear();

    if (!_database || p_resource.empty())
        return false;

    Statement statement;
    if (!statement.prepare( _database, "SELECT path FROM compile_dependency WHERE resource = ?1 ORDER BY path" ) ||
        !statement.bind_text( 1, p_resource ))
        return false;

    while (statement.step() == SQLITE_ROW) {
        if (const auto* path = reinterpret_cast<const char*>( sqlite3_column_text( statement.handle, 0 ) ))
            p_out.emplace_back( path );
    }

    return !p_out.empty();
}

bool ResourceCompileDatabase::dependents_of( StringView p_path, DynamicArray<String>& p_out ) const
{
    p_out.clear();

    if (!_database || p_path.empty())
        return false;

    Statement statement;
    if (!statement.prepare( _database, "SELECT resource FROM compile_dependency WHERE path = ?1 ORDER BY resource" ) ||
        !statement.bind_text( 1, p_path ))
        return false;

    while (statement.step() == SQLITE_ROW) {
        if (const auto* resource = reinterpret_cast<const char*>( sqlite3_column_text( statement.handle, 0 ) ))
            p_out.emplace_back( resource );
    }

    return !p_out.empty();
}

Error ResourceCompileDatabase::set_meta( StringView p_key, StringView p_value )
{
    if (!_database)
        return Error::ERR_NOT_CONFIGURED;
    if (p_key.empty())
        return Error::ERR_INVALID_PARAMETER;

    Statement statement;
    if (!statement.prepare(
            _database,
            "INSERT INTO meta(key, value) VALUES(?1, ?2) ON CONFLICT(key) DO UPDATE SET value = excluded.value"
        ) ||
        !statement.bind_text( 1, p_key ) || !statement.bind_text( 2, p_value ) || statement.step() != SQLITE_DONE) {
        log_sqlite_error( _database, "meta write" );
        return Error::FAIL;
    }

    return Error::OK;
}

bool ResourceCompileDatabase::get_meta( StringView p_key, String& p_out ) const
{
    p_out.clear();

    if (!_database || p_key.empty())
        return false;

    Statement statement;
    if (!statement.prepare( _database, "SELECT value FROM meta WHERE key = ?1" ) || !statement.bind_text( 1, p_key ))
        return false;

    if (statement.step() != SQLITE_ROW)
        return false;

    if (const auto* value = reinterpret_cast<const char*>( sqlite3_column_text( statement.handle, 0 ) ))
        p_out = value;

    return true;
}

} // namespace nc::tools
