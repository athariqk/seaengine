#include <ncore/runtime/components.h>
#include <ncore/runtime/register_base_types.h>
#include <ncore/services/io/text_serialization.h>
#include <ncore/structs/color.h>
#include <ncore/types/typedb.h>

#include <catch2/catch_all.hpp>

namespace {

void ensure_type_db()
{
    static const bool initialized = []() {
        nc::register_base_types();
        nc::TypeDB::get()->initialize();
        return true;
    }();
    ( void ) initialized;
}

} // namespace

TEST_CASE( "text serialization: primitives round-trip", "[text]" )
{
    ensure_type_db();

    const nc::Color input( 1, 2, 3, 4 );
    nc::String text;

    REQUIRE( nc::serial::serialize_text( nc::TypeDB::get()->get_record<nc::Color>(), &input, text ) == nc::Error::OK );
    REQUIRE( text.find( "\"$type\"" ) != nc::String::npos );

    nc::Color output;
    REQUIRE( nc::serial::deserialize_text( text, nc::TypeDB::get()->get_record<nc::Color>(), &output ) == nc::Error::OK );
    REQUIRE( output == input );
}

TEST_CASE( "text serialization: nested records", "[text]" )
{
    ensure_type_db();

    nc::Transform3DComponent input;
    input.translation = nc::Vec3f( 1.0f, 2.0f, 3.0f );
    input.scale       = nc::Vec3f( 4.0f, 5.0f, 6.0f );

    nc::String text;
    REQUIRE( nc::serial::serialize_text( nc::Transform3DComponent::static_info(), &input, text ) == nc::Error::OK );

    nc::Transform3DComponent output;
    REQUIRE( nc::serial::deserialize_text( text, nc::Transform3DComponent::static_info(), &output ) == nc::Error::OK );

    REQUIRE( output.translation.x == input.translation.x );
    REQUIRE( output.translation.y == input.translation.y );
    REQUIRE( output.translation.z == input.translation.z );
    REQUIRE( output.scale.x == input.scale.x );
    REQUIRE( output.scale.y == input.scale.y );
    REQUIRE( output.scale.z == input.scale.z );
}

TEST_CASE( "text serialization: missing and unknown members", "[text]" )
{
    ensure_type_db();

    nc::Color output( 9, 9, 9, 9 );
    REQUIRE(
        nc::serial::deserialize_text( "{\"r\": 7}", nc::TypeDB::get()->get_record<nc::Color>(), &output ) == nc::Error::OK
    );
    REQUIRE( output.r == 7 );
    REQUIRE( output.g == 9 );
    REQUIRE( output.b == 9 );
    REQUIRE( output.a == 9 );

    nc::Color unknown;
    REQUIRE(
        nc::serial::deserialize_text(
            "{\"r\": 1, \"not_a_field\": 2}", nc::TypeDB::get()->get_record<nc::Color>(), &unknown
        ) == nc::Error::OK
    );
    REQUIRE( unknown.r == 1 );
}

TEST_CASE( "text serialization: invalid input", "[text]" )
{
    ensure_type_db();

    nc::Color output;
    REQUIRE(
        nc::serial::deserialize_text( "{\"r\": \"red\"}", nc::TypeDB::get()->get_record<nc::Color>(), &output ) ==
        nc::Error::ERR_INVALID_PARAMETER
    );

    REQUIRE(
        nc::serial::deserialize_text(
            "{\"$type\": \"Other\", \"r\": 1}", nc::TypeDB::get()->get_record<nc::Color>(), &output
        ) == nc::Error::ERR_INVALID_PARAMETER
    );

    REQUIRE(
        nc::serial::deserialize_text( "not json", nc::TypeDB::get()->get_record<nc::Color>(), &output ) ==
        nc::Error::ERR_INVALID_PARAMETER
    );
}
