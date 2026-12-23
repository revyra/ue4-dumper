#include "sdk/memory.hpp"

#include <bit>
#include <cstddef>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <span>

namespace dumper::sdk {
  auto read_memory( Address address, std::span< std::byte > into ) -> bool {
    if ( into.empty( ) ) {
      return true;
    }

    mach_vm_size_t copied = 0;

    // The kernel makes the copy, so a range that is not mapped is an error of
    // the call and not a fault of the process.
    auto const status = ::mach_vm_read_overwrite(
      mach_task_self( ), address, into.size( ),
      std::bit_cast< mach_vm_address_t >( into.data( ) ), &copied );

    return status == KERN_SUCCESS && copied == into.size( );
  }
} // namespace dumper::sdk
