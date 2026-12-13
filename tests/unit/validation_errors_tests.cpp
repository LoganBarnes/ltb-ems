// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/validation_errors.hpp"

// external
#include <gtest/gtest.h>
#include <spdlog/spdlog.h>

namespace ltb::ems
{
namespace
{

TEST( ValidationErrorSinkTest, CollectsOnlyValidationErrors )
{
    auto const sink   = std::make_shared< ValidationErrorSink >( );
    auto       logger = spdlog::logger( "validation_test", sink );

    logger.error( "{}something is wrong", ValidationErrorSink::prefix );
    logger.error( "An unrelated error" );
    logger.warn( "{}only a warning", ValidationErrorSink::prefix );

    auto const errors = sink->take_errors( );
    ASSERT_EQ( errors.size( ), 1U );
    EXPECT_EQ( errors.front( ), "something is wrong" );

    // Taken errors are forgotten.
    EXPECT_TRUE( sink->take_errors( ).empty( ) );
}

} // namespace
} // namespace ltb::ems
