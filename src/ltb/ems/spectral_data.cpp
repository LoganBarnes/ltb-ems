// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/spectral_data.hpp"

// project
#include "ltb/ems/ltb_ems_config.hpp"

// standard
#include <algorithm>
#include <charconv>
#include <fstream>
#include <ranges>
#include <sstream>

namespace ltb::ems
{
namespace
{

auto trim( std::string_view text ) -> std::string_view
{
    auto const first = text.find_first_not_of( " \t\r" );
    if ( first == std::string_view::npos )
    {
        return { };
    }
    auto const last = text.find_last_not_of( " \t\r" );
    return text.substr( first, ( last - first ) + 1UZ );
}

auto split_columns( std::string_view const line ) -> std::vector< std::string_view >
{
    return line | std::views::split( ',' ) | std::views::transform( []( auto const& column ) {
               return trim( std::string_view{ column } );
           } )
         | std::ranges::to< std::vector >( );
}

auto parse_number( std::string_view const text ) -> std::optional< float32 >
{
    auto value  = float32{ };
    auto result = std::from_chars( text.data( ), text.data( ) + text.size( ), value );
    if ( ( result.ec != std::errc{ } ) || ( result.ptr != ( text.data( ) + text.size( ) ) ) )
    {
        return std::nullopt;
    }
    return value;
}

struct ToNamedSpectrum
{
    auto operator( )( std::string_view const name ) const -> NamedSpectrum
    {
        return { .name = std::string{ name } };
    }
};

} // namespace

auto parse_spectra_csv( std::string_view const text, std::string_view const source )
    -> utils::Result< std::vector< NamedSpectrum > >
{
    auto spectra     = std::vector< NamedSpectrum >{ };
    auto saw_header  = false;
    auto line_number = 0UZ;

    for ( auto const& line_range : text | std::views::split( '\n' ) )
    {
        ++line_number;
        auto const line = trim( std::string_view{ line_range } );
        if ( line.empty( ) || line.starts_with( '#' ) )
        {
            continue;
        }

        auto const columns = split_columns( line );

        if ( !saw_header )
        {
            if ( ( columns.size( ) < 2UZ ) || ( columns.front( ) != "wavelength_nm" ) )
            {
                return LTB_MAKE_UNEXPECTED_ERROR(
                    "{}:{}: the header must start with 'wavelength_nm' followed by spectrum names",
                    source,
                    line_number
                );
            }
            spectra = columns | std::views::drop( 1 ) | std::views::transform( ToNamedSpectrum{ } )
                    | std::ranges::to< std::vector >( );
            saw_header = true;
            continue;
        }

        if ( columns.size( ) != ( spectra.size( ) + 1UZ ) )
        {
            return LTB_MAKE_UNEXPECTED_ERROR(
                "{}:{}: expected {} columns, found {}",
                source,
                line_number,
                spectra.size( ) + 1UZ,
                columns.size( )
            );
        }

        auto const wavelength = parse_number( columns.front( ) );
        if ( !wavelength )
        {
            return LTB_MAKE_UNEXPECTED_ERROR(
                "{}:{}: '{}' is not a number",
                source,
                line_number,
                columns.front( )
            );
        }
        for ( auto const [ spectrum, column ] :
              std::views::zip( spectra, columns | std::views::drop( 1 ) ) )
        {
            auto const value = parse_number( column );
            if ( !value )
            {
                return LTB_MAKE_UNEXPECTED_ERROR(
                    "{}:{}: '{}' is not a number",
                    source,
                    line_number,
                    column
                );
            }
            spectrum.spectrum.wavelengths_nm.push_back( *wavelength );
            spectrum.spectrum.values.push_back( *value );
        }
    }

    if ( !saw_header )
    {
        return LTB_MAKE_UNEXPECTED_ERROR( "{} has no header line", source );
    }
    for ( auto const& spectrum : spectra )
    {
        LTB_CHECK(
            validate_spectrum( spectrum.spectrum, std::format( "{} in {}", spectrum.name, source ) )
        );
    }
    return spectra;
}

auto read_spectra_csv( std::filesystem::path const& file )
    -> utils::Result< std::vector< NamedSpectrum > >
{
    auto stream = std::ifstream{ file };
    if ( !stream )
    {
        return LTB_MAKE_UNEXPECTED_ERROR( "Can't open spectra file {}", file.string( ) );
    }
    auto contents = std::stringstream{ };
    contents << stream.rdbuf( );
    return parse_spectra_csv( contents.str( ), file.string( ) );
}

auto find_spectrum( std::vector< NamedSpectrum > const& spectra, std::string_view const name )
    -> utils::Result< Spectrum >
{
    auto const found = std::ranges::find( spectra, name, &NamedSpectrum::name );
    if ( found == spectra.end( ) )
    {
        return LTB_MAKE_UNEXPECTED_ERROR( "No spectrum called '{}'", name );
    }
    return found->spectrum;
}

namespace
{

auto read_complex_ior( std::filesystem::path const& file ) -> utils::Result< ComplexIor >
{
    LTB_CHECK( auto const columns, read_spectra_csv( file ) );
    auto ior = ComplexIor{ };
    LTB_CHECK( ior.n, find_spectrum( columns, "n" ) );
    LTB_CHECK( ior.k, find_spectrum( columns, "k" ) );
    return ior;
}

} // namespace

auto load_standard_spectra( std::filesystem::path const& directory )
    -> utils::Result< StandardSpectra >
{
    LTB_CHECK( auto const cmf, read_spectra_csv( directory / "cie_1931_2deg_cmf.csv" ) );
    LTB_CHECK( auto const d65, read_spectra_csv( directory / "illuminant_d65.csv" ) );
    LTB_CHECK( auto const a, read_spectra_csv( directory / "illuminant_a.csv" ) );
    LTB_CHECK( auto const fl2, read_spectra_csv( directory / "illuminant_fl2.csv" ) );
    LTB_CHECK( auto const fl11, read_spectra_csv( directory / "illuminant_fl11.csv" ) );
    LTB_CHECK( auto const solar, read_spectra_csv( directory / "astm_g173.csv" ) );
    LTB_CHECK( auto colorchecker, read_spectra_csv( directory / "colorchecker_babelcolor.csv" ) );

    auto spectra = StandardSpectra{ };
    LTB_CHECK( spectra.cie_1931.x_bar, find_spectrum( cmf, "x_bar" ) );
    LTB_CHECK( spectra.cie_1931.y_bar, find_spectrum( cmf, "y_bar" ) );
    LTB_CHECK( spectra.cie_1931.z_bar, find_spectrum( cmf, "z_bar" ) );
    LTB_CHECK( spectra.illuminant_d65, find_spectrum( d65, "relative_power" ) );
    LTB_CHECK( spectra.illuminant_a, find_spectrum( a, "relative_power" ) );
    LTB_CHECK( spectra.illuminant_fl2, find_spectrum( fl2, "relative_power" ) );
    LTB_CHECK( spectra.illuminant_fl11, find_spectrum( fl11, "relative_power" ) );
    LTB_CHECK( spectra.solar_direct_w_m2_nm, find_spectrum( solar, "direct_circumsolar" ) );
    LTB_CHECK( spectra.solar_global_tilt_w_m2_nm, find_spectrum( solar, "global_tilt" ) );
    spectra.colorchecker = std::move( colorchecker );
    LTB_CHECK( spectra.gold, read_complex_ior( directory / "metal_gold_nk.csv" ) );
    LTB_CHECK( spectra.silver, read_complex_ior( directory / "metal_silver_nk.csv" ) );
    LTB_CHECK( spectra.aluminum, read_complex_ior( directory / "metal_aluminum_nk.csv" ) );
    return spectra;
}

auto load_standard_spectra( ) -> utils::Result< StandardSpectra >
{
    return load_standard_spectra( config::res_dir_path( ) / "spectra" );
}

} // namespace ltb::ems
