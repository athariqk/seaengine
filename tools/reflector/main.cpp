// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: tools/reflector/main.cpp - the main entry point for ncore reflector CLI tool

#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include "ast_visitor.h"
#include "code_generator.h"

#include <clang/Tooling/CommonOptionsParser.h>
#include <clang/Tooling/CompilationDatabase.h>
#include <clang/Tooling/JSONCompilationDatabase.h>
#include <clang/Tooling/Tooling.h>
#include <llvm/Support/CommandLine.h>
#include <llvm/Support/raw_ostream.h>

namespace fs = std::filesystem;

static llvm::cl::OptionCategory ReflectionGenCategory( "ncore-reflector options" );

static llvm::cl::opt<std::string> OutputDir(
    "output-dir", llvm::cl::desc( "Directory where generated reflection files are written" ),
    llvm::cl::init( "generated" ), llvm::cl::cat( ReflectionGenCategory )
);

static llvm::cl::opt<std::string> ImplFileName(
    "impl-file",
    llvm::cl::desc(
        "Name of the single implementation .cpp that includes all "
        "generated headers (written into --output-dir)"
    ),
    llvm::cl::init( "reflection_impl.cpp" ), llvm::cl::cat( ReflectionGenCategory )
);

static llvm::cl::opt<std::string> SingleHeader(
    "single-header", llvm::cl::desc( "Process only this one header; skip reflection_impl.cpp generation" ),
    llvm::cl::init( "" ), llvm::cl::cat( ReflectionGenCategory )
);

static llvm::cl::opt<std::string> SingleOutput(
    "output", llvm::cl::desc( "Exact output file path (used with --single-header)" ), llvm::cl::init( "" ),
    llvm::cl::cat( ReflectionGenCategory )
);

static llvm::cl::opt<bool> DumpFlags(
    "dump-flags",
    llvm::cl::desc( "Write the header parse flags taken from --compile-commands to --flags-file, then exit" ),
    llvm::cl::init( false ), llvm::cl::cat( ReflectionGenCategory )
);

static llvm::cl::opt<std::string> CompileCommands(
    "compile-commands", llvm::cl::desc( "compile_commands.json to take header parse flags from (--dump-flags)" ),
    llvm::cl::init( "" ), llvm::cl::cat( ReflectionGenCategory )
);

static llvm::cl::opt<std::string> FlagsFrom(
    "flags-from", llvm::cl::desc( "Regex selecting which compile_commands entry to take flags from" ),
    llvm::cl::init( "ncore/src/" ), llvm::cl::cat( ReflectionGenCategory )
);

static llvm::cl::opt<std::string> FlagsFile(
    "flags-file", llvm::cl::desc( "Header parse flags file: written by --dump-flags, read by --single-header" ),
    llvm::cl::init( "" ), llvm::cl::cat( ReflectionGenCategory )
);

// NOTE: Do NOT register a cl::opt named "p" — CommonOptionsParser already owns it.
// In single-header mode we extract -p ourselves from argv.

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

static constexpr const char* kTool = "ncore-reflector";

// "ncore-reflector : <msg>"
static llvm::raw_ostream& info()
{
    auto& os = llvm::outs() << kTool << " : ";
    os.flush();
    return os;
}

// MSBuild canonical: "origin : severity CODE: message" (shows in VS Error List)
static void diag(
    llvm::raw_ostream& os, const std::string& origin, llvm::StringRef severity, llvm::StringRef code,
    llvm::StringRef msg
)
{
    os << origin << " : " << severity << ' ' << code << ": " << msg << '\n';
    os.flush();
}

static std::string file_origin( const std::string& path )
{
    return fs::path( path ).generic_string() + "(1)";
}

std::string compute_output_path( const std::string& input, const std::string& output_dir )
{
    fs::path input_path = fs::absolute( input );
    fs::path base       = fs::current_path();

    std::error_code ec;
    fs::path rel = fs::relative( input_path, base, ec );

    fs::path sub_dir;
    if (!ec && !rel.empty() && rel.begin()->string() != "..")
        sub_dir = rel.parent_path();

    std::string filename = input_path.stem().string() + ".gen.h";
    return ( fs::path( output_dir ) / sub_dir / filename ).lexically_normal().string();
}

constexpr size_t fnv1a( const char* s, size_t n ) noexcept
{
    size_t h = 14695981039346656037ULL;
    for (size_t i = 0; i < n; ++i)
        h = ( h ^ static_cast<uint8_t>( s[i] ) ) * 1099511628211ULL;
    return h ? h : 1;
}

