#pragma once

#include "sdk/memory.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

// Unreal Engine 4.26 as one build has it: the members that the project reads,
// each named after its role and placed where the code of that build keeps it.
//
// The build is the executable Client-Mac-Shipping for arm64 with the UUID
// below and the SHA-256
// 6953f24842a0d5112737121cbcff3ecd55e63a9550ba2dd72c5b986bb6f533a3. It keeps
// the case of a name, which makes a name twelve bytes and moves every member
// behind one, so the offsets of the engine as it is published do not hold.
//
// Each member names the function whose code shows it there, and the symbol
// table of the build has every one of them. A value that no code of the build
// shows is marked as one of the published engine. Another build needs its own
// reading: core checks the layout against types that every program has and
// refuses a process that it does not describe.
namespace dumper::sdk::unreal {
  // The UUID of the build that the layout was read from.
  inline constexpr std::string_view build
    = "DA19F956-AD85-321F-A82C-B97D9611E79E";

  // The names of the symbol table that lead to the state of the engine.
  namespace symbols {
    inline constexpr std::string_view objects = "_GUObjectArray";
    inline constexpr std::string_view names   = "__ZL12NamePoolData";

    // A byte that the engine sets once its startup is over.
    inline constexpr std::string_view running = "_GIsRunning";
  } // namespace symbols

  // FName. UObjectBase::AddObject stores eight bytes of it and then four.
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
  // FNamePool: a table of blocks, and in a block the entries. The upper half
  // of an id is the block and the lower half the place in it, counted in
  // strides.
  namespace name_pool {
    // The last block that the pool has allocated. An id of a later one is no
    // id. FNameEntryAllocator::ReserveBlocks compares it with the block that
    // it is asked for.
    inline constexpr Field< std::uint32_t, 0xC8 > current_block;

    // FName::GetEntry: the block at eight times the upper half behind
    // `blocks`, and in it the entry at four times the lower half.
    inline constexpr std::size_t blocks = 0xD0;
    inline constexpr std::size_t stride = 4;
    inline constexpr unsigned    shift  = 16;

    // What the places of one block span. FNameEntryAllocator::ReserveBlocks
    // allocates as much for a block.
    inline constexpr std::size_t block_size = stride << shift;

    // The longest text of a name, of the published engine.
    inline constexpr std::size_t longest = 1024;

    // FNameEntry, by FNameEntry::GetPlainNameString. The lowest bit of the
    // header says that the text is UTF-16, and the others are its length.
    namespace entry {
      inline constexpr std::size_t               text = 6;
      inline constexpr Field< std::uint16_t, 4 > header;
      inline constexpr std::uint16_t             wide = 1;

      // The length of the text is what the header has above this many bits.
      inline constexpr unsigned length_shift = 1;

      static_assert( wide < ( 1U << length_shift ) );
      static_assert( are_apart( 0, text, header ) );
    } // namespace entry

    static_assert( are_apart( 0, blocks, current_block ) );
  } // namespace name_pool

  // FUObjectArray: a table of chunks, and in a chunk the items.
  namespace object_array {
    inline constexpr std::size_t extent = 0x30;

    // FUObjectArray::IsValid: the chunk by the upper half of an index, the
    // item by the lower half, and the count that bounds the index.
    inline constexpr Field< Address, 0x10 >      chunks;
    inline constexpr Field< std::int32_t, 0x24 > count;
    inline constexpr std::size_t                 chunk_length = 0x1'0000;

    // FUObjectArray::AllocateObjectPool stores the number of items that the
    // chunks have room for.
    inline constexpr Field< std::int32_t, 0x20 > capacity;

    // FUObjectItem.
    namespace item {
      // FUObjectArray::IsValid multiplies the lower half of an index by the
      // size and compares what is there with the object.
      inline constexpr std::size_t            size = 0x18;
      inline constexpr Field< Address, 0x00 > object;

      // FWeakObjectPtr::IsValid reads the flags and gives up an object that
      // has one of the two bits below.
      inline constexpr Field< std::uint32_t, 0x08 > flags;

      // The collector has not found a reference to the object, set by
      // GatherUnreachableObjects. That it marks every object so before it
      // looks for references, so that the mark is also on objects that will
      // live, is the published engine.
      inline constexpr std::uint32_t unreachable = 1U << 28U;

