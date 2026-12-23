#pragma once

#include "sdk/memory.hpp"
#include "sdk/unreal.hpp"
#include "utils/bytes.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

// The state of an engine, as far as a dump reads it, in memory that a test
// owns. It is laid out by the same offsets as the dump reads by, so it tells
// whether the dump follows them, and not whether they are those of a real
// engine.
namespace dumper::fake {
  using sdk::Address;

  // Writes a member of a structure of the world. The world is addressed as an
  // engine is, by numbers, so a number becomes a pointer here.
  template < utils::Plain Type, std::size_t Offset >
  auto put( Address structure, sdk::Field< Type, Offset > /*member*/,
            std::type_identity_t< Type > value ) -> void {
    // NOLINTNEXTLINE(performance-no-int-to-ptr)
    auto *const place = reinterpret_cast< std::byte * >( structure + Offset );

    std::ranges::copy( std::as_bytes( std::span { &value, 1 } ), place );
  }

  class World {
  public:
    static constexpr std::size_t names_size
      = sdk::unreal::name_pool::blocks + sizeof( Address );

    // The two globals of an engine: the head of the array of objects, and the
    // pool of names.
    using Objects = std::span< std::byte, sdk::unreal::object_array::extent >;
    using Names   = std::span< std::byte, names_size >;

    // The classes that every engine starts with, and the types that the check
    // of the layout asks for.
    struct Core {
      Address package       = 0;
      Address object        = 0;
      Address field         = 0;
      Address structure     = 0;
      Address type          = 0;
      Address script_struct = 0;
      Address function      = 0;
      Address enumeration   = 0;

      // The object that holds the default values of Object.
      Address default_object = 0;

      Address vector = 0;

      // The function ExecuteUbergraph of Object, and its parameter.
      Address event       = 0;
      Address entry_point = 0;

      // The enumeration EAxis.
      Address axis = 0;

      // The struct ARFilter, its list of names, and its flag, which has a byte
      // of its own.
      Address filter     = 0;
      Address list       = 0;
      Address whole_flag = 0;

      // The class Actor, the second flag of its bit field, and its properties
      // of an actor and of an enumeration.
      Address actor    = 0;
      Address bit_flag = 0;
      Address owner    = 0;
      Address method   = 0;
    };

    // How many objects a world starts with, and how many of them are classes.
    static constexpr std::size_t first_objects   = 17;
    static constexpr std::size_t first_classes   = 9;
    static constexpr std::size_t first_structs   = 2;
    static constexpr std::size_t first_functions = 1;
    static constexpr std::size_t first_enums     = 2;

    // What an object that describes a type takes: more than a dump reads of
    // any of them.
    static constexpr std::size_t type_size = 0x200;

    using Constant = std::pair< std::string_view, std::int64_t >;

    // `code` is an address in the code of the program, for the function of
    // the engine that has code there.
    World( Objects objects, Names names, Address code );

    [[nodiscard]] auto core( ) const -> Core const & {
      return core_;
    }

    auto name( std::string_view text ) -> sdk::unreal::Name;
    auto name( std::u16string_view text ) -> sdk::unreal::Name;

    // The name of an entry that says only how long its text is, at a place of
    // the block that the names of the world do not reach.
    [[nodiscard]] auto plant( std::uint16_t place, std::uint16_t length ) const
      -> sdk::unreal::Name;

    // An object of the class `type` with `size` bytes, all zero behind its
    // head.
    auto add_object( Address type, sdk::unreal::Name name, Address outer,
                     std::size_t size ) -> Address;

    // A slot of the array that names `object`, whatever is at that address.
    auto add_item( Address object ) -> void;

    auto add_package( std::string_view name ) -> Address;

    // A class, a struct, or a function, by the class `type`. `size` is what it
    // states about its instances.
    auto add_struct( Address type, std::string_view name, Address outer,
                     Address super, std::int32_t size ) -> Address;

    // A property that belongs to no struct: the element of a container.
    auto make_property( std::string_view type, std::string_view name,
                        std::int32_t offset, std::int32_t size ) -> Address;

    // A property behind those that the struct has.
    auto add_property( Address owner, std::string_view type,
                       std::string_view name, std::int32_t offset,
                       std::int32_t size ) -> Address;

    auto add_enum( std::string_view name, Address outer,
                   std::span< Constant const > constants ) -> Address;

    // Sets the flags of the item that names the object, as the engine does
    // when it gives an object up.
    auto mark( Address object, std::uint32_t flags ) const -> void;

  private:
    // The types that the check of the layout asks for.
    auto add_known( Address code ) -> void;
    auto add_filter( ) -> void;
    auto add_actor( ) -> void;

    auto allocate( std::size_t size ) -> Address;
    auto entry( std::span< std::byte const > text, bool wide )
      -> sdk::unreal::Name;
    auto property_class( std::string_view name ) -> Address;

    std::deque< std::vector< std::byte > >           memory_;
    Address                                          array_ = 0;
    Address                                          items_ = 0;
    std::int32_t                                     count_ = 0;
    Address                                          block_ = 0;
    std::uint32_t                                    used_  = 0;
    std::unordered_map< std::string, Address >       property_classes_;
    std::unordered_map< std::string, std::uint32_t > names_;
    Core                                             core_;
  };
} // namespace dumper::fake