std::string make_guard_macro( const std::string& out_path )
{
    namespace fs = std::filesystem;
    fs::path p( out_path );

    std::string filename = p.filename().string();

    size_t path_hash = fnv1a( out_path.data(), out_path.size() );

    std::string guard;
    for (unsigned char c : filename) {
        if (std::isalnum( c )) {
            guard += static_cast<char>( std::toupper( c ) );
        } else {
            guard += '_';
        }
    }

    std::ostringstream oss;
    oss << "_" << std::hex << std::uppercase << ( path_hash & 0xFFFFFFFF );
    guard += oss.str();

    return guard;
}

std::string relative_to_output_dir( const std::string& out_path, const std::string& output_dir )
{
    std::error_code ec;
    fs::path rel = fs::relative( fs::path( out_path ), fs::path( output_dir ), ec );
    if (ec || rel.empty())
        return fs::path( out_path ).filename().string();
    return rel.generic_string(); // forward slashes for #include
}

bool has_arg_prefix( int argc, const char** argv, llvm::StringRef prefix )
{
    for (int i = 1; i < argc; ++i) {
        llvm::StringRef arg( argv[i] );
        if (arg.starts_with( prefix ) || arg == prefix.drop_back()) // e.g. "--single-header=" or "--single-header"
            return true;
        // exact match for forms without '='
        if (arg == prefix.rtrim( '=' ))
            return true;
    }
    return false;
}

// Extract value of -p / -p=... without registering a second cl::opt named "p".
std::string extract_compile_db_path( int argc, const char** argv )
{
    for (int i = 1; i < argc; ++i) {
        llvm::StringRef arg( argv[i] );
        if (arg.starts_with( "-p=" ))
            return arg.drop_front( 3 ).str();
        if (arg == "-p" && i + 1 < argc)
            return argv[++i];
    }
    return {};
}

std::unique_ptr<clang::tooling::CompilationDatabase>
load_compilation_database( const std::string& path, std::string& err_msg )
{
    if (path.empty())
        return nullptr;

    // Accept either a directory containing compile_commands.json or the file itself.
    fs::path p( path );
    if (fs::is_regular_file( p ) && p.filename() == "compile_commands.json")
        p = p.parent_path();

    return clang::tooling::CompilationDatabase::autoDetectFromDirectory( p.string(), err_msg );
}

bool write_file( const std::string& path, const std::string& content )
{
    std::error_code ec;
    fs::create_directories( fs::path( path ).parent_path(), ec );
    if (ec) {
        diag( llvm::errs(), file_origin( path ), "error", "REFL0002", "cannot create directory: " + ec.message() );
        return false;
    }

    std::ofstream file( path, std::ios::binary );
    if (!file) {
        diag( llvm::errs(), file_origin( path ), "error", "REFL0002", "cannot open file for writing" );
        return false;
    }
    file << content;
    if (!file) {
        diag( llvm::errs(), file_origin( path ), "error", "REFL0002", "failed writing file" );
        return false;
    }
    return true;
}

// Leaves the file (and its mtime) alone when the content is identical, so dependents stay up to date.
static bool write_file_if_changed( const std::string& path, const std::string& content )
{
    if (std::ifstream in( path, std::ios::binary ); in) {
        std::ostringstream existing;
        existing << in.rdbuf();
        if (existing.str() == content)
            return true;
    }
    return write_file( path, content );
}

// Always produce a .gen.h so CMake's OUTPUT is satisfied, even with zero records.
std::string generate_empty_reflection_header( const std::string& source, const std::string& guard )
{
    return "// <auto-generated>\n"
           "\n"
           "#ifndef " +
           guard +
           "\n"
           "#define " +
           guard +
           "\n\n"
           "// no content\n\n"
           "#endif // " +
           guard + "\n";
}

static void force_unbuffered_streams()
{
    llvm::outs().SetUnbuffered();
    llvm::errs().SetUnbuffered();
    setvbuf( stdout, nullptr, _IONBF, 0 );
    setvbuf( stderr, nullptr, _IONBF, 0 );
}

// ---------------------------------------------------------------------------
// Header parse flags
//
// Headers are parsed in isolation with the flags of one representative translation unit.
// --dump-flags extracts those flags once into a small file; --single-header then reads that file
// instead of the (much larger, much more volatile) compile_commands.json.
// ---------------------------------------------------------------------------

struct HeaderFlags {
    std::string directory;
    std::vector<std::string> args; // args[0] is the original compiler: it also selects the cl vs gnu driver mode
};

static bool drop_arg( llvm::StringRef a )
{
    static const char* prefixes[] = { "/Yu",
                                      "/Yc",
                                      "/Fp",
                                      "/FI",
                                      "/Fo",
                                      "/Fd",
                                      "-Werror",
                                      "-fcolor",
                                      "-fsanitize",
                                      "/fsanitize",
                                      "-fdiagnostics-absolute" };
    for (const char* prefix : prefixes) {
        if (a.starts_with( prefix ))
            return true;
    }
    return a == "-c" || a == "-nologo" || a == "/WX";
}

