// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/material_data.hpp"

// project
#include "ltb/ems/optics.hpp"

// external
#include <glm/gtc/constants.hpp>
#include <gtest/gtest.h>

// standard
#include <cmath>

namespace ltb::ems
{
namespace
{

constexpr auto small_index = std::string_view{ "# name: Test\n"
                                               "# density_kg_m3: 1500\n"
                                               "# composition: H2O\n"
                                               "# unknown_band: radio: not needed\n"
                                               "# source 0 (interpolated): No data\n"
                                               "# source 1 (measured): A paper\n"
                                               "# source 2 (model): A model\n"
                                               "wavelength_nm,n,k,source\n"
                                               "100,1.5,0.001,1\n"
                                               "1000,1.4,0.01,0\n"
                                               "10000,1.2,0.1,2\n" };

constexpr auto small_reflectance = std::string_view{ "# name: Test\n"
                                                     "# density_kg_m3: 1500\n"
                                                     "# source 0 (interpolated): No data\n"
                                                     "# source 1 (measured): A spectrometer\n"
                                                     "# source 2 (model): Graybody\n"
                                                     "wavelength_nm,reflectance,source\n"
                                                     "400,0.2,1\n"
                                                     "700,0.8,1\n"
                                                     "3000,0.1,2\n"
                                                     "4000,0.1,2\n" };

auto parse_small( ) -> MaterialData
{
    auto material = parse_material( "test", small_index, small_reflectance, "test.csv" );
    EXPECT_TRUE( material.has_value( ) ) << material.error( ).error_message( );
    return material.value_or( MaterialData{ } );
}

auto error_of( std::string_view const index_text ) -> std::string
{
    auto const material = parse_material( "test", index_text, std::nullopt, "test.csv" );
    return material ? std::string{ } : material.error( ).error_message( );
}

TEST( MaterialDataTest, ParsesTheHeader )
{
    auto const material = parse_small( );
    EXPECT_EQ( material.id, "test" );
    EXPECT_EQ( material.name, "Test" );
    EXPECT_EQ( material.density_kg_m3, 1500.0F );
    EXPECT_EQ( material.composition, "H2O" );
    EXPECT_EQ( material.unknown_bands.at( "radio" ), "not needed" );
    ASSERT_EQ( material.n.sources.size( ), 3U );
    EXPECT_EQ( material.n.sources[ 1 ].kind, DataKind::Measured );
    EXPECT_EQ( material.n.sources[ 2 ].citation, "A model" );
    EXPECT_EQ( material.k.values, ( std::vector{ 0.001F, 0.01F, 0.1F } ) );
    ASSERT_TRUE( material.reflectance.has_value( ) );
    EXPECT_EQ( material.reflectance->source, ( std::vector{ 1U, 1U, 2U, 2U } ) );
}

TEST( MaterialDataTest, InterpolatesInLogWavelength )
{
    auto const material = parse_small( );

    // Halfway between 100 and 1000 nm in log wavelength, k halfway in log: sqrt(0.001 * 0.01).
    auto const k = evaluate( material.k, std::sqrt( 100.0F * 1000.0F ) );
    ASSERT_TRUE( k.has_value( ) );
    EXPECT_NEAR( k->value, std::sqrt( 0.001F * 0.01F ), 1e-6F );

    // The worse of the two samples' kinds.
    EXPECT_EQ( k->kind, DataKind::Interpolated );
    EXPECT_EQ( evaluate( material.n, 100.0F )->kind, DataKind::Measured );

    EXPECT_FALSE( evaluate( material.n, 50.0F ).has_value( ) );
    EXPECT_FALSE( evaluate( material.n, 20000.0F ).has_value( ) );
}

TEST( MaterialDataTest, ReflectanceIsOnlyKnownWithinOneSource )
{
    auto const material = parse_small( );

    auto const visible = reflectance_at( material, 550.0F );
    ASSERT_TRUE( visible.has_value( ) );
    EXPECT_EQ( visible->kind, DataKind::Measured );
    EXPECT_GT( visible->value, 0.2F );
    EXPECT_LT( visible->value, 0.8F );

    // Between the spectrometer's last sample and the model's first: unknown.
    EXPECT_FALSE( reflectance_at( material, 1000.0F ).has_value( ) );
    EXPECT_EQ( reflectance_at( material, 3500.0F )->kind, DataKind::Model );
}

TEST( MaterialDataTest, ReportsBadFiles )
{
    EXPECT_NE(
        error_of( "wavelength_nm,n,k,source\n100,1,0,0\n" ).find( "no sources" ),
        std::string::npos
    );
    EXPECT_NE(
        error_of( "# source 0 (interpolated): x\nwavelength_nm,n,k,source\n100,1,0,0\n" )
            .find( "name and density" ),
        std::string::npos
    );
    EXPECT_NE(
        error_of(
            "# name: a\n# density_kg_m3: 1\n# source 0 (guessed): "
            "x\nwavelength_nm,n,k,source\n100,1,0,0\n"
        )
            .find( "source N (kind)" ),
        std::string::npos
    );
    EXPECT_NE(
        error_of(
            "# name: a\n# density_kg_m3: 1\n# source 0 (model): "
            "x\nwavelength_nm,n,k,source\n100,1,0,3\n"
        )
            .find( "source 3 isn't listed" ),
        std::string::npos
    );
    EXPECT_NE(
        error_of(
            "# name: a\n# density_kg_m3: 1\n# source 1 (model): "
            "x\nwavelength_nm,n,k,source\n100,1,0,0\n"
        )
            .find( "numbered 0, 1, 2" ),
        std::string::npos
    );
}

// The library itself ------------------------------------------------------------------------

class MaterialLibraryTest : public ::testing::Test
{
protected:
    void SetUp( ) override
    {
        auto library = load_material_library( );
        ASSERT_TRUE( library.has_value( ) ) << library.error( ).error_message( );
        library_ = std::move( library.value( ) );
    }

