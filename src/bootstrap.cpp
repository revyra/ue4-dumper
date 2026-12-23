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

  // How many types of each kind a dump has.
  using Counts = std::array< std::size_t, 4 >;

  auto counts_of( dumper::Dump const &dump ) -> Counts {
    return {
      dump.classes.size( ),
      dump.structs.size( ),
      dump.functions.size( ),
      dump.enums.size( ),
    };
  }

  using Clock = std::chrono::steady_clock;

  // Writes a dump that was started at `started`, and reports it. False when
  // the file could not be written.
  auto write( dumper::Dump const &dump, sdk::MainImage const &image,
              Clock::time_point started ) -> bool {
    auto const place = save(
      dumper::to_json( dump, { .name = image.name, .uuid = image.uuid } ),
      image.name );

    if ( !place ) {
      report( "the dump could not be written to the temporary directory" );

      return false;
    }

    report( "{} classes, {} structs, {} functions, and {} enums of {} objects "
            "are in {}; {} objects could not be read; it took {}",
            dump.classes.size( ), dump.structs.size( ), dump.functions.size( ),
            dump.enums.size( ), dump.objects, place->string( ), dump.unreadable,
            std::chrono::duration_cast< std::chrono::milliseconds >(
              Clock::now( ) - started ) );

    return true;
  }

  // Dumps, and dumps again whenever the engine has other types than the file
  // says: the engine goes on loading them long after its startup. Returns when
  // the first dump finds another engine than the layout describes, or when the
  // file cannot be written.
  auto watch( dumper::Engine const &engine, sdk::MainImage const &image )
    -> void {
    constexpr std::chrono::seconds pause { 10 };

    std::optional< Counts > written;
    bool                    answers = true;

    while ( true ) {
      auto const started = Clock::now( );
      auto const read    = dumper::dump( engine );

      if ( !read && !written ) {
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

      if ( read && counts_of( *read ) != written ) {
        if ( !write( *read, image, started ) ) {
          return;
        }

        written = counts_of( *read );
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