static bool same_file( const std::string& dir, const std::string& a, const std::string& b )
{
    if (a.empty() || a.front() == '-')
        return false; // an option, not a path
    std::error_code ec;
    const fs::path base( dir );
    return fs::equivalent( base / a, base / b, ec ); // base / absolute == absolute
}

// Takes the flags of the first compile_commands entry whose file matches `flags_from`.
static bool
load_header_flags( const std::string& db_path, const std::string& flags_from, HeaderFlags& out, std::string& err )
{
    // GNU tokenizing would eat Windows path separators, so pick the syntax by platform.
#if defined( _WIN32 )
    constexpr auto syntax = clang::tooling::JSONCommandLineSyntax::Windows;
#else
    constexpr auto syntax = clang::tooling::JSONCommandLineSyntax::Gnu;
#endif
    auto db = clang::tooling::JSONCompilationDatabase::loadFromFile( db_path, err, syntax );
    if (!db)
        return false;

    std::regex pattern;
    try {
        pattern = std::regex( flags_from );
    } catch (const std::regex_error& e) {
        err = std::string( "invalid --flags-from regex: " ) + e.what();
        return false;
    }

    for (const auto& cmd : db->getAllCompileCommands()) {
        if (cmd.CommandLine.empty() || !std::regex_search( fs::path( cmd.Filename ).generic_string(), pattern ))
            continue;

        out.directory = cmd.Directory;
        out.args.push_back( cmd.CommandLine.front() );
        for (size_t i = 1; i < cmd.CommandLine.size(); ++i) {
            const std::string& arg = cmd.CommandLine[i];
            if (arg == "--")
                break;
            // Also drop the stolen entry's own .cpp: only the header should be parsed.
            if (drop_arg( arg ) || same_file( cmd.Directory, arg, cmd.Filename ))
                continue;
            out.args.push_back( arg );
        }

        // Keep clang quiet when a header is the main file.
        for (const char* flag :
             { "-w", "-Wno-pragma-once-outside-header", "-Wno-unused-macros", "-Wno-unused-const-variable",
               "-Wno-exit-time-destructors" })
            out.args.push_back( flag );
        return true;
    }

    err = "no entries matching '" + flags_from + "' in " + db_path;
    return false;
}

// One directory line, then one argument per line. No quoting, so every argument round-trips as is.
static bool read_flags_file( const std::string& path, HeaderFlags& out )
{
    std::ifstream in( path, std::ios::binary );
    if (!in || !std::getline( in, out.directory ))
        return false;
    for (std::string line; std::getline( in, line );) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (!line.empty())
            out.args.push_back( line );
    }
    return !out.args.empty();
}

// The same flags for every header.
class HeaderCompilationDatabase final : public clang::tooling::CompilationDatabase {
public:
    explicit HeaderCompilationDatabase( HeaderFlags flags ) : _flags( std::move( flags ) ) {}

    std::vector<clang::tooling::CompileCommand> getCompileCommands( llvm::StringRef file ) const override
    {
        std::vector<std::string> command = _flags.args;
        command.push_back( file.str() );
        return { clang::tooling::CompileCommand( _flags.directory, file, std::move( command ), "" ) };
    }

private:
    HeaderFlags _flags;
};

