#include "sorakado/ao/ao.h"

#include <sstream>

#include "sorakado/util.h"
#include "logger.h"

namespace sorakado::ao {
    Ao::Ao(sorakado::Application *parent, std::filesystem::path dir) : sorakado::Sorakado(parent, dir), menu_initializer_({nullptr, -1, {0, 0}, {0, 0, 0, 0}}) {
    }

    std::optional<lib_skeleton::sorakado::Response> Ao::sorakadoEventImmediately(const lib_skeleton::sorakado::Request &req) {
        if (req().value() == "IsPlayingAnimation" && req(0) && req(1)) {
            int side;
            util::to_x(req(0).value(), side);
            lib_skeleton::sorakado::Response res = {200, "OK"};
            animation_key_t key = {side, req(1).value()};
            if (defer_animation_.contains(key)) {
                res() = static_cast<int>(true);
            }
            else {
                bool playing = isPlayingAnimation(side, req(1).value());
                res() = static_cast<int>(playing);
            }
            return res;
        }
        if (req().value() == "GetActiveAnimationList" && req(0)) {
            int side;
            util::to_x(req(0).value(), side);
            auto list = getActiveAnimationList(side);
            std::ostringstream oss;
            for (auto id : list) {
                oss << id << ",";
            }
            auto s = oss.str();
            if (s.empty()) {
                lib_skeleton::sorakado::Response res = {204, "No Content"};
                return res;
            }
            else {
                lib_skeleton::sorakado::Response res = {200, "OK"};
                res() = s.substr(0, s.length() - 1);
                return res;
            }
        }
        if (req().value() == "InvokeAnimation" && req(0) && req(1) && req(2)) {
            int side;
            util::to_x(req(0).value(), side);
            auto id = req(1).value();
            animation_key_t key = {side, id};
            if (req(2).value() == "start") {
                defer_animation_.emplace(key);
            }
        }
        return std::nullopt;
    }

    void Ao::sorakadoEvent(const std::vector<std::string> &args) {
        if (args[0] == "Reload") {
            reload();
        }
        else if (args[0] == "Create") {
            int side;
            util::to_x(args[1], side);
            create(side);
        }
        else if (args[0] == "Show") {
            int side;
            util::to_x(args[1], side);
            show(side);
        }
        else if (args[0] == "Hide" && args.size() == 2) {
            int side;
            util::to_x(args[1], side);
            hide(side);
        }
        else if (args[0] == "SetSurfaceID") {
            int side;
            util::to_x(args[1], side);
            setSurfaceID(side, args[2]);
        }
        else if (args[0] == "ConfigurationChanged") {
            for (int i = 1; i < args.size(); i++) {
                auto value = args[i];
                auto pos = value.find(',');
                if (pos == std::string::npos) {
                    continue;
                }
                auto key = value.substr(0, pos);
                value = value.substr(pos + 1);
                if (key == "scale") {
                    int v;
                    util::to_x(value, v);
                    setScale(v);
                    clearCache();
                }
            }
        }
        else if (args[0] == "NotifyMenuInfo" && args.size() == 3) {
            Json::Reader reader;
            Json::Value value;
            reader.parse(args[1], value);
            if (args[2] == "false") {
                auto data = parseMenuInfo(value, getDressUpList());
                createMenu(data);
            }
            else {
                Json::Value list(Json::arrayValue);
                auto l = getDressUpList();
                for (const auto &v : l) {
                    std::visit([&](const auto &e) {
                        Json::Value item;
                        item["type"] = "item";
                        item["caption"] = e.caption;
                        item["valid"] = true;
                        item["command"] = "";
                        item["args"] = e.caption;
                        list.append(item);
                    }, v);
                }
                for (int i = 0; !value[i].isNull(); i++) {
                    if (value[i]["type"].asString() != "dressup") {
                        continue;
                    }
                    value[i]["type"] = "submenu";
                    value[i]["list"] = list;
                }
                Json::StreamWriterBuilder builder;
                builder["indentation"] = "";
                std::vector<std::string> args = {Json::writeString(builder, value), util::to_s(menu_initializer_.pos.x), util::to_s(menu_initializer_.pos.y)};
                directsstp::Request req = {"EXECUTE", "OpenDefaultMenu", args};
                enqueueDirectSSTP({req});
            }
        }
        else if (args[0] == "InvokeAnimation" && args.size() >= 4) {
            int side, x = 0, y = 0;
            util::to_x(args[1], side);
            if (args[3] == "start") {
                animation_key_t key = {side, args[2]};
                defer_animation_.erase(key);
                startAnimation(side, args[2]);
            }
            else if (args[3] == "clear" || args[3] == "stop") {
                clearAnimation(side, args[2]);
            }
            else if (args[3] == "pause") {
                pauseAnimation(side, args[2]);
            }
            else if (args[3] == "resume") {
                resumeAnimation(side, args[2]);
            }
            else if (args[3] == "offset" && args.size() == 6) {
                util::to_x(args[4], x);
                util::to_x(args[5], y);
                offsetAnimation(side, args[2], x, y);
            }
        }
        else if (args[0] == "Bind") {
            std::vector<std::string> list;
            for (int i = 0; i + 6 < args.size(); i += 6) {
                int side;
                BindFlag flag = BindFlag::Toggle;
                auto arg = args[i + 5];
                if (arg == "true") {
                    flag = BindFlag::True;
                }
                else if (arg == "false") {
                    flag = BindFlag::False;
                }
                util::to_x(args[i + 1], side);
                bind(side, args[i + 2], args[i + 3], args[i + 4], flag);
                bool is_binding = isBinding(side, args[i + 2], args[i + 3]);
                std::vector<std::string> a = {
                    args[i + 1],
                    args[i + 3],
                    (is_binding ? "1" : "0"),
                    args[i + 2],
                    args[i + 4]
                };
                if (args[i + 6] != "false" || (args.size() / 6) >= 100) {
                    continue;
                }
                directsstp::Request req = {"NOTIFY", "OnDressupChanged", a};
                enqueueDirectSSTP({req});
                std::ostringstream oss;
                oss << args[i + 1] << "\x01" << args[i + 2] << "\x01"
                    << args[i + 3] << "\x01" << "\x01"
                    << (is_binding ? "1" : "0") << "\x01" << "";
                list.push_back(oss.str());
            }
            if (!list.empty()) {
                directsstp::Request req = {"NOTIFY", "OnNotifyDressupInfo", list};
                enqueueDirectSSTP({req});
            }
        }
        else if (args[0] == "OnScopeChange") {
        }
        else if (args[0] == "OnScriptBegin") {
        }
        else if (args[0] == "OnScriptEnd") {
        }
        else if (args[0] == "Raise") {
            int side;
            util::to_x(args[1], side);
            raise(side);
        }
        else if (args[0] == "Move" && args.size() >= 9) {
            int side = -1;
            util::to_x(args[1], side);
            bool is_async = args[2] == "true";
            std::string x = args[3];
            std::string y = args[4];
            int time = 0;
            util::to_x(args[5], time);
            std::string base = args[6];
            std::string base_offset = args[7];
            std::string move_offset = args[8];
            std::vector<std::string> options;
            for (int i = 9; i < args.size(); i++) {
                options.push_back(args[i]);
            }
            LOG("ao.move");
            move(side, is_async, x, y, time, base, base_offset, move_offset, options);
        }
    }

    void Ao::reserveMenu(window_t parent, int side, Position pos, Rect r) {
        LOG("reserve.ao", pos.x, pos.y);
        menu_initializer_ = {parent, side, pos, r};
    }
}
