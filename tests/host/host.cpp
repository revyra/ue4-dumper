#include "fake/world.hpp"
#include "sdk/memory.hpp"
#include "sdk/unreal.hpp"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <thread>

// The globals that the library finds an engine by. Their names in the symbol
// table are those that the engine gives them, and the library looks them up
// there, so they are neither constant nor internal.
// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables,misc-use-internal-linkage)
[[gnu::used, gnu::visibility( "default" )]] constinit std::array<
  std::byte, dumper::sdk::unreal::object_array::extent >
  object_array asm( "_GUObjectArray" ) {};

[[gnu::used, gnu::visibility( "default" )]] constinit std::array<
  std::byte, dumper::fake::World::names_size >
  name_pool asm( "__ZL12NamePoolData" ) {};

[[gnu::used, gnu::visibility( "default" )]] constinit bool
  running asm( "_GIsRunning" ) = false;
// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables,misc-use-internal-linkage)

namespace {
  using std::chrono::milliseconds;
  using std::chrono::seconds;

  // Builds an engine, starts it, and waits for the library to leave its dump.
  auto run( ) -> int {
    auto const dump
      = std::filesystem::temp_directory_path( ) / "dumper-host.json";

    // A dump of an earlier run would end this one before the library wrote.
    std::filesystem::remove( dump );

    // The event of the engine has its code in the program, and this function
    // is in it.
    dumper::fake::World world {
      object_array,
      name_pool,
      reinterpret_cast< dumper::sdk::Address >( &run ),
    };

    constexpr std::array moods {
      dumper::fake::World::Constant {  "Calm", 0 },
      dumper::fake::World::Constant { "Angry", 1 },
    };

    auto const core    = world.core( );
    auto const package = world.add_package( "/Script/Host" );
    auto const hero
      = world.add_struct( core.type, "Hero", package, core.object, 0x40 );

    world.add_property( hero, "IntProperty", "Health", 0x30, 4 );
    world.add_struct( core.function, "Jump", hero, 0, 0 );
    world.add_enum( "Mood", package, moods );

    running = true;

    constexpr milliseconds step { 20 };

    for ( milliseconds waited { 0 }; waited < seconds { 30 }; waited += step ) {
      if ( std::filesystem::exists( dump ) ) {
        return EXIT_SUCCESS;
      }

      std::this_thread::sleep_for( step );
    }

    return EXIT_FAILURE;
  }
} // namespace

// A process with an engine in it, for the library to be loaded into.
auto main( ) -> int {
  try {
    return run( );
  } catch ( ... ) {
    return EXIT_FAILURE;
  }
}
