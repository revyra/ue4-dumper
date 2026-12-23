#include "sdk/image.hpp"
#include "utils/bytes.hpp"

#include <algorithm>
#include <crt_externs.h>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <iterator>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <mach-o/nlist.h>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace dumper::sdk {
  namespace {
    using Bytes = std::span< std::byte const >;

    // The load commands that the lookup of a symbol needs.
    struct Commands {
      std::optional< segment_command_64 > text;
      std::optional< segment_command_64 > linkedit;
      std::optional< symtab_command >     symbols;
      std::optional< uuid_command >       uuid;
    };

    auto name_of( segment_command_64 const &segment ) -> std::string_view {
      std::string_view const name { std::data( segment.segname ),
                                    std::size( segment.segname ) };

      // A name of sixteen characters has no terminator.
      return name.substr( 0, name.find( '\0' ) );
    }

    auto keep( Commands &found, segment_command_64 const &segment ) -> void {
      if ( name_of( segment ) == SEG_TEXT ) {
        found.text = segment;
      } else if ( name_of( segment ) == SEG_LINKEDIT ) {
        found.linkedit = segment;
      } else {
        // The other segments hold nothing that the lookup reads.
      }
    }

    auto commands_of( mach_header_64 const &header ) -> Commands {
      // The loader maps the commands right behind the header.
      Bytes const bytes { reinterpret_cast< std::byte const * >( &header ),
                          sizeof( header ) + header.sizeofcmds };

      Commands    found;
      std::size_t offset = sizeof( header );

      for ( std::uint32_t index = 0; index < header.ncmds; ++index ) {
        auto const command = utils::load< load_command >( bytes, offset );

        // A command states its own size, and it is read from no more bytes
        // than that: one that states too few is not the command it says it
        // is, and what follows it belongs to the next one.
        if ( !command || command->cmdsize < sizeof( load_command )
             || command->cmdsize > bytes.size( ) - offset ) {
          break;
        }

        auto const own = bytes.subspan( offset, command->cmdsize );

        switch ( command->cmd ) {
          case LC_SEGMENT_64 :
            if ( auto const segment
                 = utils::load< segment_command_64 >( own, 0 ) ) {
              keep( found, *segment );
            }

            break;
          case LC_SYMTAB :
            found.symbols = utils::load< symtab_command >( own, 0 );

            break;
          case LC_UUID :
            found.uuid = utils::load< uuid_command >( own, 0 );

            break;
          default :
            break;
        }

        offset += command->cmdsize;
      }

      return found;
    }

    // __LINKEDIT as the loader mapped it, and where its bytes are in the file.
    // The symbol table states its places as offsets into the file, and this is
    // the segment that holds them.
    struct Linkedit {
      Bytes         bytes;
      std::uint64_t file_offset = 0;
    };

    // The loader maps the segments of an image in one piece that starts with
    // the header, and __LINKEDIT last.
    auto linkedit_of( mach_header_64 const     &header,
                      segment_command_64 const &text,
                      segment_command_64 const &linkedit )
      -> std::optional< Linkedit > {
      if ( linkedit.vmaddr < text.vmaddr
           || linkedit.filesize > linkedit.vmsize ) {
        return std::nullopt;
      }

      auto const  start = linkedit.vmaddr - text.vmaddr;
      Bytes const image { reinterpret_cast< std::byte const * >( &header ),
                          start + linkedit.vmsize };

      return Linkedit {
        .bytes       = image.subspan( start, linkedit.filesize ),
        .file_offset = linkedit.fileoff,
      };
    }

    // A range of the file. There is none when the segment does not hold all of
    // it.
    auto range( Linkedit const &linkedit, std::uint64_t offset,
                std::uint64_t size ) -> std::optional< Bytes > {
      if ( offset < linkedit.file_offset ) {
        return std::nullopt;
      }

      auto const start = offset - linkedit.file_offset;

      if ( start > linkedit.bytes.size( )
           || size > linkedit.bytes.size( ) - start ) {
        return std::nullopt;
      }

      return linkedit.bytes.subspan( start, size );
    }

    // Whether the image has the symbol in one of its sections. A symbol for a
    // debugger, one of another image, and one that names no section have no
    // address in this image.
    auto is_defined( nlist_64 const &symbol ) -> bool {
      return ( symbol.n_type & N_STAB ) == 0
          && ( symbol.n_type & N_TYPE ) == N_SECT && symbol.n_sect != NO_SECT;
    }

    // Whether the name at the start of `strings` is the one wanted. A name ends
    // with a zero, and what follows it are the names of other symbols.
    auto names( std::string_view strings, std::string_view wanted ) -> bool {
      return strings.starts_with( wanted )
          && strings.substr( wanted.size( ) ).starts_with( '\0' );
    }

    auto resolve( Bytes table, std::string_view strings, std::uintptr_t slide,
                  std::span< std::string_view const > wanted )
      -> std::vector< std::optional< std::uintptr_t > > {
      std::vector< std::uintptr_t > addresses( wanted.size( ) );
      std::vector< std::size_t >    hits( wanted.size( ) );

      for ( auto const entry : utils::records( table, sizeof( nlist_64 ) ) ) {
        auto const symbol = utils::load< nlist_64 >( entry, 0 );

        if ( !symbol || !is_defined( *symbol ) ) {
          continue;
        }

        auto const name = strings.substr(
          std::min< std::size_t >( symbol->n_un.n_strx, strings.size( ) ) );

        for ( auto &&[ candidate, address, count ] :
              std::views::zip( wanted, addresses, hits ) ) {
          if ( names( name, candidate ) ) {
            address = symbol->n_value + slide;
            ++count;
          }
        }
      }

      // Two symbols of one name are two answers, which is none.
      return std::views::zip_transform(
               []( std::uintptr_t address,
                   std::size_t    count ) -> std::optional< std::uintptr_t > {
                 return count == 1 ? std::optional { address } : std::nullopt;
               },
               addresses, hits )
           | std::ranges::to< std::vector >( );
    }

    auto file_name( ) -> std::string {
      std::uint32_t size = 0;

      // The first call tells how long the path is.
      if ( ::_NSGetExecutablePath( nullptr, &size ) == 0 ) {
        return {};
      }

      std::string path( size, '\0' );

      if ( ::_NSGetExecutablePath( path.data( ), &size ) != 0 ) {
        return {};
      }

      path.resize( std::min( path.find( '\0' ), path.size( ) ) );

      return std::filesystem::path { path }.filename( ).string( );
    }

    auto text_of( std::span< std::uint8_t const, 16 > uuid ) -> std::string {
      std::string text;

      for ( auto const [ index, byte ] :
            std::views::zip( std::views::iota( 0 ), uuid ) ) {
        if ( index == 4 || index == 6 || index == 8 || index == 10 ) {
          text.push_back( '-' );
        }

        std::format_to( std::back_inserter( text ), "{:02X}", byte );
      }

      return text;
    }
  } // namespace

  auto main_image( std::span< std::string_view const > symbols )
    -> std::expected< MainImage, ImageError > {
    mach_header_64 const *const header = ::_NSGetMachExecuteHeader( );

    if ( header == nullptr || header->magic != MH_MAGIC_64 ) {
      return std::unexpected( ImageError::malformed );
    }

    auto const commands = commands_of( *header );

    if ( !commands.text ) {
      return std::unexpected( ImageError::malformed );
    }

    if ( !commands.linkedit || !commands.symbols ) {
      return std::unexpected( ImageError::no_symbol_table );
    }

    auto const &table = *commands.symbols;
    auto const  linkedit
      = linkedit_of( *header, *commands.text, *commands.linkedit );

    if ( !linkedit ) {
      return std::unexpected( ImageError::malformed );
    }

    auto const entries
      = range( *linkedit, table.symoff,
               std::uint64_t { table.nsyms } * sizeof( nlist_64 ) );
    auto const strings = range( *linkedit, table.stroff, table.strsize );

    if ( !entries || !strings ) {
      return std::unexpected( ImageError::no_symbol_table );
    }

    auto const slide
      = reinterpret_cast< std::uintptr_t >( header ) - commands.text->vmaddr;

    return MainImage {
      .name  = file_name( ),
      .uuid  = commands.uuid ? text_of( commands.uuid->uuid ) : std::string {},
      .slide = slide,
      .code  = reinterpret_cast< std::uintptr_t >( header ),
      .code_size = commands.text->vmsize,
      .symbols   = resolve(
        *entries,
        std::string_view { reinterpret_cast< char const * >( strings->data( ) ),
                           strings->size( ) },
        slide, symbols ),
    };
  }
} // namespace dumper::sdk