static int run_dump_flags()
{
    if (CompileCommands.empty() || FlagsFile.empty()) {
        diag( llvm::errs(), kTool, "error", "REFL0005", "--dump-flags requires --compile-commands and --flags-file" );
        return 1;
    }

    HeaderFlags flags;
    std::string err;
    if (!load_header_flags( CompileCommands, FlagsFrom, flags, err )) {
        diag( llvm::errs(), kTool, "error", "REFL0006", err );
        return 1;
    }

    std::string text = flags.directory + '\n';
    for (const std::string& arg : flags.args)
        text += arg + '\n';
    if (!write_file_if_changed( FlagsFile, text ))
        return 1;

    info() << "parse flags: " << flags.args.size() << " args\n";
    return 0;
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------

int main( int argc, const char** argv )
{
    force_unbuffered_streams();

    if (has_arg_prefix( argc, argv, "--dump-flags=" )) {
        llvm::cl::ParseCommandLineOptions( argc, argv, "ncore-reflector: C++ header reflection code generator\n" );
        return run_dump_flags();
    }

    const bool single_header_mode = has_arg_prefix( argc, argv, "--single-header=" );

    std::unique_ptr<clang::tooling::CompilationDatabase> compilations;
    std::unique_ptr<clang::tooling::CommonOptionsParser> options_parser;
    std::vector<std::string> sources;

    if (single_header_mode) {
        // Extract -p BEFORE filtering/parsing, from the untouched argv.
        std::string db_path = extract_compile_db_path( argc, argv );

        // Build a filtered argv with -p / -p=... removed, since no cl::opt
        // named "p" exists in this branch (CommonOptionsParser isn't built).
        std::vector<const char*> filtered_argv;
        filtered_argv.reserve( static_cast<size_t>( argc ) );
        for (int i = 0; i < argc; ++i) {
            llvm::StringRef arg( argv[i] );
            if (arg == "-p") {
                ++i; // also skip the separate value token, e.g. `-p "path"`
                continue;
            }
            if (arg.starts_with( "-p=" ))
                continue;
            filtered_argv.push_back( argv[i] );
        }
        int filtered_argc = static_cast<int>( filtered_argv.size() );

        llvm::cl::ParseCommandLineOptions(
            filtered_argc, filtered_argv.data(), "ncore-reflector: C++ header reflection code generator\n"
        );

        if (SingleHeader.empty()) {
            diag( llvm::errs(), kTool, "error", "REFL0003", "--single-header requires a header path" );
            return 1;
        }
        sources.push_back( SingleHeader.getValue() );

        if (!FlagsFile.empty()) {
            HeaderFlags flags;
            if (!read_flags_file( FlagsFile, flags )) {
                diag(
                    llvm::errs(), kTool, "error", "REFL0007",
                    "cannot read parse flags from '" + FlagsFile.getValue() + "'"
                );
                return 1;
            }
            compilations = std::make_unique<HeaderCompilationDatabase>( std::move( flags ) );
        } else {
            std::string err_msg;
            compilations = load_compilation_database( db_path, err_msg );
            if (!compilations) {
                if (!db_path.empty()) {
                    diag(
                        llvm::errs(), kTool, "warning", "REFL0004",
                        "could not load compilation database from '" + db_path + "': " + err_msg +
                            " (using empty compilation database)"
                    );
                }
                compilations =
                    std::make_unique<clang::tooling::FixedCompilationDatabase>( ".", std::vector<std::string>{} );
            }
        }
    } else {
        auto expected = clang::tooling::CommonOptionsParser::create( argc, argv, ReflectionGenCategory );
        if (!expected) {
            llvm::errs() << expected.takeError();
            return 1;
        }
        options_parser = std::make_unique<clang::tooling::CommonOptionsParser>( std::move( *expected ) );
        sources        = options_parser->getSourcePathList();
        // compilations live inside options_parser
    }

    const clang::tooling::CompilationDatabase& db = options_parser ? options_parser->getCompilations() : *compilations;

    std::vector<std::string> relative_includes;
    int exit_code = 0;

    const size_t total = sources.size();
    size_t index       = 0;

    for (const auto& source : sources) {
        ++index;

        const std::string out_path =
            !SingleOutput.empty() ? SingleOutput.getValue() : compute_output_path( source, OutputDir );

        ReflectionResult result;
        ReflectionStats stats;

        clang::tooling::ClangTool tool( db, { source } );
        auto factory = create_reflection_action_factory( result, stats );
        if (tool.run( factory.get() ) != 0) {
            diag( llvm::errs(), file_origin( source ), "warning", "REFL0001", "parse errors, emitting stub" );
            // Still emit a stub so the OUTPUT file exists for CMake.
        }

        std::string content;
        std::string note;
        if (result.records.empty()) {
            content = generate_empty_reflection_header( source, make_guard_macro( out_path ) );
            note    = "no reflectables";
        } else {
            content        = generate_reflection_header( result, source, make_guard_macro( out_path ) );
            const size_t n = result.records.size();
            note           = std::to_string( n ) + ( n == 1 ? " class" : " classes" );
        }

        if (!write_file( out_path, content )) {
            exit_code = 1;
            continue;
        }

        const std::string rel = relative_to_output_dir( out_path, OutputDir );
        relative_includes.push_back( rel );

        const std::string shown = single_header_mode ? fs::path( source ).filename().string() : rel;

        auto& os = info();
        if (!single_header_mode)
            os << '[' << index << '/' << total << "] ";
        os << shown << " (" << note << ")\n";
    }

    // Batch mode only: rewrite the aggregate implementation unit.
    if (!single_header_mode) {
        const fs::path impl_path = ( fs::path( OutputDir.getValue() ) / ImplFileName.getValue() ).lexically_normal();

        const std::string impl_content = generate_reflection_impl( relative_includes );
        if (!write_file( impl_path.string(), impl_content ))
            return 1;

        info() << "implementation unit: " << impl_path.filename().string() << " (" << relative_includes.size()
               << " headers)\n";
    }

    return exit_code;
}
