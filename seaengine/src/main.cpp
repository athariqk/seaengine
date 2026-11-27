#define NC_LOG_CHANNEL_NAME "SEA"

#if defined( _WIN32 )
#include <windows.h>
#endif

#include <generated/misc/splash0.gen.h>

#include <ncore/application.h>
#include <ncore/utils/log.h>

// Global operator new/delete overrides for the SeaEngine executable.
// Must be included in exactly one translation unit in this module.
// memalloc/memfree resolve to DLL imports from ncore.dll, ensuring both
// modules share the same mimalloc heap.
#include <ncore/core/alloc_overrides.h>

#include "scenes/main_scene.h"
#include "version.h"

class SeaEngineApp : public nc::Application {
public:
    SeaEngineApp( const nc::AppDesc& p_desc ) : nc::Application( p_desc ) {}

    nc::Ptr<nc::IGameWorld> create_world() override
    {
        return std::make_unique<sea::MainScene>();
    }
};

constexpr const char* CONFIG_FILE = "settings.cfg";

void report_startup_failure( nc::Error p_error )
{
    auto reason = std::format( "{} ({})", nc::get_error_string( p_error ), nc::TypeDB::get_enum_name( &p_error ) );
    NC_LOG_ERROR( "Startup failed: {}", reason );
    nc::log::flush();

#if defined( _WIN32 )
    std::string text = std::format( "SeaEngine failed to start. See the logs for more details.\nError: {}", reason );
    MessageBoxA( nullptr, text.c_str(), "SeaEngine", MB_OK | MB_ICONERROR );
#endif
}

int main( int argc, char* argv[] )
{
    nc::CommandLineParser args;
    args.add_optional_bool( "editor", "Launch in editor/authoring mode (default: Explore Mode)", false );

    if (!args.parse( argc, argv )) {
        args.print_help( "SeaEngine" );
        // let the app run normally even if args are invalid.
    }

#if defined( DEBUG )
    args.set_bool( "editor", true );
#endif

    NC_LOG_INFO( "SeaEngine starting in {} mode", args.get_bool( "editor" ) ? "EDITOR" : "EXPLORE" );

    SeaEngineApp app(
        nc::AppDesc{
            .name = "SeaEngine",
            .version =
                nc::AppVersion{
                    .major      = SEAENGINE_VERSION_MAJOR,
                    .minor      = SEAENGINE_VERSION_MINOR,
                    .patch      = SEAENGINE_VERSION_PATCH,
                    .identifier = SEAENGINE_VERSION_IDENTIFIER
                },
            .config_file  = CONFIG_FILE,
            .cmdline_args = &args,
            .splash_bmp   = { reinterpret_cast<const std::byte*>( g_splash0_bmp_data ), g_splash0_bmp_size }
        }
    );

    if (auto e = app.init(); NC_FAILED( e )) {
        report_startup_failure( e );
        app.finish();
        return static_cast<int>( e );
    }
    app.run();
    app.finish();

    return static_cast<int>( nc::Error::OK );
}

#if defined( _WIN32 )
int WINAPI WinMain( HINSTANCE, HINSTANCE, LPSTR, int )
{
    return main( __argc, __argv );
}
#endif