    auto material( std::string_view const id ) const -> MaterialData
    {
        auto found = find_material( library_, id );
        EXPECT_TRUE( found.has_value( ) ) << found.error( ).error_message( );
        return found.value_or( MaterialData{ } );
    }

    auto n_at( std::string_view const id, float32 const wavelength_nm ) const -> float32
    {
        return evaluate( material( id ).n, wavelength_nm ).value_or( SourcedValue{ } ).value;
    }

    auto k_at( std::string_view const id, float32 const wavelength_nm ) const -> float32
    {
        return evaluate( material( id ).k, wavelength_nm ).value_or( SourcedValue{ } ).value;
    }

    /// \brief The X-ray mass attenuation coefficient, cm^2/g, from k = mu lambda / (4 pi).
    auto mass_attenuation_cm2_g( std::string_view const id, float32 const energy_kev ) const
        -> float32
    {
        auto const wavelength_nm = 1.23984198F / energy_kev;
        auto const mu_per_m
            = 4.0F * glm::pi< float32 >( ) * k_at( id, wavelength_nm ) / ( wavelength_nm * 1e-9F );
        return mu_per_m / ( material( id ).density_kg_m3 * 0.1F );
    }

    /// \brief The depth at which absorption leaves 1 / e of the light: lambda / (4 pi k).
    auto absorption_depth_m( std::string_view const id, float32 const wavelength_nm ) const
        -> float32
    {
        return wavelength_nm * 1e-9F / ( 4.0F * glm::pi< float32 >( ) * k_at( id, wavelength_nm ) );
    }

    /// \brief The reflectance of a smooth surface at normal incidence.
    auto normal_reflectance( std::string_view const id, float32 const wavelength_nm ) const
        -> float32
    {
        return fresnel_conductor( 1.0F, n_at( id, wavelength_nm ), k_at( id, wavelength_nm ) );
    }