      // The object is on its way out, and the engine no longer calls it. The
      // meaning of the bit is the one of the published engine.
      inline constexpr std::uint32_t pending_kill = 1U << 29U;

      static_assert( are_apart( 0, size, object, flags ) );
    } // namespace item

    static_assert( are_apart( 0, extent, chunks, capacity, count ) );
  } // namespace object_array

  // UObjectBase.
  namespace object {
    // UObject::GetPrivateStaticClass states it.
    inline constexpr std::size_t size = 0x30;

    // The constructor of UObjectBase stores the flags, the class, and the
    // object around.
    inline constexpr Field< std::uint32_t, 0x08 > flags;
    inline constexpr Field< Address, 0x10 >       type;
    inline constexpr Field< Address, 0x28 >       outer;

    // The number of the item of the array that names the object.
    // FUObjectArray::FreeUObjectIndex reads it.
    inline constexpr Field< std::int32_t, 0x0C > index;

    // UObjectBase::AddObject stores it.
    inline constexpr Field< Name, 0x18 > name;

    // The object holds the default values of its class.
    // UClass::CreateDefaultObject allocates it with the flags 0x31, and which
    // of the three bits says so is the published engine.
    inline constexpr std::uint32_t class_default = 0x10;

    // An object starts with the pointer to the functions of its class.
    static_assert( are_apart( sizeof( Address ), size, flags, index, type, name,
                              outer ) );
  } // namespace object

  // UField. The project reads none of its members.
  namespace field {
    // UField::GetPrivateStaticClass states it.
    inline constexpr std::size_t size = 0x38;
  } // namespace field

  // UStruct.
  namespace structure {
    // UStruct::GetPrivateStaticClass states it.
    inline constexpr std::size_t size = 0xB8;

    // UStruct::SetSuperStruct stores it.
    inline constexpr Field< Address, 0x48 > super;

    // UStruct::Link walks the properties from here, and keeps the largest
    // alignment of them in `alignment`.
    inline constexpr Field< Address, 0x58 >      properties;
    inline constexpr Field< std::int32_t, 0x64 > alignment;

    // The constructor of UStruct stores the size that it is given.
    inline constexpr Field< std::int32_t, 0x60 > properties_size;

    static_assert( are_apart( field::size, size, super, properties,
                              properties_size, alignment ) );
  } // namespace structure

  // UFunction.
  namespace function {
    // UFunction::GetPrivateStaticClass states it.
    inline constexpr std::size_t size = 0xE8;

    // The constructor of UFunction stores the flags that it is given.
    inline constexpr Field< std::uint32_t, 0xB8 > flags;

    // UObject::ProcessEvent copies so many bytes of parameters.
    inline constexpr Field< std::uint16_t, 0xBE > parameters_size;

    // UFunction::Invoke calls it, and UFunction::Bind stores it.
    inline constexpr Field< Address, 0xE0 > native;

    // The flags that the check of the layout knows, with the values of the
    // published engine: the code of the function is native, the engine calls
    // it as an event, and a script may define it. UFunction::Bind tests the
    // first one.
    namespace flag {
      inline constexpr std::uint32_t native       = 0x0000'0400;
      inline constexpr std::uint32_t event        = 0x0000'0800;
      inline constexpr std::uint32_t script_event = 0x0800'0000;
    } // namespace flag

    static_assert( are_apart( structure::size, size, flags, parameters_size,
                              native ) );
  } // namespace function

  // UEnum. UEnum::GetPrivateStaticClass states the size 0x68.
  namespace enumeration {
    inline constexpr std::size_t extent = 0x58;

    // UEnum::GetNameByIndex bounds an index by the count and reads the name
    // of the constant at that index.
    inline constexpr Field< Address, 0x48 >      constants;
    inline constexpr Field< std::int32_t, 0x50 > count;

    namespace constant {
      inline constexpr std::size_t         size = 0x18;
      inline constexpr Field< Name, 0x00 > name;

      // UEnum::GetValueByName returns it.
      inline constexpr Field< std::int64_t, 0x10 > value;

