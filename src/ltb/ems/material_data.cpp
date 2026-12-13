// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/material_data.hpp"

// project
#include "ltb/ems/ltb_ems_config.hpp"
#include "ltb/ems/spectral_data.hpp"

// standard
#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <ranges>
#include <sstream>

namespace ltb::ems
{
namespace
{

constexpr auto reflectance_suffix = std::string_view{ "_reflectance" };

auto trim( std::string_view text ) -> std::string_view
{
    auto const first = text.find_first_not_of( " \t\r" );
    if ( first == std::string_view::npos )
    {
        return { };
    }
    return text.substr( first, text.find_last_not_of( " \t\r" ) - first + 1UZ );
}

auto parse_kind( std::string_view const kind ) -> std::optional< DataKind >
{
    if ( kind == "measured" )
    {
        return DataKind::Measured;
    }
    if ( kind == "proxy" )
    {
        return DataKind::Proxy;
    }
    if ( kind == "model" )
    {
        return DataKind::Model;
    }
    if ( kind == "interpolated" )
    {
        return DataKind::Interpolated;
    }
    return std::nullopt;
}

/// \brief The `# key: value` lines of a material file, with `# source N (kind): citation`
///        lines collected separately.
struct Header
{
    std::map< std::string, std::string > values        = { };
    std::map< std::string, std::string > unknown_bands = { };
    std::vector< DataSource >            sources       = { };
};

auto parse_source( std::string_view const text, std::string_view const where )
    -> utils::Result< std::pair< size_t, DataSource > >
{
    // "N (kind): citation"
    auto const open  = text.find( '(' );
    auto const close = text.find( "): " );
    if ( ( open == std::string_view::npos ) || ( close == std::string_view::npos )
         || ( close < open ) )
    {
        return LTB_MAKE_UNEXPECTED_ERROR(
            "{}: a source must look like 'source N (kind): citation'",
            where
        );
    }
    auto       index      = 0UZ;
    auto const index_text = trim( text.substr( 0UZ, open ) );
    auto const parsed
        = std::from_chars( index_text.data( ), index_text.data( ) + index_text.size( ), index );
    auto const kind = parse_kind( text.substr( open + 1UZ, close - open - 1UZ ) );
    if ( ( parsed.ec != std::errc{ } ) || !kind )
    {
        return LTB_MAKE_UNEXPECTED_ERROR(
            "{}: a source must look like 'source N (kind): citation'",
            where
        );
    }
    return std::pair{
        index,
        DataSource{ .kind = *kind, .citation = std::string{ text.substr( close + 3UZ ) } }
    };
}

auto parse_header( std::string_view const text, std::string_view const source )
    -> utils::Result< Header >
{
    auto header      = Header{ };
    auto line_number = 0UZ;
    for ( auto const& line_range : text | std::views::split( '\n' ) )
    {
        ++line_number;
        auto const line = trim( std::string_view{ line_range } );
        if ( !line.starts_with( '#' ) )
        {
            continue;
        }
        auto const content = trim( line.substr( 1UZ ) );
        auto const colon   = content.find( ':' );
        if ( colon == std::string_view::npos )
        {
            continue;
        }
        auto const key   = trim( content.substr( 0UZ, colon ) );
        auto const value = trim( content.substr( colon + 1UZ ) );
        auto const where = std::format( "{}:{}", source, line_number );

        if ( key.starts_with( "source " ) )
        {
            LTB_CHECK( auto const indexed, parse_source( content.substr( 7UZ ), where ) );
            if ( indexed.first != header.sources.size( ) )
            {
                return LTB_MAKE_UNEXPECTED_ERROR(
                    "{}: sources must be numbered 0, 1, 2, ... in order",
                    where
                );
            }
            header.sources.push_back( indexed.second );
        }
        else if ( key == "unknown_band" )
        {
            auto const reason_colon = value.find( ':' );
            if ( reason_colon == std::string_view::npos )
            {
                return LTB_MAKE_UNEXPECTED_ERROR(
                    "{}: an unknown band must look like 'unknown_band: band: reason'",
                    where
                );
            }
            header.unknown_bands.emplace(
                std::string{ trim( value.substr( 0UZ, reason_colon ) ) },
                std::string{ trim( value.substr( reason_colon + 1UZ ) ) }
            );
        }
        else
        {
            header.values.emplace( std::string{ key }, std::string{ value } );
        }
    }
    return header;
}

/// \brief The `source` column as indices, checked against the header's sources.
auto to_source_indices(
    Spectrum const&        column,
    size_t const           source_count,
    std::string_view const source
) -> utils::Result< std::vector< uint32 > >
{
    auto indices = std::vector< uint32 >{ };
    indices.reserve( column.values.size( ) );
    for ( auto const value : column.values )
    {
        if ( ( value < 0.0F ) || ( std::floor( value ) != value )
             || ( static_cast< size_t >( value ) >= source_count ) )
        {
            return LTB_MAKE_UNEXPECTED_ERROR(
                "{}: source {} isn't listed in the header",
                source,
                value
            );
        }
        indices.push_back( static_cast< uint32 >( value ) );
    }
    return indices;
}

auto parse_table(
    std::string_view const text,
    std::string_view const value_column,
    std::string_view const source
) -> utils::Result< std::pair< Header, std::vector< NamedSpectrum > > >
{
    LTB_CHECK( auto header, parse_header( text, source ) );
    LTB_CHECK( auto columns, parse_spectra_csv( text, source ) );
    LTB_CHECK( auto const values, find_spectrum( columns, value_column ) );
    LTB_CHECK( auto const source_column, find_spectrum( columns, "source" ) );
    LTB_CHECK( validate_spectrum( values, std::format( "{} in {}", value_column, source ) ) );
    if ( header.sources.empty( ) )
    {
        return LTB_MAKE_UNEXPECTED_ERROR( "{}: no sources are listed", source );
    }
    return std::pair{ std::move( header ), std::move( columns ) };
}

auto make_table(
    Spectrum const&           values,
    std::vector< uint32 >     source,
    std::vector< DataSource > sources
) -> SourcedTable
{
    return {
        .wavelengths_nm = values.wavelengths_nm,
        .values         = values.values,
        .source         = std::move( source ),
        .sources        = std::move( sources ),
    };
}

auto read_text( std::filesystem::path const& file ) -> utils::Result< std::string >
{
    auto stream = std::ifstream{ file };
    if ( !stream )
    {
        return LTB_MAKE_UNEXPECTED_ERROR( "Could not open {}", file.string( ) );
    }
    auto buffer = std::stringstream{ };
    buffer << stream.rdbuf( );
    return buffer.str( );
}

auto worse( DataKind const a, DataKind const b ) -> DataKind
{
    return static_cast< uint32 >( a ) > static_cast< uint32 >( b ) ? a : b;
}

} // namespace

auto parse_material(
    std::string_view const                  id,
    std::string_view const                  index_text,
    std::optional< std::string_view > const reflectance_text,
    std::string_view const                  source
) -> utils::Result< MaterialData >
{
    LTB_CHECK( auto index, parse_table( index_text, "n", source ) );
    auto& [ header, columns ] = index;

    auto material = MaterialData{ .id = std::string{ id }, .unknown_bands = header.unknown_bands };
    if ( !header.values.contains( "name" ) || !header.values.contains( "density_kg_m3" ) )
    {
        return LTB_MAKE_UNEXPECTED_ERROR( "{}: the header needs a name and density_kg_m3", source );
    }
    material.name        = header.values.at( "name" );
    material.composition = header.values.contains( "composition" )
                             ? header.values.at( "composition" )
                             : std::string{ };
    auto const& density  = header.values.at( "density_kg_m3" );
    if ( std::from_chars(
             density.data( ),
             density.data( ) + density.size( ),
             material.density_kg_m3
         )
             .ec
         != std::errc{ } )
    {
        return LTB_MAKE_UNEXPECTED_ERROR(
            "{}: density_kg_m3 '{}' is not a number",
            source,
            density
        );
    }

    LTB_CHECK( auto const n, find_spectrum( columns, "n" ) );
    LTB_CHECK( auto const k, find_spectrum( columns, "k" ) );
    LTB_CHECK( auto const n_source, find_spectrum( columns, "source" ) );
    LTB_CHECK( auto const indices, to_source_indices( n_source, header.sources.size( ), source ) );
    material.n = make_table( n, indices, header.sources );
    material.k = make_table( k, indices, header.sources );

    if ( reflectance_text )
    {
        auto const reflectance_source = std::format( "{} (reflectance)", source );
        LTB_CHECK(
            auto reflectance,
            parse_table( *reflectance_text, "reflectance", reflectance_source )
        );
        auto& [ reflectance_header, reflectance_columns ] = reflectance;
        LTB_CHECK( auto const values, find_spectrum( reflectance_columns, "reflectance" ) );
        LTB_CHECK( auto const column, find_spectrum( reflectance_columns, "source" ) );
        LTB_CHECK(
            auto const reflectance_indices,
            to_source_indices( column, reflectance_header.sources.size( ), reflectance_source )
        );
        material.reflectance
            = make_table( values, reflectance_indices, reflectance_header.sources );
    }
    return material;
}

auto read_material( std::filesystem::path const& directory, std::string_view const id )
    -> utils::Result< MaterialData >
{
    auto const index_file       = directory / std::format( "{}.csv", id );
    auto const reflectance_file = directory / std::format( "{}{}.csv", id, reflectance_suffix );

    LTB_CHECK( auto const index_text, read_text( index_file ) );
    auto reflectance_text = std::optional< std::string >{ };
    if ( std::filesystem::exists( reflectance_file ) )
    {
        LTB_CHECK( reflectance_text, read_text( reflectance_file ) );
    }
    auto const reflectance_view
        = reflectance_text ? std::optional< std::string_view >{ *reflectance_text } : std::nullopt;
    return parse_material( id, index_text, reflectance_view, index_file.string( ) );
}

auto load_material_library( std::filesystem::path const& directory )
    -> utils::Result< std::vector< MaterialData > >
{
    auto ids = std::vector< std::string >{ };
    if ( !std::filesystem::is_directory( directory ) )
    {
        return LTB_MAKE_UNEXPECTED_ERROR( "{} is not a directory", directory.string( ) );
    }
    for ( auto const& entry : std::filesystem::directory_iterator{ directory } )
    {
        auto const stem = entry.path( ).stem( ).string( );
        if ( ( entry.path( ).extension( ) == ".csv" ) && !stem.ends_with( reflectance_suffix ) )
        {
            ids.push_back( stem );
        }
    }
    std::ranges::sort( ids );

    auto library = std::vector< MaterialData >{ };
    for ( auto const& id : ids )
    {
        LTB_CHECK( auto material, read_material( directory, id ) );
        library.push_back( std::move( material ) );
    }
    return library;
}

auto load_material_library( ) -> utils::Result< std::vector< MaterialData > >
{
    return load_material_library( config::res_dir_path( ) / "materials" );
}

auto find_material( std::vector< MaterialData > const& library, std::string_view const id )
    -> utils::Result< MaterialData >
{
    auto const found = std::ranges::find( library, id, &MaterialData::id );
    if ( found == library.end( ) )
    {
        return LTB_MAKE_UNEXPECTED_ERROR( "The material library has no material '{}'", id );
    }
    return *found;
}

auto evaluate(
    SourcedTable const& table,
    float32 const       wavelength_nm,
    bool const          within_one_source
) -> std::optional< SourcedValue >
{
    auto const& wavelengths = table.wavelengths_nm;
    if ( wavelengths.empty( ) || ( wavelength_nm < wavelengths.front( ) )
         || ( wavelength_nm > wavelengths.back( ) ) )
    {
        return std::nullopt;
    }
    auto const upper = static_cast< size_t >(
        std::
            distance( wavelengths.begin( ), std::ranges::lower_bound( wavelengths, wavelength_nm ) )
    );
    if ( wavelengths[ upper ] == wavelength_nm )
    {
        return SourcedValue{
            .value = table.values[ upper ],
            .kind  = table.sources[ table.source[ upper ] ].kind
        };
    }
    auto const lower = upper - 1UZ;
    if ( within_one_source && ( table.source[ lower ] != table.source[ upper ] ) )
    {
        return std::nullopt;
    }

    auto const t = std::log( wavelength_nm / wavelengths[ lower ] )
                 / std::log( wavelengths[ upper ] / wavelengths[ lower ] );
    auto const a     = table.values[ lower ];
    auto const b     = table.values[ upper ];
    auto const value = ( ( a > 0.0F ) && ( b > 0.0F ) )
                         ? std::exp( std::lerp( std::log( a ), std::log( b ), t ) )
                         : std::lerp( a, b, t );
    return SourcedValue{
        .value = value,
        .kind  = worse(
            table.sources[ table.source[ lower ] ].kind,
            table.sources[ table.source[ upper ] ].kind
        ),
    };
}

auto reflectance_at( MaterialData const& material, float32 const wavelength_nm )
    -> std::optional< SourcedValue >
{
    if ( !material.reflectance )
    {
        return std::nullopt;
    }
    return evaluate( *material.reflectance, wavelength_nm, true );
}

} // namespace ltb::ems
