// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: ncore_tools/resources/compile_database.h
//
// SQLite compilation database shared by ncore-resourced and ncore-resourcec.
//
// The database is the single source of truth for incremental compilation:
//
//   compiled_resource(resource, output, source_hash)
//   compile_dependency(resource, path)
//   meta(key, value)
//
// `resource` and `path` are source-root-relative, lower-case, forward-slash
// keys. `output` is output-root-relative. On a failed compile the record is
// removed while the dependency edges are kept, so fixing a broken include still
// re-triggers the resources that depend on it.

#pragma once

#include <cstdint>

#include <ncore/foundation/collection.h>
#include <ncore/foundation/errors.h>
#include <ncore_tools/export.h>
#include <ncore_tools/filesystem/path.h>

struct sqlite3;

namespace nc::tools {

class NCTOOLS_API ResourceCompileDatabase {
public:
    struct Record {
        String resource;
        String output;
        uint64_t hash = 0;
    };

    ResourceCompileDatabase() = default;
    ~ResourceCompileDatabase();

    ResourceCompileDatabase( const ResourceCompileDatabase& )            = delete;
    ResourceCompileDatabase& operator=( const ResourceCompileDatabase& ) = delete;

    /**
     * @brief Open (or create) the database and install the schema.
     */
    Error open( const PlatformPath& p_path );

    void close();

    bool is_open() const
    {
        return _database != nullptr;
    }

    bool find( StringView p_resource, Record& p_out ) const;

    /**
     * @brief Write a record and replace its dependency edges in one transaction.
     *
     * A different resource already claiming `p_record.output` is evicted from
     * `compiled_resource` so one artifact path has a single owner.
     */
    Error store( const Record& p_record, Span<const String> p_dependencies );

    /**
     * @brief Drop the compiled record and replace dependency edges in one transaction.
     *
     * Used after a failed compile. Passing empty `p_dependencies` keeps the
     * existing edges, for failures before dependencies could be resolved.
     */
    Error store_failure( StringView p_resource, Span<const String> p_dependencies );

    /**
     * @brief Remove the compiled record but keep dependency edges.
     */
    Error erase_record( StringView p_resource );

    /**
     * @brief Remove the record and its dependency edges (source deleted).
     */
    Error remove( StringView p_resource );

    /**
     * @brief Remove every compiled record while keeping dependency edges.
     */
    Error clear_records();

    int record_count() const;

    /**
     * @brief True when any record's key starts with `p_prefix`.
     *
     * Used to decide whether a pack still needs its cold-start dependency
     * scan; an empty pack has no edges to query.
     */
    bool has_records_under( StringView p_prefix ) const;

    bool read_dependencies( StringView p_resource, DynamicArray<String>& p_out ) const;

    /**
     * @brief Resources that include/import `p_path`.
     */
    bool dependents_of( StringView p_path, DynamicArray<String>& p_out ) const;

    Error set_meta( StringView p_key, StringView p_value );

    bool get_meta( StringView p_key, String& p_out ) const;

    static constexpr StringView SCHEMA_VERSION = "1";

private:
    sqlite3* _database = nullptr;
};

} // namespace nc::tools
