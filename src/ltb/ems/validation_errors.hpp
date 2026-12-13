// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#pragma once

// external
#include <spdlog/sinks/base_sink.h>

// standard
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace ltb::ems
{

/// \brief Collects the Vulkan validation errors that are logged.
///
/// `vlk::Instance` logs validation messages with spdlog as `Validation Layer: ...`. Only
/// debug builds load the validation layer, so release builds never report any.
class ValidationErrorSink : public spdlog::sinks::base_sink< std::mutex >
{
public:
    static constexpr auto prefix = std::string_view{ "Validation Layer: " };

    /// \brief Returns the errors logged since the last call, and forgets them.
    auto take_errors( ) -> std::vector< std::string >;

protected:
    auto sink_it_( spdlog::details::log_msg const& message ) -> void override;
    auto flush_( ) -> void override;

private:
    std::vector< std::string > errors_ = { };
};

/// \brief Adds a new sink to the default logger and returns it.
auto install_validation_error_sink( ) -> std::shared_ptr< ValidationErrorSink >;

} // namespace ltb::ems
