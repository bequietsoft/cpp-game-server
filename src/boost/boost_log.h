#pragma once

#include <boost/log/core.hpp>
#include <boost/log/trivial.hpp>
#include <boost/log/expressions.hpp>
#include <boost/log/sources/severity_logger.hpp>
#include <boost/log/utility/setup/common_attributes.hpp>
#include <boost/log/utility/setup/console.hpp>
#include <boost/log/utility/manipulators/add_value.hpp>
#include <boost/log/utility/formatting_ostream.hpp>
#include <boost/date_time/posix_time/posix_time.hpp>
#include <boost/json.hpp>

#include <string>

namespace json = boost::json;
namespace expr = boost::log::expressions;

using namespace std::literals;

BOOST_LOG_ATTRIBUTE_KEYWORD(additional_data, "AdditionalData", json::value)
BOOST_LOG_ATTRIBUTE_KEYWORD(log_timestamp, "TimeStamp", boost::posix_time::ptime)

namespace boost::log {

inline void InitBoostLog() {
    boost::log::add_common_attributes();

    auto sink = boost::log::add_console_log(std::cout,
        boost::log::keywords::auto_flush = true);

    sink->set_formatter(
        [](boost::log::record_view const& rec, boost::log::formatting_ostream& strm) {
            json::object log_obj;

            auto ts = rec[log_timestamp];
            if (ts) {
                log_obj["timestamp"] = boost::posix_time::to_iso_extended_string(*ts);
            }

            auto data = rec[additional_data];
            if (data) {
                log_obj["data"] = *data;
            } 
            else {
                log_obj["data"] = json::object{};
            }

            auto msg = rec[expr::smessage];
            if (msg) {
                log_obj["message"] = *msg;
            }

            strm << json::serialize(log_obj);
        }
    );
}

}  // namespace boost::log
