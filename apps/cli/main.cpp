#include <cstdio>
#include <cstdlib>
#include <dumper/image.hpp>
#include <string_view>

namespace {
  // std::println throws, and it brings half a megabyte of runtime along.
  auto print( std::FILE *stream, std::string_view text ) -> bool {
    return std::fwrite( text.data( ), sizeof( char ), text.size( ), stream )
        == text.size( );
  }
} // namespace

// Names the platform that the program was built for, from its own headers.
auto main( ) -> int {
  auto const image = dumper::identify_self( );

  if ( !image ) {
    print( stderr, "dumper: the headers of the program are damaged\n" );

    return EXIT_FAILURE;
  }

  bool const printed = print( stdout, dumper::name( image->format ) )
                    && print( stdout, " " )
                    && print( stdout, dumper::name( image->machine ) )
                    && print( stdout, "\n" ) && std::fflush( stdout ) == 0;

  return printed ? EXIT_SUCCESS : EXIT_FAILURE;
}
