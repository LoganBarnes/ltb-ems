// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/validation_errors.hpp"

// external
#include <spdlog/spdlog.h>

// standard
#include <utility>

namespace ltb::ems
{

auto ValidationErrorSink::take_errors( ) -> std::vector< std::string >
{
    auto const lock = std::lock_guard{ mutex_ };
    return std::exchange( errors_, { } );
}

auto ValidationErrorSink::sink_it_( spdlog::details::log_msg const& message ) -> void
{
    // `base_sink` holds `mutex_` while this runs.
    auto const text = std::string_view{ message.payload.data( ), message.payload.size( ) };
    if ( ( message.level >= spdlog::level::err ) && text.starts_with( prefix ) )
    {
        errors_.emplace_back( text.substr( prefix.size( ) ) );
    }
}

auto ValidationErrorSink::flush_( ) -> void
{
}

auto install_validation_error_sink( ) -> std::shared_ptr< ValidationErrorSink >
{
    auto sink = std::make_shared< ValidationErrorSink >( );
    spdlog::default_logger( )->sinks( ).push_back( sink );
    return sink;
}

} // namespace ltb::ems
