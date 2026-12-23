#include "core/dump.hpp"
#include "sdk/console.hpp"
#include "sdk/image.hpp"
#include "sdk/memory.hpp"
#include "sdk/unreal.hpp"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <optional>
#include <ostream>
#include <ranges>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>

namespace {
  namespace sdk     = dumper::sdk;
  namespace symbols = dumper::sdk::unreal::symbols;

  template < typename... Arguments >
  auto report( std::format_string< Arguments... > format,
               Arguments &&...arguments ) -> void {
    sdk::print( std::format(
      "dumper: {}\n",
      std::format( format, std::forward< Arguments >( arguments )... ) ) );
  }

  // Waits for the engine to say that its startup is over: only then are the
  // classes of the program all there. False when the flag cannot be read.
  auto wait_for( sdk::Address running ) -> bool {
    constexpr sdk::Field< std::uint8_t, 0 > flag;

    while ( true ) {
      auto const value = sdk::read( running, flag );

      if ( !value ) {
        return false;
      }

      if ( *value != 0 ) {
        return true;
      }

      std::this_thread::sleep_for( std::chrono::milliseconds { 100 } );
    }
  }

  // Writes beside the place and renames, so that the file is either whole or
  // not there. There is no path when the file could not be written.
  auto save( std::string_view text, std::string_view image )
    -> std::optional< std::filesystem::path > {
    std::error_code failure;

    auto const directory = std::filesystem::temp_directory_path( failure );

    if ( failure ) {
      return std::nullopt;
    }

    auto place   = directory / std::format( "dumper-{}.json", image );
    auto partial = place;

    partial += ".part";

    bool const written = static_cast< bool >(
      std::ofstream { partial, std::ios::binary | std::ios::trunc }
      << text << std::flush );

    if ( written ) {
      std::filesystem::rename( partial, place, failure );
    }

    if ( !written || failure ) {
      // What is left of the attempt is of no use to anyone.
      std::error_code ignored;

      std::filesystem::remove( partial, ignored );

      return std::nullopt;
    }

    return place;
  }

  using Clock = std::chrono::steady_clock;

  // Writes the types that the dumps have shown so far, and reports it with
  // what the dump that was started at `started` changed. False when the file
  // could not be written.
  auto write( dumper::Dump const &types, sdk::MainImage const &image,
              dumper::Change const &change, Clock::time_point started )
    -> bool {
    // A type that reads differently is rare, and each is worth a look. A
    // flood of them is not.
    constexpr std::size_t named = 8;
    auto const            place = save(
      dumper::to_json( types, { .name = image.name, .uuid = image.uuid } ),
      image.name );

    if ( !place ) {
      report( "the dump could not be written to the temporary directory" );

      return false;
    }

    report( "{} classes, {} structs, {} functions, and {} enums are in {}; {} "
            "of them are new and {} read differently, from {} objects, of "
            "which {} could not be read; it took {}",
            types.classes.size( ), types.structs.size( ),
            types.functions.size( ), types.enums.size( ), place->string( ),
            change.added, change.replaced.size( ), types.objects,
            types.unreadable,
            std::chrono::duration_cast< std::chrono::milliseconds >(
              Clock::now( ) - started ) );

    for ( auto const &path : change.replaced | std::views::take( named ) ) {
      report( "reads differently: {}", path );
    }

    if ( change.repeated > 0 ) {
      report( "{} types have the path of another type of the same dump; the "
              "first of a path is the one in the file",
              change.repeated );
    }

    return true;
  }

  // Dumps every ten seconds, keeps every type that a dump has shown, and
  // writes the file anew when a dump brought one that is new or has changed:
  // the engine goes on loading types long after its startup, and lets them go
  // again. Returns when the first dump finds another engine than the layout
  // describes, or when the file cannot be written.
  auto watch( dumper::Engine const &engine, sdk::MainImage const &image )
    -> void {
    constexpr std::chrono::seconds pause { 10 };

    dumper::Archive archive;
    bool            known   = false;
    bool            answers = true;

    while ( true ) {
      auto const started = Clock::now( );
      auto       read    = dumper::dump( engine );

      if ( !read && !known ) {
        report( "this is not the engine that the layout describes: {}",
                dumper::describe( read.error( ) ) );

        return;
      }

      // An engine that was read before is the one that the layout describes.
      // When it stops answering it is busy with itself, as it is when it shuts
      // down and gives all of its objects up.
      if ( !read && answers ) {
        report(
          "the engine cannot be read for now: {}; the file stays as it is",
          dumper::describe( read.error( ) ) );
      }

      answers = read.has_value( );
      known   = known || answers;

      if ( read ) {
        auto const change = archive.add( std::move( *read ) );

        if ( !dumper::is_empty( change )
             && !write( archive.types( ), image, change, started ) ) {
          return;
        }
      }

      std::this_thread::sleep_for( pause );
    }
  }

  auto run( ) -> void {
    static constexpr std::array wanted {
      symbols::objects,
      symbols::names,
      symbols::running,
    };

    auto const image = sdk::main_image( wanted );

    if ( !image ) {
      report( "the program has no symbol table to find the engine by" );

      return;
    }

    auto const objects = image->symbols.at( 0 );
    auto const names   = image->symbols.at( 1 );
    auto const running = image->symbols.at( 2 );

    if ( !objects || !names || !running ) {
      report( "{} does not define each of {}, {}, and {} once", image->name,
              symbols::objects, symbols::names, symbols::running );

      return;
    }

    report( "found the engine in {}; waiting for its startup", image->name );

    if ( !wait_for( *running ) ) {
      report( "{} cannot be read", symbols::running );

      return;
    }

    watch( { .objects = *objects, .names = *names, .slide = image->slide },
           *image );
  }

  // Nothing may unwind into the program that the library is in. What reports a
  // failure allocates nothing, because the failure may be a lack of memory.
  auto guarded( ) noexcept -> void {
    try {
      run( );
    } catch ( std::exception const &failure ) {
      sdk::print( "dumper: gave up: " );
      sdk::print( failure.what( ) );
      sdk::print( "\n" );
    } catch ( ... ) {
      sdk::print( "dumper: gave up\n" );
    }
  }

  // The entry of the library: the loader calls it as it maps the library. The
  // thread is on its own from then on. The process may end at any time, or
  // fork into one that has no such thread, so nothing waits for the thread at
  // the end, and nothing that it uses is destroyed there.
  [[gnu::constructor]] auto start( ) noexcept -> void {
    try {
      std::thread { guarded }.detach( );
    } catch ( ... ) {
      sdk::print( "dumper: no thread could be started\n" );
    }
  }
} // namespace
