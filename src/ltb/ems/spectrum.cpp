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
    if ( products.size( ) < 2UZ )
    {
        return 0.0F;
    }

    // Trapezoid rule: every interior sample counts fully, the two ends by half.
    auto const sum = std::ranges::fold_left( products, 0.0, std::plus{ } );
    return static_cast< float32 >(
        ( sum - ( 0.5 * ( products.front( ) + products.back( ) ) ) ) * grid.step_nm
    );
}

} // namespace ltb::ems