      static_assert( are_apart( 0, size, name, value ) );
    } // namespace constant

    static_assert( are_apart( field::size, extent, constants, count ) );
  } // namespace enumeration

  // FFieldClass. Its constructor stores the name.
  namespace property_class {
    inline constexpr Field< Name, 0x00 > name;

    // The class of a flag, by the name that the engine gives it.
    inline constexpr std::string_view boolean = "BoolProperty";
  } // namespace property_class

  // FField and FProperty.
  namespace property {
    // Where each class of properties keeps its first member of its own.
    inline constexpr std::size_t size = 0x80;

    // The constructors of FField store the class and the name.
    inline constexpr Field< Address, 0x08 > type;
    inline constexpr Field< Name, 0x28 >    name;

    // UStruct::Link goes from a property to the next one.
    inline constexpr Field< Address, 0x20 > next;

    // The constructor of FProperty stores a count of one, a size of zero, and
    // the flags that it is given. FMapProperty::LinkInternal multiplies the
    // count by the size.
    inline constexpr Field< std::int32_t, 0x38 >  count;
    inline constexpr Field< std::int32_t, 0x3C >  element_size;
    inline constexpr Field< std::uint64_t, 0x40 > flags;

    // FProperty::SetOffset_Internal stores it.
    inline constexpr Field< std::int32_t, 0x4C > offset;

    // The flags that the check of the layout knows, with the values of the
    // published engine.
    namespace flag {
      // A parameter of a function.
      inline constexpr std::uint64_t parameter = 0x80;

      // Zero constructs it, it is plain data, it needs no destructor, and it
      // can be hashed.
      inline constexpr std::uint64_t zero_constructed = 0x0000'0000'0000'0200;
      inline constexpr std::uint64_t plain_data       = 0x0000'0000'4000'0000;
      inline constexpr std::uint64_t no_destructor    = 0x0000'0010'0000'0000;
      inline constexpr std::uint64_t hashable         = 0x0008'0000'0000'0000;

      // What the engine gives every number by itself.
      inline constexpr std::uint64_t number
        = zero_constructed | plain_data | no_destructor | hashable;
    } // namespace flag

    // What a class of properties keeps behind the members of FProperty. The
    // offsets count from the end of FProperty.
    namespace tail {
      inline constexpr std::size_t extent = 0x10;

      // The class, the struct, the enumeration of a byte, the function of a
      // delegate, the element of a container, the key of a map, or the
      // property under an enumeration. Serialize of FObjectPropertyBase,
      // FStructProperty, FByteProperty, FDelegateProperty, FInterfaceProperty,
      // FArrayProperty, and FSetProperty reads it, and LinkInternal of
      // FMapProperty and FEnumProperty.
      inline constexpr Field< Address, 0x00 > first;

      // The class of a class, the value of a map, or the enumeration of an
      // enumeration property. FClassProperty::Serialize,
      // FMapProperty::LinkInternal, and FEnumProperty::Serialize read it.
      inline constexpr Field< Address, 0x08 > second;

      // A flag: the byte that holds it, counted from the offset of the
      // property, its bits in that byte, and the bits of that byte that are
      // flags at all. A flag that has its byte to itself has them all there,
      // and one in a bit field only its own. FBoolProperty::Identical adds
      // the first to the address of a value and compares under the third,
      // FBoolProperty::SerializeItem sets the second, and
      // FBoolProperty::SetBoolSize writes them all.
      inline constexpr Field< std::uint8_t, 0x01 > byte_offset;
      inline constexpr Field< std::uint8_t, 0x02 > byte_mask;
      inline constexpr Field< std::uint8_t, 0x03 > field_mask;

      inline constexpr std::uint8_t whole_byte = 0xFF;

      // The two pointers and the bytes of a flag are of different classes, and
      // lie in the same bytes.
      static_assert( are_apart( 0, extent, first, second ) );
      static_assert( are_apart( 0, extent, byte_offset, byte_mask,
                                field_mask ) );
    } // namespace tail

    // A property starts with the pointer to the functions of its class.
    static_assert( are_apart( sizeof( Address ), size, type, next, name, count,
                              element_size, flags, offset ) );
  } // namespace property
} // namespace dumper::sdk::unreal
