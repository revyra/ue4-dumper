#include <cerrno>
#include <cstddef>
#include <dumper/image.hpp>
#include <string_view>
#include <unistd.h>

namespace {
  // Writes to the descriptor itself: the buffers of stdio belong to the process
  // that loaded the library.
  auto print( std::string_view text ) noexcept -> void {
    while ( !text.empty( ) ) {
      auto const written = ::write( STDERR_FILENO, text.data( ), text.size( ) );

      if ( written > 0 ) {
        text.remove_prefix( static_cast< std::size_t >( written ) );

        continue;
      }

      if ( written == 0 || errno != EINTR ) {
        return;
      }
    }
  }

  // Runs when the loader maps the library into a process. Names the platform
  // that the library was built for, from its own headers.
  [[gnu::constructor]] auto bootstrap( ) noexcept -> void {
    auto const image = dumper::identify_self( );

    if ( !image ) {
      print( "dumper: the headers of the library are damaged\n" );

      return;
    }

    print( dumper::name( image->format ) );
    print( " " );
    print( dumper::name( image->machine ) );
    print( "\n" );
  }
} // namespace