    std::vector< MaterialData > library_ = { };
};

struct RequiredWavelength
{
    std::string_view band;
    float32          wavelength_nm;
};

// Matches BANDS in tools/materials/generate_materials.py.
constexpr auto required_wavelengths = std::array{
    RequiredWavelength{ "X-ray", 0.01F },
    RequiredWavelength{ "X-ray", 0.05F },
    RequiredWavelength{ "X-ray", 0.1F },
    RequiredWavelength{ "visible", 450.0F },
    RequiredWavelength{ "visible", 550.0F },
    RequiredWavelength{ "visible", 650.0F },
    RequiredWavelength{ "thermal infrared", 10'000.0F },
    RequiredWavelength{ "microwave", 122.4e6F }, // 2.45 GHz.
    RequiredWavelength{ "radio", 2.998e9F }, // 100 MHz.
};

TEST_F( MaterialLibraryTest, HasTheScenesMaterials )
{
    for ( auto const* id :
          { "aluminum",
            "bone",
            "concrete",
            "copper",
            "cotton",
            "drywall",
            "lead",
            "muscle",
            "polyethylene",
            "skin",
            "steel",
            "vinyl_tile",
            "water",
            "window_glass",
            "wood" } )
    {
        EXPECT_TRUE( find_material( library_, id ).has_value( ) ) << id;
    }
}

TEST_F( MaterialLibraryTest, EveryMaterialSpansXRaysToRadio )
{
    for ( auto const& material : library_ )
    {
        ASSERT_FALSE( material.n.wavelengths_nm.empty( ) ) << material.id;
        EXPECT_LE( material.n.wavelengths_nm.front( ), 0.01F ) << material.id;
        EXPECT_GE( material.n.wavelengths_nm.back( ), 1e10F ) << material.id;
    }
}

TEST_F( MaterialLibraryTest, EveryBandHasDataOrAReason )
{
    // At each required wavelength: a refractive index from data or a model, or a known
    // reflectance, unless the file says why there is none.
    for ( auto const& material : library_ )
    {
        for ( auto const& [ band, wavelength_nm ] : required_wavelengths )
        {
            if ( material.unknown_bands.contains( std::string{ band } ) )
            {
                continue;
            }
            auto const index       = evaluate( material.n, wavelength_nm );
            auto const has_index   = index && ( index->kind != DataKind::Interpolated );
            auto const reflectance = reflectance_at( material, wavelength_nm );
            auto const has_measured
                = reflectance && ( reflectance->kind != DataKind::Interpolated );
            EXPECT_TRUE( has_index || has_measured )
                << material.id << " has no data in the " << band << " band at " << wavelength_nm
                << " nm";
        }
    }
}

TEST_F( MaterialLibraryTest, WaterMatchesKnownValues )
{
    // Visible: n_D = 1.333. Thermal infrared: k = 0.051 at 10 um (Hale and Querry 1973).
    EXPECT_NEAR( n_at( "water", 589.0F ), 1.333F, 0.001F );
    EXPECT_NEAR( k_at( "water", 10'000.0F ), 0.051F, 0.002F );

    // 2.45 GHz: relative permittivity about 78 + 10i at room temperature, so n + ik ~ 8.8 + 0.55i.
    EXPECT_NEAR( n_at( "water", 122.4e6F ), 8.8F, 0.2F );
    EXPECT_NEAR( k_at( "water", 122.4e6F ), 0.55F, 0.1F );

    // X-rays: NIST gives mu/rho = 0.2059 cm^2/g at 60 keV.
    EXPECT_NEAR( mass_attenuation_cm2_g( "water", 60.0F ), 0.2059F, 0.002F );
}

TEST_F( MaterialLibraryTest, XRaysSeparateTissuesAndShielding )
{
    // At 60 keV: lead stops X-rays (NIST: 5.021 cm^2/g), bone more than muscle.
    EXPECT_NEAR( mass_attenuation_cm2_g( "lead", 60.0F ), 5.021F, 0.05F );
    EXPECT_GT(
        mass_attenuation_cm2_g( "bone", 60.0F ),
        1.2F * mass_attenuation_cm2_g( "muscle", 60.0F )
    );

    // Lead's K edge at 88.0 keV: attenuation jumps fourfold (NIST: 1.910 to 7.683 cm^2/g).
    EXPECT_GT(
        mass_attenuation_cm2_g( "lead", 88.5F ),
        3.5F * mass_attenuation_cm2_g( "lead", 87.5F )
    );
}

TEST_F( MaterialLibraryTest, GlassIsClearInVisibleAndOpaqueInThermal )
{
    EXPECT_NEAR( n_at( "window_glass", 589.0F ), 1.52F, 0.01F );
    EXPECT_GT( absorption_depth_m( "window_glass", 550.0F ), 0.1F ); // Clear through a window pane.
    EXPECT_LT( absorption_depth_m( "window_glass", 10'000.0F ), 1e-5F ); // Opaque within microns.
}

TEST_F( MaterialLibraryTest, MetalsReflectAndShield )
{
    EXPECT_GT( normal_reflectance( "aluminum", 550.0F ), 0.9F );
    EXPECT_GT( normal_reflectance( "copper", 650.0F ), normal_reflectance( "copper", 450.0F ) );

    // Radio: the skin depth lambda / (4 pi k) is micrometers, so metal blocks FM.
    auto const skin_depth_m
        = 2.998F / ( 4.0F * glm::pi< float32 >( ) * k_at( "copper", 2.998e9F ) );
    EXPECT_LT( skin_depth_m, 10e-6F );
}

TEST_F( MaterialLibraryTest, BuildingMaterialsFollowItuP2040 )
{
    // Concrete at 2.45 GHz: eps' = 5.24, sigma = 0.0462 f^0.7822 S/m, eps'' = 17.98 sigma / f.
    EXPECT_NEAR( n_at( "concrete", 122.4e6F ), 2.294F, 0.005F );
    EXPECT_NEAR( k_at( "concrete", 122.4e6F ), 0.149F, 0.003F );

    // Drywall is far more transparent to microwaves than concrete.
    EXPECT_LT( k_at( "drywall", 122.4e6F ), 0.5F * k_at( "concrete", 122.4e6F ) );
}

TEST_F( MaterialLibraryTest, MeasuredReflectancesLookRight )
{
    // White gypsum is bright, concrete grey, and skin redder than it is blue.
    EXPECT_GT( reflectance_at( material( "drywall" ), 550.0F )->value, 0.7F );
    EXPECT_NEAR( reflectance_at( material( "concrete" ), 550.0F )->value, 0.28F, 0.08F );
    EXPECT_GT(
        reflectance_at( material( "skin" ), 650.0F )->value,
        reflectance_at( material( "skin" ), 450.0F )->value
    );
}

} // namespace
} // namespace ltb::ems
