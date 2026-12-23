// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: resource.cpp

#include <ncore/services/io/binary_serialization.h>
#include <ncore/services/io/resource.h>
#include <ncore/utils/four_cc.h>

namespace nc {

ResourceTypeId::ResourceTypeId( StringView p_ascii_id )
{
    value = FourCC::from_string( p_ascii_id );
}

ResourceTypeId::ResourceTypeId( const char* p_ascii_id )
{
    value = FourCC::from_string( p_ascii_id );
}

ResourceTypeId::ResourceTypeId( uint32_t p_id )
{
    value = p_id;
}

bool ResourceTypeId::is_valid() const
{
    return value != 0 && FourCC::is_valid_fourcc( value );
}

String ResourceTypeId::to_string() const
{
    return is_valid() ? FourCC::to_string( value ) : String();
}

// -------------------------------------------------------------------------

uint32_t IResource::get_version() const
{
    return 1;
}

size_t IResource::get_size_bytes() const
{
    return 0;
}

void IResource::set_path( const fs::Path& p_path )
{
    _path = p_path;
}

fs::Path IResource::get_path() const
{
    return _path;
}

RID IResource::get_rid() const
{
    return _installed_rid;
}

uint32_t IResource::get_revision() const
{
    return _revision;
}

RID IResource::install( AppContext& p_app_ctx )
{
    UNUSED( p_app_ctx );
    return _installed_rid;
}

bool IResource::refresh_from( IResource* p_source )
{
    if (this == p_source || get_resource_type() != p_source->get_resource_type())
        return false;

    serial::StreamWriter writer;
    serial::BinaryWriterVisitor writer_visitor( writer );
    p_source->get_class_info().visit( p_source, &writer_visitor );
    if (!writer_visitor.success())
        return false;

    serial::StreamReader reader;
    reader.str( writer.str() );

    serial::BinaryReaderVisitor reader_visitor( reader );
    get_class_info().visit( this, &reader_visitor );
    return reader_visitor.success();
}

void IResource::mark_reloaded()
{
    release();
    ++_revision;
    on_loaded();
}

void IResource::set_installed( RID p_rid, uint32_t p_service_revision )
{
    _installed_rid    = p_rid;
    _service_revision = p_service_revision;
    ++_revision;
}

} // namespace nc
