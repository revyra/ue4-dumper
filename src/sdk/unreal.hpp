#pragma once

#include "sdk/memory.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

// Unreal Engine 4.26 as one build has it: the members that the project reads,
// each named after its role and placed where the code of that build keeps it.
// The offsets were read from the functions named beside them in the executable
// Client-Mac-Shipping for arm64 with the UUID
// DA19F956-AD85-321F-A82C-B97D9611E79E. That build keeps the case of a name,
// which makes a name twelve bytes and moves every member behind one. Another
// build needs its own reading: core checks these against the objects that it
// finds and refuses a process that they do not describe.
namespace dumper::sdk::unreal {
  // The names of the symbol table that lead to the state of the engine.
  namespace symbols {
    inline constexpr std::string_view objects = "_GUObjectArray";
    inline constexpr std::string_view names   = "__ZL12NamePoolData";

    // A byte that the engine sets once its startup is over.
    inline constexpr std::string_view running = "_GIsRunning";
  } // namespace symbols

  // FName.
  struct Name {
    std::uint32_t comparison;
    std::uint32_t display;

    // One more than the number that follows the text, and zero for none.
    std::uint32_t number;

    friend auto operator== ( Name const &, Name const & ) -> bool = default;
  };

  // A structure has a `size` when the engine states one and the project holds
  // it to that. It has an `extent` when the project reads only so much of it:
  // the structure is larger.
  //
  // FNamePool, by FName::GetEntry and FNameEntryAllocator::ReserveBlocks: a
  // table of blocks, and in a block the entries. The upper half of an id is the
  // block and the lower half the place in it, counted in strides.
  namespace name_pool {
    // The last block that the pool has allocated. An id of a later one is no
    // id.
    inline constexpr Field< std::uint32_t, 0xC8 > current_block;

    inline constexpr std::size_t blocks = 0xD0;
    inline constexpr std::size_t stride = 4;
    inline constexpr unsigned    shift  = 16;

    inline constexpr std::size_t longest = 1024;

    // FNameEntry, by FNameEntry::GetPlainNameString. The lowest bit of the
    // header says that the text is UTF-16, and the others are its length.
    namespace entry {
      inline constexpr std::size_t               text = 6;
      inline constexpr Field< std::uint16_t, 4 > header;
      inline constexpr std::uint16_t             wide = 1;
    } // namespace entry
  } // namespace name_pool

  // FUObjectArray, by FUObjectArray::AllocateUObjectIndex: a table of chunks.
  namespace object_array {
    inline constexpr std::size_t extent = 0x30;

    inline constexpr Field< Address, 0x10 >      chunks;
    inline constexpr Field< std::int32_t, 0x20 > capacity;
    inline constexpr Field< std::int32_t, 0x24 > count;

    inline constexpr std::size_t chunk_length = 0x1'0000;

    // FUObjectItem, by UObject::ProcessEvent and GatherUnreachableObjects.
    namespace item {
      inline constexpr std::size_t size = 0x18;

      inline constexpr Field< Address, 0x00 >       object;
      inline constexpr Field< std::uint32_t, 0x08 > flags;

      // The collector has not found a reference to the object. It marks every
      // object so before it looks for references, so while it runs the mark
      // is on objects that will live as well as on those that will not.
      inline constexpr std::uint32_t unreachable = 1U << 28U;

      // The object is on its way out, and the engine no longer calls it.
      inline constexpr std::uint32_t pending_kill = 1U << 29U;
    } // namespace item
  } // namespace object_array

  // UObjectBase, by its constructor.
  namespace object {
    inline constexpr std::size_t size = 0x30;

    inline constexpr Field< std::uint32_t, 0x08 > flags;

    // The number of the item of the array that names the object.
    inline constexpr Field< std::int32_t, 0x0C > index;

    // The object holds the default values of its class, by
    // UClass::CreateDefaultObject, which allocates it with the flags 0x31. The
    // bit among them is the one of the engine as it is published.
    inline constexpr std::uint32_t class_default = 0x10;

    inline constexpr Field< Address, 0x10 > type;
    inline constexpr Field< Name, 0x18 >    name;
    inline constexpr Field< Address, 0x28 > outer;
  } // namespace object

  // UField. No function shows `next`: it is the one pointer between the end of
  // an object and the first member of a structure.
  namespace field {
    inline constexpr std::size_t size = 0x38;

    inline constexpr Field< Address, 0x30 > next;
  } // namespace field

  // UStruct, by its constructor, GetInheritanceSuper, and AddCppProperty.
  namespace structure {
    inline constexpr std::size_t size = 0xB8;

    inline constexpr Field< Address, 0x48 >      super;
    inline constexpr Field< Address, 0x50 >      children;
    inline constexpr Field< Address, 0x58 >      properties;
    inline constexpr Field< std::int32_t, 0x60 > properties_size;
    inline constexpr Field< std::int32_t, 0x64 > alignment;
  } // namespace structure

  // UFunction, by its constructor, Link, and Invoke.
  namespace function {
    inline constexpr std::size_t size = 0xE8;

    inline constexpr Field< std::uint32_t, 0xB8 > flags;
    inline constexpr Field< std::uint16_t, 0xBE > parameters_size;
    inline constexpr Field< Address, 0xE0 >       native;
  } // namespace function

  // UEnum, by GetNameByIndex and IsValidEnumValue.
  namespace enumeration {
    inline constexpr std::size_t extent = 0x58;

    inline constexpr Field< Address, 0x48 >      constants;
    inline constexpr Field< std::int32_t, 0x50 > count;

    namespace constant {
      inline constexpr std::size_t size = 0x18;

      inline constexpr Field< Name, 0x00 >         name;
      inline constexpr Field< std::int64_t, 0x10 > value;
    } // namespace constant
  } // namespace enumeration

  // FFieldClass, by its constructor.
  namespace property_class {
    inline constexpr Field< Name, 0x00 > name;
  } // namespace property_class

  // FField and FProperty, by their constructors.
  namespace property {
    inline constexpr std::size_t size = 0x80;

    inline constexpr Field< Address, 0x08 >       type;
    inline constexpr Field< Address, 0x20 >       next;
    inline constexpr Field< Name, 0x28 >          name;
    inline constexpr Field< std::int32_t, 0x38 >  count;
    inline constexpr Field< std::int32_t, 0x3C >  element_size;
    inline constexpr Field< std::uint64_t, 0x40 > flags;
    inline constexpr Field< std::int32_t, 0x4C >  offset;

    // What a class of properties keeps behind the members of FProperty, by
    // SameType, AddCppProperty, and SetBoolSize of each class. The offsets
    // count from the end of FProperty.
    namespace tail {
      inline constexpr std::size_t extent = 0x10;

      // The class, the struct, the enumeration of a byte, the function of a
      // delegate, the element of a container, the key of a map, or the
      // property under an enumeration.
      inline constexpr Field< Address, 0x00 > first;

      // The class of a class, the value of a map, or the enumeration of an
      // enumeration property.
      inline constexpr Field< Address, 0x08 > second;

      // A flag: the byte that holds it, counted from the offset of the
      // property, its bits in that byte, and the bits of that byte that are
      // flags at all. A flag that has its byte to itself has them all there,
      // and one in a bit field only its own.
      inline constexpr Field< std::uint8_t, 0x01 > byte_offset;
      inline constexpr Field< std::uint8_t, 0x02 > byte_mask;
      inline constexpr Field< std::uint8_t, 0x03 > field_mask;

      inline constexpr std::uint8_t whole_byte = 0xFF;
    } // namespace tail
  } // namespace property
} // namespace dumper::sdk::unreal
