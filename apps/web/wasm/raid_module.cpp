// One engine session per Web Worker. The scheduler assigns non-overlapping
// iteration ranges, so workers never need SharedArrayBuffer or a server.
#include "src/core/runtime/target_timeline.hpp"
#include "src/raid/team.hpp"

namespace {
using namespace JX3DPS::raid;

Json dispatch(const Json &message)
{
    static std::unique_ptr<BatchSession> session;
    if (message.contains("catalog")) {
        auto data         = Catalog();
        data["maxPhases"] = JX3DPS::runtime::MaximumTargetEvents;
        data["foods"]     = {
            { "tank", SupportFoods(true)  },
            { "heal", SupportFoods(false) }
        };
        return data;
    }
    if (message.contains("team")) {
        auto request = Request(message.at("team"), message.value("excludeId", 0), message.value("excludeEffect", -1));
        if (message.contains("watch")) {
            request["watch"] = message.at("watch");
            return Trace(request);
        }
        return request;
    }
    if (message.contains("prepare")) {
        session.reset();
        session = std::make_unique<BatchSession>(message.at("prepare"), message.value("baselineMask", ~0u), message.value("compileRotations", true));
        return Json::object();
    }
    if (!session) {
        throw std::invalid_argument("请先载入团队");
    }
    return session->RunBlock(message.at("start"), message.at("size"), message.at("paired"));
}
} // namespace

extern "C" const char *raid_request(const char *input)
{
    static std::string reply;
    try {
        reply = dispatch(Json::parse(input)).dump();
    } catch (const std::exception &error) {
        reply = Json{
            { "error", error.what() }
        }.dump(-1, ' ', false, Json::error_handler_t::replace);
    }
    return reply.c_str();
}
