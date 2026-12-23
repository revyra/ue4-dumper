#pragma once

#include <cstddef>
#include <cstdint>

namespace dumper {
  // What a dump that failed means for the dumps of its program.
  enum class Failure : std::uint8_t {
    // The first one behind a dump that was read, or the first of all: it is
    // worth a word.
    first,

    // One more of a row that has been spoken of.
    another,

    // No dump was ever read, and the row is long enough to say that none
    // will be.
    last,
  };

  // How the dumps of one program have gone so far. The engine runs while it is
  // read, so one dump that fails proves little: an engine that was read before
  // is busy with itself, as it is when it shuts down, and one that was never
  // read gets a few more tries before it is given up.
  class Session {
  public:
    constexpr auto succeeded( ) -> void {
      read_     = true;
      answers_  = true;
      failures_ = 0;
    }

    [[nodiscard]] constexpr auto failed( ) -> Failure {
      if ( !read_ && ++failures_ == decisive ) {
        return Failure::last;
      }

      bool const first = answers_;

      answers_ = false;

      return first ? Failure::first : Failure::another;
    }

    // Whether a dump was ever read.
    [[nodiscard]] constexpr auto has_read( ) const -> bool {
      return read_;
    }

  private:
    // So many failures in a row, with no dump before them, are the last.
    static constexpr std::size_t decisive = 3;

    bool        read_     = false;
    bool        answers_  = true;
    std::size_t failures_ = 0;
  };
} // namespace dumper
