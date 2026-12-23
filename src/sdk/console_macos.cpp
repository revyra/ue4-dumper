#include "sdk/console.hpp"

#include <cerrno>
#include <cstddef>
#include <fcntl.h>
#include <string_view>
#include <unistd.h>

namespace dumper::sdk {
  namespace {
    // A pipe that nobody reads answers a write with a signal that ends the
    // process, and the program may not expect one. While this is alive the
    // write fails instead. The setting is of the open file, which the program
    // shares, so it is put back.
    class QuietPipe {
    public:
      QuietPipe( ) noexcept : changed_ { silence( ) } { }

      QuietPipe( QuietPipe const & )                      = delete;
      auto operator= ( QuietPipe const & ) -> QuietPipe & = delete;

      ~QuietPipe( ) {
        if ( changed_ ) {
          // Nobody is left to tell when this fails.
          static_cast< void >( ::fcntl( STDERR_FILENO, F_SETNOSIGPIPE, 0 ) );
        }
      }

    private:
      // Whether the setting was off and is on now.
      static auto silence( ) noexcept -> bool {
        return ::fcntl( STDERR_FILENO, F_GETNOSIGPIPE ) == 0
            && ::fcntl( STDERR_FILENO, F_SETNOSIGPIPE, 1 ) == 0;
      }

      bool changed_;
    };
  } // namespace

  auto print( std::string_view text ) noexcept -> void {
    QuietPipe const quiet;

    while ( !text.empty( ) ) {
      auto const written = ::write( STDERR_FILENO, text.data( ), text.size( ) );

      if ( written > 0 ) {
        text.remove_prefix( static_cast< std::size_t >( written ) );

        continue;
      }

      // Nobody is left to tell that the descriptor is gone.
      if ( written == 0 || errno != EINTR ) {
        return;
      }
    }
  }
} // namespace dumper::sdk
