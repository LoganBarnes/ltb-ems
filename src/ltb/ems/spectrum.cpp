// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/spectrum.hpp"

// standard
#include <algorithm>
#include <ranges>

namespace ltb::ems
{
namespace
{

struct MultiplyBy
{
    float32 factor;

    auto operator( )( float32& value ) const -> void
    {
        value *= factor;
    }
};

struct WavelengthAt
{
    SpectralGrid const& grid;

    auto operator( )( uint32 const index ) const -> float32
    {
        return grid.wavelength_nm( index );
    }
};

/// \brief Evaluates a spectrum at wavelengths, for views.
struct EvaluateAt
{
    Spectrum const& spectrum;

    auto operator( )( float32 const wavelength_nm ) const -> float32
    {
        return evaluate( spectrum, wavelength_nm );
    }
};

} // namespace

auto constant_spectrum( float32 const value ) -> Spectrum
{
    return { .wavelengths_nm = { 0.0F }, .values = { value } };
}

auto zero_outside( Spectrum spectrum ) -> Spectrum
{
    if ( spectrum.wavelengths_nm.empty( ) )
    {
        return spectrum;
    }
    // Just outside each end, by a relative amount small enough not to change the table.
    constexpr auto margin = 1e-4F;
    spectrum.wavelengths_nm.insert(
        spectrum.wavelengths_nm.begin( ),
        spectrum.wavelengths_nm.front( ) * ( 1.0F - margin )
    );
    spectrum.values.insert( spectrum.values.begin( ), 0.0F );
    spectrum.wavelengths_nm.push_back( spectrum.wavelengths_nm.back( ) * ( 1.0F + margin ) );
    spectrum.values.push_back( 0.0F );
    return spectrum;
}

auto linear_grid( float32 const first_nm, float32 const last_nm, uint32 const count )
    -> SpectralGrid
{
    return {
        .first_nm = first_nm,
        .step_nm  = ( last_nm - first_nm ) / static_cast< float32 >( count - 1U ),
        .count    = count,
    };
}

auto log_grid( float32 const first_nm, float32 const last_nm, uint32 const count ) -> SpectralGrid
{
    return {
        .first_nm  = first_nm,
        .count     = count,
        .log2_step = std::log2( last_nm / first_nm ) / static_cast< float32 >( count - 1U ),
    };
}

auto scaled( Spectrum spectrum, float32 const factor ) -> Spectrum
{
    std::ranges::for_each( spectrum.values, MultiplyBy{ factor } );
    return spectrum;
}

auto validate_spectrum( Spectrum const& spectrum, std::string_view const name )
    -> utils::Result< void >
{
    if ( spectrum.values.empty( ) )
    {
        return LTB_MAKE_UNEXPECTED_ERROR( "Spectrum '{}' has no values", name );
    }
    if ( spectrum.values.size( ) != spectrum.wavelengths_nm.size( ) )
    {
        return LTB_MAKE_UNEXPECTED_ERROR(
            "Spectrum '{}' has {} values for {} wavelengths",
            name,
            spectrum.values.size( ),
            spectrum.wavelengths_nm.size( )
        );
    }
    if ( auto const unsorted
         = std::ranges::adjacent_find( spectrum.wavelengths_nm, std::ranges::greater_equal{ } );
         unsorted != spectrum.wavelengths_nm.end( ) )
    {
        return LTB_MAKE_UNEXPECTED_ERROR(
            "Spectrum '{}' has wavelength {} nm followed by {} nm, but wavelengths must increase",
            name,
            *unsorted,
            *std::next( unsorted )
        );
    }
    return utils::success( );
}

auto evaluate( Spectrum const& spectrum, float32 const wavelength_nm ) -> float32
{
    auto const& wavelengths = spectrum.wavelengths_nm;

    auto const above = std::ranges::upper_bound( wavelengths, wavelength_nm );
    if ( above == wavelengths.begin( ) )
    {
        return spectrum.values.front( );
    }
    if ( above == wavelengths.end( ) )
    {
        return spectrum.values.back( );
    }

    auto const upper    = static_cast< size_t >( std::distance( wavelengths.begin( ), above ) );
    auto const lower    = upper - 1UZ;
    auto const fraction = ( wavelength_nm - wavelengths[ lower ] )
                        / ( wavelengths[ upper ] - wavelengths[ lower ] );
    return spectrum.values[ lower ]
         + ( fraction * ( spectrum.values[ upper ] - spectrum.values[ lower ] ) );
}

auto sample( Spectrum const& spectrum, SpectralGrid const& grid ) -> std::vector< float32 >
{
    return std::views::iota( 0U, grid.count ) | std::views::transform( WavelengthAt{ grid } )
         | std::views::transform( EvaluateAt{ spectrum } ) | std::ranges::to< std::vector >( );
}

auto integrate_product( Spectrum const& a, Spectrum const& b, SpectralGrid const& grid ) -> float32
{
    auto const products
        = std::views::zip_transform( std::multiplies{ }, sample( a, grid ), sample( b, grid ) )
        | std::ranges::to< std::vector >( );

    // Trapezoid rule, with each interval's own width (log grids are uneven).
    auto sum = 0.0;
    for ( auto index = 1U; index < products.size( ); ++index )
    {
        auto const width = static_cast< float64 >( grid.wavelength_nm( index ) )
                         - static_cast< float64 >( grid.wavelength_nm( index - 1U ) );
        sum += 0.5
             * ( static_cast< float64 >( products[ index - 1U ] )
                 + static_cast< float64 >( products[ index ] ) )
             * width;
    }
    return static_cast< float32 >( sum );
}

} // namespace ltb::ems
