// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////

// Fails any GPU test during which the Vulkan validation layer reports an error.
//
// Errors are checked when each test ends, which is after its fixture is destroyed, so
// errors from destroying objects in the wrong order are caught as well. Nothing is reported
// if the validation layer isn't enabled (release builds) or installed.

// project
#include "ltb/ems/validation_errors.hpp"

// external
#include <gtest/gtest.h>

namespace ltb::ems
{
namespace
{

/// \brief Adds a failure to any test that logged validation errors.
class FailOnValidationErrors : public ::testing::EmptyTestEventListener
{
public:
    explicit FailOnValidationErrors( std::shared_ptr< ValidationErrorSink > sink )
        : sink_( std::move( sink ) )
    {
    }

    auto OnTestStart( ::testing::TestInfo const& ) -> void override
    {
        // Anything logged between tests doesn't belong to this one.
        auto const ignored = sink_->take_errors( );
    }

    auto OnTestEnd( ::testing::TestInfo const& ) -> void override
    {
        for ( auto const& error : sink_->take_errors( ) )
        {
            ADD_FAILURE( ) << "Vulkan validation error: " << error;
        }
    }

private:
    std::shared_ptr< ValidationErrorSink > sink_;
};

/// \brief Installs the sink and the listener before any test runs.
class ValidationErrorEnvironment : public ::testing::Environment
{
public:
    auto SetUp( ) -> void override
    {
        // GoogleTest owns the listener.
        ::testing::UnitTest::GetInstance( )->listeners( ).Append(
            new FailOnValidationErrors{ install_validation_error_sink( ) }
        );
    }
};

// GoogleTest owns the environment. Registered here because the suite uses gtest_main.
[[maybe_unused]] auto* const validation_error_environment
    = ::testing::AddGlobalTestEnvironment( new ValidationErrorEnvironment{ } );

} // namespace
} // namespace ltb::ems
